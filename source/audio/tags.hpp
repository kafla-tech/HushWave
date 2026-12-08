#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct TagInfo {
    std::string title;
    std::string artist;
    std::string album;
    int trackNumber = 0;
    double duration = -1.0;        // заполняется для FLAC из STREAMINFO
    std::vector<uint8_t> picture;  // встроенная обложка (байты JPG/PNG)
};

// Читает ID3v2 / ID3v1 (для MP3) и Vorbis Comments (для FLAC).
bool readAudioTags(const std::wstring& filePath, TagInfo& out, bool loadPicture);
