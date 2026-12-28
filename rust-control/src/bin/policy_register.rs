use quick_xml::events::Event;
use quick_xml::Reader;
use std::env;
use std::fs;
use std::path::Path;

const UUID: &str = "9e4d6b20-7c31-4a91-a4d8-5259534e4401";
const LIB_NAME: &str = "rysound";
const LIB_PATH: &str = "libeffect_rysound.so";
const EFFECT_NAME: &str = "RySound";
const NS_PREFIX: &str = "http://schemas.android.com/audio/audio_effects_conf/";

fn local_name(name: &[u8]) -> &[u8] {
    name.rsplit(|b| *b == b':').next().unwrap_or(name)
}

fn attrs(e: &quick_xml::events::BytesStart<'_>, reader: &Reader<&[u8]>) -> Result<Vec<(String, String)>, String> {
    e.attributes().with_checks(false).map(|a| {
        let a = a.map_err(|x| x.to_string())?;
        let key = String::from_utf8_lossy(a.key.as_ref()).into_owned();
        let value = a.decode_and_unescape_value(reader.decoder()).map_err(|x| x.to_string())?.into_owned();
        Ok((key, value))
    }).collect()
}

fn merge(input: &[u8], library_file: &Path) -> Result<Vec<u8>, String> {
    if !library_file.is_file() { return Err(format!("adapter library unavailable: {}", library_file.display())); }
    let mut reader = Reader::from_reader(input);
    reader.config_mut().trim_text(false);
    let mut buf = Vec::new();
    let mut root_seen = false;
    let mut root_prefix = String::new();
    let mut version = String::new();
    let mut namespace = String::new();
    let mut section = String::new();
    let mut lib_insert = None;
    let mut effect_insert = None;
    let mut matching_lib: Vec<(String, String)> = Vec::new();
    let mut matching_path = false;
    let mut uuid_effects: Vec<(String, String)> = Vec::new();
    let mut name_effects: Vec<(String, String)> = Vec::new();

    loop {
        let event = reader.read_event_into(&mut buf).map_err(|e| format!("invalid audio policy XML: {e}"))?;
        match event {
            Event::Start(ref e) => {
                let raw = e.name();
                let raw_name = raw.as_ref();
                let local = local_name(raw_name);
                if !root_seen {
                    if local != b"audio_effects_conf" { return Err("unsupported XML root; expected audio_effects_conf".into()); }
                    root_seen = true;
                    if let Some(i) = raw_name.iter().position(|b| *b == b':') {
                        root_prefix = String::from_utf8_lossy(&raw_name[..i]).into_owned();
                    }
                    for (k, v) in attrs(e, &reader)? {
                        if k == "version" { version = v.clone(); }
                        if k == "xmlns" && root_prefix.is_empty() { namespace = v.clone(); }
                        if k == format!("xmlns:{root_prefix}") && !root_prefix.is_empty() { namespace = v.clone(); }
                    }
                    if !namespace.starts_with(NS_PREFIX) { return Err("unsupported audio policy schema or namespace".into()); }
                    let ns_ver = namespace.rsplit('/').next().unwrap_or("");
                    let normalized = ns_ver.strip_prefix('v').unwrap_or(ns_ver).replace('_', ".");
                    if version.is_empty() || normalized != version {
                        return Err(format!("schema version/namespace mismatch: version={version}, namespace={ns_ver}"));
                    }
                } else if local == b"libraries" || local == b"effects" {
                    section = String::from_utf8_lossy(local).into_owned();
                } else if section == "libraries" && local == b"library" {
                    let mut name = String::new(); let mut path = String::new();
                    for (k,v) in attrs(e, &reader)? { if k=="name" {name=v.clone();} if k=="path" {path=v.clone();} }
                    if name == LIB_NAME { matching_lib.push((name.clone(),path.clone())); }
                    if path == LIB_PATH { matching_path = true; }
                } else if section == "effects" && (local == b"effect" || local == b"effectProxy") {
                    let mut name=String::new(); let mut lib=String::new(); let mut uuid=String::new();
                    for (k,v) in attrs(e, &reader)? { if k=="name" {name=v.clone();} if k=="library" {lib=v.clone();} if k=="uuid" {uuid=v.to_ascii_lowercase();} }
                    if uuid == UUID { uuid_effects.push((name.clone(),lib.clone())); }
                    if name == EFFECT_NAME { name_effects.push((name,lib)); }
                }
            }
            Event::Empty(ref e) => {
                let end_name = e.name();
                let local = local_name(end_name.as_ref());
                if section == "libraries" && local == b"library" {
                    let mut name=String::new(); let mut path=String::new();
                    for (k,v) in attrs(e,&reader)? {if k=="name"{name=v.clone();}if k=="path"{path=v.clone();}}
                    if name==LIB_NAME {matching_lib.push((name.clone(),path.clone()));}
                    if path==LIB_PATH {matching_path=true;}
                } else if section=="effects" && (local==b"effect" || local==b"effectProxy") {
                    let mut name=String::new();let mut lib=String::new();let mut uuid=String::new();
                    for (k,v) in attrs(e,&reader)? {if k=="name"{name=v.clone();}if k=="library"{lib=v.clone();}if k=="uuid"{uuid=v.to_ascii_lowercase();}}
                    if uuid==UUID {uuid_effects.push((name.clone(),lib.clone()));}
                    if name==EFFECT_NAME {name_effects.push((name,lib));}
                }
            }
            Event::End(ref e) => {
                let end_name = e.name();
                let local = local_name(end_name.as_ref());
                if local == b"libraries" { lib_insert = Some(reader.buffer_position() as usize - e.as_ref().len() - 3); section.clear(); }
                if local == b"effects" { effect_insert = Some(reader.buffer_position() as usize - e.as_ref().len() - 3); section.clear(); }
            }
            Event::Eof => break,
            _ => {}
        }
        buf.clear();
    }
    if !root_seen { return Err("empty audio policy XML".into()); }
    let lib_pos = lib_insert.ok_or("audio policy missing libraries section")?;
    let effect_pos = effect_insert.ok_or("audio policy missing effects section")?;
    if matching_lib.len() > 1 || matching_lib.first().map(|x| x.1.as_str()) == Some("") ||
       matching_lib.first().is_some_and(|x| x.1 != LIB_PATH) {
        return Err("conflicting RySound library name already exists".into());
    }
    if matching_lib.is_empty() && matching_path { return Err("RySound library path is already assigned to another name".into()); }
    if !uuid_effects.is_empty() || !name_effects.is_empty() {
        if uuid_effects.len()!=1 || name_effects.len()!=1 || uuid_effects[0].0!=EFFECT_NAME ||
           uuid_effects[0].1!=LIB_NAME || name_effects[0].1!=LIB_NAME {
            return Err("conflicting or duplicate RySound effect name/UUID".into());
        }
    }
    let q = if root_prefix.is_empty() { String::new() } else { format!("{root_prefix}:") };
    let mut inserts: Vec<(usize, Vec<u8>)> = Vec::new();
    if matching_lib.is_empty() {
        inserts.push((lib_pos, format!("\n  <{q}library name=\"{LIB_NAME}\" path=\"{LIB_PATH}\"/>").into_bytes()));
    }
    if uuid_effects.is_empty() {
        inserts.push((effect_pos, format!("\n  <{q}effect name=\"{EFFECT_NAME}\" library=\"{LIB_NAME}\" uuid=\"{UUID}\"/>").into_bytes()));
    }
    let mut output=input.to_vec();
    inserts.sort_by_key(|x| std::cmp::Reverse(x.0));
    for (pos, bytes) in inserts { output.splice(pos..pos, bytes); }
    Ok(output)
}

