#include "game.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace idlecrypt {
namespace {
constexpr int kTickMilliseconds = 250;
constexpr int kAmbientEveryTurns = 40;
constexpr int kDropChancePercent = 28;
// A monster this close to the hero walks toward them. Farther monsters hold.
constexpr int kAggroRadius = 7;
// Time the death screen and the camp screen show before the loop moves on.
constexpr int kDeathPauseMilliseconds = 3000;
constexpr int kCampPauseMilliseconds = 6000;
constexpr const char* kSaveFile = "idle_crypt_save.txt";

const char* const kAmbientMessages[] = {
    "A rat skitters somewhere in the dark.",
    "Water drips from the ceiling.",
    "A distant bell tolls once.",
    "The torches gutter in the cold draft.",
};

struct SpawnPoint {
    int x;
    int y;
};

// The hall is the same on every floor. Only the creatures change.
const SpawnPoint kMonsterSpawns[] = {
    {6, 4}, {16, 2}, {33, 3}, {22, 10}, {38, 11},
    {24, 14}, {40, 12}, {18, 13}, {5, 10}, {15, 3},
};

struct ItemPoint {
    int x;
    int y;
    char glyph;
};

const ItemPoint kItems[] = {
    {8, 2, '$'},  {20, 1, '$'}, {42, 5, '$'},
    {11, 12, '$'}, {25, 9, '!'}, {15, 14, '!'},
    {27, 2, '?'}, {10, 10, '?'},
};

const char* statName(Slot slot) {
    switch (slot) {
        case Slot::Armor:
            return "def";
        case Slot::Charm:
            return "hp";
        default:
            return "atk";
    }
}

bool parseInt(const std::string& text, int& out) {
    try {
        std::size_t used = 0;
        const int value = std::stoi(text, &used);
        if (used != text.size()) {
            return false;
        }
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseGold(const std::string& text, long long& out) {
    try {
        std::size_t used = 0;
        const long long value = std::stoll(text, &used);
        if (used != text.size()) {
            return false;
        }
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::string> splitFields(const std::string& line) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t bar = line.find('|', start);
        if (bar == std::string::npos) {
            parts.push_back(line.substr(start));
            break;
        }
        parts.push_back(line.substr(start, bar - start));
        start = bar + 1;
    }
    return parts;
}
}  // namespace

Game::Game() : rng_(std::random_device{}()) {
    if (!load()) {
        startRun();
        return;
    }

    // A save file means the player quit during a dive or came back from one.
    // Open at camp, so the stash and the bank are the first thing they see.
    hero_ = Hero();
    floor_ = 1;
    turns_ = 0;
    slain_ = 0;
    status_ = Status::Camp;
    messages_.clear();
    addMessage("Welcome back to camp.");
}

void Game::update(int deltaMilliseconds) {
    if (deltaMilliseconds <= 0) {
        return;
    }

    // The loop runs by itself: death shows, then camp, then the next dive.
    if (status_ == Status::Camp && !autoDive_) {
        return;
    }

    timerMilliseconds_ += deltaMilliseconds;

    if (status_ == Status::Dead || status_ == Status::Camp) {
        const int pause =
            status_ == Status::Dead ? kDeathPauseMilliseconds : kCampPauseMilliseconds;
        if (timerMilliseconds_ < pause) {
            return;
        }
        timerMilliseconds_ = 0;
        if (status_ == Status::Dead) {
            returnToCamp();
        } else {
            startRun();
        }
        return;
    }

    while (timerMilliseconds_ >= kTickMilliseconds) {
        timerMilliseconds_ -= kTickMilliseconds;
        ++turns_;
        tick();
        if (status_ == Status::Dead) {
            return;
        }
    }
}

int Game::attack() const noexcept {
    return hero_.atk + (weapon_ ? weapon_->bonus : 0) + sharpening_;
}

int Game::defense() const noexcept {
    return hero_.def + (armor_ ? armor_->bonus : 0) + plating_;
}

int Game::maxHp() const noexcept {
    return hero_.maxHp + (charm_ ? charm_->bonus : 0) + training_ * 2;
}

int Game::upgradeLevel(int index) const noexcept {
    switch (index) {
        case 1:
            return sharpening_;
        case 2:
            return plating_;
        default:
            return training_;
    }
}

int Game::upgradeCost(int index) const noexcept {
    const int base = index == 1 ? 30 : index == 2 ? 40 : 20;
    const int level = upgradeLevel(index);
    return base * (level + 1) * (level + 1);
}

int Game::pauseSecondsLeft() const noexcept {
    const int pause =
        status_ == Status::Dead ? kDeathPauseMilliseconds : kCampPauseMilliseconds;
    return (pause - timerMilliseconds_ + 999) / 1000;
}

void Game::toggleAutoDive() {
    if (status_ != Status::Camp) {
        return;
    }
    autoDive_ = !autoDive_;
    timerMilliseconds_ = 0;
}

bool Game::buyUpgrade(int index) {
    if (status_ != Status::Camp || index < 0 || index > 2) {
        return false;
    }

    // Give the player time to shop before the next dive starts.
    timerMilliseconds_ = 0;

    static const char* const kNames[3] = {"Training", "Sharpening", "Plating"};
    static const char* const kEffects[3] = {"+2 max HP", "+1 attack", "+1 defense"};

    const int cost = upgradeCost(index);
    if (bankGold_ < cost) {
        addMessage(std::string("You need ") + std::to_string(cost) + " gold for " +
                   kNames[index] + ".");
        return false;
    }

    bankGold_ -= cost;
    if (index == 1) {
        ++sharpening_;
    } else if (index == 2) {
        ++plating_;
    } else {
        ++training_;
    }

    addMessage(std::string(kNames[index]) + " " + kEffects[index] + ". Level " +
               std::to_string(upgradeLevel(index)) + ".");
    save();
    return true;
}

const std::optional<Item>& Game::equipped(Slot slot) const noexcept {
    switch (slot) {
        case Slot::Armor:
            return armor_;
        case Slot::Charm:
            return charm_;
        default:
            return weapon_;
    }
}

void Game::startRun() {
    hero_ = Hero();
    floor_ = 1;
    turns_ = 0;
    slain_ = 0;
    timerMilliseconds_ = 0;
    ambientStep_ = 0;
    status_ = Status::Delving;
    pack_.clear();
    weapon_.reset();
    armor_.reset();
    charm_.reset();
    equipBest();

    buildDungeon();
    hero_.hp = maxHp();

    messages_.clear();
    addMessage("You enter the Sleeping King's Hall.");
    addMessage("Your delver moves on their own. Watch.");
}

void Game::returnToCamp() {
    if (status_ == Status::Camp) {
        return;
    }

    const int gold = hero_.gold;
    const int items = static_cast<int>(pack_.size()) + (weapon_ ? 1 : 0) +
                      (armor_ ? 1 : 0) + (charm_ ? 1 : 0);

    ++runs_;
    const bool newBest = floor_ > bestFloor_;
    bestFloor_ = std::max(bestFloor_, floor_);
    bankGold_ += gold;

    for (const auto& item : pack_) {
        stash_.push_back(item);
    }
    pack_.clear();
    for (auto* slot : {&weapon_, &armor_, &charm_}) {
        if (*slot) {
            stash_.push_back(**slot);
            slot->reset();
        }
    }

    hero_.gold = 0;
    status_ = Status::Camp;
    timerMilliseconds_ = 0;

    messages_.clear();
    addMessage("You return to camp with " + std::to_string(items) + " items and " +
               std::to_string(gold) + " gold.");
    addMessage(std::string("Best floor ") + std::to_string(bestFloor_) +
               (newBest ? " - a new record." : "."));
    save();
}

void Game::equipBest() {
    auto takeBest = [this](Slot slot) -> std::optional<Item> {
        int best = -1;
        for (std::size_t index = 0; index < stash_.size(); ++index) {
            if (stash_[index].slot != slot) {
                continue;
            }
            if (best < 0 || stash_[index].bonus > stash_[static_cast<std::size_t>(best)].bonus) {
                best = static_cast<int>(index);
            }
        }
        if (best < 0) {
            return std::nullopt;
        }
        Item item = stash_[static_cast<std::size_t>(best)];
        stash_.erase(stash_.begin() + best);
        return item;
    };

    weapon_ = takeBest(Slot::Weapon);
    armor_ = takeBest(Slot::Armor);
    charm_ = takeBest(Slot::Charm);
}

Item Game::rollItem() {
    struct Base {
        const char* name;
        int bonus;
        int value;
    };
    const Base weapons[4] = {
        {"Rusty Blade", 1, 5},
        {"Iron Sword", 2, 12},
        {"Crypt Axe", 3, 25},
        {"King's Edge", 5, 50},
    };
    const Base armors[4] = {
        {"Cloth Vest", 1, 4},
        {"Leather Guard", 2, 10},
        {"Chain Mail", 3, 22},
        {"Warden Plate", 5, 45},
    };
    const Base charms[4] = {
        {"Bone Charm", 3, 6},
        {"Blood Amulet", 6, 14},
        {"Heart Stone", 10, 30},
        {"Soul Prism", 15, 60},
    };

    const int tier = std::min(3, (floor_ - 1) / 5 + static_cast<int>(rng_() % 2));
    const int pick = static_cast<int>(rng_() % 3);

    Item item;
    if (pick == 0) {
        item.slot = Slot::Weapon;
        item.name = weapons[tier].name;
        item.bonus = weapons[tier].bonus;
        item.value = weapons[tier].value;
    } else if (pick == 1) {
        item.slot = Slot::Armor;
        item.name = armors[tier].name;
        item.bonus = armors[tier].bonus;
        item.value = armors[tier].value;
    } else {
        item.slot = Slot::Charm;
        item.name = charms[tier].name;
        item.bonus = charms[tier].bonus;
        item.value = charms[tier].value;
    }
    return item;
}

void Game::addToPack(const Item& item) {
    if (static_cast<int>(pack_.size()) >= kPackSize) {
        addMessage("Your pack is full. The " + item.name + " stays behind.");
        return;
    }
    pack_.push_back(item);
    addMessage("Loot: " + item.name + " (+" + std::to_string(item.bonus) + " " +
               statName(item.slot) + ").");
}

void Game::save() const {
    // Binary mode keeps the line endings the same on Windows and on Linux.
    std::ofstream out(kSaveFile, std::ios::binary);
    if (!out) {
        return;
    }

    out << "best|" << bestFloor_ << '\n';
    out << "runs|" << runs_ << '\n';
    out << "bank|" << (bankGold_ + hero_.gold) << '\n';
    out << "upg|T|" << training_ << '\n';
    out << "upg|S|" << sharpening_ << '\n';
    out << "upg|P|" << plating_ << '\n';

    auto writeItem = [&out](const Item& item) {
        const char code =
            item.slot == Slot::Armor ? 'A' : item.slot == Slot::Charm ? 'C' : 'W';
        out << "item|" << code << '|' << item.name << '|' << item.bonus << '|'
            << item.value << '\n';
    };

    for (const auto& item : stash_) {
        writeItem(item);
    }
    for (const auto& item : pack_) {
        writeItem(item);
    }
    for (const auto* slot : {&weapon_, &armor_, &charm_}) {
        if (*slot) {
            writeItem(**slot);
        }
    }
}

bool Game::load() {
    std::ifstream in(kSaveFile);
    if (!in) {
        return false;
    }

    std::string line;
    while (std::getline(in, line)) {
        // Older Windows saves end their lines with a carriage return.
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::vector<std::string> parts = splitFields(line);
        if (parts.size() < 2) {
            continue;
        }

        if (parts[0] == "best") {
            parseInt(parts[1], bestFloor_);
        } else if (parts[0] == "runs") {
            parseInt(parts[1], runs_);
        } else if (parts[0] == "bank") {
            parseGold(parts[1], bankGold_);
        } else if (parts[0] == "upg" && parts.size() >= 3) {
            int level = 0;
            if (!parseInt(parts[2], level) || level < 0) {
                continue;
            }
            if (parts[1] == "T") {
                training_ = level;
            } else if (parts[1] == "S") {
                sharpening_ = level;
            } else if (parts[1] == "P") {
                plating_ = level;
            }
        } else if (parts[0] == "item" && parts.size() >= 5) {
            Item item;
            item.slot = parts[1] == "A" ? Slot::Armor
                        : parts[1] == "C" ? Slot::Charm
                                          : Slot::Weapon;
            item.name = parts[2];
            if (!parseInt(parts[3], item.bonus) || !parseInt(parts[4], item.value)) {
                continue;
            }
            if (item.name.empty() || item.name.size() > 40) {
                continue;
            }
            stash_.push_back(item);
        }
    }
    return true;
}

char Game::tileAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= kMapWidth || y >= kMapHeight) {
        return ' ';
    }
    if (hero_.x == x && hero_.y == y) {
        return '@';
    }
    const int index = monsterAt(x, y);
    if (index >= 0) {
        return monsters_[static_cast<std::size_t>(index)].glyph;
    }
    return terrain_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
}

