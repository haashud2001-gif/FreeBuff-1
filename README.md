# Doomsday Wiki

An offline wiki for hard times. It runs on Windows and Linux from a USB stick. One small program,
no install, no internet, no accounts.

## What it does

- **Searchable wiki** with full-text search across every page. The search index is built at
  startup from plain Markdown files, so pages are easy to add and edit.
- **Medical and first aid:** triage, CPR, bleeding, shock, burns, fractures, heat and cold,
  allergies, infection, dental, birth, and a kit list.
- **Water, food and hygiene:** purification, latrines, storage, preservation without power.
- **Gardening and agriculture:** soil, compost, seed saving, planting calendar, pests, calorie
  crops.
- **Livestock:** chickens, goats, rabbits, bees, animal health.
- **Foraging for every US state and every region:** 50 state pages, 188 region pages built from biome
  plant lists, plus safety, mushroom safety, common edibles and poisonous look-alikes.
- **Hunting and fishing:** scouting, stalking, shot placement, snares and deadfalls, hooks and set
  lines, field dressing for deer, rabbit, squirrel and birds, and safe cooking of wild meat.
- **Shelter and fire:** site choice, tarps, debris hut, snow shelters, fire lays, fire without
  matches.
- **Craft recipes:** soap from fat and ash, lye, candles, cordage, glue and pitch, charcoal,
  tanning hides, pottery, salt and vinegar, cleaning without shops.
- **Radio and comms:** weather, marine, aviation, CB, FRS, GMRS and ham frequencies, channel plans,
  antenna basics.
- **Energy and repair:** load planning, solar, batteries, generators, hand and water power, tools,
  sharpening, patches, 12 V wiring.

## Run it

### Windows

Double-click `doomsday-wiki.exe`, or in a terminal:

```
doomsday-wiki.exe
```

### Linux

```
./doomsday-wiki
```

The app opens your browser at `http://127.0.0.1:8080/`. Your browser is the user interface; the
program only serves files from the stick.

Options:

```
--port 9000      use another port
--lan            let other devices on your network connect
--host 0.0.0.0   bind address
--no-browser     do not open a browser
--quiet          do not log each request
```

## Put it on a USB stick

The stick needs five things:

```
DOOMSDAY/               <- any folder name
  doomsday-wiki.exe     <- Windows program (or ./doomsday-wiki for Linux)
  content/              <- the wiki pages (Markdown)
  data/                 <- foraging data
  web/                  <- the user interface files
  run.bat / run.sh      <- optional launchers
```

Copy the whole folder. Drive letters do not matter: the program finds its own folder.

Format the stick as **exFAT** so Windows and Linux both read it. Keep a second copy of the stick.
Flash memory fails without warning.

You do not need Python or Rust installed. The program is one compiled binary with SQLite built in.

## Add your own pages

Every page is a Markdown file in `content/`. The folder name is the section.

```markdown
---
title: My page
summary: One line shown in lists and search.
tags: notes, local
order: 20
---

# My page

Text with **bold**, lists and [links](#/p/medical/triage).
```

Restart the program, or use **Reload content from disk** at the bottom of the left menu.

## Build from source

Install Rust (stable) from <https://rustup.rs>, then:

```
cargo build --release
```

The binary is `target/release/doomsday-wiki` (or `doomsday-wiki.exe` on Windows). It is
self-contained: SQLite and the search engine are compiled in.

To build for Windows on a Linux machine, add the target and a linker:

```
rustup target add x86_64-pc-windows-gnu
sudo apt install mingw-w64
cargo build --release --target x86_64-pc-windows-gnu
```

The GitHub Actions workflow in `.github/workflows/build.yml` builds both platforms on every push.

## Project layout

```
src/main.rs       startup, options, banner, browser launch
src/server.rs     HTTP server and JSON API
src/wiki.rs       Markdown loading, rendering, SQLite FTS5 search
src/foraging.rs   builds state and region pages from JSON
src/json.rs       small JSON parser (no serde)
web/              interface: HTML, CSS, JavaScript, no frameworks
content/          wiki pages, one folder per section
data/foraging/    state, region and biome data
```

## Limits

- This is a field reference. It is not a doctor, nurse, vet or pharmacist.
- The server is meant for one user on one machine. `--lan` shares it on a local network only; there
  is no password, so use it on a network you trust.

## Licence

MIT for the code.
