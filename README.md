# IDLE CRYPT

A Windows ASCII idle dungeon crawler, written in C++17. The delver moves on
their own. They fight what they meet, take the stairs, and go deeper until they
die. The loot comes back to camp, so every dive makes the next one stronger.

## Build on Windows

You need one of these:

- MinGW-w64, with `g++` on `PATH`
- Visual Studio with the C++ workload, started from a Developer Command Prompt

Then run:

    build.bat

Start the game with:

    build\idle_crypt.exe

## Build on Linux or macOS

    make
    ./idle_crypt

## How it plays

- The whole loop runs by itself. The delver walks to the stairs on the idle
  tick, one step every 250 ms. The hero fights, takes the stairs and dives on.
- When the hero dies, the death screen shows for 3 seconds, then the hero
  returns to camp. At camp the next dive starts on its own after 6 seconds.
  Buying an upgrade restarts that 6-second wait.
- Press `Space` at camp to turn the automatic dives off or on. With them off,
  the game stays at camp until you press `R` to dive.
- A monster next to the delver is attacked first. A monster in the path is
  attacked when the delver steps into its tile.
- A monster within 7 tiles walks toward the delver, so fights start on the way
to the stairs. Monsters stay on their floor tile when they reach the delver.
- Gold and potions are picked up when the delver steps on them. A `?` tile is a
  loot pile with one gear item.
- Gear drops from some monsters. The hero starts a dive with the best weapon,
  armor and charm in the camp stash. New loot goes into the pack.
- The pack holds 8 items. When it is full, new loot is left behind.
- Killing monsters gives gold and XP. A new level adds max HP, attack, and
  heal.
- The hero dies when HP reaches 0. Press `R` to return to camp. The pack, the
  worn gear and the gold all come back.
- At camp you see the stash, the gear for the next dive, the bank and the best
  floor. Press `R` to dive again.
- Bank gold buys permanent camp upgrades. Each level costs more than the last.
  The bonuses apply to every later dive.
  - `1` Training: +2 max HP per level, 20 gold at level 0
  - `2` Sharpening: +1 attack per level, 30 gold at level 0
  - `3` Plating: +1 defense per level, 40 gold at level 0
- The stash, bank, run count and best floor are saved to
  `idle_crypt_save.txt`. The file is written on death, on return to camp and on
  quit. If you quit in the middle of a dive, the loot still goes to camp.

## Controls

- `1`, `2`, `3`: buy a camp upgrade, at camp only
- `Space`: turn automatic dives off or on, at camp only
- `R`: return to camp after death at once, or start a new dive at camp
- `Q` or `Esc`: quit

The game needs a terminal of at least 80 columns by 25 rows. The Windows console
must support virtual terminal sequences. Windows 10 and later support them.

## Layout

    +------------------------------------------------------------------------------+
    | IDLE CRYPT  |  Floor 1 - The Sleeping King's Hall                    [Q] QUIT|
    | 50 x 17 dungeon map                       | HERO                           |
    |                                           | level, HP, XP, attack, kills   |
    |                                           | gold, floor, turn, status      |
    |                                           | gear and pack count            |
    +------------------------------------------------------------------------------+
    | > message log                                                                |
    | > message log                                                                |
    | > message log                                                                |
    | [Q] Quit    Idle ticker: 250 ms                                      80 x 25 |
    +------------------------------------------------------------------------------+

At camp the map area shows the stash, the gear for the next dive and the three
camp upgrades, with their level and next cost.

Legend:

- `@` hero
- `r` rat
- `s` slime
- `g` goblin
- `$` gold
- `!` potion
- `?` loot pile
- `>` stairs
- `#` wall
- `.` floor

## Gear

Each item has one slot and one bonus.

- Weapon `)` adds attack.
- Armor `[` adds defense.
- Charm `"` adds max HP.

The best item in each slot in the stash is worn at the start of a dive. It
leaves the stash for the length of the dive and comes back when the hero
returns to camp.