void Game::tick() {
    const bool inFight = monsterAdjacent(hero_.x, hero_.y);
    status_ = inFight ? Status::Fighting : Status::Delving;

    if (inFight) {
        // Always fight first. A blocked corridor opens this way.
        const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& offset : offsets) {
            const int index = monsterAt(hero_.x + offset[0], hero_.y + offset[1]);
            if (index >= 0) {
                attackMonster(static_cast<std::size_t>(index));
                break;
            }
        }
    } else {
        const auto path = pathTo(stairsX_, stairsY_);
        if (!path.empty()) {
            const auto next = path.front();
            const int index = monsterAt(next.first, next.second);
            if (index >= 0) {
                attackMonster(static_cast<std::size_t>(index));
            } else {
                moveHero(next.first, next.second);

                const char tile =
                    terrain_[static_cast<std::size_t>(hero_.y)][static_cast<std::size_t>(hero_.x)];
                if (tile == '$') {
                    terrain_[static_cast<std::size_t>(hero_.y)][static_cast<std::size_t>(hero_.x)] =
                        '.';
                    const int found = 5 + static_cast<int>(rng_() % 6);
                    hero_.gold += found;
                    addMessage("You pick up " + std::to_string(found) + " gold.");
                } else if (tile == '!') {
                    terrain_[static_cast<std::size_t>(hero_.y)][static_cast<std::size_t>(hero_.x)] =
                        '.';
                    const int healed = std::min(8, maxHp() - hero_.hp);
                    hero_.hp += healed;
                    addMessage("You drink a potion. +" + std::to_string(healed) + " HP.");
                } else if (tile == '?') {
                    terrain_[static_cast<std::size_t>(hero_.y)][static_cast<std::size_t>(hero_.x)] =
                        '.';
                    addToPack(rollItem());
                } else if (tile == '>') {
                    descend();
                    return;
                }
            }
        }
    }

    if (status_ == Status::Dead) {
        return;
    }

    moveMonsters();

    if (turns_ % kAmbientEveryTurns == 0) {
        const int count =
            static_cast<int>(sizeof(kAmbientMessages) / sizeof(kAmbientMessages[0]));
        addMessage(kAmbientMessages[ambientStep_ % count]);
        ++ambientStep_;
    }
}