fn main() {
    let args: Vec<String> = env::args().collect();
    if args.len()!=4 { eprintln!("usage: rysound-policy-register INPUT OUTPUT LIBRARY_SO"); std::process::exit(2); }
    let input=match fs::read(&args[1]) {Ok(v)=>v,Err(e)=>{eprintln!("read input: {e}");std::process::exit(1)}};
    match merge(&input,Path::new(&args[3])) {
        Ok(output)=>{
            let temp=format!("{}.tmp",args[2]);
            if let Err(e)=fs::write(&temp,output).and_then(|_|fs::rename(&temp,&args[2])) {
                let _=fs::remove_file(&temp);eprintln!("write output: {e}");std::process::exit(1)
            }
            println!("RySound audio policy generated: {}",args[2]);
        }
        Err(e)=>{eprintln!("registration skipped safely: {e}");std::process::exit(1)}
    }
}


#[cfg(test)]
mod tests {
    use super::*;
    fn fixture() -> Vec<u8> {
        br#"<?xml version="1.0" encoding="UTF-8"?>
<audio_effects_conf version="2.0" xmlns="http://schemas.android.com/audio/audio_effects_conf/v2_0">
  <libraries>
    <library name="stock" path="libstock.so"/>
  </libraries>
  <effects>
    <effect name="StockEffect" library="stock" uuid="11111111-1111-1111-1111-111111111111"/>
  </effects>
</audio_effects_conf>"#.to_vec()
    }
    #[test]
    fn inserts_registration_without_corrupting_xml() {
        let path = std::env::temp_dir().join(format!("rysound-test-lib-{}", std::process::id()));
        fs::write(&path, b"test").unwrap();
        let output = merge(&fixture(), &path).unwrap();
        let mut reader = Reader::from_reader(output.as_slice());
        let mut buf = Vec::new();
        let mut libs = 0;
        let mut effects = 0;
        loop {
            match reader.read_event_into(&mut buf).unwrap() {
                Event::Empty(e) | Event::Start(e) => {
                    match local_name(e.name().as_ref()) {
                        b"library" => {
                            let a = attrs(&e, &reader).unwrap();
                            if a.iter().any(|(k,v)| k=="name" && v==LIB_NAME) { libs += 1; }
                        }
                        b"effect" => {
                            let a = attrs(&e, &reader).unwrap();
                            if a.iter().any(|(k,v)| k=="uuid" && v==UUID) { effects += 1; }
                        }
                        _ => {}
                    }
                }
                Event::Eof => break,
                _ => {}
            }
            buf.clear();
        }
        let _ = fs::remove_file(path);
        assert_eq!(libs, 1);
        assert_eq!(effects, 1);
    }
    #[test]
    fn rejects_duplicate_uuid() {
        let path = std::env::temp_dir().join(format!("rysound-test-lib-dup-{}", std::process::id()));
        fs::write(&path, b"test").unwrap();
        let mut xml = fixture();
        let text = String::from_utf8(xml).unwrap().replace(
            "</effects>",
            r#"<effect name="Other" library="stock" uuid="9e4d6b20-7c31-4a91-a4d8-5259534e4401"/></effects>"#
        );
        xml = text.into_bytes();
        assert!(merge(&xml, &path).is_err());
        let _ = fs::remove_file(path);
    }
}
