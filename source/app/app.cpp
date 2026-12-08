#include "app/app.hpp"
#include "terminal/utf8.hpp"
#include "ui/widgets.hpp"

#include <algorithm>

namespace fs = std::filesystem;

App::App(Terminal& term, Canvas& canv, MusicLibrary& lib, AudioPlayer& pl, std::atomic<bool>& quitFlag)
    : terminal(term), canvas(canv), library(lib), player(pl), shouldQuit(quitFlag) {}

void App::showToast(const std::string& message) {
    toastText = message;
    toastUntil = Clock::now() + std::chrono::seconds(3);
}

double App::currentTrackLength() const {
    double len = player.lengthSeconds();
    if (len <= 0.0 && currentTrackIndex >= 0) {
        len = library.tracks[currentTrackIndex].duration;
    }
    return len;
}

void App::playQueueIndex(int index) {
    if (index < 0 || index >= static_cast<int>(queue.size())) return;

    currentQueuePos = index;
    currentTrackIndex = queue[index];
    const Track& track = library.tracks[currentTrackIndex];

    if (!player.playFile(track.path)) {
        showToast("Cannot play: " + track.fileName);
    }
    player.setVolumePercent(volume);
}

void App::nextTrack(bool manualSkip) {
    if (queue.empty()) {
        player.stop();
        currentQueuePos = -1;
        return;
    }

    if (!manualSkip && single) {
        if (repeat && currentQueuePos >= 0) playQueueIndex(currentQueuePos);
        else player.stop();
        return;
    }

    int nextPos = currentQueuePos + 1;

    if (consume && currentQueuePos >= 0 && currentQueuePos < static_cast<int>(queue.size())) {
        queue.erase(queue.begin() + currentQueuePos);
        nextPos = currentQueuePos;
        if (queue.empty()) {
            player.stop();
            currentQueuePos = -1;
            return;
        }
    }

    if (random && queue.size() > 1) {
        int r = currentQueuePos;
        while (r == currentQueuePos) {
            r = static_cast<int>(rng() % queue.size());
        }
        nextPos = r;
    }

    if (nextPos >= static_cast<int>(queue.size())) {
        if (!repeat) {
            player.stop();
            currentQueuePos = -1;
            return;
        }
        nextPos = 0;
    }

    playQueueIndex(nextPos);
}

void App::prevTrack() {
    if (player.isLoaded() && player.positionSeconds() > 3.0) {
        player.seekSeconds(0.0, currentTrackLength());
        return;
    }
    if (queue.empty()) return;

    int prevPos = currentQueuePos - 1;
    if (prevPos < 0) {
        prevPos = repeat ? static_cast<int>(queue.size()) - 1 : 0;
    }
    playQueueIndex(prevPos);
}

void App::addToQueueAndPlay(int trackIndex) {
    queue.push_back(trackIndex);
    playQueueIndex(static_cast<int>(queue.size()) - 1);
}

void App::addToQueue(const std::vector<int>& trackIndices) {
    queue.insert(queue.end(), trackIndices.begin(), trackIndices.end());
    showToast("Added " + std::to_string(trackIndices.size()) + " song(s) to queue");
}

void App::refreshGroupsIfNeeded() {
    if (groupsLibVersion == library.version) return;
    groupsLibVersion = library.version;
    library.buildGroups(artists, albums);
}

void App::refreshSearchIfNeeded() {
    if (lastSearchQuery == searchQuery && searchLibVersion == library.version) return;
    lastSearchQuery = searchQuery;
    searchLibVersion = library.version;
    searchResults = library.searchTracks(searchQuery);
}

void App::reloadDirectory() {
    dirNeedsReload = false;
    dirEntries = library.listDirectory(currentDir);
}

// ---------------------------------------------------------------- отрисовка

