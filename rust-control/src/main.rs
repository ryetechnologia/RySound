use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::collections::BTreeMap;
use std::fs;
use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, atomic::{AtomicUsize, Ordering}};
use std::thread;
use std::time::Duration;

const MAX_BODY: usize = 16 * 1024;
const MAX_HEADER: usize = 8 * 1024;

#[derive(Clone, Serialize, Deserialize)]
struct Profile {
    gain_db: f32,
    limiter_ceiling: f32,
}

#[derive(Clone, Serialize, Deserialize)]
struct Config {
    schema: u32,
    active_profile: String,
    profiles: BTreeMap<String, Profile>,
}

impl Default for Config {
    fn default() -> Self {
        let mut profiles = BTreeMap::new();
        profiles.insert("neutral".into(), Profile { gain_db: 0.0, limiter_ceiling: 0.98 });
        profiles.insert("punch".into(), Profile { gain_db: 2.0, limiter_ceiling: 0.92 });
        profiles.insert("night".into(), Profile { gain_db: -6.0, limiter_ceiling: 0.85 });
        profiles.insert("headroom".into(), Profile { gain_db: -3.0, limiter_ceiling: 0.99 });
        Self { schema: 1, active_profile: "neutral".into(), profiles }
    }
}

struct App {
    root: PathBuf,
    config_path: PathBuf,
    config: Mutex<Config>,
    active_connections: AtomicUsize,
}

fn save_config(path: &Path, config: &Config) -> std::io::Result<()> {
    if let Some(parent) = path.parent() { fs::create_dir_all(parent)?; }
    let temp = path.with_extension("json.tmp");
    let bytes = serde_json::to_vec_pretty(config).map_err(std::io::Error::other)?;
    fs::write(&temp, bytes)?;
    fs::rename(temp, path)
}

fn valid_profile(profile: &Profile) -> bool {
    profile.gain_db.is_finite()
        && (-24.0..=12.0).contains(&profile.gain_db)
        && profile.limiter_ceiling.is_finite()
        && (0.05..=1.0).contains(&profile.limiter_ceiling)
}

fn load_config(path: &Path) -> Config {
    let Some(mut config) = fs::read(path).ok()
        .and_then(|v| serde_json::from_slice::<Config>(&v).ok()) else {
        return Config::default();
    };
    if config.schema != 1 || config.profiles.is_empty() || config.profiles.len() > 16
        || config.profiles.values().any(|profile| !valid_profile(profile)) {
        return Config::default();
    }
    for (name, profile) in Config::default().profiles {
        config.profiles.entry(name).or_insert(profile);
    }
    if !config.profiles.contains_key(&config.active_profile) {
        config.active_profile = "neutral".into();
    }
    config
}

fn response(stream: &mut TcpStream, status: &str, mime: &str, body: &[u8]) {
    let head = format!(
        "HTTP/1.1 {status}\r\nContent-Type: {mime}\r\nContent-Length: {}\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type\r\nAccess-Control-Max-Age: 600\r\nConnection: close\r\n\r\n",
        body.len()
    );
    let _ = stream.write_all(head.as_bytes());
    let _ = stream.write_all(body);
}

fn json_response(stream: &mut TcpStream, status: &str, value: Value) {
    response(stream, status, "application/json; charset=utf-8", value.to_string().as_bytes());
}

fn read_request(stream: &mut TcpStream) -> std::io::Result<(String, String, Vec<u8>)> {
    let mut data = Vec::with_capacity(4096);
    let mut chunk = [0u8; 2048];
    let header_end;
    loop {
        let n = stream.read(&mut chunk)?;
        if n == 0 { return Err(std::io::Error::new(std::io::ErrorKind::UnexpectedEof, "closed")); }
        data.extend_from_slice(&chunk[..n]);
        if data.len() > MAX_HEADER + MAX_BODY {
            return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, "request too large"));
        }
        if let Some(pos) = data.windows(4).position(|w| w == b"\r\n\r\n") {
            header_end = pos + 4;
            break;
        }
        if data.len() > MAX_HEADER {
            return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, "headers too large"));
        }
    }
    let header = String::from_utf8_lossy(&data[..header_end]);
    let mut lines = header.lines();
    let mut first = lines.next().unwrap_or("").split_whitespace();
    let method = first.next().unwrap_or("").to_string();
    let path = first.next().unwrap_or("/").split('?').next().unwrap_or("/").to_string();
    let mut content_len = 0usize;
    for line in lines {
        if let Some((k, v)) = line.split_once(':') {
            if k.eq_ignore_ascii_case("content-length") {
                content_len = v.trim().parse().unwrap_or(0);
            }
        }
    }
    if content_len > MAX_BODY {
        return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, "body too large"));
    }
    while data.len() < header_end + content_len {
        let n = stream.read(&mut chunk)?;
        if n == 0 { break; }
        data.extend_from_slice(&chunk[..n]);
    }
    if data.len() < header_end + content_len {
        return Err(std::io::Error::new(std::io::ErrorKind::UnexpectedEof, "short body"));
    }
    Ok((method, path, data[header_end..header_end + content_len].to_vec()))
}

