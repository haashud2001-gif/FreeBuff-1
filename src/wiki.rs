//! Content loading, Markdown rendering and full-text search.

use std::collections::HashMap;
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

use pulldown_cmark::{html, Event, Options, Parser};
use rusqlite::{params, Connection};

pub const CATEGORY_ORDER: [&str; 12] = [
    "medical", "water", "food", "gardening", "livestock", "foraging", "hunting", "shelter",
    "crafting", "radio", "energy", "reference",
];

pub fn category_label(cat: &str) -> String {
    match cat {
        "medical" => "Medical & First Aid",
        "water" => "Water & Sanitation",
        "food" => "Food & Storage",
        "gardening" => "Gardening & Agriculture",
        "livestock" => "Livestock & Bees",
        "foraging" => "Foraging",
        "hunting" => "Hunting & Fishing",
        "shelter" => "Shelter & Fire",
        "crafting" => "Craft Recipes",
        "radio" => "Radio & Comms",
        "energy" => "Energy & Repair",
        "reference" => "Reference",
        other => other,
    }
    .to_string()
}

#[derive(Clone, Debug)]
pub struct Page {
    pub id: String,
    pub title: String,
    pub category: String,
    pub tags: Vec<String>,
    pub summary: String,
    pub region: String,
    pub state: String,
    pub order: i32,
    pub body: String,
    pub html: String,
    pub file: String,
}

pub struct Wiki {
    pub pages: HashMap<String, Page>,
    db: Mutex<Connection>,
}

pub struct SearchHit {
    pub id: String,
    pub title: String,
    pub category: String,
    pub snippet: String,
}

pub fn escape_html(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    for c in s.chars() {
        match c {
            '&' => out.push_str("&amp;"),
            '<' => out.push_str("&lt;"),
            '>' => out.push_str("&gt;"),
            '"' => out.push_str("&quot;"),
            '\'' => out.push_str("&#39;"),
            _ => out.push(c),
        }
    }
    out
}

/// Render Markdown to HTML. Raw HTML in the source is shown as text, not run.
pub fn render_markdown(md: &str) -> String {
    let mut opts = Options::empty();
    opts.insert(Options::ENABLE_TABLES);
    opts.insert(Options::ENABLE_STRIKETHROUGH);
    let parser = Parser::new_ext(md, opts).map(|ev| match ev {
        Event::Html(s) | Event::InlineHtml(s) => Event::Text(s),
        other => other,
    });
    let mut out = String::with_capacity(md.len() * 2);
    html::push_html(&mut out, parser);
    out
}

/// Strip Markdown syntax so search snippets read as normal prose.
pub fn plain_text(md: &str) -> String {
    let mut out = String::with_capacity(md.len());
    for line in md.lines() {
        let trimmed = line.trim();
        if trimmed.is_empty() {
            continue;
        }
        // Table separator rows carry no words.
        if trimmed.starts_with('|') && trimmed.chars().all(|c| matches!(c, '|' | '-' | ':' | ' ')) {
            continue;
        }
        let mut text: String = trimmed
            .chars()
            .skip_while(|c| matches!(c, '#' | '>' | '-' | '*' | '+' | '|' | ' '))
            .collect();
        // Drop an ordered list marker such as "1. " or "2) ".
        let digits = text.chars().take_while(|c| c.is_ascii_digit()).count();
        if digits > 0 {
            let rest = &text[digits..];
            if let Some(r) = rest.strip_prefix('.').or_else(|| rest.strip_prefix(')')) {
                text = r.trim_start().to_string();
            }
        }
        out.push_str(&plain_words(&text));
        out.push(' ');
    }
    out.split_whitespace().collect::<Vec<_>>().join(" ")
}

/// Remove link targets, emphasis markers and table pipes from one line.
fn plain_words(text: &str) -> String {
    let chars: Vec<char> = text.chars().collect();
    let mut out = String::with_capacity(text.len());
    let mut i = 0;
    while i < chars.len() {
        match chars[i] {
            '[' => {
                if let Some(close) = chars[i + 1..].iter().position(|c| *c == ']').map(|p| p + i + 1) {
                    if chars.get(close + 1) == Some(&'(') {
                        if let Some(end) = chars[close + 2..].iter().position(|c| *c == ')') {
                            out.extend(chars[i + 1..close].iter());
                            i = close + 2 + end + 1;
                            continue;
                        }
                    }
                }
                i += 1;
            }
            '*' | '`' | '|' => {
                out.push(' ');
                i += 1;
            }
            c => {
                out.push(c);
                i += 1;
            }
        }
    }
    out
}

