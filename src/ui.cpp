#include "ui.h"

#include <algorithm>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace idlecrypt {
namespace {

constexpr int kScreenWidth = 80;
constexpr int kScreenHeight = 25;
constexpr int kInteriorWidth = kScreenWidth - 2;
constexpr int kSidebarWidth = 27;
constexpr int kSidebarInterior = kSidebarWidth - 2;
constexpr int kBarWidth = 10;

std::string repeat(char character, std::size_t count) {
    return std::string(count, character);
}

std::string fit(std::string text, std::size_t width) {
    if (text.size() > width) {
        text.resize(width);
    } else {
        text.append(width - text.size(), ' ');
    }
    return text;
}

std::string borderLine(char corner, char horizontal) {
    return corner + repeat(horizontal, kInteriorWidth) + corner;
}

std::string frameLine(const std::string& left, const std::string& right) {
    const std::size_t width = static_cast<std::size_t>(kInteriorWidth);
    std::string interior = left;
    if (interior.size() + right.size() < width) {
        interior.append(width - interior.size() - right.size(), ' ');
    }
    interior += right;
    return "|" + fit(interior, width) + "|";
}

std::string sidebarLine(const std::string& text) {
    return " " + fit(text, static_cast<std::size_t>(kSidebarInterior)) + " ";
}

std::string splitLine(const std::string& left, const std::string& right) {
    const std::size_t width = static_cast<std::size_t>(kSidebarInterior);
    if (left.size() + right.size() >= width) {
        return sidebarLine(left + right);
    }
    return sidebarLine(left + repeat(' ', width - left.size() - right.size()) + right);
}

std::string color(const std::string& text, const char* code) {
    return std::string(code) + text + "\x1b[0m";
}

std::string bar(int value, int maximum) {
    const int safeMax = std::max(1, maximum);
    const int filled = std::max(0, std::min(kBarWidth, value * kBarWidth / safeMax));
    return std::string(static_cast<std::size_t>(filled), '#') +
           std::string(static_cast<std::size_t>(kBarWidth - filled), '-');
}

std::string mapCell(char glyph) {
    switch (glyph) {
        case '#':
            return color("#", "\x1b[34m");
        case '.':
            return color(".", "\x1b[90m");
        case '@':
            return color("@", "\x1b[1;93m");
        case 'r':
        case 's':
        case 'g':
            return color(std::string(1, glyph), "\x1b[1;91m");
        case '$':
            return color("$", "\x1b[1;93m");
        case '!':
            return color("!", "\x1b[1;95m");
        case '?':
            return color("?", "\x1b[1;97m");
        case '>':
            return color(">", "\x1b[1;96m");
        default:
            return std::string(1, glyph);
    }
}

std::string mapRow(const Game& game, int row) {
    std::string line;
    line.reserve(Game::kMapWidth * 14);
    for (int column = 0; column < Game::kMapWidth; ++column) {
        line += mapCell(game.tileAt(column, row));
    }
    return line;
}

std::string turnText(long long turns) {
    std::ostringstream stream;
    stream << std::setw(6) << std::setfill('0') << turns;
    return stream.str();
}

const char* statusText(Status status) {
    switch (status) {
        case Status::Fighting:
            return "FIGHTING";
        case Status::Dead:
            return "DEAD";
        case Status::Camp:
            return "AT CAMP";
        default:
            return "DELVING";
    }
}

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

char itemGlyph(Slot slot) {
    switch (slot) {
        case Slot::Armor:
            return '[';
        case Slot::Charm:
            return '"';
        default:
            return ')';
    }
}

std::string gearLine(const char* label, const std::optional<Item>& item) {
    if (!item) {
        return std::string(label) + " -";
    }
    return std::string(label) + " " + item->name + " +" + std::to_string(item->bonus);
}

std::optional<Item> bestInStash(const Game& game, Slot slot) {
    std::optional<Item> best;
    for (const auto& item : game.stash()) {
        if (item.slot == slot && (!best || item.bonus > best->bonus)) {
            best = item;
        }
    }
    return best;
}

std::string gearName(const std::optional<Item>& item, const char* stat) {
    if (!item) {
        return "-";
    }
    return item->name + " +" + std::to_string(item->bonus) + " " + stat;
}

std::string itemLine(const Item& item) {
    std::string line;
    line += itemGlyph(item.slot);
    line += ' ';
    line += fit(item.name, 18);
    line += ' ';
    line += fit("+" + std::to_string(item.bonus) + " " + statName(item.slot), 8);
    line += std::to_string(item.value) + "g";
    return line;
}

std::string sidebarRow(const Game& game, int row) {
    const Hero& hero = game.hero();
    const int packSize = static_cast<int>(game.pack().size());
    switch (row) {
        case 0:
            return sidebarLine("HERO");
        case 1:
            return splitLine("@ Delver", "LV " + std::to_string(hero.level));
        case 2:
            return sidebarLine("HP [" + bar(hero.hp, game.maxHp()) + "] " +
                               std::to_string(hero.hp) + "/" + std::to_string(game.maxHp()));
        case 3:
            return sidebarLine("XP [" + bar(hero.xp, hero.xpNext) + "] " +
                               std::to_string(hero.xp) + "/" + std::to_string(hero.xpNext));
        case 4:
            return sidebarLine("ATK " + std::to_string(game.attack()) + "  DEF " +
                               std::to_string(game.defense()) + "  Kills " +
                               std::to_string(game.slain()));
        case 5:
            return sidebarLine("Gold " + std::to_string(hero.gold));
        case 6:
            return repeat('-', kSidebarWidth);
        case 7:
            return sidebarLine("DELVE");
        case 8:
            return sidebarLine("Floor " + std::to_string(game.floor()));
        case 9:
            return sidebarLine("Turn  " + turnText(game.turns()));
        case 10:
            return sidebarLine(std::string("Status ") + statusText(game.status()));
        case 11:
            return repeat('-', kSidebarWidth);
        case 12:
            return sidebarLine("GEAR / PACK");
        case 13:
            return sidebarLine(gearLine("Wpn", game.equipped(Slot::Weapon)));
        case 14:
            return sidebarLine(gearLine("Arm", game.equipped(Slot::Armor)));
        case 15:
            return sidebarLine(gearLine("Chm", game.equipped(Slot::Charm)));
        case 16:
            return sidebarLine("Pack " + std::to_string(packSize) + "/" +
                               std::to_string(kPackSize));
        default:
            return sidebarLine("");
    }
}

std::string campRow(const std::string& left, const std::string& right) {
    constexpr std::size_t kLeft = 40;
    constexpr std::size_t kRight = 38;
    return "|" + fit(left, kLeft) + fit(right, kRight) + "|";
}

void campBody(std::vector<std::string>& lines, const Game& game) {
    std::vector<Item> items = game.stash();
    std::sort(items.begin(), items.end(),
              [](const Item& a, const Item& b) { return a.value > b.value; });

    lines.push_back(campRow(" STASH: " + std::to_string(items.size()) + " items",
                            " NEXT DIVE"));
    lines.push_back(campRow(" " + repeat('-', 37), " " + repeat('-', 36)));

    for (int index = 0; index < 12; ++index) {
        std::string left = " ";
        if (index < static_cast<int>(items.size())) {
            left = " " + itemLine(items[static_cast<std::size_t>(index)]);
        }

        std::string right;
        switch (index) {
            case 0:
                right = " Weapon  " + gearName(bestInStash(game, Slot::Weapon), "atk");
                break;
            case 1:
                right = " Armor   " + gearName(bestInStash(game, Slot::Armor), "def");
                break;
            case 2:
                right = " Charm   " + gearName(bestInStash(game, Slot::Charm), "hp");
                break;
            case 4:
                right = " Best floor " + std::to_string(game.bestFloor());
                break;
            case 5:
                right = " Bank " + std::to_string(game.bankGold()) + " gold";
                break;
            case 6:
                right = " Runs " + std::to_string(game.runs());
                break;
            case 7:
                right = " CAMP UPGRADES";
                break;
            case 8:
                right = " [1] Training  +2 HP    Lv " +
                        std::to_string(game.upgradeLevel(0)) + "  " +
                        std::to_string(game.upgradeCost(0)) + "g";
                break;
            case 9:
                right = " [2] Sharpening +1 atk  Lv " +
                        std::to_string(game.upgradeLevel(1)) + "  " +
                        std::to_string(game.upgradeCost(1)) + "g";
                break;
            case 10:
                right = " [3] Plating   +1 def   Lv " +
                        std::to_string(game.upgradeLevel(2)) + "  " +
                        std::to_string(game.upgradeCost(2)) + "g";
                break;
            default:
                break;
        }
        lines.push_back(campRow(left, right));
    }

    const int hidden = static_cast<int>(items.size()) - 12;
    lines.push_back(campRow(hidden > 0 ? " +" + std::to_string(hidden) + " more items" : "",
                            ""));
    const std::string campStatus =
        game.autoDive() ? " Next dive in " + std::to_string(game.pauseSecondsLeft()) + "s"
                        : " Auto-dive off - press Space or R";
    lines.push_back(campRow(campStatus, ""));
    lines.push_back(campRow("", ""));
    lines.push_back("|" +
                    fit(" Best gear is worn each dive. Pack 8. Spend gold: [1] [2] [3]",
                        static_cast<std::size_t>(kInteriorWidth)) +
                    "|");
}

}  // namespace