fn property(name: &str) -> String {
    std::process::Command::new("getprop").arg(name).output().ok()
        .filter(|output| output.status.success())
        .map(|output| String::from_utf8_lossy(&output.stdout).trim().to_string())
        .unwrap_or_default()
}

fn command_output(program: &str, args: &[&str]) -> String {
    std::process::Command::new(program).args(args).output().ok()
        .filter(|output| output.status.success())
        .map(|output| String::from_utf8_lossy(&output.stdout).trim().to_string())
        .filter(|value| !value.is_empty())
        .unwrap_or_else(|| "unknown".into())
}

fn process_selinux_context(process_name: &str) -> String {
    let pid_output = command_output("pidof", &[process_name]);
    let pid = pid_output.split_whitespace().next().unwrap_or("unknown");
    if pid == "unknown" || !pid.bytes().all(|byte| byte.is_ascii_digit()) {
        return "unknown".into();
    }
    std::fs::read_to_string(format!("/proc/{pid}/attr/current"))
        .map(|value| value.trim().to_string())
        .ok().filter(|value| !value.is_empty())
        .unwrap_or_else(|| "unknown".into())
}

fn platform_diagnostics() -> Value {
    // File presence and SELinux labels are diagnostic only; neither proves
    // that a permitted daemon-to-audio-server IPC route exists.
    let daemon_selinux_context = command_output("id", &["-Z"]);
    let audio_server_selinux_context = process_selinux_context("audioserver");
    let selinux_mode = command_output("getenforce", &[]);
    let candidates = [        "/vendor/etc/audio_effects.xml",
        "/odm/etc/audio_effects.xml",
        "/system/etc/audio_effects.xml",
        "/vendor/etc/audio_effects.conf",
        "/odm/etc/audio_effects.conf",
        "/system/etc/audio_effects.conf",
    ];
    let found: Vec<&str> = candidates.iter().copied()
        .filter(|path| Path::new(path).is_file()).collect();
    json!({
        "android_sdk": property("ro.build.version.sdk"),
        "cpu_abi": property("ro.product.cpu.abi"),
        "hardware": property("ro.hardware"),
        "selinux_mode": selinux_mode,
        "daemon_selinux_context": daemon_selinux_context,
        "audio_server_selinux_context": audio_server_selinux_context,
        "audio_effect_config_files": found,
        "legacy_adapter_shipped": true,
        "integration_state": "not_integrated",
        "diagnostic_note": "Audio policy file presence does not prove ABI compatibility, registration, attachment, or live processing."
    })
}

// No daemon-to-AudioFlinger transport is enabled in the generic root module.
// A legacy effect handle is process-local; the daemon cannot invoke it directly.
// Keep this fail-closed until a platform-owned Binder/AIDL route is integrated.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum ControlLinkState {
    Unavailable,
}
impl ControlLinkState {
    fn as_str(self) -> &'static str {
        match self { Self::Unavailable => "unavailable" }
    }
    fn apply(self, _profile: &Profile) -> Result<(), &'static str> {
        match self {
            Self::Unavailable => Err("no_supported_audio_server_control_transport"),
        }
    }
}
fn control_link_state() -> ControlLinkState { ControlLinkState::Unavailable }

fn status(app: &App) -> Value {
    let cfg = app.config.lock().unwrap();
    let active = cfg.profiles.get(&cfg.active_profile).cloned().unwrap_or(Profile { gain_db: 0.0, limiter_ceiling: 0.98 });
    let control = control_link_state();
    json!({
        "ok": true,
        "service": "running",
        "dsp_core_shipped": true,
        "playback_hook_active": false,
        "control_channel": control.as_str(),
        "settings_persisted": true,
        "settings_applied_to_dsp": false,
        "playback_note": "Settings are stored locally but are NOT applied to the AudioEffect instance: no SELinux-validated daemon-to-audio-server control transport is available.",
        "platform_diagnostics": platform_diagnostics(),
        "active_profile": cfg.active_profile,
        "gain_db": active.gain_db,
        "limiter_ceiling": active.limiter_ceiling,
        "profiles": cfg.profiles
    })
}

