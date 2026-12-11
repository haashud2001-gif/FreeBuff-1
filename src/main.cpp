#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <conio.h>
#else
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

#include "game.h"
#include "ui.h"

namespace {
#ifdef _WIN32
HANDLE g_output = INVALID_HANDLE_VALUE;
HANDLE g_input = INVALID_HANDLE_VALUE;
DWORD g_savedOutputMode = 0;
DWORD g_savedInputMode = 0;
bool g_haveInputMode = false;

bool initPlatform() {
    g_output = GetStdHandle(STD_OUTPUT_HANDLE);
    g_input = GetStdHandle(STD_INPUT_HANDLE);
    if (g_output == INVALID_HANDLE_VALUE || g_input == INVALID_HANDLE_VALUE) {
        std::cerr << "This program needs a Windows console.\n";
        return false;
    }

    if (!GetConsoleMode(g_output, &g_savedOutputMode)) {
        std::cerr << "Cannot read the console output mode.\n";
        return false;
    }
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleMode(g_output, g_savedOutputMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);

    if (GetConsoleMode(g_input, &g_savedInputMode)) {
        g_haveInputMode = true;
        SetConsoleMode(g_input, (g_savedInputMode | ENABLE_EXTENDED_FLAGS) &
                                   ~ENABLE_QUICK_EDIT_MODE);
    }

    std::cout << "\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H" << std::flush;
    return true;
}

void shutdownPlatform() {
    std::cout << "\x1b[0m\x1b[?25h\x1b[?1049l" << std::flush;
    SetConsoleMode(g_output, g_savedOutputMode);
    if (g_haveInputMode) {
        SetConsoleMode(g_input, g_savedInputMode);
    }
}

int readKey() {
    if (!_kbhit()) {
        return -1;
    }
    const int key = _getch();
    if (key == 0 || key == 224) {
        _getch();
        return -1;
    }
    return key;
}

void sleepMilliseconds(int milliseconds) {
    Sleep(static_cast<DWORD>(milliseconds));
}
#else
termios g_originalSettings;
bool g_haveTermios = false;

bool initPlatform() {
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        std::cerr << "Run IDLE CRYPT inside a terminal.\n";
        return false;
    }

    if (tcgetattr(STDIN_FILENO, &g_originalSettings) != 0) {
        std::cerr << "Cannot read the terminal settings.\n";
        return false;
    }
    g_haveTermios = true;

    termios raw = g_originalSettings;
    raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
    raw.c_iflag &= static_cast<tcflag_t>(~(IXON | ICRNL));
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) {
        std::cerr << "Cannot set the terminal to game mode.\n";
        return false;
    }

    std::cout << "\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H" << std::flush;
    return true;
}

void shutdownPlatform() {
    std::cout << "\x1b[0m\x1b[?25h\x1b[?1049l" << std::flush;
    if (g_haveTermios) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_originalSettings);
    }
}

int readKey() {
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(STDIN_FILENO, &readSet);

    timeval timeout{};
    const int ready = select(STDIN_FILENO + 1, &readSet, nullptr, nullptr, &timeout);
    if (ready <= 0) {
        return -1;
    }

    unsigned char key = 0;
    const ssize_t count = read(STDIN_FILENO, &key, 1);
    if (count == 1) {
        return key;
    }
    return -1;
}

void sleepMilliseconds(int milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}
#endif
}  // namespace

int main() {
    if (!initPlatform()) {
        return 1;
    }

    idlecrypt::Game game;
    bool running = true;
    std::string previousFrame;
    auto previousTime = std::chrono::steady_clock::now();

    while (running) {
        int key = readKey();
        while (key != -1) {
            if (key == 'q' || key == 'Q' || key == 27) {
                running = false;
            } else if (key == 'r' || key == 'R') {
                if (game.dead()) {
                    game.returnToCamp();
                    previousFrame.clear();
                } else if (game.atBase()) {
                    game.startRun();
                    previousFrame.clear();
                }
            } else if (game.atBase() && key >= '1' && key <= '3') {
                game.buyUpgrade(key - '1');
            } else if (game.atBase() && key == ' ') {
                game.toggleAutoDive();
            }
            key = readKey();
        }
        if (!running) {
            break;
        }

        const auto now = std::chrono::steady_clock::now();
        int elapsed = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now - previousTime).count());
        previousTime = now;
        elapsed = std::max(0, std::min(elapsed, 1000));

        game.update(elapsed);

        std::string frame = idlecrypt::render(game);
        if (frame != previousFrame) {
            std::cout << "\x1b[H" << frame << std::flush;
            previousFrame = std::move(frame);
        }

        sleepMilliseconds(80);
    }

    game.save();
    shutdownPlatform();
    return 0;
}
