#pragma once

#include <atomic>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

struct Track {
    std::filesystem::path path;
    std::string fileName;
    std::string title;
    std::string artist;
    std::string album;
    int trackNumber = 0;
    double duration = -1.0;
    int kbps = 0;
};

struct TrackGroup {
    std::string name;
    std::vector<int> tracks;
};

struct DirEntry {
    bool isDir = false;
    std::string name;
    std::filesystem::path path;
    int trackIndex = -1;
};

bool isSupportedAudioFile(const std::filesystem::path& path);

// Библиотека треков: ищет файлы в папке и дочитывает теги в фоновом потоке.
class MusicLibrary {
public:
    std::filesystem::path rootDir;
    std::vector<Track> tracks;
    std::mutex mutex;
    std::atomic<int> version{0};
    std::atomic<int> scannedCount{0};

    ~MusicLibrary();

    bool scanFolder(const std::filesystem::path& folder);
    void startTagScanner();
    void stopTagScanner();

    std::vector<DirEntry> listDirectory(const std::filesystem::path& dir) const;
    std::vector<int> tracksUnderDirectory(const std::filesystem::path& dir) const;
    void buildGroups(std::vector<TrackGroup>& outArtists, std::vector<TrackGroup>& outAlbums) const;
    std::vector<int> searchTracks(const std::string& query) const;

private:
    std::set<std::wstring> dirsWithAudio;
    std::map<std::wstring, int> pathToIndex;
    std::atomic<bool> stopWorker{false};
    std::thread workerThread;

    void tagScannerLoop();
};
