//! Foraging pages generated for every US state and every region of a state.
//!
//! The source data is data/foraging/states.json (states, regions, biome per
//! region) and data/foraging/biomes.json (the plant and mushroom list for each
//! biome). Editing the JSON regenerates the wiki pages on the next start, so
//! there are no duplicated hand-written state files to keep in sync.

use std::fs;
use std::path::Path;

use crate::json::{self, Json};
use crate::wiki::{render_markdown, Page};

fn slug(s: &str) -> String {
    s.to_lowercase()
        .chars()
        .map(|c| if c.is_ascii_alphanumeric() { c } else { '-' })
        .collect::<String>()
        .split('-')
        .filter(|p| !p.is_empty())
        .collect::<Vec<_>>()
        .join("-")
}

fn read_json(path: &Path) -> Option<Json> {
    let text = fs::read_to_string(path).ok()?;
    json::parse(&text)
}

fn text(parent: &Json, key: &str) -> String {
    parent.get_str(key).unwrap_or_default()
}

fn entries(v: &Json) -> Vec<(String, Json)> {
    match v {
        Json::Obj(map) => map.iter().map(|(k, v)| (k.clone(), v.clone())).collect(),
        _ => Vec::new(),
    }
}

fn make(id: String, title: String, summary: String, body: String, tags: Vec<String>, order: i32, region: String, state: String) -> Page {
    Page {
        id,
        title,
        category: "foraging".to_string(),
        tags,
        summary,
        region,
        state,
        order,
        html: render_markdown(&body),
        body,
        file: "data/foraging/*.json".to_string(),
    }
}