void Game::attackMonster(std::size_t index) {
    Monster& monster = monsters_[index];
    const int damage = attack() + static_cast<int>(rng_() % 2);
    monster.hp -= damage;

    if (monster.hp <= 0) {
        addMessage(std::string("You strike the ") + monster.name + " down.");
        hero_.gold += monster.gold;
        ++slain_;
        gainXp(monster.xp);
        monsters_.erase(monsters_.begin() + static_cast<std::ptrdiff_t>(index));
        if (static_cast<int>(rng_() % 100) < kDropChancePercent) {
            addToPack(rollItem());
        }
        return;
    }

    addMessage("You hit the " + std::string(monster.name) + " for " +
               std::to_string(damage) + ".");
    const int back = std::max(1, monster.atk - defense() / 2 + static_cast<int>(rng_() % 2));
    hero_.hp -= back;
    addMessage("The " + std::string(monster.name) + " hits you for " +
               std::to_string(back) + ".");

    if (hero_.hp <= 0) {
        hero_.hp = 0;
        status_ = Status::Dead;
        addMessage("The hero falls. The hall is silent.");
    }
}

void Game::moveHero(int x, int y) {
    hero_.x = x;
    hero_.y = y;
}

std::vector<int> Game::heroDistanceField() const {
    constexpr int kWidth = Game::kMapWidth;
    constexpr int kHeight = Game::kMapHeight;
    std::vector<int> distance(static_cast<std::size_t>(kWidth * kHeight), -1);

    const int start = hero_.y * kWidth + hero_.x;
    distance[static_cast<std::size_t>(start)] = 0;
    std::vector<int> queue;
    queue.reserve(static_cast<std::size_t>(kWidth * kHeight));
    queue.push_back(start);

    const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const int current = queue[head];
        const int cx = current % kWidth;
        const int cy = current / kWidth;
        for (const auto& offset : offsets) {
            const int nx = cx + offset[0];
            const int ny = cy + offset[1];
            if (nx < 0 || ny < 0 || nx >= kWidth || ny >= kHeight) {
                continue;
            }
            if (terrain_[static_cast<std::size_t>(ny)][static_cast<std::size_t>(nx)] == '#') {
                continue;
            }
            const int next = ny * kWidth + nx;
            if (distance[static_cast<std::size_t>(next)] != -1) {
                continue;
            }
            distance[static_cast<std::size_t>(next)] = distance[static_cast<std::size_t>(current)] + 1;
            queue.push_back(next);
        }
    }
    return distance;
}

