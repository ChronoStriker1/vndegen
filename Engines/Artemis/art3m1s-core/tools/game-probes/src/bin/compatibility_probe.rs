use art3m1s_core::{
    backend::BackendSelection,
    backend::gl::platform::{AngleBackend, GfxBackend},
    ffi, host_events,
    host_files::HostResources,
    runtime::CoreRuntime,
};
use std::{
    ffi::CString,
    path::{Path, PathBuf},
    sync::OnceLock,
    time::{Duration, Instant},
};

static OUTPUT_DIR: OnceLock<PathBuf> = OnceLock::new();
static HOST_EVENTS: OnceLock<host_events::HostEvents> = OnceLock::new();
static RESOURCES: OnceLock<HostResources> = OnceLock::new();

// VNDegen's headless host: finishes sounds after their Ogg length and
// fullscreen videos at once, so scripts that wait on them keep running.
struct Pending {
    due_ms: u64,
    sound: Option<Option<String>>,
    video: Option<Option<String>>,
}
static CLOCK: std::sync::Mutex<(u64, Vec<Pending>)> = std::sync::Mutex::new((0, Vec::new()));

fn ogg_duration_ms(bytes: &[u8]) -> Option<u64> {
    let id = bytes.windows(7).position(|w| w == b"\x01vorbis")?;
    let rate = u32::from_le_bytes(bytes.get(id + 12..id + 16)?.try_into().ok()?) as u64;
    let last = bytes.windows(4).rposition(|w| w == b"OggS")?;
    let granule = u64::from_le_bytes(bytes.get(last + 6..last + 14)?.try_into().ok()?);
    (rate > 0).then(|| granule * 1000 / rate)
}

fn media_length_ms(resolved: &str) -> u64 {
    let resources = RESOURCES.get().unwrap();
    for ext in ["", ".ogg", ".wav"] {
        if let Ok(bytes) = resources.read_file(&format!("{resolved}{ext}")) {
            return ogg_duration_ms(&bytes).unwrap_or(500);
        }
    }
    eprintln!("[HOST] media not found: {resolved}");
    0
}

fn handle_host_event(payload: &str) {
    let Ok(event) = serde_json::from_str::<serde_json::Value>(payload) else {
        return;
    };
    let kind = event["kind"].as_str().unwrap_or("");
    let body = &event["payload"];
    let file = body["resolved_file"]
        .as_str()
        .or(body["file"].as_str())
        .unwrap_or("");
    let looping = body["loop"].as_bool().unwrap_or(false);
    let mut clock = CLOCK.lock().unwrap();
    let now = clock.0;
    match kind {
        "audio_se_play" | "audio_voice_play" if !looping => {
            let id = body["id"].as_str().map(str::to_string);
            let due = now + media_length_ms(file);
            clock.1.push(Pending {
                due_ms: due,
                sound: Some(id),
                video: None,
            });
        }
        "audio_bgm_play" if !looping => {
            let due = now + media_length_ms(file);
            clock.1.push(Pending {
                due_ms: due,
                sound: Some(None),
                video: None,
            });
        }
        "video_play" => {
            let id = body["id"].as_str().map(str::to_string);
            eprintln!("[HOST] video {file} id={id:?}");
            if id.is_none() {
                clock.1.push(Pending {
                    due_ms: now + 100,
                    sound: None,
                    video: Some(None),
                });
            }
        }
        _ => {}
    }
}

fn run_due_completions(rt: &mut CoreRuntime) {
    let due: Vec<Pending> = {
        let mut clock = CLOCK.lock().unwrap();
        let now = clock.0;
        let (due, rest) = std::mem::take(&mut clock.1)
            .into_iter()
            .partition(|p| p.due_ms <= now);
        clock.1 = rest;
        due
    };
    for pending in due {
        if let Some(id) = pending.sound {
            rt.notify_sound_finished(id.as_deref());
        }
        if let Some(id) = pending.video {
            rt.notify_video_finished(id.as_deref());
        }
    }
}

