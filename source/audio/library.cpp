#include "audio/library.hpp"
#include "audio/tags.hpp"
#include "terminal/utf8.hpp"
#include "miniaudio.h"

#include <algorithm>
#include <cwctype>

namespace fs = std::filesystem;

bool isSupportedAudioFile(const fs::path& path) {
    std::wstring ext = path.extension().wstring();
    for (wchar_t& ch : ext) ch = static_cast<wchar_t>(std::towlower(ch));
    return ext == L".mp3" || ext == L".flac" || ext == L".wav";
}

MusicLibrary::~MusicLibrary() {
    stopTagScanner();
}

bool MusicLibrary::scanFolder(const fs::path& folder) {
    stopTagScanner();

    rootDir = folder;
    tracks.clear();
    dirsWithAudio.clear();
    pathToIndex.clear();
    scannedCount = 0;
    version = 0;

    std::error_code ec;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
    fs::recursive_directory_iterator end;

    while (!ec && it != end) {
        std::error_code fileEc;
        if (it->is_regular_file(fileEc) && isSupportedAudioFile(it->path())) {
            Track track;
            track.path = it->path();
            track.fileName = utf8::fromWide(track.path.filename().wstring());
            track.title = utf8::fromWide(track.path.stem().wstring());
            tracks.push_back(std::move(track));
        }
        it.increment(ec);
    }

    std::sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) {
        return _wcsicmp(a.path.c_str(), b.path.c_str()) < 0;
    });

    for (size_t i = 0; i < tracks.size(); i++) {
        pathToIndex[tracks[i].path.wstring()] = static_cast<int>(i);

        // Запоминаем все родительские папки, в которых есть музыка.
        for (fs::path dir = tracks[i].path.parent_path(); ; dir = dir.parent_path()) {
            if (!dirsWithAudio.insert(dir.wstring()).second) break;
            if (dir == rootDir || dir == dir.parent_path()) break;
        }
    }

    return !tracks.empty();
}

void MusicLibrary::startTagScanner() {
    stopTagScanner();
    stopWorker = false;
    workerThread = std::thread(&MusicLibrary::tagScannerLoop, this);
}

void MusicLibrary::stopTagScanner() {
    stopWorker = true;
    if (workerThread.joinable()) {
        workerThread.join();
    }
}

void MusicLibrary::tagScannerLoop() {
    for (size_t i = 0; i < tracks.size() && !stopWorker; i++) {
        const fs::path& filePath = tracks[i].path; // путь не меняется, читать безопасно

        TagInfo tag;
        readAudioTags(filePath.wstring(), tag, false);

        double duration = tag.duration;
        if (duration <= 0.0) {
            ma_decoder decoder;
            ma_decoder_config cfg = ma_decoder_config_init(ma_format_unknown, 0, 0);
            if (ma_decoder_init_file_w(filePath.wstring().c_str(), &cfg, &decoder) == MA_SUCCESS) {
                ma_uint64 frames = 0;
                if (ma_decoder_get_length_in_pcm_frames(&decoder, &frames) == MA_SUCCESS &&
                    decoder.outputSampleRate > 0) {
                    duration = static_cast<double>(frames) / decoder.outputSampleRate;
                }
                ma_decoder_uninit(&decoder);
            }
        }

        std::error_code ec;
        uintmax_t fileSize = fs::file_size(filePath, ec);

        std::lock_guard<std::mutex> lock(mutex);
        Track& track = tracks[i];
        if (!tag.title.empty()) track.title = tag.title;
        track.artist = tag.artist;
        track.album = tag.album;
        track.trackNumber = tag.trackNumber;
        track.duration = duration;
        if (duration > 0.0 && !ec) {
            track.kbps = static_cast<int>(fileSize * 8.0 / duration / 1000.0);
        }

        scannedCount++;
        version++;
    }
}

std::vector<DirEntry> MusicLibrary::listDirectory(const fs::path& dir) const {
    std::vector<DirEntry> folders;
    std::vector<DirEntry> files;

    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    fs::directory_iterator end;

    while (!ec && it != end) {
        std::error_code entryEc;
        const fs::path& p = it->path();
        if (it->is_directory(entryEc)) {
            if (dirsWithAudio.count(p.wstring())) {
                folders.push_back({true, utf8::fromWide(p.filename().wstring()), p, -1});
            }
        } else if (isSupportedAudioFile(p)) {
            auto found = pathToIndex.find(p.wstring());
            if (found != pathToIndex.end()) {
                files.push_back({false, tracks[found->second].fileName, p, found->second});
            }
        }
        it.increment(ec);
    }

    auto byName = [](const DirEntry& a, const DirEntry& b) {
        return utf8::toLower(a.name) < utf8::toLower(b.name);
    };
    std::sort(folders.begin(), folders.end(), byName);
    std::sort(files.begin(), files.end(), byName);

    folders.insert(folders.end(), files.begin(), files.end());
    return folders;
}

std::vector<int> MusicLibrary::tracksUnderDirectory(const fs::path& dir) const {
    std::wstring prefix = dir.wstring();
    if (!prefix.empty() && prefix.back() != L'\\') prefix += L'\\';

    std::vector<int> result;
    for (int i = 0; i < static_cast<int>(tracks.size()); i++) {
        if (_wcsnicmp(tracks[i].path.c_str(), prefix.c_str(), prefix.size()) == 0) {
            result.push_back(i);
        }
    }
    return result;
}

void MusicLibrary::buildGroups(std::vector<TrackGroup>& outArtists, std::vector<TrackGroup>& outAlbums) const {
    std::map<std::string, std::vector<int>> artistMap;
    std::map<std::string, std::vector<int>> albumMap;

    for (int i = 0; i < static_cast<int>(tracks.size()); i++) {
        const Track& t = tracks[i];
        artistMap[t.artist.empty() ? "<unknown>" : t.artist].push_back(i);
        albumMap[t.album.empty() ? "<unknown>" : t.album].push_back(i);
    }

    auto sortTracks = [&](int a, int b) {
        const Track& left = tracks[a];
        const Track& right = tracks[b];
        if (left.album != right.album) return left.album < right.album;
        if (left.trackNumber != right.trackNumber) return left.trackNumber < right.trackNumber;
        return left.fileName < right.fileName;
    };

    outArtists.clear();
    outAlbums.clear();

    for (auto& [name, list] : artistMap) {
        std::sort(list.begin(), list.end(), sortTracks);
        outArtists.push_back({name, std::move(list)});
    }
    for (auto& [name, list] : albumMap) {
        std::sort(list.begin(), list.end(), sortTracks);
        outAlbums.push_back({name, std::move(list)});
    }
}

std::vector<int> MusicLibrary::searchTracks(const std::string& query) const {
    std::vector<int> result;
    if (query.empty()) return result;

    std::string needle = utf8::toLower(query);
    for (int i = 0; i < static_cast<int>(tracks.size()); i++) {
        const Track& t = tracks[i];
        std::string haystack = utf8::toLower(t.artist + "\n" + t.title + "\n" + t.album + "\n" + t.fileName);
        if (haystack.find(needle) != std::string::npos) {
            result.push_back(i);
        }
    }
    return result;
}
