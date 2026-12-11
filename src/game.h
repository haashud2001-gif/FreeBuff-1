#pragma once

#include <deque>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace idlecrypt {

enum class Status { Delving, Fighting, Dead, Camp };
enum class Slot { Weapon, Armor, Charm };

// How many items the hero can carry out of a dive. Gear worn at the start of a
// dive does not use a pack slot.
constexpr int kPackSize = 8;

struct Item {
    Slot slot = Slot::Weapon;
    std::string name;
    int bonus = 0;
    int value = 0;
};

struct Hero {
    int x = 0;
    int y = 0;
    int hp = 30;
    int maxHp = 30;
    int atk = 4;
    int def = 1;
    int level = 1;
    int xp = 0;
    int xpNext = 10;
    int gold = 0;
};

struct Monster {
    int x = 0;
    int y = 0;
    char glyph = 'r';
    const char* name = "rat";
    int hp = 1;
    int maxHp = 1;
    int atk = 1;
    int gold = 1;
    int xp = 1;
};

class Game {
public:
    static constexpr int kMapWidth = 50;
    static constexpr int kMapHeight = 17;

    Game();

    void update(int deltaMilliseconds);

    int floor() const noexcept { return floor_; }
    long long turns() const noexcept { return turns_; }
    const Hero& hero() const noexcept { return hero_; }
    Status status() const noexcept { return status_; }
    bool dead() const noexcept { return status_ == Status::Dead; }
    bool atBase() const noexcept { return status_ == Status::Camp; }
    int slain() const noexcept { return slain_; }
    char tileAt(int x, int y) const;
    const std::deque<std::string>& messages() const noexcept { return messages_; }

    // Stats as they stand in a dive: hero numbers plus worn gear.
    int attack() const noexcept;
    int defense() const noexcept;
    int maxHp() const noexcept;

    const std::optional<Item>& equipped(Slot slot) const noexcept;
    const std::vector<Item>& pack() const noexcept { return pack_; }
    const std::vector<Item>& stash() const noexcept { return stash_; }
    long long bankGold() const noexcept { return bankGold_; }
    int bestFloor() const noexcept { return bestFloor_; }
    int runs() const noexcept { return runs_; }

    // Dives start again on their own. Space at camp turns this off and on.
    bool autoDive() const noexcept { return autoDive_; }
    int pauseSecondsLeft() const noexcept;
    void toggleAutoDive();

    // Camp upgrades. Index 0 is training, 1 is sharpening, 2 is plating.
    int upgradeLevel(int index) const noexcept;
    int upgradeCost(int index) const noexcept;
    bool buyUpgrade(int index);

    // Leave the dive and move the pack, the worn gear and the gold to camp.
    void returnToCamp();
    // Begin a new dive with the best gear in the stash.
    void startRun();
    void save() const;

private:
    bool load();
    void equipBest();
    Item rollItem();
    void addToPack(const Item& item);

    void buildDungeon();
    void tick();
    void attackMonster(std::size_t index);
    void moveHero(int x, int y);
    void descend();
    void gainXp(int amount);
    int monsterAt(int x, int y) const;
    bool monsterAdjacent(int x, int y) const;
    std::vector<std::pair<int, int>> pathTo(int tx, int ty) const;
    std::vector<int> heroDistanceField() const;
    // Move nearby monsters one step toward the hero. Adjacent monsters hold.
    void moveMonsters();

    void carveRoom(int x, int y, int width, int height);
    void carveHorizontal(int x1, int x2, int y);
    void carveVertical(int x, int y1, int y2);
    void place(int x, int y, char glyph);
    void addMessage(const std::string& message);

    std::vector<std::string> terrain_;
    std::deque<std::string> messages_;
    std::vector<Monster> monsters_;
    Hero hero_;
    Status status_ = Status::Delving;
    std::mt19937 rng_;
    int floor_ = 1;
    long long turns_ = 0;
    int slain_ = 0;
    // One clock: dive ticks while delving, a pause while dead or at camp.
    int timerMilliseconds_ = 0;
    bool autoDive_ = true;
    int ambientStep_ = 0;
    int stairsX_ = 0;
    int stairsY_ = 0;

    std::vector<Item> stash_;
    std::vector<Item> pack_;
    std::optional<Item> weapon_;
    std::optional<Item> armor_;
    std::optional<Item> charm_;
    long long bankGold_ = 0;
    int bestFloor_ = 0;
    int runs_ = 0;
    int training_ = 0;
    int sharpening_ = 0;
    int plating_ = 0;
};

}  // namespace idlecrypt