fn host_step(rt: &mut CoreRuntime, ms: u64) {
    CLOCK.lock().unwrap().0 += ms;
    run_due_completions(rt);
}

fn drain_host_events() {
    let events = HOST_EVENTS.get().expect("host events initialized");
    loop {
        let next = unsafe {
            host_events::art3m1s_host_events_next_v1(
                events as *const host_events::HostEvents as *mut host_events::HostEvents,
            )
        };
        if next == 0 {
            break;
        }
        let mut bytes = vec![0u8; next];
        let mut count = 0u32;
        let written = unsafe {
            host_events::art3m1s_poll_events_v1(
                events as *const host_events::HostEvents as *mut host_events::HostEvents,
                bytes.as_mut_ptr(),
                bytes.len(),
                &mut count,
            )
        };
        if written == 0 || count == 0 {
            break;
        }
        let mut offset = 0usize;
        for _ in 0..count {
            if offset + 24 > written {
                break;
            }
            let kind = u32::from_ne_bytes(bytes[offset + 4..offset + 8].try_into().unwrap());
            let len =
                u32::from_ne_bytes(bytes[offset + 16..offset + 20].try_into().unwrap()) as usize;
            let aux = u32::from_ne_bytes(bytes[offset + 20..offset + 24].try_into().unwrap());
            offset += 24;
            if offset + len > written {
                break;
            }
            if kind == host_events::EVENT_KIND_LOG {
                let level = char::from_u32(aux).unwrap_or('I');
                let message = String::from_utf8_lossy(&bytes[offset..offset + len]);
                eprintln!("[{level}] {message}");
            } else {
                let payload = String::from_utf8_lossy(&bytes[offset..offset + len]);
                eprintln!("[EV{kind}] {payload}");
                handle_host_event(&payload);
            }
            offset += len;
        }
    }
}

fn tick(rt: &mut CoreRuntime, count: usize, pixels: &mut Vec<u8>) {
    for _ in 0..count {
        rt.advance_and_render_into(17, pixels);
        drain_host_events();
        host_step(rt, 17);
    }
}

fn paced_tick(rt: &mut CoreRuntime, count: usize, pixels: &mut Vec<u8>) {
    let frame_time = Duration::from_nanos(16_666_667);
    for _ in 0..count {
        let started = Instant::now();
        rt.advance_and_render_into(17, pixels);
        drain_host_events();
        host_step(rt, 17);
        std::thread::sleep(frame_time.saturating_sub(started.elapsed()));
    }
}

fn click(rt: &mut CoreRuntime, x: i32, y: i32, pixels: &mut Vec<u8>) {
    rt.feed_mouse(x, y);
    rt.feed_mouse_button(1, true);
    tick(rt, 1, pixels);
    rt.feed_mouse_button(1, false);
    tick(rt, 150, pixels);
}

fn snapshot(rt: &CoreRuntime, pixels: &[u8], name: &str) {
    image::save_buffer(
        OUTPUT_DIR
            .get()
            .expect("probe output directory is initialized")
            .join(format!("compat-{name}.png")),
        pixels,
        rt.stage_width(),
        rt.stage_height(),
        image::ColorType::Rgba8,
    )
    .unwrap();
}