fn handle(mut stream: TcpStream, app: Arc<App>) {
    let _ = stream.set_read_timeout(Some(Duration::from_secs(5)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(5)));
    let request = read_request(&mut stream);
    let (method, route, body) = match request {
        Ok(v) => v,
        Err(_) => { response(&mut stream, "400 Bad Request", "text/plain", b"Bad Request"); return; }
    };

    if method == "OPTIONS" && (route == "/api/status" || route == "/api/settings") {
        response(&mut stream, "204 No Content", "text/plain; charset=utf-8", b"");
        return;
    }

    if method == "GET" && route == "/api/status" {
        json_response(&mut stream, "200 OK", status(&app));
        return;
    }

    if method == "POST" && route == "/api/settings" {
        let parsed: Value = match serde_json::from_slice(&body) {
            Ok(v) => v,
            Err(_) => { json_response(&mut stream, "400 Bad Request", json!({"ok":false,"error":"invalid JSON"})); return; }
        };
        let profile_name = match parsed.get("profile").and_then(Value::as_str) {
            Some(value) => value,
            None => {
                json_response(&mut stream, "400 Bad Request", json!({"ok":false,"error":"profile_required"}));
                return;
            }
        };
        if !["neutral", "punch", "night", "headroom"].contains(&profile_name) {
            json_response(&mut stream, "400 Bad Request", json!({"ok":false,"error":"unknown_profile"}));
            return;
        }
        let gain = match parsed.get("gain_db").and_then(Value::as_f64) {
            Some(value) => value as f32,
            None => {
                json_response(&mut stream, "400 Bad Request", json!({"ok":false,"error":"gain_db_required_number"}));
                return;
            }
        };
        let ceiling = match parsed.get("limiter_ceiling").and_then(Value::as_f64) {
            Some(value) => value as f32,
            None => {
                json_response(&mut stream, "400 Bad Request", json!({"ok":false,"error":"limiter_ceiling_required_number"}));
                return;
            }
        };
        if !gain.is_finite() || !(-24.0..=12.0).contains(&gain) || !ceiling.is_finite() || !(0.05..=1.0).contains(&ceiling) {
            json_response(&mut stream, "422 Unprocessable Content", json!({"ok":false,"error":"gain must be -24..12 dB and ceiling 0.05..1.0"}));
            return;
        }
        let mut cfg = app.config.lock().unwrap();
        let mut candidate = cfg.clone();
        candidate.active_profile = profile_name.to_string();
        candidate.profiles.insert(profile_name.to_string(), Profile { gain_db: gain, limiter_ceiling: ceiling });

        // Persist the candidate before publishing it to in-memory state. A disk
        // error must not leave the UI reporting failure while runtime status
        // silently reflects values that were never saved.
        if let Err(error) = save_config(&app.config_path, &candidate) {
            drop(cfg);
            json_response(&mut stream, "500 Internal Server Error", json!({
                "ok": false,
                "saved": false,
                "applied": false,
                "error": "configuration_persistence_failed",
                "detail": error.to_string()
            }));
            return;
        }

        *cfg = candidate;
        let applied = control_link_state().apply(&Profile { gain_db: gain, limiter_ceiling: ceiling }).is_ok();
        drop(cfg);
        json_response(&mut stream, "200 OK", json!({
            "ok": true, "saved": true, "applied": applied,
            "control_channel": control_link_state().as_str(),
            "playback_hook_active": false,
            "error": if applied { Value::Null } else { json!("no_supported_audio_server_control_transport") },
            "message": if applied {
                "Settings saved and acknowledged by the AudioEffect control channel."
            } else {
                "Settings saved locally only. DSP application failed closed because no SELinux-validated AudioEffect control channel is available."
            }
        }));
        return;
    }

    if method != "GET" {
        json_response(&mut stream, "405 Method Not Allowed", json!({"ok":false,"error":"method not allowed"}));
        return;
    }

    let requested = if route == "/" { "index.html" } else { route.trim_start_matches('/') };
    let candidate = app.root.join(requested);
    let canonical_root = match fs::canonicalize(&app.root) {
        Ok(p) => p,
        Err(_) => { response(&mut stream, "503 Service Unavailable", "text/plain", b"Web root unavailable"); return; }
    };
    let canonical_file = match fs::canonicalize(&candidate) {
        Ok(p) if p.starts_with(&canonical_root) && p.is_file() => p,
        _ => { response(&mut stream, "404 Not Found", "text/plain", b"Not Found"); return; }
    };
    let bytes = match fs::read(&canonical_file) {
        Ok(v) => v,
        Err(_) => { response(&mut stream, "500 Internal Server Error", "text/plain", b"Read failed"); return; }
    };
    let mime = match canonical_file.extension().and_then(|s| s.to_str()).unwrap_or("") {
        "html" => "text/html; charset=utf-8",
        "css" => "text/css; charset=utf-8",
        "js" => "application/javascript; charset=utf-8",
        "svg" => "image/svg+xml",
        "json" => "application/json; charset=utf-8",
        _ => "application/octet-stream",
    };
    response(&mut stream, "200 OK", mime, &bytes);
}