void Game::moveMonsters() {
    const std::vector<int> distance = heroDistanceField();
    const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

    for (auto& monster : monsters_) {
        const int gap = std::abs(monster.x - hero_.x) + std::abs(monster.y - hero_.y);
        if (gap <= 1 || gap > kAggroRadius) {
            continue;
        }

        const std::size_t here = static_cast<std::size_t>(monster.y * kMapWidth + monster.x);
        if (distance[here] < 0) {
            continue;
        }

        int bestX = monster.x;
        int bestY = monster.y;
        int bestDistance = distance[here];
        for (const auto& offset : offsets) {
            const int nx = monster.x + offset[0];
            const int ny = monster.y + offset[1];
            if (nx < 0 || ny < 0 || nx >= kMapWidth || ny >= kMapHeight) {
                continue;
            }
            if (nx == hero_.x && ny == hero_.y) {
                continue;
            }
            if (terrain_[static_cast<std::size_t>(ny)][static_cast<std::size_t>(nx)] == '#') {
                continue;
            }
            if (monsterAt(nx, ny) >= 0) {
                continue;
            }
            const int step = distance[static_cast<std::size_t>(ny * kMapWidth + nx)];
            if (step >= 0 && step < bestDistance) {
                bestDistance = step;
                bestX = nx;
                bestY = ny;
            }
        }

        if (bestX != monster.x || bestY != monster.y) {
            monster.x = bestX;
            monster.y = bestY;
        }
    }
}

