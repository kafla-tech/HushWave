#pragma once

#include "audio/library.hpp"
#include "terminal/canvas.hpp"
#include "ui/theme.hpp"

#include <string>
#include <vector>

struct ListRow {
    std::string leftText;
    std::string rightText;
    Style style;
};

struct HeaderData {
    bool isLoaded = false;
    bool isPaused = false;
    double position = 0.0;
    double length = 0.0;
    int kbps = 0;
    int volume = 60;
    bool repeat = false;
    bool random = false;
    bool consume = false;
    bool single = false;
    const Track* currentTrack = nullptr;
};

namespace ui {

void drawHeader(Canvas& canvas, int width, const HeaderData& data);
void drawTabs(Canvas& canvas, int width, Tab activeTab);

void drawTrackTable(Canvas& canvas, int x, int y, int width, int height,
                    const std::vector<Track>& allTracks,
                    const std::vector<int>& trackIndices,
                    ListState& listState, int playingRow,
                    bool isFocused, const char* emptyText);

void drawList(Canvas& canvas, int x, int y, int width, int height,
              const std::vector<ListRow>& rows,
              ListState& listState, bool isFocused, const char* emptyText);

void drawProgressBar(Canvas& canvas, int width, int y,
                     double position, double length,
                     const std::string& toastMessage,
                     int scannedCount, int totalCount);

void drawKeyHints(Canvas& canvas, int width, int y, Tab activeTab);
void drawHelpOverlay(Canvas& canvas, int width, int height);

} // namespace ui
