use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::collections::BTreeMap;
use std::ffi::{c_char, c_int, c_void, CString};
use std::fs::{self, OpenOptions};
use std::io::{Read, Seek, SeekFrom, Write};
use std::net::{TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex, atomic::{AtomicBool, AtomicUsize, Ordering}};
use std::thread;
use std::time::Duration;

const MAX_BODY: usize = 16 * 1024;
const MAX_HEADER: usize = 8 * 1024;
const SHARED_STATE_MAGIC: u32 = 0x3159_5352; // RYS1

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

#[link(name = "dl")]
extern "C" {
    fn dlopen(filename: *const c_char, flags: c_int) -> *mut c_void;
    fn dlsym(handle: *mut c_void, symbol: *const c_char) -> *mut c_void;
}
type SetGain = unsafe extern "C" fn(f32) -> i32;
type SetLimiter = unsafe extern "C" fn(f32) -> i32;

struct Engine {
    loaded: bool,
    set_gain: Option<SetGain>,
    set_limiter: Option<SetLimiter>,
}

impl Engine {
    fn load(path: &Path) -> Self {
        let Ok(cpath) = CString::new(path.to_string_lossy().as_bytes()) else {
            return Self { loaded: false, set_gain: None, set_limiter: None };
        };
        unsafe {
            let handle = dlopen(cpath.as_ptr(), 2);
            if handle.is_null() {
                return Self { loaded: false, set_gain: None, set_limiter: None };
            }
            let gain = dlsym(handle, b"rysound_set_gain\0".as_ptr() as *const c_char);
            let limiter = dlsym(handle, b"rysound_set_limiter\0".as_ptr() as *const c_char);
            if gain.is_null() || limiter.is_null() {
                return Self { loaded: false, set_gain: None, set_limiter: None };
            }
            Self {
                loaded: true,
                set_gain: Some(std::mem::transmute::<*mut c_void, SetGain>(gain)),
                set_limiter: Some(std::mem::transmute::<*mut c_void, SetLimiter>(limiter)),
            }
        }
    }

    fn apply(&self, profile: &Profile) -> bool {
        if !self.loaded { return false; }
        unsafe {
            let a = self.set_gain.map(|f| f(profile.gain_db) == 0).unwrap_or(false);
            let b = self.set_limiter.map(|f| f(profile.limiter_ceiling) == 0).unwrap_or(false);
            a && b
        }
    }
}

struct App {
    root: PathBuf,
    config_path: PathBuf,
    state_path: PathBuf,
    state_ready: AtomicBool,
    config: Mutex<Config>,
    engine: Engine,
    active_connections: AtomicUsize,
}

fn save_config(path: &Path, config: &Config) -> std::io::Result<()> {
    if let Some(parent) = path.parent() { fs::create_dir_all(parent)?; }
    let temp = path.with_extension("json.tmp");
    let bytes = serde_json::to_vec_pretty(config).map_err(std::io::Error::other)?;
    fs::write(&temp, bytes)?;
    fs::rename(temp, path)
}

fn load_config(path: &Path) -> Config {
    fs::read(path).ok()
        .and_then(|v| serde_json::from_slice::<Config>(&v).ok())
        .unwrap_or_default()
}

// Shared 20-byte seqlock record. AudioEffect maps it read-only and reads it
// without file I/O or locks from the real-time processing callback.
fn write_shared_state(path: &Path, profile: &Profile) -> std::io::Result<()> {
    if let Some(parent) = path.parent() { fs::create_dir_all(parent)?; }
    let mut file = OpenOptions::new().read(true).write(true).create(true).open(path)?;
    file.set_len(20)?;
    let mut seq_bytes = [0u8; 4];
    file.seek(SeekFrom::Start(0))?;
    let current = if file.read_exact(&mut seq_bytes).is_ok() {
        u32::from_le_bytes(seq_bytes)
    } else { 0 };
    let odd = if current & 1 == 0 { current.wrapping_add(1) } else { current.wrapping_add(2) };
    let even = odd.wrapping_add(1);
    file.seek(SeekFrom::Start(0))?;
    file.write_all(&odd.to_le_bytes())?;
    file.seek(SeekFrom::Start(4))?;
    file.write_all(&SHARED_STATE_MAGIC.to_le_bytes())?;
    file.write_all(&profile.gain_db.to_bits().to_le_bytes())?;
    file.write_all(&profile.limiter_ceiling.to_bits().to_le_bytes())?;
    file.write_all(&1u32.to_le_bytes())?;
    file.seek(SeekFrom::Start(0))?;
    file.write_all(&even.to_le_bytes())?;
    file.sync_data()?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        fs::set_permissions(path, fs::Permissions::from_mode(0o644))?;
    }
    Ok(())
}

