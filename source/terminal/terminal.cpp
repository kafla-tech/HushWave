#include "terminal/terminal.hpp"
#include "terminal/utf8.hpp"

#include <algorithm>

char keyToCommandChar(const KeyEvent& key) {
    if (key.vk >= 'A' && key.vk <= 'Z') {
        return key.shift ? static_cast<char>(key.vk)
                         : static_cast<char>(key.vk - 'A' + 'a');
    }
    if (key.vk >= '0' && key.vk <= '9' && !key.shift) {
        return static_cast<char>(key.vk);
    }

    switch (key.vk) {
    case VK_OEM_COMMA:  return key.shift ? '<' : ',';
    case VK_OEM_PERIOD: return key.shift ? '>' : '.';
    case VK_OEM_PLUS:
    case VK_ADD:        return '+';
    case VK_OEM_MINUS:
    case VK_SUBTRACT:   return '-';
    case VK_OEM_2:      return key.shift ? '?' : '/';
    case VK_SPACE:      return ' ';
    default:            break;
    }

    if (key.ch > 0 && key.ch < 128) {
        return static_cast<char>(key.ch);
    }
    return 0;
}

bool Terminal::init() {
    if (!GetConsoleWindow()) {
        AllocConsole();
    }

    inputHandle = CreateFileW(
        L"CONIN$", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr
    );
    outputHandle = CreateFileW(
        L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr
    );

    if (inputHandle == INVALID_HANDLE_VALUE || outputHandle == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD mode = 0;
    if (!GetConsoleMode(outputHandle, &mode)) return false;
    oldOutputMode = mode;

    DWORD vtMode = mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN;
    if (!SetConsoleMode(outputHandle, vtMode)) return false;

    GetConsoleMode(inputHandle, &mode);
    oldInputMode = mode;
    SetConsoleMode(inputHandle, ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS);

    oldCodePage = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);

    isActive = true;
    // Включаем альтернативный буфер, прячем курсор, чистим экран.
    writeRaw("\x1b[?1049h\x1b[?25l\x1b[2J");
    return true;
}

void Terminal::restore() {
    if (!isActive) return;

    writeRaw("\x1b[0m\x1b[2J\x1b[?25h\x1b[?1049l");
    SetConsoleMode(outputHandle, oldOutputMode);
    SetConsoleMode(inputHandle, oldInputMode);
    SetConsoleOutputCP(oldCodePage);
    isActive = false;
}

void Terminal::getSize(int& width, int& height) const {
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(outputHandle, &info)) {
        width = info.srWindow.Right - info.srWindow.Left + 1;
        height = info.srWindow.Bottom - info.srWindow.Top + 1;
    } else {
        width = 80;
        height = 24;
    }
}

void Terminal::writeRaw(const std::string& data) const {
    DWORD written = 0;
    WriteFile(outputHandle, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
}

void Terminal::pollKeys(int timeoutMs, std::vector<KeyEvent>& outKeys) const {
    if (WaitForSingleObject(inputHandle, timeoutMs) != WAIT_OBJECT_0) return;

    DWORD count = 0;
    if (!GetNumberOfConsoleInputEvents(inputHandle, &count) || count == 0) return;

    std::vector<INPUT_RECORD> records(count);
    DWORD readCount = 0;
    ReadConsoleInputW(inputHandle, records.data(), count, &readCount);

    for (DWORD i = 0; i < readCount; i++) {
        if (records[i].EventType != KEY_EVENT) continue;
        const KEY_EVENT_RECORD& rec = records[i].Event.KeyEvent;
        if (!rec.bKeyDown) continue;

        WORD vk = rec.wVirtualKeyCode;
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU ||
            vk == VK_CAPITAL || vk == VK_LWIN || vk == VK_RWIN) {
            continue;
        }

        KeyEvent key;
        key.vk = vk;
        key.ch = rec.uChar.UnicodeChar;
        key.ctrl = (rec.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
        key.alt = (rec.dwControlKeyState & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
        key.shift = (rec.dwControlKeyState & SHIFT_PRESSED) != 0;

        int repeats = std::max<int>(1, rec.wRepeatCount);
        for (int r = 0; r < repeats; r++) {
            outKeys.push_back(key);
        }
    }
}

void Terminal::showFatalMessage(const std::wstring& message) {
    HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (out == INVALID_HANDLE_VALUE || in == INVALID_HANDLE_VALUE) return;

    std::wstring text = L"\n" + message + L"\n\nНажми Enter для выхода...";
    DWORD written = 0;
    WriteConsoleW(out, text.c_str(), static_cast<DWORD>(text.size()), &written, nullptr);

    FlushConsoleInputBuffer(in);
    wchar_t buf[32];
    DWORD read = 0;
    ReadConsoleW(in, buf, 31, &read, nullptr);
}
