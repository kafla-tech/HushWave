#pragma once

#include "audio/library.hpp"
#include "audio/player.hpp"
#include "terminal/canvas.hpp"
#include "terminal/terminal.hpp"
#include "ui/cover_art.hpp"
#include "ui/theme.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

// Основной класс приложения: очередь, вкладки, обработка клавиш и отрисовка.
class App {
public:
    App(Terminal& terminal, Canvas& canvas, MusicLibrary& library, AudioPlayer& player, std::atomic<bool>& quitFlag);

    int run();

private:
    using Clock = std::chrono::steady_clock;

    Terminal& terminal;
    Canvas& canvas;
    MusicLibrary& library;
    AudioPlayer& player;
    std::atomic<bool>& shouldQuit;

    CoverArt coverArt;
    std::mt19937 rng{std::random_device{}()};

    // Состояние воспроизведения и очереди.
    Tab activeTab = Tab::Queue;
    std::vector<int> queue;
    int currentQueuePos = -1;
    int currentTrackIndex = -1;
    int volume = 60;
    bool repeat = false;
    bool random = false;
    bool consume = false;
    bool single = false;
    bool showHelp = false;

    // Временное уведомление на полосе прогресса.
    std::string toastText;
    Clock::time_point toastUntil{};

    // Состояния списков по вкладкам.
    ListState queueList;
    ListState dirList;
    ListState artistList, artistTracksList;
    ListState albumList, albumTracksList;
    ListState searchList;
    bool artistFocusTracks = false;
    bool albumFocusTracks = false;

    // Кэш вкладок.
    std::filesystem::path currentDir;
    std::vector<DirEntry> dirEntries;
    std::vector<int> dirCursorHistory;
    bool dirNeedsReload = true;

    std::vector<TrackGroup> artists;
    std::vector<TrackGroup> albums;
    int groupsLibVersion = -1;

    std::string searchQuery;
    std::vector<int> searchResults;
    std::string lastSearchQuery = "\x01";
    int searchLibVersion = -1;

    // Управление воспроизведением.
    double currentTrackLength() const;
    void playQueueIndex(int index);
    void nextTrack(bool manualSkip);
    void prevTrack();
    void addToQueueAndPlay(int trackIndex);
    void addToQueue(const std::vector<int>& trackIndices);
    void showToast(const std::string& message);

    // Обновление кэшей вкладок.
    void refreshGroupsIfNeeded();
    void refreshSearchIfNeeded();
    void reloadDirectory();

    // Отрисовка.
    void render(bool clearScreen);
    void renderQueueTab(int bodyY, int bodyH, int width);
    void renderDirectoriesTab(int bodyY, int bodyH, int width);
    void renderGroupsTab(bool isArtists, int bodyY, int bodyH, int width);
    void renderSearchTab(int bodyY, int bodyH, int width);

    // Обработка клавиатуры.
    void handleKey(const KeyEvent& key);
    bool handleGlobalKey(const KeyEvent& key, char cmd);
    void handleSearchKey(const KeyEvent& key);
    bool handleQueueKey(const KeyEvent& key, char cmd);
    bool handleDirectoriesKey(const KeyEvent& key, char cmd);
    bool handleGroupsKey(bool isArtists, const KeyEvent& key, char cmd);
};
