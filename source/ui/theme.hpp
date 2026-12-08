#pragma once

#include "terminal/terminal.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// Цветовая палитра (в стиле Tokyo Night / rmpc).
namespace theme {
constexpr uint32_t ACCENT      = 0x7AA2F7;
constexpr uint32_t ORANGE      = 0xE0AF68;
constexpr uint32_t DIM         = 0x565F89;
constexpr uint32_t SELECTED_FG = 0x1A1B26;
constexpr uint32_t UNFOCUSED   = 0x2F3549;
constexpr uint32_t RED         = 0xF7768E;
}

enum class Tab {
    Queue = 0,
    Directories,
    Artists,
    Albums,
    Search,
    Count
};

constexpr int TAB_COUNT = static_cast<int>(Tab::Count);
inline const char* TAB_NAMES[TAB_COUNT] = {"Queue", "Directories", "Artists", "Albums", "Search"};

inline std::string formatTime(double seconds) {
    if (seconds < 0.0) return "-:--";
    int total = static_cast<int>(seconds);
    int hours = total / 3600;
    int mins = (total / 60) % 60;
    int secs = total % 60;

    char buf[32];
    if (hours > 0) std::snprintf(buf, sizeof(buf), "%d:%02d:%02d", hours, mins, secs);
    else           std::snprintf(buf, sizeof(buf), "%d:%02d", mins, secs);
    return buf;
}

// Состояние прокручиваемого списка (курсор и смещение скролла).
struct ListState {
    int cursor = 0;
    int scroll = 0;
    int visibleRows = 1;

    void clamp(int itemCount, int visible) {
        visibleRows = std::max(1, visible);
        if (itemCount <= 0) {
            cursor = 0;
            scroll = 0;
            return;
        }
        cursor = std::clamp(cursor, 0, itemCount - 1);
        if (cursor < scroll) scroll = cursor;
        if (cursor >= scroll + visibleRows) scroll = cursor - visibleRows + 1;
        scroll = std::clamp(scroll, 0, std::max(0, itemCount - visibleRows));
    }

    bool handleNavKey(const KeyEvent& key, char cmd) {
        switch (key.vk) {
        case VK_UP:    cursor--; return true;
        case VK_DOWN:  cursor++; return true;
        case VK_PRIOR: cursor -= visibleRows; return true;
        case VK_NEXT:  cursor += visibleRows; return true;
        case VK_HOME:  cursor = 0; return true;
        case VK_END:   cursor = 1 << 30; return true;
        default:       break;
        }
        if (cmd == 'k') { cursor--; return true; }
        if (cmd == 'j') { cursor++; return true; }
        if (cmd == 'g') { cursor = 0; return true; }
        if (cmd == 'G') { cursor = 1 << 30; return true; }
        return false;
    }
};