void Game::descend() {
    ++floor_;
    hero_.hp = std::min(maxHp(), hero_.hp + maxHp() / 3);
    buildDungeon();
    addMessage("You reach the stairs and go deeper. Floor " +
               std::to_string(floor_) + ".");
}

void Game::gainXp(int amount) {
    hero_.xp += amount;
    while (hero_.xp >= hero_.xpNext) {
        hero_.xp -= hero_.xpNext;
        ++hero_.level;
        hero_.maxHp += 4;
        hero_.hp = std::min(maxHp(), hero_.hp + maxHp() / 2);
        hero_.atk += 1;
        hero_.xpNext = 10 + hero_.level * 6;
        addMessage("You reach level " + std::to_string(hero_.level) + "!");
    }
}

int Game::monsterAt(int x, int y) const {
    for (std::size_t index = 0; index < monsters_.size(); ++index) {
        if (monsters_[index].x == x && monsters_[index].y == y) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

bool Game::monsterAdjacent(int x, int y) const {
    const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& offset : offsets) {
        if (monsterAt(x + offset[0], y + offset[1]) >= 0) {
            return true;
        }
    }
    return false;
}

std::vector<std::pair<int, int>> Game::pathTo(int tx, int ty) const {
    std::vector<std::pair<int, int>> path;
    if (tx < 0 || ty < 0 || tx >= kMapWidth || ty >= kMapHeight) {
        return path;
    }

    const int width = kMapWidth;
    const int height = kMapHeight;
    const int start = hero_.y * width + hero_.x;
    const int goal = ty * width + tx;

    std::vector<int> parent(static_cast<std::size_t>(width * height), -2);
    std::vector<int> queue;
    queue.reserve(static_cast<std::size_t>(width * height));
    parent[static_cast<std::size_t>(start)] = -1;
    queue.push_back(start);

    bool found = false;
    for (std::size_t head = 0; head < queue.size() && !found; ++head) {
        const int current = queue[head];
        if (current == goal) {
            found = true;
            break;
        }
        const int cx = current % width;
        const int cy = current / width;
        const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& offset : offsets) {
            const int nx = cx + offset[0];
            const int ny = cy + offset[1];
            if (nx < 0 || ny < 0 || nx >= width || ny >= height) {
                continue;
            }
            if (terrain_[static_cast<std::size_t>(ny)][static_cast<std::size_t>(nx)] == '#') {
                continue;
            }
            const int next = ny * width + nx;
            if (parent[static_cast<std::size_t>(next)] != -2) {
                continue;
            }
            parent[static_cast<std::size_t>(next)] = current;
            queue.push_back(next);
        }
    }

    if (!found) {
        return path;
    }
    for (int current = goal; current != start; current = parent[static_cast<std::size_t>(current)]) {
        path.emplace_back(current % width, current / width);
    }
    std::reverse(path.begin(), path.end());
    return path;
}

