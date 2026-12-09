//! HTTP layer: static files and the JSON API.

use std::sync::{Arc, RwLock, RwLockReadGuard};
use std::thread;

use tiny_http::{Header, Method, Request, Response, Server, StatusCode};

use crate::foraging;
use crate::json::Json;
use crate::wiki::{category_label, Wiki};

pub struct App {
    pub base: std::path::PathBuf,
    pub wiki: RwLock<Wiki>,
    pub quiet: bool,
}

impl App {
    pub fn wiki(&self) -> RwLockReadGuard<'_, Wiki> {
        self.wiki.read().unwrap_or_else(|e| e.into_inner())
    }
}

fn header(name: &str, value: &str) -> Header {
    Header::from_bytes(name.as_bytes(), value.as_bytes()).expect("valid header")
}

fn send(req: Request, code: u16, ctype: &str, body: Vec<u8>, cache: &str) {
    let resp = Response::from_data(body)
        .with_status_code(StatusCode(code))
        .with_header(header("Content-Type", ctype))
        .with_header(header("Cache-Control", cache))
        .with_header(header("X-Content-Type-Options", "nosniff"));
    let _ = req.respond(resp);
}

fn send_json(req: Request, body: &Json) {
    send(req, 200, "application/json; charset=utf-8", body.stringify().into_bytes(), "no-store");
}

fn send_text(req: Request, code: u16, text: &str) {
    send(req, code, "text/plain; charset=utf-8", text.as_bytes().to_vec(), "no-store");
}

fn percent_decode(s: &str) -> String {
    let bytes = s.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'%' && i + 2 < bytes.len() {
            if let Ok(v) = u8::from_str_radix(&s[i + 1..i + 3], 16) {
                out.push(v);
                i += 3;
                continue;
            }
        }
        out.push(bytes[i]);
        i += 1;
    }
    String::from_utf8_lossy(&out).to_string()
}

fn query_param(query: &str, key: &str) -> String {
    for pair in query.split('&') {
        if let Some((k, v)) = pair.split_once('=') {
            if k == key {
                return percent_decode(&v.replace('+', " "));
            }
        }
    }
    String::new()
}

fn content_type(path: &std::path::Path) -> &'static str {
    match path.extension().and_then(|e| e.to_str()).unwrap_or("") {
        "js" => "text/javascript; charset=utf-8",
        "css" => "text/css; charset=utf-8",
        "html" => "text/html; charset=utf-8",
        "svg" => "image/svg+xml",
        "png" => "image/png",
        "json" => "application/json",
        _ => "application/octet-stream",
    }
}

fn serve_file(req: Request, path: &std::path::Path) {
    match std::fs::read(path) {
        Ok(data) => send(req, 200, content_type(path), data, "no-cache"),
        Err(_) => send_text(req, 404, "Not found"),
    }
}

/// Start the server and handle requests until the process stops.
pub fn serve(app: Arc<App>, host: &str, port: u16) -> std::io::Result<()> {
    let server = Server::http(format!("{host}:{port}"))
        .map_err(|e| std::io::Error::new(std::io::ErrorKind::AddrInUse, e.to_string()))?;
    for request in server.incoming_requests() {
        let app = app.clone();
        thread::spawn(move || handle(app, request));
    }
    Ok(())
}