void App::renderQueueTab(int bodyY, int bodyH, int width) {
    int artW = (width >= 80) ? std::min(bodyH * 2, width * 2 / 5) : 0;
    const fs::path* trackPath = (currentTrackIndex >= 0) ? &library.tracks[currentTrackIndex].path : nullptr;
    coverArt.draw(canvas, 0, bodyY, artW, bodyH, currentTrackIndex, trackPath);

    int tableX = (artW > 0) ? (artW + 1) : 0;
    int playingRow = -1;
    if (currentQueuePos >= 0 &&
        currentQueuePos < static_cast<int>(queue.size()) &&
        queue[currentQueuePos] == currentTrackIndex &&
        player.isLoaded()) {
        playingRow = currentQueuePos;
    }

    ui::drawTrackTable(
        canvas, tableX, bodyY, width - tableX, bodyH,
        library.tracks, queue, queueList, playingRow, true,
        "Queue is empty — add songs from other tabs"
    );
}

void App::renderDirectoriesTab(int bodyY, int bodyH, int width) {
    if (dirNeedsReload) reloadDirectory();

    std::error_code ec;
    fs::path rel = fs::relative(currentDir, library.rootDir, ec);
    std::string location = utf8::fromWide(library.rootDir.filename().wstring());
    if (!ec && rel != ".") {
        location += "\\" + utf8::fromWide(rel.wstring());
    }
    canvas.drawText(1, bodyY, utf8::truncate(location, width - 2), {theme::DIM});

    std::vector<ListRow> rows;
    rows.reserve(dirEntries.size());
    for (const DirEntry& entry : dirEntries) {
        if (entry.isDir) {
            rows.push_back({"▸ " + entry.name, "", {theme::ACCENT, COLOR_DEFAULT, true}});
        } else {
            const Track& t = library.tracks[entry.trackIndex];
            uint32_t color = (entry.trackIndex == currentTrackIndex) ? theme::ORANGE : COLOR_DEFAULT;
            rows.push_back({"  " + entry.name, formatTime(t.duration), {color}});
        }
    }

    ui::drawList(canvas, 0, bodyY + 1, width, bodyH - 1, rows, dirList, true, "Empty folder");
}

void App::renderGroupsTab(bool isArtists, int bodyY, int bodyH, int width) {
    refreshGroupsIfNeeded();

    const auto& groups = isArtists ? artists : albums;
    ListState& leftList = isArtists ? artistList : albumList;
    ListState& rightList = isArtists ? artistTracksList : albumTracksList;
    bool focusRight = isArtists ? artistFocusTracks : albumFocusTracks;

    int leftWidth = std::max(20, width * 30 / 100);
    std::vector<ListRow> rows;
    rows.reserve(groups.size());
    for (const TrackGroup& g : groups) {
        rows.push_back({g.name, std::to_string(g.tracks.size()), {}});
    }

    ui::drawList(canvas, 0, bodyY, leftWidth, bodyH, rows, leftList, !focusRight, "Nothing here yet");
    canvas.fillRect(leftWidth, bodyY, 1, bodyH, "│", {theme::DIM});

    static const std::vector<int> emptyTracks;
    const std::vector<int>& tracks = groups.empty()
        ? emptyTracks
        : groups[std::min(leftList.cursor, static_cast<int>(groups.size()) - 1)].tracks;

    ui::drawTrackTable(
        canvas, leftWidth + 2, bodyY, width - leftWidth - 2, bodyH,
        library.tracks, tracks, rightList, -1, focusRight, ""
    );
}

void App::renderSearchTab(int bodyY, int bodyH, int width) {
    refreshSearchIfNeeded();

    int x = canvas.drawText(1, bodyY, "Search: ", {theme::ACCENT, COLOR_DEFAULT, true});
    x += canvas.drawText(1 + x, bodyY, utf8::truncate(searchQuery, width - x - 20), {});
    canvas.drawText(1 + x, bodyY, "█", {theme::ACCENT});

    std::string countText = std::to_string(searchResults.size()) + " result(s)";
    canvas.drawText(width - utf8::displayWidth(countText) - 1, bodyY, countText, {theme::DIM});

    const char* emptyMsg = searchQuery.empty()
        ? "Type to search by artist, title, album or file name"
        : "No results";

    ui::drawTrackTable(
        canvas, 0, bodyY + 1, width, bodyH - 1,
        library.tracks, searchResults, searchList, -1, true, emptyMsg
    );
}