pub fn pages(base: &Path) -> Vec<Page> {
    let dir = base.join("data").join("foraging");
    let (Some(biomes), Some(states)) = (read_json(&dir.join("biomes.json")), read_json(&dir.join("states.json"))) else {
        return Vec::new();
    };

    let mut out = Vec::new();
    let mut state_rows: Vec<(String, String, String, usize)> = Vec::new(); // name, slug, abbr, regions
    let mut states_sorted = entries(&states);
    states_sorted.sort_by_key(|(_, s)| text(s, "name"));

    for (state_slug, state) in states_sorted {
        let name = text(&state, "name");
        let abbr = text(&state, "abbr");
        let note = text(&state, "note");
        let state_id = format!("foraging/states/{state_slug}");
        let regions = state.get_arr("regions").unwrap_or_default();

        let mut body = format!("# Foraging in {name}\n\n");
        if !note.is_empty() {
            body.push_str(&format!("{note}\n\n"));
        }
        body.push_str("> **Rule one:** eat only what you can identify with 100% certainty. A wrong meal can kill you. When in doubt, leave it out.\n\n");

        body.push_str(&format!("## Regions of {name}\n\n| Region | Biome | Guide |\n| --- | --- | --- |\n"));
        let mut region_links = Vec::new();
        for region in &regions {
            let arr = match region {
                Json::Arr(a) => a.clone(),
                _ => continue,
            };
            let region_name = arr.first().and_then(|v| v.as_str()).unwrap_or("Region").to_string();
            let biome_key = arr.get(1).and_then(|v| v.as_str()).unwrap_or("").to_string();
            let biome_name = biomes
                .get(&biome_key)
                .map(|b| text(b, "name"))
                .filter(|n| !n.is_empty())
                .unwrap_or_else(|| biome_key.clone());
            let region_slug = slug(&region_name);
            let region_id = format!("{state_id}/{region_slug}");
            body.push_str(&format!("| {region_name} | {biome_name} | [Open region guide](#/p/{region_id}) |\n"));

            // Region page
            let b = biomes.get(&biome_key).cloned().unwrap_or(Json::Null);
            let mut rb = format!("# {region_name}, {name}\n\n");
            rb.push_str(&format!("*Biome: {biome_name}*  \n"));
            rb.push_str(&format!("*State: {name} ({abbr})*\n\n"));
            let habitat = text(&b, "habitat");
            if !habitat.is_empty() {
                rb.push_str(&format!("{habitat}\n\n"));
            }
            let season = text(&b, "season");
            if !season.is_empty() {
                rb.push_str(&format!("**Best time of year:** {season}\n\n"));
            }
            rb.push_str("## Edible plants to look for\n\n| Plant | Season | Part to take | How to use it | Caution |\n| --- | --- | --- | --- | --- |\n");
            for p in b.get_arr("plants").unwrap_or_default() {
                if let Json::Arr(cols) = p {
                    let cell = |i: usize| cols.get(i).and_then(|v| v.as_str()).unwrap_or("").to_string();
                    rb.push_str(&format!(
                        "| **{}** | {} | {} | {} | {} |\n",
                        cell(0), cell(1), cell(2), cell(3), cell(4)
                    ));
                }
            }
            rb.push('\n');
            let mushrooms = b.get_arr("mushrooms").unwrap_or_default();
            if !mushrooms.is_empty() {
                rb.push_str("## Mushrooms and fungi\n\nHave a local expert check every mushroom. Photograph it. Keep one whole sample.\n\n");
                for m in mushrooms {
                    if let Some(s) = m.as_str() {
                        rb.push_str(&format!("- {s}\n"));
                    }
                }
                rb.push('\n');
            }
            rb.push_str("## Rules and safety\n\n");
            rb.push_str("- Take only what you need, and never more than one third of a patch.\n");
            rb.push_str("- Stay off private land. Ask before you pick.\n");
            rb.push_str("- Wash everything. Cook plants you are not sure about.\n");
            rb.push_str("- Check the state rules for hunting, parks and protected plants.\n\n");
            let hazards = text(&b, "hazards");
            if !hazards.is_empty() {
                rb.push_str(&format!("## Hazards\n\n{hazards}\n\n"));
            }
            rb.push_str(&format!("[All states](#/p/foraging/by-state) · [Foraging safety](#/p/foraging/safety) · [{name} overview](#/p/{state_id})\n"));

            out.push(make(
                region_id,
                format!("{region_name}, {name}"),
                format!("{biome_name} foraging guide for {region_name}, {name}: plants, mushrooms and rules."),
                rb,
                vec!["foraging".into(), state_slug.clone(), biome_key.clone()],
                400,
                region_name.clone(),
                name.clone(),
            ));
            region_links.push(region_name);
        }
        body.push('\n');

        body.push_str("## What to take\n\n- A basket or cloth bag, a knife, and gloves\n- Two field guides for your region\n- A phone or camera for photos\n- Water, and a way to mark your route\n\n");
        body.push_str("## Common mistakes\n\n- Picking on roadsides with heavy traffic or spraying\n- Mixing safe and unsafe plants in one bag\n- Trusting a phone app alone\n\n");
        body.push_str("[All states](#/p/foraging/by-state) · [Foraging safety](#/p/foraging/safety) · [Mushroom safety](#/p/foraging/mushroom-safety)\n");

        state_rows.push((name.clone(), state_slug.clone(), abbr.clone(), region_links.len()));
        out.push(make(
            state_id,
            format!("Foraging in {name}"),
            format!("Foraging guide for {name}: regions, habitats and links to plant lists."),
            body,
            vec!["foraging".into(), "state".into(), state_slug],
            300,
            name.clone(),
            abbr,
        ));
    }

    let mut index = String::from("# Foraging guides by state\n\nPick your state. Each state page lists its regions and the plants and mushrooms to look for.\n\n| State | Abbr. | Regions | Guide |\n| --- | --- | --- | --- |\n");
    for (name, state_slug, abbr, count) in &state_rows {
        index.push_str(&format!(
            "| {name} | {abbr} | {count} | [Open](#/p/foraging/states/{state_slug}) |\n"
        ));
    }
    index.push_str("\nRead [Foraging safety](#/p/foraging/safety) and [Mushroom safety](#/p/foraging/mushroom-safety) before your first trip.\n");

    out.push(make(
        "foraging/by-state".to_string(),
        "Foraging guides by state".to_string(),
        format!("Foraging guides for all {} US states, with every region listed.", state_rows.len()),
        index,
        vec!["foraging".into(), "index".into()],
        6,
        "United States".into(),
        String::new(),
    ));

    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn slugs_are_plain() {
        assert_eq!(slug("Northeast Ohio"), "northeast-ohio");
        assert_eq!(slug("  Great Plains / West "), "great-plains-west");
    }
}
