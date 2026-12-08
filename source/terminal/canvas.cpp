#include "terminal/canvas.hpp"
#include "terminal/utf8.hpp"

#include <algorithm>
#include <cstdio>

void Canvas::resize(int newWidth, int newHeight) {
    width = newWidth;
    height = newHeight;
    cells.assign(static_cast<size_t>(width) * height, Cell{});
}

void Canvas::clear() {
    for (Cell& cell : cells) {
        cell = Cell{};
    }
}

Cell* Canvas::at(int x, int y) {
    if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
    return &cells[static_cast<size_t>(y) * width + x];
}

const Cell* Canvas::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) return nullptr;
    return &cells[static_cast<size_t>(y) * width + x];
}

int Canvas::drawText(int x, int y, const std::string& text, Style style, int maxWidth) {
    if (y < 0 || y >= height) return 0;

    int limit = (maxWidth < 0) ? width : std::min(width, x + maxWidth);
    int cursorX = x;
    Cell* prevCell = nullptr;

    for (size_t i = 0; i < text.size();) {
        char32_t cp = utf8::nextCodepoint(text, i);
        if (cp == '\t') cp = ' ';

        int cw = utf8::charWidth(cp);
        if (cw == 0) {
            if (prevCell && cp >= 0x20) {
                prevCell->glyph += utf8::encode(cp);
            }
            continue;
        }

        if (cursorX + cw > limit) break;

        if (cursorX >= 0) {
            Cell* cell = at(cursorX, y);
            if (cell->isContinuation && cursorX > 0) {
                at(cursorX - 1, y)->glyph = " ";
            }

            cell->glyph = utf8::encode(cp);
            cell->style = style;
            cell->isContinuation = false;

            if (cw == 2) {
                Cell* right = at(cursorX + 1, y);
                right->glyph.clear();
                right->style = style;
                right->isContinuation = true;
            }

            Cell* after = at(cursorX + cw, y);
            if (after && after->isContinuation) {
                after->glyph = " ";
                after->isContinuation = false;
            }
            prevCell = cell;
        }
        cursorX += cw;
    }

    return cursorX - x;
}

void Canvas::fillRect(int x, int y, int rectWidth, int rectHeight, const std::string& glyph, Style style) {
    for (int row = y; row < y + rectHeight; row++) {
        for (int col = x; col < x + rectWidth; col++) {
            if (Cell* cell = at(col, row)) {
                cell->glyph = glyph;
                cell->style = style;
                cell->isContinuation = false;
            }
        }
    }
}

void Canvas::drawBox(int x, int y, int boxWidth, int boxHeight, Style borderStyle) {
    if (boxWidth < 2 || boxHeight < 2) return;

    fillRect(x + 1, y, boxWidth - 2, 1, "─", borderStyle);
    fillRect(x + 1, y + boxHeight - 1, boxWidth - 2, 1, "─", borderStyle);
    fillRect(x, y + 1, 1, boxHeight - 2, "│", borderStyle);
    fillRect(x + boxWidth - 1, y + 1, 1, boxHeight - 2, "│", borderStyle);

    drawText(x, y, "╭", borderStyle);
    drawText(x + boxWidth - 1, y, "╮", borderStyle);
    drawText(x, y + boxHeight - 1, "╰", borderStyle);
    drawText(x + boxWidth - 1, y + boxHeight - 1, "╯", borderStyle);
}

static void appendAnsiStyle(std::string& out, const Style& style) {
    out += "\x1b[0";
    if (style.bold) out += ";1";

    char buf[48];
    if (style.fg != COLOR_DEFAULT) {
        std::snprintf(buf, sizeof(buf), ";38;2;%u;%u;%u",
                      (style.fg >> 16) & 255, (style.fg >> 8) & 255, style.fg & 255);
        out += buf;
    }
    if (style.bg != COLOR_DEFAULT) {
        std::snprintf(buf, sizeof(buf), ";48;2;%u;%u;%u",
                      (style.bg >> 16) & 255, (style.bg >> 8) & 255, style.bg & 255);
        out += buf;
    }
    out += 'm';
}

std::string Canvas::renderToAnsi() const {
    std::string out;
    out.reserve(static_cast<size_t>(width) * height * 4);

    for (int y = 0; y < height; y++) {
        out += "\x1b[" + std::to_string(y + 1) + ";1H";
        Style currentStyle;
        bool isFirst = true;

        for (int x = 0; x < width; x++) {
            const Cell& cell = cells[static_cast<size_t>(y) * width + x];
            if (cell.isContinuation) continue;

            if (isFirst || cell.style != currentStyle) {
                appendAnsiStyle(out, cell.style);
                currentStyle = cell.style;
                isFirst = false;
            }
            out += cell.glyph;
        }
    }

    out += "\x1b[0m";
    return out;
}