void App::render(bool clearScreen) {
    int width = 0, height = 0;
    terminal.getSize(width, height);
    if (canvas.width != width || canvas.height != height) {
        canvas.resize(width, height);
        clearScreen = true;
    }
    canvas.clear();

    if (width < 50 || height < 13) {
        canvas.drawText(0, 0, "Terminal too small", {theme::RED});
        terminal.writeRaw((clearScreen ? "\x1b[2J" : "") + canvas.renderToAnsi());
        return;
    }

    HeaderData header;
    header.isLoaded = player.isLoaded();
    header.isPaused = player.isPaused();
    header.position = player.isLoaded() ? player.positionSeconds() : 0.0;
    header.length = currentTrackLength();
    header.volume = volume;
    header.repeat = repeat;
    header.random = random;
    header.consume = consume;
    header.single = single;
    if (currentTrackIndex >= 0) {
        header.currentTrack = &library.tracks[currentTrackIndex];
        header.kbps = library.tracks[currentTrackIndex].kbps;
    }

    ui::drawHeader(canvas, width, header);
    ui::drawTabs(canvas, width, activeTab);

    int bodyY = 5;
    int bodyH = height - 7;

    switch (activeTab) {
    case Tab::Queue:       renderQueueTab(bodyY, bodyH, width); break;
    case Tab::Directories: renderDirectoriesTab(bodyY, bodyH, width); break;
    case Tab::Artists:     renderGroupsTab(true, bodyY, bodyH, width); break;
    case Tab::Albums:      renderGroupsTab(false, bodyY, bodyH, width); break;
    case Tab::Search:      renderSearchTab(bodyY, bodyH, width); break;
    default:               break;
    }

    std::string activeToast = (Clock::now() < toastUntil) ? toastText : "";
    ui::drawProgressBar(
        canvas, width, height - 2,
        header.position, header.length, activeToast,
        library.scannedCount.load(), static_cast<int>(library.tracks.size())
    );
    ui::drawKeyHints(canvas, width, height - 1, activeTab);

    if (showHelp) {
        ui::drawHelpOverlay(canvas, width, height);
    }

    terminal.writeRaw((clearScreen ? "\x1b[2J" : "") + canvas.renderToAnsi());
}

// ---------------------------------------------------------------- клавиатура

bool App::handleGlobalKey(const KeyEvent& key, char cmd) {
    if (key.ctrl && key.vk == 'C') {
        shouldQuit = true;
        return true;
    }
    if (key.vk == VK_TAB) {
        int cur = static_cast<int>(activeTab);
        int delta = key.shift ? (TAB_COUNT - 1) : 1;
        activeTab = static_cast<Tab>((cur + delta) % TAB_COUNT);
        return true;
    }

    switch (cmd) {
    case 'q': shouldQuit = true; return true;
    case '?': showHelp = !showHelp; return true;
    case '1': case '2': case '3': case '4': case '5':
        activeTab = static_cast<Tab>(cmd - '1');
        return true;
    case ' ': case 'p': player.togglePause(); return true;
    case 's': player.stop(); return true;
    case '>': case 'n': nextTrack(true); return true;
    case '<': prevTrack(); return true;
    case 'f': player.seekSeconds(player.positionSeconds() + 5.0, currentTrackLength()); return true;
    case 'b': player.seekSeconds(player.positionSeconds() - 5.0, currentTrackLength()); return true;
    case '+': case '=':
        volume = std::min(100, volume + 5);
        player.setVolumePercent(volume);
        return true;
    case '-':
        volume = std::max(0, volume - 5);
        player.setVolumePercent(volume);
        return true;
    case 'z': repeat = !repeat; return true;
    case 'x': random = !random; return true;
    case 'c': consume = !consume; return true;
    case 'v': single = !single; return true;
    default:  return false;
    }
}