fn arg_value(args: &[String], key: &str, default: &str) -> String {
    args.windows(2).find(|w| w[0] == key).map(|w| w[1].clone()).unwrap_or_else(|| default.into())
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let root = PathBuf::from(arg_value(&args, "--root", "/data/adb/modules/rysound_universal/webroot"));
    let config_path = PathBuf::from(arg_value(&args, "--config", "/data/adb/rysound/config.json"));
    let bind = arg_value(&args, "--bind", "127.0.0.1:8765");
    let config = load_config(&config_path);
    let app = Arc::new(App { root, config_path, config: Mutex::new(config), active_connections: AtomicUsize::new(0) });
    let listener = TcpListener::bind(&bind).unwrap_or_else(|e| {
        eprintln!("RySound cannot bind {bind}: {e}");
        std::process::exit(2);
    });
    eprintln!("RySound Rust control service listening on {bind}");
    for stream in listener.incoming() {
        if let Ok(mut stream) = stream {
            // Bound local clients so a buggy app cannot create unbounded threads.
            if app.active_connections.fetch_add(1, Ordering::AcqRel) >= 8 {
                app.active_connections.fetch_sub(1, Ordering::AcqRel);
                response(&mut stream, "503 Service Unavailable", "text/plain; charset=utf-8", b"RySound busy");
                continue;
            }
            let state = Arc::clone(&app);
            let worker_state = Arc::clone(&state);
            let spawned = thread::Builder::new().name("rysound-http".into()).spawn(move || {
                handle(stream, worker_state.clone());
                worker_state.active_connections.fetch_sub(1, Ordering::AcqRel);
            });
            if spawned.is_err() {
                state.active_connections.fetch_sub(1, Ordering::AcqRel);
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn platform_diagnostics_never_claim_unverified_playback_support() {
        let diagnostics = platform_diagnostics();
        assert_eq!(diagnostics["integration_state"], "not_integrated");
        assert_eq!(diagnostics["legacy_adapter_shipped"], true);
        assert!(diagnostics["audio_effect_config_files"].is_array());
        assert!(diagnostics["diagnostic_note"].as_str().unwrap().contains("does not prove"));
    }

    fn exercise_http(app: Arc<App>, request: &str) -> String {
        let listener = TcpListener::bind("127.0.0.1:0").expect("bind test listener");
        let address = listener.local_addr().expect("test listener address");
        let worker = thread::spawn(move || {
            let (stream, _) = listener.accept().expect("accept test request");
            handle(stream, app);
        });
        let mut client = TcpStream::connect(address).expect("connect test client");
        client.write_all(request.as_bytes()).expect("write test request");
        let mut response = String::new();
        client.read_to_string(&mut response).expect("read test response");
        worker.join().expect("HTTP handler thread");
        response
    }

    #[test]
    fn settings_http_persists_but_never_claims_dsp_application_without_ipc() {
        let config_path = std::env::temp_dir().join(format!(
            "rysound-http-config-{}.json", std::process::id()
        ));
        let app = Arc::new(App {
            root: std::env::temp_dir(),
            config_path: config_path.clone(),
            config: Mutex::new(Config::default()),
            active_connections: AtomicUsize::new(0),
        });
        let body = r#"{"profile":"punch","gain_db":2.5,"limiter_ceiling":0.91}"#;
        let request = format!(
            "POST /api/settings HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{}",
            body.len(), body
        );
        let response = exercise_http(Arc::clone(&app), &request);
        assert!(response.starts_with("HTTP/1.1 200 OK"));
        let response_body = response.split("\r\n\r\n").nth(1).expect("JSON response body");
        let value: Value = serde_json::from_str(response_body).expect("valid JSON response");
        assert_eq!(value["saved"], true);
        assert_eq!(value["applied"], false);
        assert_eq!(value["control_channel"], "unavailable");
        assert!(config_path.is_file());

        let status_request = "GET /api/status HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
        let status_response = exercise_http(app, status_request);
        let status_body = status_response.split("\r\n\r\n").nth(1).expect("status body");
        let status: Value = serde_json::from_str(status_body).expect("valid status JSON");
        assert_eq!(status["settings_applied_to_dsp"], false);
        assert_eq!(status["control_channel"], "unavailable");
        let _ = fs::remove_file(config_path);
    }

    #[test]
    fn failed_persistence_does_not_publish_unsaved_runtime_settings() {
        let blocker = std::env::temp_dir().join(format!(
            "rysound-config-blocker-{}", std::process::id()
        ));
        let _ = fs::remove_file(&blocker);
        fs::write(&blocker, b"not a directory").expect("create persistence blocker");
        let config_path = blocker.join("config.json");
        let app = Arc::new(App {
            root: std::env::temp_dir(),
            config_path,
            config: Mutex::new(Config::default()),
            active_connections: AtomicUsize::new(0),
        });
        let body = r#"{"profile":"punch","gain_db":5.0,"limiter_ceiling":0.9}"#;
        let request = format!(
            "POST /api/settings HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{}",
            body.len(), body
        );
        let response = exercise_http(Arc::clone(&app), &request);
        assert!(response.starts_with("HTTP/1.1 500 Internal Server Error"));
        let response_body = response.split("\r\n\r\n").nth(1).expect("error JSON response body");
        let error_value: Value = serde_json::from_str(response_body).expect("valid error JSON");
        assert_eq!(error_value["saved"], false);
        let cfg = app.config.lock().unwrap();
        assert_eq!(cfg.active_profile, "neutral");
        assert_eq!(cfg.profiles["punch"].gain_db, 2.0);
        drop(cfg);
        let _ = fs::remove_file(blocker);
    }

    #[test]
    fn settings_http_rejects_missing_or_wrongly_typed_fields() {
        let config_path = std::env::temp_dir().join(format!(
            "rysound-invalid-http-config-{}.json", std::process::id()
        ));
        let _ = fs::remove_file(&config_path);
        let app = Arc::new(App {
            root: std::env::temp_dir(),
            config_path: config_path.clone(),
            config: Mutex::new(Config::default()),
            active_connections: AtomicUsize::new(0),
        });
        let invalid_bodies = [
            r#"{"gain_db":1.0,"limiter_ceiling":0.9}"#,
            r#"{"profile":"punch","limiter_ceiling":0.9}"#,
            r#"{"profile":"punch","gain_db":1.0}"#,
            r#"{"profile":"punch","gain_db":"loud","limiter_ceiling":0.9}"#,
            r#"{"profile":"unknown","gain_db":1.0,"limiter_ceiling":0.9}"#,
        ];
        for body in invalid_bodies {
            let request = format!(
                "POST /api/settings HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{}",
                body.len(), body
            );
            let response = exercise_http(Arc::clone(&app), &request);
            assert!(response.starts_with("HTTP/1.1 400 Bad Request"));
        }
        let cfg = app.config.lock().unwrap();
        assert_eq!(cfg.active_profile, "neutral");
        assert_eq!(cfg.profiles["neutral"].gain_db, 0.0);
        drop(cfg);
        assert!(!config_path.exists());
    }

    #[test]
    fn control_channel_fails_closed_without_audio_server_transport() {
        let link = control_link_state();
        let profile = Config::default().profiles["neutral"].clone();
        assert_eq!(link.as_str(), "unavailable");
        assert_eq!(link.apply(&profile), Err("no_supported_audio_server_control_transport"));
    }

    #[test]
    fn default_profiles_stay_within_engine_bounds() {
        let config = Config::default();
        assert_eq!(config.active_profile, "neutral");
        for profile in config.profiles.values() {
            assert!((-24.0..=12.0).contains(&profile.gain_db));
            assert!((0.05..=1.0).contains(&profile.limiter_ceiling));
        }
    }

    #[test]
    fn invalid_persisted_profile_is_replaced_with_safe_defaults() {
        let path = std::env::temp_dir().join(format!("rysound-config-{}.json", std::process::id()));
        let invalid = serde_json::json!({
            "schema": 1,
            "active_profile": "punch",
            "profiles": {
                "punch": { "gain_db": 99.0, "limiter_ceiling": 0.9 }
            }
        });
        fs::write(&path, invalid.to_string()).expect("write invalid config");
        let loaded = load_config(&path);
        assert_eq!(loaded.active_profile, "neutral");
        assert_eq!(loaded.profiles["neutral"].gain_db, 0.0);
        let _ = fs::remove_file(path);
    }
}