fn main() {
    let mut args = std::env::args().skip(1);
    let path = args.next().unwrap_or_else(|| {
        eprintln!("usage: compatibility_probe <game.pfs> [mode] [output-dir]");
        std::process::exit(2);
    });
    let mode = args.next().unwrap_or("config".into());
    let output_dir = args
        .next()
        .map(PathBuf::from)
        .unwrap_or_else(|| std::env::temp_dir().join("art3m1s-compatibility-probe"));
    std::fs::create_dir_all(&output_dir).expect("create probe output directory");
    OUTPUT_DIR.set(output_dir.clone()).unwrap();
    let save_dir = output_dir.join("saves");
    std::fs::create_dir_all(&save_dir).expect("create isolated save directory");
    let input = Path::new(&path);
    let resources = HostResources::new();
    if input.is_dir() {
        resources.mount_directory(input).unwrap();
    } else {
        // Archive names are in the game's charset, Shift_JIS unless an
        // archive's names read as UTF-8 (VNDegen).
        resources.mount_pfs(input, "shift_jis").unwrap();
    }
    resources.set_save_dir(Some(&save_dir)).unwrap();
    RESOURCES.set(resources.clone()).ok();
    if let Ok(font) = std::env::var("PROBE_DEFAULT_FONT") {
        resources
            .set_override(
                "font/sourcehansans-medium.otf",
                std::fs::read(font).unwrap(),
            )
            .unwrap();
    }
    // The font a host such as VNDegen gives for faces the game ships no file for.
    if let Ok(font) = std::env::var("PROBE_HOST_FONT") {
        ffi::set_font_override(std::fs::read(font).unwrap()).unwrap();
    }
    let events = HOST_EVENTS.get_or_init(host_events::HostEvents::new);
    events.set_enabled(true);
    unsafe {
        ffi::art3m1s_set_debug(1);
    }
    let ini = resources.read_file("system.ini").unwrap();
    let backend = match std::env::var("ART3M1S_PROBE_BACKEND").as_deref() {
        Ok("native") => BackendSelection::PlatformDefault,
        #[cfg(all(feature = "metal-backend", target_os = "macos"))]
        Ok("native-metal") => BackendSelection::NativeMetal,
        Ok("angle-metal") => GfxBackend::Angle(AngleBackend::Metal).into(),
        Ok("angle-vulkan") => GfxBackend::Angle(AngleBackend::Vulkan).into(),
        Ok("angle-opengl") => GfxBackend::Angle(AngleBackend::OpenGL).into(),
        Ok("angle-d3d11") => GfxBackend::Angle(AngleBackend::D3D11).into(),
        _ => GfxBackend::Cgl.into(),
    };
    let mut rt = CoreRuntime::create(1280, 720, backend).unwrap();
    rt.set_resources(resources.clone());
    // Games whose archives are pf8 use the newer save files (VNDegen).
    let mut magic = [0; 3];
    let pf8 = std::fs::File::open(input)
        .and_then(|mut file| std::io::Read::read_exact(&mut file, &mut magic))
        .is_ok_and(|()| &magic == b"pf8");
    if pf8 {
        rt.set_pc_save_version(art3m1s_core::save::bow::Version::V1002);
    }
    #[cfg(feature = "ffmpeg")]
    if std::env::var_os("PROBE_RUNTIME_MEDIA").is_some() {
        rt.set_runtime_media_enabled(true);
    }
    if let Ok(os) = std::env::var("ART3M1S_PROBE_OS") {
        let os = CString::new(os).unwrap();
        unsafe { ffi::art3m1s_runtime_set_reported_os(&mut rt, os.as_ptr()) };
    }
    let config_section = std::env::var("ART3M1S_PROBE_CONFIG").unwrap_or_else(|_| "WINDOWS".into());
    rt.load_project_bytes(&ini, &config_section).unwrap();
    let mut pixels = vec![0; rt.pixel_buffer_size()];
    if mode.ends_with("interactive") {
        for _ in 0..900 {
            rt.advance_without_render(17);
            drain_host_events();
            host_step(&mut rt, 17);
        }
        tick(&mut rt, 1, &mut pixels);
    } else {
        tick(&mut rt, 900, &mut pixels);
    }
    snapshot(&rt, &pixels, "title");
    if mode.ends_with("interactive") {
        use std::io::BufRead;
        println!("PROBE READY");
        for line in std::io::stdin().lock().lines() {
            let line = line.unwrap();
            let args: Vec<_> = line.split_whitespace().collect();
            match args.as_slice() {
                ["click", x, y] => {
                    click(&mut rt, x.parse().unwrap(), y.parse().unwrap(), &mut pixels)
                }
                ["mouse", x, y] => rt.feed_mouse(x.parse().unwrap(), y.parse().unwrap()),
                ["button", key, down] => rt.feed_mouse_button(key.parse().unwrap(), *down == "1"),
                ["tick", count] => tick(&mut rt, count.parse().unwrap(), &mut pixels),
                ["pace", count] => paced_tick(&mut rt, count.parse().unwrap(), &mut pixels),
                ["fast", count] => {
                    for _ in 0..count.parse().unwrap() {
                        rt.advance_without_render(17);
                        drain_host_events();
                        host_step(&mut rt, 17);
                    }
                }
                ["shot", name] => snapshot(&rt, &pixels, name),
                ["profile"] => println!("{}", rt.profiler_snapshot_json()),
                ["trace"] => rt.set_string_variable("codex.trace", "1"),
                ["setvar", name, value] => rt.set_string_variable(name, value),
                ["dialog", accepted] => {
                    rt.submit_dialog_response(*accepted == "1", None);
                }
                ["video-finished"] => rt.notify_video_finished(None),
                ["video-finished", id] => rt.notify_video_finished(Some(id)),
                ["sound-finished"] => rt.notify_sound_finished(None),
                ["sound-finished", id] => rt.notify_sound_finished(Some(id)),
                ["quit"] => break,
                _ => println!("UNKNOWN {line}"),
            }
            println!("PROBE OK {line}");
        }
        return;
    }
    if mode == "config" {
        click(&mut rt, 270, 590, &mut pixels);
        snapshot(&rt, &pixels, "config");
        click(&mut rt, 637, 377, &mut pixels);
        rt.feed_mouse(520, 15);
        rt.feed_mouse_button(1, true);
        tick(&mut rt, 1, &mut pixels);
        rt.feed_mouse(400, 15);
        tick(&mut rt, 2, &mut pixels);
        rt.feed_mouse_button(1, false);
        tick(&mut rt, 100, &mut pixels);
        snapshot(&rt, &pixels, "config-after-drag");
        rt.feed_mouse_button(2, true);
        tick(&mut rt, 1, &mut pixels);
        rt.feed_mouse_button(2, false);
        tick(&mut rt, 150, &mut pixels);
        snapshot(&rt, &pixels, "back-title");
        click(&mut rt, 270, 410, &mut pixels);
        tick(&mut rt, 500, &mut pixels);
        snapshot(&rt, &pixels, "start-after-config");
    } else {
        click(&mut rt, 270, 410, &mut pixels);
        tick(&mut rt, 600, &mut pixels);
        snapshot(&rt, &pixels, "story");
        for n in 0..10 {
            click(&mut rt, 640, 400, &mut pixels);
            snapshot(&rt, &pixels, &format!("page-{n}"));
        }
        let key = if mode == "skip" { 16 } else { 17 };
        rt.set_string_variable("codex.trace", "1");
        eprintln!("PROBE SKIP key={key}");
        rt.feed_key_down(key);
        tick(&mut rt, 15, &mut pixels);
        rt.feed_key_up(key);
        tick(&mut rt, 100, &mut pixels);
        snapshot(&rt, &pixels, "ctrl-release");
        for n in 0..5 {
            click(&mut rt, 640, 400, &mut pixels);
            snapshot(&rt, &pixels, &format!("after-ctrl-{n}"));
        }
    }
    eprintln!("PROBE FINISHED exit={}", rt.is_exit_requested());
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn paced_tick_advances_host_clock_and_delivers_completions() {
        let Ok(mut rt) = CoreRuntime::create(16, 16, BackendSelection::PlatformDefault) else {
            return;
        };
        HOST_EVENTS.get_or_init(host_events::HostEvents::new);
        {
            let mut clock = CLOCK.lock().unwrap();
            clock.0 = 0;
            clock.1.clear();
            clock.1.push(Pending {
                due_ms: 17,
                sound: Some(None),
                video: None,
            });
        }
        let mut pixels = vec![0; rt.pixel_buffer_size()];
        paced_tick(&mut rt, 2, &mut pixels);
        let clock = CLOCK.lock().unwrap();
        assert_eq!(clock.0, 34);
        assert!(clock.1.is_empty());
    }
}