void App::handleSearchKey(const KeyEvent& key) {
    if (key.ctrl && key.vk == 'C') { shouldQuit = true; return; }
    if (key.vk == VK_TAB) { handleGlobalKey(key, 0); return; }
    if (key.vk == VK_ESCAPE) { searchQuery.clear(); return; }
    if (key.vk == VK_BACK) { utf8::popBack(searchQuery); searchList.cursor = 0; return; }

    if (key.vk == VK_RETURN) {
        refreshSearchIfNeeded();
        if (searchList.cursor < static_cast<int>(searchResults.size())) {
            addToQueueAndPlay(searchResults[searchList.cursor]);
        }
        return;
    }

    if (key.vk == VK_UP || key.vk == VK_DOWN || key.vk == VK_PRIOR || key.vk == VK_NEXT) {
        searchList.handleNavKey(key, 0);
        return;
    }

    if (key.ch >= 32 && !key.ctrl) {
        if (key.ch >= 0xD800 && key.ch <= 0xDFFF) return;
        searchQuery += utf8::encode(key.ch);
        searchList.cursor = 0;
        return;
    }

    if (key.ctrl && key.vk == 'A') {
        refreshSearchIfNeeded();
        addToQueue(searchResults);
        return;
    }
    if (key.ctrl && key.vk == 'P') {
        player.togglePause();
    }
}

bool App::handleQueueKey(const KeyEvent& key, char cmd) {
    if (queueList.handleNavKey(key, cmd)) return true;

    int i = queueList.cursor;
    bool valid = (i >= 0 && i < static_cast<int>(queue.size()));

    if (key.vk == VK_RETURN && valid) {
        playQueueIndex(i);
        return true;
    }
    if ((cmd == 'd' || key.vk == VK_DELETE) && valid) {
        queue.erase(queue.begin() + i);
        if (i < currentQueuePos) currentQueuePos--;
        else if (i == currentQueuePos) currentQueuePos = i - 1;
        return true;
    }
    if (cmd == 'D') {
        queue.clear();
        currentQueuePos = -1;
        showToast("Queue cleared");
        return true;
    }
    if (cmd == 'K' && valid && i > 0) {
        std::swap(queue[i], queue[i - 1]);
        if (currentQueuePos == i) currentQueuePos--;
        else if (currentQueuePos == i - 1) currentQueuePos++;
        queueList.cursor--;
        return true;
    }
    if (cmd == 'J' && valid && i + 1 < static_cast<int>(queue.size())) {
        std::swap(queue[i], queue[i + 1]);
        if (currentQueuePos == i) currentQueuePos++;
        else if (currentQueuePos == i + 1) currentQueuePos--;
        queueList.cursor++;
        return true;
    }
    return false;
}

bool App::handleDirectoriesKey(const KeyEvent& key, char cmd) {
    if (dirList.handleNavKey(key, cmd)) return true;

    bool goBack = (key.vk == VK_LEFT || key.vk == VK_BACK || cmd == 'h');
    bool goIn   = (key.vk == VK_RETURN || key.vk == VK_RIGHT || cmd == 'l');

    int i = dirList.cursor;
    bool valid = (i >= 0 && i < static_cast<int>(dirEntries.size()));

    if (goIn && valid) {
        if (dirEntries[i].isDir) {
            currentDir = dirEntries[i].path;
            dirCursorHistory.push_back(i);
            dirList.cursor = 0;
            dirNeedsReload = true;
        } else if (key.vk == VK_RETURN) {
            addToQueueAndPlay(dirEntries[i].trackIndex);
        }
        return true;
    }

    if (goBack && currentDir != library.rootDir) {
        currentDir = currentDir.parent_path();
        dirNeedsReload = true;
        dirList.cursor = dirCursorHistory.empty() ? 0 : dirCursorHistory.back();
        if (!dirCursorHistory.empty()) dirCursorHistory.pop_back();
        return true;
    }

    if (cmd == 'a' && valid) {
        if (dirEntries[i].isDir) addToQueue(library.tracksUnderDirectory(dirEntries[i].path));
        else addToQueue({dirEntries[i].trackIndex});
        return true;
    }
    return false;
}

