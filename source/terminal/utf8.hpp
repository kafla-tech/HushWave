#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <cstdint>
#include <string>

// Хелперы для работы с UTF-8 строками в консоли Windows (включая кириллицу и CJK).
namespace utf8 {

inline char32_t nextCodepoint(const std::string& text, size_t& pos) {
    unsigned char byte = static_cast<unsigned char>(text[pos]);
    if (byte < 0x80) {
        pos++;
        return byte;
    }

    int extraBytes = 0;
    if (byte >= 0xF0) extraBytes = 3;
    else if (byte >= 0xE0) extraBytes = 2;
    else if (byte >= 0xC0) extraBytes = 1;

    if (extraBytes == 0 || pos + extraBytes >= text.size()) {
        pos++;
        return 0xFFFD;
    }

    char32_t cp = byte & (0x3F >> extraBytes);
    for (int k = 1; k <= extraBytes; k++) {
        cp = (cp << 6) | (static_cast<unsigned char>(text[pos + k]) & 0x3F);
    }
    pos += extraBytes + 1;
    return cp;
}

inline std::string encode(char32_t cp) {
    std::string out;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    return out;
}

// Сколько колонок терминала занимает символ (иероглифы и эмодзи занимают 2).
inline int charWidth(char32_t cp) {
    if (cp == 0 || cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) return 0;
    if ((cp >= 0x0300 && cp <= 0x036F) ||
        (cp >= 0x200B && cp <= 0x200F) ||
        (cp >= 0xFE00 && cp <= 0xFE0F)) {
        return 0;
    }
    if ((cp >= 0x1100 && cp <= 0x115F) ||
        (cp >= 0x2E80 && cp <= 0x303E) ||
        (cp >= 0x3041 && cp <= 0x33FF) ||
        (cp >= 0x3400 && cp <= 0x4DBF) ||
        (cp >= 0x4E00 && cp <= 0x9FFF) ||
        (cp >= 0xA000 && cp <= 0xA4CF) ||
        (cp >= 0xAC00 && cp <= 0xD7A3) ||
        (cp >= 0xF900 && cp <= 0xFAFF) ||
        (cp >= 0xFE30 && cp <= 0xFE4F) ||
        (cp >= 0xFF00 && cp <= 0xFF60) ||
        (cp >= 0xFFE0 && cp <= 0xFFE6) ||
        (cp >= 0x1F300 && cp <= 0x1F64F) ||
        (cp >= 0x1F900 && cp <= 0x1F9FF) ||
        (cp >= 0x20000 && cp <= 0x3FFFD)) {
        return 2;
    }
    return 1;
}

inline int displayWidth(const std::string& text) {
    int width = 0;
    for (size_t i = 0; i < text.size();) {
        width += charWidth(nextCodepoint(text, i));
    }
    return width;
}

// Обрезает строку под заданную ширину и добавляет "..." если не влезла.
inline std::string truncate(const std::string& text, int maxWidth) {
    if (maxWidth <= 0) return "";
    if (displayWidth(text) <= maxWidth) return text;

    int limit = (maxWidth > 3) ? (maxWidth - 3) : maxWidth;
    std::string out;
    int currentWidth = 0;

    for (size_t i = 0; i < text.size();) {
        size_t start = i;
        int w = charWidth(nextCodepoint(text, i));
        if (currentWidth + w > limit) break;
        out.append(text, start, i - start);
        currentWidth += w;
    }

    if (maxWidth > 3) out += "...";
    return out;
}

// Удаляет последний UTF-8 символ (нужно для Backspace).
inline void popBack(std::string& text) {
    while (!text.empty()) {
        unsigned char byte = static_cast<unsigned char>(text.back());
        text.pop_back();
        if ((byte & 0xC0) != 0x80) break;
    }
}

inline std::string fromWide(const std::wstring& wide) {
    if (wide.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), size, nullptr, nullptr);
    return out;
}

inline std::wstring toWide(const std::string& text) {
    if (text.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

// Для старых ID3-тегов в локальной кодировке (например, Windows-1251).
inline std::string fromAnsi(const std::string& text) {
    bool isAscii = true;
    for (unsigned char c : text) {
        if (c >= 0x80) {
            isAscii = false;
            break;
        }
    }
    if (isAscii || text.empty()) return text;

    int size = MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(size, L'\0');
    MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
    return fromWide(wide);
}

inline std::string toLower(const std::string& text) {
    std::wstring wide = toWide(text);
    if (!wide.empty()) {
        CharLowerBuffW(wide.data(), static_cast<DWORD>(wide.size()));
    }
    return fromWide(wide);
}

} // namespace utf8
