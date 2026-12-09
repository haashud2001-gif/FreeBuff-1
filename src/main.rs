//! Doomsday Wiki: an offline survival wiki that runs from a USB stick. One
//! self-contained binary, no install, no network.

mod foraging;
mod json;
mod server;
mod wiki;

use std::net::TcpListener;
use std::path::PathBuf;
use std::process::Command;
use std::sync::{Arc, RwLock};
use std::time::Duration;

use wiki::Wiki;

fn usage() {
    println!(
        "Doomsday Wiki\n\n\
         Usage: doomsday-wiki [options]\n\n  \
         --port N        Port to use (default 8080)\n  \
         --lan           Let other devices on your network connect\n  \
         --host ADDR     Bind address (default 127.0.0.1)\n  \
         --no-browser    Do not open a browser\n  \
         --quiet         Do not log every request\n  \
         --version       Print the version\n  \
         --help          Show this text\n"
    );
}

/// Find the folder that holds content/ and data/, so the drive letter can
/// change without breaking anything.
fn find_base() -> PathBuf {
    let mut candidates: Vec<PathBuf> = Vec::new();
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            candidates.push(dir.to_path_buf());
        }
    }
    if let Ok(cwd) = std::env::current_dir() {
        candidates.push(cwd);
    }
    candidates.push(PathBuf::from(env!("CARGO_MANIFEST_DIR")));
    for dir in &candidates {
        if dir.join("content").is_dir() {
            return dir.clone();
        }
    }
    for dir in &candidates {
        if dir.join("web").is_dir() {
            return dir.clone();
        }
    }
    PathBuf::from(".")
}

fn lan_ip() -> String {
    std::net::UdpSocket::bind("0.0.0.0:0")
        .and_then(|s| {
            s.connect("8.8.8.8:80")?;
            s.local_addr()
        })
        .map(|a| a.ip().to_string())
        .unwrap_or_else(|_| "127.0.0.1".to_string())
}

fn open_browser(url: &str) {
    #[cfg(target_os = "windows")]
    let _ = Command::new("cmd").args(["/C", "start", "", url]).spawn();
    #[cfg(target_os = "macos")]
    let _ = Command::new("open").arg(url).spawn();
    #[cfg(all(unix, not(target_os = "macos")))]
    let _ = Command::new("xdg-open").arg(url).spawn();
}

fn pick_port(host: &str, preferred: u16) -> u16 {
    for candidate in preferred..preferred.saturating_add(25) {
        if TcpListener::bind((host, candidate)).is_ok() {
            return candidate;
        }
    }
    preferred
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let mut port: u16 = 8080;
    let mut lan = false;
    let mut host: Option<String> = None;
    let mut open = true;
    let mut quiet = false;

    let mut i = 0;
    while i < args.len() {
        match args[i].as_str() {
            "--port" | "-p" => {
                port = args.get(i + 1).and_then(|v| v.parse().ok()).unwrap_or(8080);
                i += 1;
            }
            "--lan" => lan = true,
            "--host" => {
                host = args.get(i + 1).cloned();
                i += 1;
            }
            "--no-browser" => open = false,
            "--quiet" | "-q" => quiet = true,
            "--version" | "-V" => {
                println!("doomsday-wiki {}", env!("CARGO_PKG_VERSION"));
                return;
            }
            "--help" | "-h" => {
                usage();
                return;
            }
            other => {
                eprintln!("Unknown option: {other}");
                usage();
                std::process::exit(2);
            }
        }
        i += 1;
    }

    let base = find_base();
    let host = host.unwrap_or_else(|| if lan { "0.0.0.0".into() } else { "127.0.0.1".into() });
    let port = pick_port(if host == "0.0.0.0" { "127.0.0.1" } else { &host }, port);

    let mut wiki = Wiki::load(&base);
    wiki.add_pages(foraging::pages(&base));
    wiki.rebuild();
    let (pages, cats, words) = wiki.stats();

    let app = Arc::new(server::App {
        base,
        wiki: RwLock::new(wiki),
        quiet,
    });

    let bar = "=".repeat(64);
    let url = format!("http://127.0.0.1:{port}/");
    println!("{bar}");
    println!("  DOOMSDAY WIKI  -  offline survival wiki");
    println!("{bar}");
    println!("  Content folder : {}", app.base.display());
    println!("  Pages indexed  : {pages} in {cats} sections ({words} words)");
    println!("  Open           : {url}");
    if host == "0.0.0.0" {
        println!("  Other devices  : http://{}:{port}/", lan_ip());
    }
    println!("  Stop           : press Ctrl+C");
    println!("{bar}");

    if open {
        let u = url.clone();
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(400));
            open_browser(&u);
        });
    }

    if let Err(e) = server::serve(app, &host, port) {
        eprintln!("Could not start the server on {host}:{port}: {e}");
        std::process::exit(1);
    }
}