void Game::buildDungeon() {
    terrain_.assign(kMapHeight, std::string(kMapWidth, '#'));

    carveRoom(2, 2, 8, 3);
    carveRoom(14, 1, 8, 3);
    carveRoom(31, 2, 14, 4);
    carveRoom(3, 9, 9, 4);
    carveRoom(19, 8, 8, 4);
    carveRoom(34, 10, 11, 3);
    carveRoom(13, 13, 15, 3);

    carveHorizontal(10, 14, 3);
    carveHorizontal(22, 31, 2);
    carveVertical(6, 5, 9);
    carveHorizontal(12, 19, 10);
    carveHorizontal(27, 34, 11);
    carveVertical(40, 6, 10);
    carveVertical(22, 12, 13);

    hero_.x = 4;
    hero_.y = 3;
    if (hero_.hp <= 0) {
        hero_.hp = hero_.maxHp;
    }

    stairsX_ = 43;
    stairsY_ = 4;
    place(stairsX_, stairsY_, '>');

    for (const auto& item : kItems) {
        if (item.x == hero_.x && item.y == hero_.y) {
            continue;
        }
        place(item.x, item.y, item.glyph);
    }

    std::vector<SpawnPoint> spawns(std::begin(kMonsterSpawns), std::end(kMonsterSpawns));
    std::shuffle(spawns.begin(), spawns.end(), rng_);

    struct Kind {
        char glyph;
        const char* name;
        int hp;
        int atk;
        int gold;
        int xp;
    };
    const Kind kinds[3] = {
        {'r', "rat", 3, 2, 2, 3},
        {'s', "slime", 5, 2, 3, 4},
        {'g', "goblin", 8, 4, 5, 6},
    };

    monsters_.clear();
    const int count = std::min<int>(static_cast<int>(spawns.size()), 3 + floor_ / 2);
    for (int index = 0; index < count; ++index) {
        const int tier = std::min(2, (index + floor_) / 2);
        const Kind& kind = kinds[tier];

        Monster monster;
        monster.x = spawns[static_cast<std::size_t>(index)].x;
        monster.y = spawns[static_cast<std::size_t>(index)].y;
        monster.glyph = kind.glyph;
        monster.name = kind.name;
        monster.maxHp = kind.hp + (floor_ - 1);
        monster.hp = monster.maxHp;
        monster.atk = kind.atk + (floor_ - 1);
        monster.gold = kind.gold + floor_ / 2;
        monster.xp = kind.xp + floor_;
        monsters_.push_back(monster);
    }
}

void Game::carveRoom(int x, int y, int width, int height) {
    for (int row = y; row < y + height; ++row) {
        for (int column = x; column < x + width; ++column) {
            if (row >= 0 && row < kMapHeight && column >= 0 && column < kMapWidth) {
                terrain_[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] = '.';
            }
        }
    }
}

void Game::carveHorizontal(int x1, int x2, int y) {
    const int start = std::min(x1, x2);
    const int end = std::max(x1, x2);
    for (int x = start; x <= end; ++x) {
        if (y >= 0 && y < kMapHeight && x >= 0 && x < kMapWidth) {
            terrain_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = '.';
        }
    }
}

void Game::carveVertical(int x, int y1, int y2) {
    const int start = std::min(y1, y2);
    const int end = std::max(y1, y2);
    for (int y = start; y <= end; ++y) {
        if (y >= 0 && y < kMapHeight && x >= 0 && x < kMapWidth) {
            terrain_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = '.';
        }
    }
}

void Game::place(int x, int y, char glyph) {
    if (x >= 0 && y >= 0 && x < kMapWidth && y < kMapHeight) {
        terrain_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = glyph;
    }
}

void Game::addMessage(const std::string& message) {
    messages_.push_back(message);
    while (messages_.size() > 3) {
        messages_.pop_front();
    }
}

}  // namespace idlecrypt