fn response(stream: &mut TcpStream, status: &str, mime: &str, body: &[u8]) {
    let head = format!(
        "HTTP/1.1 {status}\r\nContent-Type: {mime}\r\nContent-Length: {}\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n",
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

fn status(app: &App) -> Value {
    let cfg = app.config.lock().unwrap();
    let active = cfg.profiles.get(&cfg.active_profile).cloned().unwrap_or(Profile { gain_db: 0.0, limiter_ceiling: 0.98 });
    json!({
        "ok": true,
        "service": "running",
        "engine_library_loaded": app.engine.loaded,
        "shared_state_ready": app.state_ready.load(Ordering::Relaxed),
        "playback_hook_active": false,
        "playback_note": "DSP library controls are available, but Android playback integration is not registered on this device build.",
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

    if method == "GET" && route == "/api/status" {
        json_response(&mut stream, "200 OK", status(&app));
        return;
    }

    if method == "POST" && route == "/api/settings" {
        let parsed: Value = match serde_json::from_slice(&body) {
            Ok(v) => v,
            Err(_) => { json_response(&mut stream, "400 Bad Request", json!({"ok":false,"error":"invalid JSON"})); return; }
        };
        let profile_name = parsed.get("profile").and_then(Value::as_str).unwrap_or("neutral");
        if !["neutral", "punch", "night", "headroom"].contains(&profile_name) {
            json_response(&mut stream, "400 Bad Request", json!({"ok":false,"error":"unknown profile"}));
            return;
        }
        let gain = parsed.get("gain_db").and_then(Value::as_f64).unwrap_or(0.0) as f32;
        let ceiling = parsed.get("limiter_ceiling").and_then(Value::as_f64).unwrap_or(0.98) as f32;
        if !gain.is_finite() || !(-24.0..=12.0).contains(&gain) || !ceiling.is_finite() || !(0.05..=1.0).contains(&ceiling) {
            json_response(&mut stream, "422 Unprocessable Content", json!({"ok":false,"error":"gain must be -24..12 dB and ceiling 0.05..1.0"}));
            return;
        }
        let mut cfg = app.config.lock().unwrap();
        cfg.active_profile = profile_name.to_string();
        cfg.profiles.insert(profile_name.to_string(), Profile { gain_db: gain, limiter_ceiling: ceiling });
        let saved = save_config(&app.config_path, &cfg).is_ok();
        let active = cfg.profiles.get(profile_name).cloned().unwrap();
        let applied = app.engine.apply(&active);
        let shared = write_shared_state(&app.state_path, &active).is_ok();
        app.state_ready.store(shared, Ordering::Relaxed);
        drop(cfg);
        json_response(&mut stream, "200 OK", json!({
            "ok": true, "saved": saved, "engine_applied": applied, "shared_state_written": shared,
            "playback_hook_active": false,
            "message": if shared { "Settings saved; shared DSP state updated. Playback still requires device effect registration." } else { "Settings saved, but shared DSP state could not be written; check audio_data_file access." }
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
    let library_path = PathBuf::from(arg_value(&args, "--library", "/data/adb/rysound/lib/libsounduniversal.so"));
    let state_path = PathBuf::from(arg_value(&args, "--state", "/data/misc/audio/rysound_state.bin"));
    let bind = arg_value(&args, "--bind", "127.0.0.1:8765");
    let config = load_config(&config_path);
    let engine = Engine::load(&library_path);
    if let Some(active) = config.profiles.get(&config.active_profile) { let _ = engine.apply(active); }
    let active = config.profiles.get(&config.active_profile).cloned().unwrap_or(Profile { gain_db: 0.0, limiter_ceiling: 0.98 });
    let state_ready = write_shared_state(&state_path, &active).is_ok();
    let app = Arc::new(App { root, config_path, state_path, state_ready: AtomicBool::new(state_ready), config: Mutex::new(config), engine, active_connections: AtomicUsize::new(0) });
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
    fn shared_state_record_is_versioned_and_sequence_protected() {
        let path = std::env::temp_dir().join(format!("rysound-state-{}.bin", std::process::id()));
        let profile = Profile { gain_db: 2.5, limiter_ceiling: 0.91 };
        let _ = fs::remove_file(&path);
        write_shared_state(&path, &profile).expect("shared state write");
        let bytes = fs::read(&path).expect("shared state read");
        assert_eq!(bytes.len(), 20);
        let word = |offset: usize| u32::from_le_bytes(bytes[offset..offset + 4].try_into().unwrap());
        assert_eq!(word(0) & 1, 0, "published sequence must be even");
        assert_eq!(word(4), SHARED_STATE_MAGIC);
        assert_eq!(f32::from_bits(word(8)), profile.gain_db);
        assert_eq!(f32::from_bits(word(12)), profile.limiter_ceiling);
        assert_eq!(word(16), 1);
        let _ = fs::remove_file(&path);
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
}
