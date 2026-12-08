#pragma once

#include <cstdint>
#include <string>
#include <vector>

constexpr uint32_t COLOR_DEFAULT = 0xFFFFFFFF;

struct Style {
    uint32_t fg = COLOR_DEFAULT;
    uint32_t bg = COLOR_DEFAULT;
    bool bold = false;

    bool operator==(const Style& other) const {
        return fg == other.fg && bg == other.bg && bold == other.bold;
    }
    bool operator!=(const Style& other) const {
        return !(*this == other);
    }
};

struct Cell {
    std::string glyph = " ";
    Style style;
    bool isContinuation = false; // правая половина широкого символа (CJK)
};

// Буфер экрана: рисуем всё сюда, а потом одним куском отправляем в терминал.
class Canvas {
public:
    int width = 0;
    int height = 0;

    void resize(int newWidth, int newHeight);
    void clear();

    Cell* at(int x, int y);
    const Cell* at(int x, int y) const;

    // Выводит текст с обрезкой по ширине. Возвращает, сколько колонок занял текст.
    int drawText(int x, int y, const std::string& text, Style style, int maxWidth = -1);
    void fillRect(int x, int y, int rectWidth, int rectHeight, const std::string& glyph, Style style);
    void drawBox(int x, int y, int boxWidth, int boxHeight, Style borderStyle);

    // Собирает весь буфер в одну строку с ANSI true-color кодами.
    std::string renderToAnsi() const;

private:
    std::vector<Cell> cells;
};
