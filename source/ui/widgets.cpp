#include "ui/widgets.hpp"
#include "terminal/utf8.hpp"

#include <algorithm>
#include <cmath>

namespace ui {

static void drawScrollbar(Canvas& canvas, int x, int y, int height, int totalItems, const ListState& state) {
    if (totalItems <= height || height < 3) return;

    canvas.drawText(x, y, "▲", {theme::ACCENT});
    canvas.drawText(x, y + height - 1, "▼", {theme::ACCENT});

    int trackHeight = height - 2;
    int thumbHeight = std::max(1, trackHeight * height / totalItems);
    int thumbPos = (trackHeight - thumbHeight) * state.scroll / std::max(1, totalItems - height);

    for (int i = 0; i < trackHeight; i++) {
        bool inThumb = (i >= thumbPos && i < thumbPos + thumbHeight);
        canvas.drawText(x, y + 1 + i, inThumb ? "█" : "│", {inThumb ? theme::ACCENT : theme::DIM});
    }
}

static void applySelectionRow(Canvas& canvas, int x, int y, int width, bool isCursor, bool isFocused, Style& style) {
    if (!isCursor) return;

    if (isFocused) {
        style = {theme::SELECTED_FG, theme::ACCENT, false};
        canvas.fillRect(x, y, width, 1, " ", style);
    } else {
        style.bg = theme::UNFOCUSED;
        canvas.fillRect(x, y, width, 1, " ", style);
    }
}

void drawHeader(Canvas& canvas, int width, const HeaderData& data) {
    // Левая часть: статус и время.
    std::string status = data.isLoaded ? (data.isPaused ? "[Paused]" : "[Playing]") : "[Stopped]";
    int leftW0 = canvas.drawText(0, 0, status, {theme::ORANGE, COLOR_DEFAULT, true});

    std::string timeLine = data.isLoaded
        ? (formatTime(data.position) + " / " + formatTime(data.length))
        : "0:00 / 0:00";
    if (data.isLoaded && data.kbps > 0) {
        timeLine += " (" + std::to_string(data.kbps) + " kbps)";
    }
    int leftW1 = canvas.drawText(0, 1, timeLine, {});

    // Правая верхняя часть: громкость столбиками.
    static const char* volumeBars[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    std::string volText = " " + std::to_string(data.volume) + "%";
    int volWidth = 8 + 8 + utf8::displayWidth(volText);
    int volX = width - volWidth;

    canvas.drawText(volX, 0, "Volume: ", {});
    int filledBars = static_cast<int>(std::lround(data.volume / 100.0 * 8.0));
    for (int i = 0; i < 8; i++) {
        canvas.drawText(volX + 8 + i, 0, volumeBars[i], {i < filledBars ? theme::ACCENT : theme::DIM});
    }
    canvas.drawText(volX + 16, 0, volText, {});

    // Правая нижняя часть: режимы Repeat / Random / Consume / Single.
    struct ModeFlag { const char* name; bool enabled; };
    ModeFlag flags[] = {
        {"Repeat", data.repeat},
        {"Random", data.random},
        {"Consume", data.consume},
        {"Single", data.single},
    };
    int flagsWidth = 0;
    for (int i = 0; i < 4; i++) {
        flagsWidth += utf8::displayWidth(flags[i].name) + (i > 0 ? 3 : 0);
    }
    int flagX = width - flagsWidth;
    for (int i = 0; i < 4; i++) {
        if (i > 0) flagX += canvas.drawText(flagX, 1, " / ", {theme::DIM});
        Style st = flags[i].enabled ? Style{COLOR_DEFAULT, COLOR_DEFAULT, true} : Style{theme::DIM};
        flagX += canvas.drawText(flagX, 1, flags[i].name, st);
    }

    // Центр: название трека и "Исполнитель - Альбом".
    int sideMargin = std::max({leftW0, leftW1, volWidth, flagsWidth}) + 2;
    int centerWidth = width - sideMargin * 2;
    if (centerWidth <= 4) return;

    std::string title = data.currentTrack ? data.currentTrack->title : "Hushwave";
    title = utf8::truncate(title, centerWidth);
    canvas.drawText((width - utf8::displayWidth(title)) / 2, 0, title, {COLOR_DEFAULT, COLOR_DEFAULT, true});

    if (data.currentTrack) {
        std::string artist = data.currentTrack->artist.empty() ? "Unknown" : data.currentTrack->artist;
        std::string album = data.currentTrack->album.empty() ? "Unknown" : data.currentTrack->album;

        int half = std::max(4, (centerWidth - 3) / 2);
        artist = utf8::truncate(artist, half);
        album = utf8::truncate(album, centerWidth - 3 - utf8::displayWidth(artist));

        int totalW = utf8::displayWidth(artist) + 3 + utf8::displayWidth(album);
        int x = (width - totalW) / 2;
        x += canvas.drawText(x, 1, artist, {theme::ORANGE, COLOR_DEFAULT, true});
        x += canvas.drawText(x, 1, " - ", {});
        canvas.drawText(x, 1, album, {theme::ACCENT});
    }
}

void drawTabs(Canvas& canvas, int width, Tab activeTab) {
    canvas.fillRect(0, 2, width, 1, "─", {theme::ACCENT});

    int tabWidth = width / TAB_COUNT;
    for (int i = 0; i < TAB_COUNT; i++) {
        int x = i * tabWidth;
        int w = (i == TAB_COUNT - 1) ? (width - x) : tabWidth;
        bool isSelected = (i == static_cast<int>(activeTab));

        Style style = isSelected ? Style{theme::SELECTED_FG, theme::ACCENT, true} : Style{};
        if (isSelected) canvas.fillRect(x, 3, w, 1, " ", style);

        std::string name = TAB_NAMES[i];
        canvas.drawText(x + (w - utf8::displayWidth(name)) / 2, 3, name, style);
    }

    canvas.fillRect(0, 4, width, 1, "─", {theme::ACCENT});
}

void drawTrackTable(Canvas& canvas, int x, int y, int width, int height,
                    const std::vector<Track>& allTracks,
                    const std::vector<int>& trackIndices,
                    ListState& listState, int playingRow,
                    bool isFocused, const char* emptyText) {
    int lenWidth = 6;
    int available = width - lenWidth - 4;
    if (available < 10) return;

    int artistW = available * 24 / 100;
    int albumW  = available * 30 / 100;
    int titleW  = available - artistW - albumW;

    int colArtist = x;
    int colTitle  = colArtist + artistW + 1;
    int colAlbum  = colTitle + titleW + 1;
    int colLen    = colAlbum + albumW + 1;

    Style headerStyle{COLOR_DEFAULT, COLOR_DEFAULT, true};
    canvas.drawText(colArtist, y, "Artist", headerStyle);
    canvas.drawText(colTitle, y, "Title", headerStyle);
    canvas.drawText(colAlbum, y, "Album", headerStyle);
    canvas.drawText(colLen + lenWidth - 3, y, "Len", headerStyle);
    canvas.fillRect(x, y + 1, width, 1, "─", {theme::DIM});

    int visible = height - 2;
    int count = static_cast<int>(trackIndices.size());
    listState.clamp(count, visible);

    if (count == 0) {
        int emptyX = x + std::max(0, (width - utf8::displayWidth(emptyText)) / 2);
        canvas.drawText(emptyX, y + 2 + visible / 2, emptyText, {theme::DIM});
        return;
    }

    for (int row = 0; row < visible; row++) {
        int idx = listState.scroll + row;
        if (idx >= count) break;

        const Track& track = allTracks[trackIndices[idx]];
        int rowY = y + 2 + row;

        Style style;
        if (idx == playingRow) style = {theme::ORANGE, COLOR_DEFAULT, true};
        applySelectionRow(canvas, x, rowY, width - 1, idx == listState.cursor, isFocused, style);

        canvas.drawText(colArtist, rowY, utf8::truncate(track.artist.empty() ? "-" : track.artist, artistW), style);
        canvas.drawText(colTitle, rowY, utf8::truncate(track.title, titleW), style);
        canvas.drawText(colAlbum, rowY, utf8::truncate(track.album.empty() ? "-" : track.album, albumW), style);

        std::string lenStr = formatTime(track.duration);
        canvas.drawText(colLen + lenWidth - utf8::displayWidth(lenStr), rowY, lenStr, style);
    }

    drawScrollbar(canvas, x + width - 1, y + 2, visible, count, listState);
}

void drawList(Canvas& canvas, int x, int y, int width, int height,
              const std::vector<ListRow>& rows,
              ListState& listState, bool isFocused, const char* emptyText) {
    int count = static_cast<int>(rows.size());
    listState.clamp(count, height);

    if (count == 0) {
        int emptyX = x + std::max(0, (width - utf8::displayWidth(emptyText)) / 2);
        canvas.drawText(emptyX, y + height / 2, emptyText, {theme::DIM});
        return;
    }

    for (int row = 0; row < height; row++) {
        int idx = listState.scroll + row;
        if (idx >= count) break;

        Style style = rows[idx].style;
        int rowY = y + row;
        applySelectionRow(canvas, x, rowY, width - 1, idx == listState.cursor, isFocused, style);

        int rightW = utf8::displayWidth(rows[idx].rightText);
        canvas.drawText(x + 1, rowY, utf8::truncate(rows[idx].leftText, width - rightW - 4), style);

        if (rightW > 0) {
            Style rightStyle = style;
            if (idx != listState.cursor || !isFocused) rightStyle.fg = theme::DIM;
            canvas.drawText(x + width - rightW - 2, rowY, rows[idx].rightText, rightStyle);
        }
    }

    drawScrollbar(canvas, x + width - 1, y, height, count, listState);
}

void drawProgressBar(Canvas& canvas, int width, int y,
                     double position, double length,
                     const std::string& toastMessage,
                     int scannedCount, int totalCount) {
    int filled = (length > 0.0) ? static_cast<int>(width * std::min(1.0, position / length)) : 0;
    canvas.fillRect(0, y, filled, 1, "━", {theme::ACCENT});
    canvas.fillRect(filled, y, width - filled, 1, "─", {theme::DIM});

    if (!toastMessage.empty()) {
        canvas.drawText(1, y, " " + toastMessage + " ", {theme::SELECTED_FG, theme::ORANGE, true});
    } else if (scannedCount < totalCount) {
        std::string text = " scanning " + std::to_string(scannedCount) + "/" + std::to_string(totalCount) + " ";
        canvas.drawText(width - utf8::displayWidth(text) - 1, y, text, {theme::DIM});
    }
}

void drawKeyHints(Canvas& canvas, int width, int y, Tab activeTab) {
    struct Hint { const char* key; const char* label; };
    std::vector<Hint> left;
    std::vector<Hint> right;

    switch (activeTab) {
    case Tab::Queue:
        left = {{"Enter", "Play"}, {"Space", "Pause"}, {"</>", "Prev/Next"}, {"+/-", "Vol"},
                {"f/b", "Seek"}, {"d", "Del"}, {"J/K", "Move"}, {"zxcv", "Modes"}};
        break;
    case Tab::Directories:
        left = {{"Enter", "Play/Open"}, {"←/→", "Back/Open"}, {"a", "Add"}, {"Space", "Pause"}, {"+/-", "Vol"}};
        break;
    case Tab::Artists:
    case Tab::Albums:
        left = {{"←/→", "Pane"}, {"Enter", "Play/Open"}, {"a", "Add"}, {"Space", "Pause"}, {"+/-", "Vol"}};
        break;
    case Tab::Search:
        left = {{"Enter", "Play"}, {"Ctrl+A", "Add all"}, {"Esc", "Clear"}, {"Ctrl+P", "Pause"}};
        break;
    default:
        break;
    }

    if (activeTab == Tab::Search) {
        right = {{"Tab", "Tabs"}, {"Ctrl+C", "Quit"}};
    } else {
        right = {{"Tab/1-5", "Tabs"}, {"?", "Help"}, {"q", "Quit"}};
    }

    auto hintWidth = [](const Hint& h) {
        return utf8::displayWidth(h.key) + 1 + utf8::displayWidth(h.label);
    };

    int rightTotal = 0;
    for (size_t i = 0; i < right.size(); i++) {
        rightTotal += hintWidth(right[i]) + (i > 0 ? 2 : 0);
    }

    int rightX = width - rightTotal - 1;
    if (rightX > 0) {
        int x = rightX;
        for (size_t i = 0; i < right.size(); i++) {
            if (i > 0) x += 2;
            x += canvas.drawText(x, y, right[i].key, {theme::ORANGE, COLOR_DEFAULT, true});
            x += 1;
            x += canvas.drawText(x, y, right[i].label, {theme::DIM});
        }
    }

    int maxLeftX = std::max(0, rightX - 2);
    int x = 1;
    for (const Hint& h : left) {
        if (x + hintWidth(h) > maxLeftX) break;
        x += canvas.drawText(x, y, h.key, {theme::ACCENT, COLOR_DEFAULT, true});
        x += 1;
        x += canvas.drawText(x, y, h.label, {theme::DIM});
        x += 2;
    }
}

void drawHelpOverlay(Canvas& canvas, int width, int height) {
    static const char* lines[] = {
        "Hushwave — клавиши",
        "",
        "Tab / 1-5      переключить вкладку",
        "j k ↑ ↓        перемещение  (g G Home End PgUp PgDn)",
        "Enter          играть / открыть",
        "a              добавить в очередь",
        "h l ← → Bksp   назад / войти (папки, артисты, альбомы)",
        "Space / p      пауза / продолжить     s  стоп",
        "> n   <        следующий / предыдущий трек",
        "f  b           перемотка +5с / -5с",
        "+  -           громкость",
        "z x c v        repeat / random / consume / single",
        "d  D           удалить из очереди / очистить очередь",
        "K  J           подвинуть трек вверх / вниз",
        "Search:        ввод текста, Esc очистить, Ctrl+A всё",
        "?              закрыть справку        q  выход",
    };

    int lineCount = static_cast<int>(sizeof(lines) / sizeof(lines[0]));
    int boxW = 60;
    int boxH = lineCount + 2;
    int x = (width - boxW) / 2;
    int y = (height - boxH) / 2;

    canvas.fillRect(x, y, boxW, boxH, " ", {COLOR_DEFAULT, theme::SELECTED_FG});
    canvas.drawBox(x, y, boxW, boxH, {theme::ACCENT, theme::SELECTED_FG});

    for (int i = 0; i < lineCount; i++) {
        Style st = (i == 0)
            ? Style{theme::ORANGE, theme::SELECTED_FG, true}
            : Style{COLOR_DEFAULT, theme::SELECTED_FG, false};
        canvas.drawText(x + 2, y + 1 + i, lines[i], st, boxW - 4);
    }
}

} // namespace ui