fn front_matter(raw: &str) -> (HashMap<String, String>, String) {
    let mut meta = HashMap::new();
    if let Some(rest) = raw.strip_prefix("---") {
        if let Some(end) = rest.find("\n---") {
            for line in rest[..end].lines() {
                if let Some((k, v)) = line.split_once(':') {
                    let v = v.trim().trim_matches('"').trim_matches('\'');
                    meta.insert(k.trim().to_lowercase(), v.to_string());
                }
            }
            let body = &rest[end + 4..];
            return (meta, body.trim_start_matches('\n').to_string());
        }
    }
    (meta, raw.to_string())
}

fn collect_md(dir: &Path, out: &mut Vec<PathBuf>) {
    let Ok(entries) = fs::read_dir(dir) else { return };
    for entry in entries.flatten() {
        let path = entry.path();
        if path.is_dir() {
            collect_md(&path, out);
        } else if path.extension().map(|e| e == "md").unwrap_or(false) {
            out.push(path);
        }
    }
}

pub fn valid_id(id: &str) -> bool {
    !id.is_empty()
        && id
            .chars()
            .all(|c| c.is_ascii_alphanumeric() || matches!(c, '_' | '.' | '/' | '-'))
        && !id.contains("..")
}

impl Wiki {
    pub fn load(base: &Path) -> Wiki {
        let content_dir = base.join("content");
        let mut pages = HashMap::new();
        let mut files = Vec::new();
        collect_md(&content_dir, &mut files);
        files.sort();

        for path in files {
            let Ok(raw) = fs::read_to_string(&path) else { continue };
            let rel = path
                .strip_prefix(&content_dir)
                .ok()
                .map(|p| p.with_extension(""));
            let Some(rel) = rel else { continue };
            let id = rel
                .components()
                .map(|c| c.as_os_str().to_string_lossy().to_string())
                .collect::<Vec<_>>()
                .join("/");
            if !valid_id(&id) {
                continue;
            }
            let (meta, body) = front_matter(&raw);
            let title = meta
                .get("title")
                .cloned()
                .or_else(|| {
                    body.lines()
                        .find(|l| l.starts_with("# "))
                        .map(|l| l[2..].trim().to_string())
                })
                .unwrap_or_else(|| id.rsplit('/').next().unwrap_or(&id).replace('-', " "));
            let category = if id.contains('/') {
                id.split('/').next().unwrap_or("reference").to_string()
            } else {
                "reference".to_string()
            };
            let tags = meta
                .get("tags")
                .map(|t| {
                    t.split([',', ';'])
                        .map(|s| s.trim().to_lowercase())
                        .filter(|s| !s.is_empty())
                        .collect()
                })
                .unwrap_or_default();
            let html = render_markdown(&body);
            let page = Page {
                id: id.clone(),
                title,
                category,
                tags,
                summary: meta.get("summary").cloned().unwrap_or_default(),
                region: meta.get("region").cloned().unwrap_or_default(),
                state: meta.get("state").cloned().unwrap_or_default(),
                order: meta
                    .get("order")
                    .and_then(|v| v.parse::<i32>().ok())
                    .unwrap_or(100),
                body,
                html,
                file: path
                    .strip_prefix(base)
                    .unwrap_or(&path)
                    .to_string_lossy()
                    .to_string(),
            };
            pages.insert(id, page);
        }

        let db = Self::build_index(&pages);
        Wiki { pages, db }
    }

    fn build_index(pages: &HashMap<String, Page>) -> Mutex<Connection> {
        let conn = Connection::open_in_memory().expect("in-memory sqlite");
        conn.execute_batch(
            "CREATE VIRTUAL TABLE page_fts USING fts5(
                 title, body, tags, page_id UNINDEXED,
                 tokenize='porter unicode61');
             CREATE TABLE meta (page_id TEXT PRIMARY KEY, category TEXT);",
        )
        .expect("fts5 schema (bundled sqlite must include fts5)");