std::string render(const Game& game) {
    std::vector<std::string> lines;
    lines.reserve(kScreenHeight);

    lines.push_back(color(borderLine('+', '-'), "\x1b[90m"));

    std::string title;
    std::string right;
    if (game.atBase()) {
        title = " IDLE CRYPT  |  CAMP  |  Bank " + std::to_string(game.bankGold()) +
                " gold  |  Best floor " + std::to_string(game.bestFloor());
        right = " [R] DIVE";
    } else if (game.dead()) {
        title = " IDLE CRYPT  |  THE HERO HAS FALLEN  |  Floor " +
                std::to_string(game.floor());
        right = " [R] CAMP";
    } else {
        title = " IDLE CRYPT  |  Floor " + std::to_string(game.floor()) +
                " - The Sleeping King's Hall";
        right = " [Q] QUIT";
    }
    lines.push_back(frameLine(title, right));

    if (game.atBase()) {
        campBody(lines, game);
    } else {
        for (int row = 0; row < Game::kMapHeight; ++row) {
            lines.push_back("|" + mapRow(game, row) + "|" + sidebarRow(game, row) + "|");
        }
        lines.push_back(color(borderLine('+', '-'), "\x1b[90m"));
    }

    const auto& messages = game.messages();
    for (std::size_t index = 0; index < 3; ++index) {
        std::string message;
        if (index < messages.size()) {
            message = "> " + messages[index];
        }
        lines.push_back("|" + fit(" " + message, static_cast<std::size_t>(kInteriorWidth)) + "|");
    }

    if (game.atBase()) {
        lines.push_back(frameLine(" [R] Dive    [Space] Auto-dive", "80 x 25 "));
    } else if (game.dead()) {
        const std::string finalLine =
            " [R] Camp now   Auto in " + std::to_string(game.pauseSecondsLeft()) +
            "s   Pack " + std::to_string(game.pack().size()) + "   Gold " +
            std::to_string(game.hero().gold) + "   [Q] Quit";
        lines.push_back(frameLine(finalLine, "80 x 25 "));
    } else {
        lines.push_back(frameLine(" [Q] Quit    Idle ticker: 250 ms", "80 x 25 "));
    }
    lines.push_back(color(borderLine('+', '-'), "\x1b[90m"));

    std::string screen;
    screen.reserve(kScreenWidth * kScreenHeight + 2048);
    for (std::size_t index = 0; index < lines.size(); ++index) {
        screen += lines[index];
        if (index + 1 < lines.size()) {
            screen += '\n';
        }
    }
    return screen;
}

}  // namespace idlecrypt