fn handle(app: Arc<App>, request: Request) {
    let method = request.method().clone();
    let url = request.url().to_string();
    let (raw_path, query) = match url.split_once('?') {
        Some((p, q)) => (p.to_string(), q.to_string()),
        None => (url.clone(), String::new()),
    };
    let mut path = percent_decode(&raw_path);
    while path.len() > 1 && path.ends_with('/') {
        path.pop();
    }
    if path.is_empty() {
        path = "/".to_string();
    }
    if !app.quiet {
        println!("  {path}");
    }

    if method == Method::Post {
        if path == "/api/reload" {
            let mut fresh = Wiki::load(&app.base);
            fresh.add_pages(foraging::pages(&app.base));
            fresh.rebuild();
            let (pages, _, _) = fresh.stats();
            *app.wiki.write().unwrap_or_else(|e| e.into_inner()) = fresh;
            return send_json(request, &Json::obj(vec![("ok", Json::Bool(true)), ("pages", Json::Num(pages as f64))]));
        }
        return send_text(request, 404, "Not found");
    }
    if method != Method::Get && method != Method::Head {
        return send_text(request, 405, "Method not allowed");
    }

    match path.as_str() {
        "/" | "/index.html" => {
            let index = app.base.join("web").join("index.html");
            return serve_file(request, &index);
        }
        "/favicon.ico" => {
            let _ = request.respond(Response::empty(StatusCode(204)));
            return;
        }
        "/api/tree" => {
            let wiki = app.wiki();
            let mut cats = Vec::new();
            for (name, label, pages) in wiki.tree() {
                let items: Vec<Json> = pages
                    .iter()
                    .map(|p| {
                        Json::obj(vec![
                            ("id", Json::s(&p.id)),
                            ("title", Json::s(&p.title)),
                            ("summary", Json::s(&p.summary)),
                            ("state", Json::s(&p.state)),
                        ])
                    })
                    .collect();
                cats.push(Json::obj(vec![
                    ("name", Json::s(&name)),
                    ("label", Json::s(&label)),
                    ("count", Json::Num(pages.len() as f64)),
                    ("pages", Json::Arr(items)),
                ]));
            }
            let (pages, cats_n, words) = wiki.stats();
            let body = Json::obj(vec![
                ("categories", Json::Arr(cats)),
                (
                    "stats",
                    Json::obj(vec![
                        ("pages", Json::Num(pages as f64)),
                        ("categories", Json::Num(cats_n as f64)),
                        ("words", Json::Num(words as f64)),
                    ]),
                ),
            ]);
            return send_json(request, &body);
        }
        "/api/page" => {
            let id = query_param(&query, "id");
            let wiki = app.wiki();
            let Some(page) = wiki.page(&id) else {
                return send_text(request, 404, "Page not found");
            };
            let mut siblings: Vec<_> = wiki.pages.values().filter(|p| p.category == page.category).collect();
            siblings.sort_by(|a, b| a.order.cmp(&b.order).then(a.title.cmp(&b.title)));
            let idx = siblings.iter().position(|p| p.id == page.id);
            let link = |p: &crate::wiki::Page| Json::obj(vec![("id", Json::s(&p.id)), ("title", Json::s(&p.title))]);
            let prev = idx
                .and_then(|i| i.checked_sub(1).map(|j| link(siblings[j])))
                .unwrap_or(Json::Null);
            let next = idx.and_then(|i| siblings.get(i + 1).map(|p| link(p))).unwrap_or(Json::Null);
            let body = Json::obj(vec![
                ("id", Json::s(&page.id)),
                ("title", Json::s(&page.title)),
                ("category", Json::s(&page.category)),
                ("categoryLabel", Json::s(&category_label(&page.category))),
                ("tags", Json::Arr(page.tags.iter().map(Json::s).collect())),
                ("region", Json::s(&page.region)),
                ("state", Json::s(&page.state)),
                ("html", Json::s(&page.html)),
                ("file", Json::s(&page.file)),
                ("summary", Json::s(&page.summary)),
                ("prev", prev),
                ("next", next),
            ]);
            return send_json(request, &body);
        }
        "/api/search" => {
            let q = query_param(&query, "q");
            let cat = query_param(&query, "category");
            let wiki = app.wiki();
            let hits = wiki.search(&q, &cat, 40);
            let results: Vec<Json> = hits
                .iter()
                .map(|h| {
                    Json::obj(vec![
                        ("id", Json::s(&h.id)),
                        ("title", Json::s(&h.title)),
                        ("category", Json::s(&h.category)),
                        ("categoryLabel", Json::s(&category_label(&h.category))),
                        ("snippet", Json::s(&h.snippet)),
                    ])
                })
                .collect();
            let body = Json::obj(vec![("query", Json::s(&q)), ("results", Json::Arr(results))]);
            return send_json(request, &body);
        }
        _ => {}
    }

    if let Some(rest) = path.strip_prefix("/static/") {
        let target = app.base.join("web").join(rest);
        let web_root = app.base.join("web");
        let (Ok(target), Ok(root)) = (target.canonicalize(), web_root.canonicalize()) else {
            return send_text(request, 404, "Not found");
        };
        if !target.starts_with(&root) || !target.is_file() {
            return send_text(request, 403, "Forbidden");
        }
        return serve_file(request, &target);
    }

    send_text(request, 404, "Not found")
}