        let mut ids: Vec<&String> = pages.keys().collect();
        ids.sort();
        for id in ids {
            let p = &pages[id];
            let _ = conn.execute(
                "INSERT INTO page_fts (title, body, tags, page_id) VALUES (?1,?2,?3,?4)",
                params![p.title, plain_text(&p.body), p.tags.join(" "), p.id],
            );
            let _ = conn.execute(
                "INSERT INTO meta (page_id, category) VALUES (?1,?2)",
                params![p.id, p.category],
            );
        }
        Mutex::new(conn)
    }

    pub fn page(&self, id: &str) -> Option<&Page> {
        self.pages.get(id)
    }

    /// Category tree with pages in reading order.
    pub fn tree(&self) -> Vec<(String, String, Vec<&Page>)> {
        let mut groups: HashMap<&str, Vec<&Page>> = HashMap::new();
        for p in self.pages.values() {
            groups.entry(p.category.as_str()).or_default().push(p);
        }
        let mut cats: Vec<&str> = groups.keys().copied().collect();
        cats.sort_by_key(|c| {
            CATEGORY_ORDER
                .iter()
                .position(|x| x == c)
                .unwrap_or(99)
        });
        cats.into_iter()
            .map(|c| {
                let mut items = groups[c].clone();
                items.sort_by(|a, b| a.order.cmp(&b.order).then(a.title.cmp(&b.title)));
                (c.to_string(), category_label(c), items)
            })
            .collect()
    }

    pub fn search(&self, query: &str, category: &str, limit: usize) -> Vec<SearchHit> {
        let tokens: Vec<String> = query
            .split(|c: char| !(c.is_alphanumeric() || c == '\'' || c == '-'))
            .filter(|t| !t.is_empty())
            .map(|t| t.to_lowercase())
            .collect();
        if tokens.is_empty() {
            return Vec::new();
        }
        let sql = "SELECT f.page_id, f.title,
                          snippet(page_fts, 1, char(1), char(2), '…', 22),
                          bm25(page_fts, 8.0, 1.0, 4.0)
                   FROM page_fts f JOIN meta m ON m.page_id = f.page_id
                   WHERE page_fts MATCH ?1 AND (?2 = '' OR m.category = ?2)
                   ORDER BY bm25(page_fts, 8.0, 1.0, 4.0) LIMIT 60";
        let db = self.db.lock().unwrap();
        let mut rows: Vec<SearchHit> = Vec::new();
        for join in [" AND ", " OR "] {
            let expr = tokens
                .iter()
                .map(|t| format!("\"{}\"", t.replace('"', "")))
                .collect::<Vec<_>>()
                .join(join);
            let mut stmt = match db.prepare(sql) {
                Ok(s) => s,
                Err(_) => return Vec::new(),
            };
            let mapped = stmt.query_map(params![expr, category], |row| {
                Ok((
                    row.get::<_, String>(0)?,
                    row.get::<_, String>(1)?,
                    row.get::<_, String>(2)?,
                ))
            });
            let Ok(mapped) = mapped else { continue };
            for row in mapped.flatten() {
                let (id, title, snippet) = row;
                let Some(page) = self.pages.get(&id) else { continue };
                rows.push(SearchHit {
                    id,
                    title,
                    category: page.category.clone(),
                    snippet: escape_html(&snippet)
                        .replace('\u{1}', "<mark>")
                        .replace('\u{2}', "</mark>"),
                });
            }
            if !rows.is_empty() {
                break;
            }
        }
        rows.truncate(limit);
        rows
    }

    pub fn stats(&self) -> (usize, usize, usize) {
        let words = self.pages.values().map(|p| p.body.split_whitespace().count()).sum();
        let cats = self
            .pages
            .values()
            .map(|p| p.category.as_str())
            .collect::<std::collections::HashSet<_>>()
            .len();
        (self.pages.len(), cats, words)
    }

    pub fn rebuild(&mut self) {
        self.db = Self::build_index(&self.pages);
    }

    pub fn add_pages(&mut self, extra: Vec<Page>) {
        for p in extra {
            self.pages.entry(p.id.clone()).or_insert(p);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn renders_markdown_without_running_html() {
        let out = render_markdown("# Hi\n\n**bold** and <script>alert(1)</script>");
        assert!(out.contains("<h1>Hi</h1>"));
        assert!(out.contains("<strong>bold</strong>"));
        assert!(!out.contains("<script>"));
    }

    #[test]
    fn front_matter_is_parsed() {
        let (meta, body) = front_matter("---\ntitle: Test\ntags: a, b\n---\nBody text\n");
        assert_eq!(meta.get("title").unwrap(), "Test");
        assert!(body.starts_with("Body text"));
    }

    #[test]
    fn plain_text_removes_syntax() {
        let md = "## Core kit\n\n| Group | Items |\n| --- | --- |\n| Bleeding | Gauze |\n\n1. Stop the **bleeding** now.\n\nSee [Wounds](#/p/medical/bleeding).";
        let text = plain_text(md);
        assert!(!text.contains('|'));
        assert!(!text.contains('#'));
        assert!(!text.contains('*'));
        assert!(!text.contains("]("), "link target should be gone: {text}");
        assert!(text.contains("Stop the bleeding now."));
        assert!(text.contains("See Wounds."));
    }

    #[test]
    fn ids_are_path_safe() {
        assert!(valid_id("medical/bleeding"));
        assert!(!valid_id("../etc/passwd"));
        assert!(!valid_id("a b"));
    }
}