bool App::handleGroupsKey(bool isArtists, const KeyEvent& key, char cmd) {
    refreshGroupsIfNeeded();

    const auto& groups = isArtists ? artists : albums;
    if (groups.empty()) return false;

    ListState& leftList = isArtists ? artistList : albumList;
    ListState& rightList = isArtists ? artistTracksList : albumTracksList;
    bool& focusRight = isArtists ? artistFocusTracks : albumFocusTracks;

    bool goBack = (key.vk == VK_LEFT || key.vk == VK_BACK || cmd == 'h');
    bool goIn   = (key.vk == VK_RETURN || key.vk == VK_RIGHT || cmd == 'l');

    int safeIdx = std::clamp(leftList.cursor, 0, static_cast<int>(groups.size()) - 1);
    const TrackGroup& group = groups[safeIdx];

    if (!focusRight) {
        if (leftList.handleNavKey(key, cmd)) {
            rightList.cursor = 0;
            rightList.scroll = 0;
            return true;
        }
        if (goIn) { focusRight = true; return true; }
        if (cmd == 'a') { addToQueue(group.tracks); return true; }
    } else {
        if (rightList.handleNavKey(key, cmd)) return true;
        if (goBack || key.vk == VK_ESCAPE) { focusRight = false; return true; }

        bool valid = (rightList.cursor >= 0 && rightList.cursor < static_cast<int>(group.tracks.size()));
        if (key.vk == VK_RETURN && valid) { addToQueueAndPlay(group.tracks[rightList.cursor]); return true; }
        if (cmd == 'a' && valid) { addToQueue({group.tracks[rightList.cursor]}); return true; }
    }

    return false;
}

void App::handleKey(const KeyEvent& key) {
    char cmd = keyToCommandChar(key);
    if (showHelp && (key.vk == VK_ESCAPE || cmd == '?' || cmd == 'q')) {
        showHelp = false;
        return;
    }

    if (activeTab == Tab::Search) {
        handleSearchKey(key);
        return;
    }

    bool handled = false;
    switch (activeTab) {
    case Tab::Queue:       handled = handleQueueKey(key, cmd); break;
    case Tab::Directories: handled = handleDirectoriesKey(key, cmd); break;
    case Tab::Artists:     handled = handleGroupsKey(true, key, cmd); break;
    case Tab::Albums:      handled = handleGroupsKey(false, key, cmd); break;
    default:               break;
    }

    if (!handled) {
        handleGlobalKey(key, cmd);
    }
}

// ---------------------------------------------------------------- главный цикл

int App::run() {
    currentDir = library.rootDir;
    queue.resize(library.tracks.size());
    for (size_t i = 0; i < library.tracks.size(); i++) {
        queue[i] = static_cast<int>(i);
    }

    player.setVolumePercent(volume);

    auto lastRedraw = Clock::now() - std::chrono::seconds(1);
    render(true);

    while (!shouldQuit) {
        std::vector<KeyEvent> keys;
        terminal.pollKeys(50, keys);

        std::lock_guard<std::mutex> lock(library.mutex);
        bool dirty = !keys.empty();

        for (const KeyEvent& key : keys) {
            handleKey(key);
            if (shouldQuit) break;
        }
        if (shouldQuit) break;

        if (player.isFinished()) {
            nextTrack(false);
            dirty = true;
        }

        if (dirty || (Clock::now() - lastRedraw) > std::chrono::milliseconds(250)) {
            render(false);
            lastRedraw = Clock::now();
        }
    }

    return 0;
}
