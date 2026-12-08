#include "audio/tags.hpp"
#include "terminal/utf8.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// Удобная обёртка над FILE*, чтобы файл всегда закрывался сам.
struct BinaryFile {
    FILE* handle = nullptr;

    explicit BinaryFile(const std::wstring& path) {
        handle = _wfopen(path.c_str(), L"rb");
    }
    ~BinaryFile() {
        if (handle) fclose(handle);
    }

    bool read(void* dst, size_t size) {
        return fread(dst, 1, size, handle) == size;
    }
    bool seek(long long offset, int origin = SEEK_SET) {
        return _fseeki64(handle, offset, origin) == 0;
    }
    bool readBytes(std::vector<uint8_t>& out, size_t size) {
        out.resize(size);
        return size == 0 || read(out.data(), size);
    }
};

uint32_t readBE32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
uint32_t readBE24(const uint8_t* p) {
    return (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2];
}
uint32_t readLE32(const uint8_t* p) {
    return (uint32_t(p[3]) << 24) | (uint32_t(p[2]) << 16) | (uint32_t(p[1]) << 8) | p[0];
}
uint32_t readSyncsafe(const uint8_t* p) {
    return ((p[0] & 0x7F) << 21) | ((p[1] & 0x7F) << 14) | ((p[2] & 0x7F) << 7) | (p[3] & 0x7F);
}

std::string trim(std::string s) {
    while (!s.empty() && static_cast<unsigned char>(s.back()) <= ' ') s.pop_back();
    size_t start = 0;
    while (start < s.size() && static_cast<unsigned char>(s[start]) <= ' ') start++;
    return s.substr(start);
}

std::string decodeUtf16(const uint8_t* data, size_t len, bool bigEndian) {
    std::wstring wide;
    for (size_t i = 0; i + 1 < len; i += 2) {
        wchar_t ch = bigEndian
            ? static_cast<wchar_t>((data[i] << 8) | data[i + 1])
            : static_cast<wchar_t>((data[i + 1] << 8) | data[i]);
        if (ch == 0) break;
        wide += ch;
    }
    return utf8::fromWide(wide);
}

std::string decodeId3Text(uint8_t encoding, const uint8_t* data, size_t len) {
    if (encoding == 1) {
        bool bigEndian = false;
        if (len >= 2 && data[0] == 0xFE && data[1] == 0xFF) { bigEndian = true; data += 2; len -= 2; }
        else if (len >= 2 && data[0] == 0xFF && data[1] == 0xFE) { data += 2; len -= 2; }
        return trim(decodeUtf16(data, len, bigEndian));
    }
    if (encoding == 2) {
        return trim(decodeUtf16(data, len, true));
    }
    if (encoding == 3) {
        return trim(std::string(reinterpret_cast<const char*>(data), strnlen(reinterpret_cast<const char*>(data), len)));
    }
    return trim(utf8::fromAnsi(std::string(reinterpret_cast<const char*>(data), strnlen(reinterpret_cast<const char*>(data), len))));
}

void removeUnsync(std::vector<uint8_t>& data) {
    std::vector<uint8_t> cleaned;
    cleaned.reserve(data.size());
    for (size_t i = 0; i < data.size(); i++) {
        cleaned.push_back(data[i]);
        if (data[i] == 0xFF && i + 1 < data.size() && data[i + 1] == 0x00) i++;
    }
    data.swap(cleaned);
}

size_t skipNullTerminated(const std::vector<uint8_t>& data, size_t pos, uint8_t encoding) {
    if (encoding == 1 || encoding == 2) {
        while (pos + 1 < data.size() && !(data[pos] == 0 && data[pos + 1] == 0)) pos += 2;
        return std::min(data.size(), pos + 2);
    }
    while (pos < data.size() && data[pos] != 0) pos++;
    return std::min(data.size(), pos + 1);
}

void savePictureIfBetter(TagInfo& tag, bool& hasFrontCover, int picType, const uint8_t* ptr, size_t len) {
    if (len == 0) return;
    // Тип 3 — лицевая обложка (Front Cover), отдаём ей приоритет.
    if (tag.picture.empty() || (picType == 3 && !hasFrontCover)) {
        tag.picture.assign(ptr, ptr + len);
        if (picType == 3) hasFrontCover = true;
    }
}

// Возвращает смещение конца ID3v2-тега (или 0, если тега нет).
long long parseId3v2(BinaryFile& file, TagInfo& tag, bool loadPicture) {
    uint8_t header[10];
    if (!file.seek(0) || !file.read(header, 10) || memcmp(header, "ID3", 3) != 0) {
        return 0;
    }

    int version = header[3];
    uint8_t flags = header[5];
    long long tagDataEnd = 10 + static_cast<long long>(readSyncsafe(header + 6));
    long long fullTagEnd = tagDataEnd + ((flags & 0x10) ? 10 : 0);
    if (version < 2 || version > 4) return fullTagEnd;

    long long pos = 10;
    if ((flags & 0x40) && version >= 3) {
        uint8_t ext[4];
        if (!file.read(ext, 4)) return fullTagEnd;
        pos += (version == 3) ? (4 + readBE32(ext)) : readSyncsafe(ext);
    }

    bool hasFrontCover = false;
    int frameHeaderSize = (version == 2) ? 6 : 10;

    while (pos + frameHeaderSize <= tagDataEnd) {
        uint8_t fh[10];
        if (!file.seek(pos) || !file.read(fh, frameHeaderSize)) break;
        if (fh[0] == 0) break; // дошли до пустого отступа (padding)

        std::string id(reinterpret_cast<const char*>(fh), (version == 2) ? 3 : 4);
        uint32_t frameSize = (version == 2) ? readBE24(fh + 3)
                           : (version == 3) ? readBE32(fh + 4)
                                            : readSyncsafe(fh + 4);
        uint8_t fmtFlags = (version == 2) ? 0 : fh[9];
        pos += frameHeaderSize;

        if (frameSize == 0 || pos + frameSize > tagDataEnd) break;

        bool isCompressedOrEncrypted =
            (version == 3 && (fmtFlags & 0xC0)) ||
            (version == 4 && (fmtFlags & 0x0C));

        bool isText = (id == "TIT2" || id == "TPE1" || id == "TALB" || id == "TRCK" || id == "TPE2" ||
                       id == "TT2"  || id == "TP1"  || id == "TAL"  || id == "TRK"  || id == "TP2");
        bool isPic = (id == "APIC" || id == "PIC");

        if (!isCompressedOrEncrypted && ((isText && frameSize < 65536) || (isPic && loadPicture))) {
            std::vector<uint8_t> data;
            if (!file.readBytes(data, frameSize)) break;

            if ((version == 4 && (fmtFlags & 0x02)) || (version < 4 && (flags & 0x80))) {
                removeUnsync(data);
            }
            if (version == 4 && (fmtFlags & 0x01) && data.size() >= 4) {
                data.erase(data.begin(), data.begin() + 4);
            }
            if (data.empty()) {
                pos += frameSize;
                continue;
            }

            if (isText) {
                std::string value = decodeId3Text(data[0], data.data() + 1, data.size() - 1);
                if (id == "TIT2" || id == "TT2") tag.title = value;
                else if (id == "TPE1" || id == "TP1") tag.artist = value;
                else if ((id == "TPE2" || id == "TP2") && tag.artist.empty()) tag.artist = value;
                else if (id == "TALB" || id == "TAL") tag.album = value;
                else if (id == "TRCK" || id == "TRK") tag.trackNumber = std::atoi(value.c_str());
            } else {
                uint8_t encoding = data[0];
                size_t i = 0;
                int picType = 0;
                if (id == "PIC") {
                    i = 4;
                    if (i < data.size()) picType = data[i];
                    i++;
                } else {
                    i = skipNullTerminated(data, 1, 0);
                    if (i < data.size()) picType = data[i];
                    i++;
                }
                i = skipNullTerminated(data, std::min(i, data.size()), encoding);
                if (i < data.size()) {
                    savePictureIfBetter(tag, hasFrontCover, picType, data.data() + i, data.size() - i);
                }
            }
        }
        pos += frameSize;
    }

    return fullTagEnd;
}

void parseId3v1(BinaryFile& file, TagInfo& tag) {
    uint8_t buf[128];
    if (!file.seek(-128, SEEK_END) || !file.read(buf, 128) || memcmp(buf, "TAG", 3) != 0) {
        return;
    }

    auto readField = [&](int offset, int maxLen) {
        const char* ptr = reinterpret_cast<const char*>(buf + offset);
        return trim(utf8::fromAnsi(std::string(ptr, strnlen(ptr, maxLen))));
    };

    if (tag.title.empty()) tag.title = readField(3, 30);
    if (tag.artist.empty()) tag.artist = readField(33, 30);
    if (tag.album.empty()) tag.album = readField(63, 30);
    if (tag.trackNumber == 0 && buf[125] == 0 && buf[126] != 0) {
        tag.trackNumber = buf[126];
    }
}

bool parseFlac(BinaryFile& file, long long startOffset, TagInfo& tag, bool loadPicture) {
    uint8_t magic[4];
    if (!file.seek(startOffset) || !file.read(magic, 4) || memcmp(magic, "fLaC", 4) != 0) {
        return false;
    }

    bool hasFrontCover = false;
    bool isLastBlock = false;
    std::string albumArtist;

    while (!isLastBlock) {
        uint8_t header[4];
        if (!file.read(header, 4)) break;

        isLastBlock = (header[0] & 0x80) != 0;
        int blockType = header[0] & 0x7F;
        uint32_t blockLen = readBE24(header + 1);
        std::vector<uint8_t> data;

        if (blockType == 0 && blockLen >= 34) {
            // STREAMINFO — здесь хранится длительность.
            if (!file.readBytes(data, blockLen)) break;
            uint32_t sampleRate = (uint32_t(data[10]) << 12) | (uint32_t(data[11]) << 4) | (data[12] >> 4);
            uint64_t totalSamples = (uint64_t(data[13] & 0x0F) << 32) | uint64_t(readBE32(data.data() + 14));
            if (sampleRate > 0) {
                tag.duration = static_cast<double>(totalSamples) / sampleRate;
            }
        } else if (blockType == 4 && blockLen < (1u << 24)) {
            // VORBIS_COMMENT — текстовые теги.
            if (!file.readBytes(data, blockLen)) break;
            size_t pos = 0;
            auto nextLE32 = [&](uint32_t& val) {
                if (pos + 4 > data.size()) return false;
                val = readLE32(data.data() + pos);
                pos += 4;
                return true;
            };

            uint32_t vendorLen = 0, commentCount = 0;
            if (!nextLE32(vendorLen) || (pos += vendorLen) > data.size() || !nextLE32(commentCount)) continue;

            for (uint32_t i = 0; i < commentCount; i++) {
                uint32_t len = 0;
                if (!nextLE32(len) || pos + len > data.size()) break;
                std::string entry(reinterpret_cast<const char*>(data.data() + pos), len);
                pos += len;

                size_t eq = entry.find('=');
                if (eq == std::string::npos) continue;

                std::string key = entry.substr(0, eq);
                std::string value = trim(entry.substr(eq + 1));
                for (char& ch : key) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));

                if (key == "TITLE") tag.title = value;
                else if (key == "ARTIST") tag.artist = value;
                else if (key == "ALBUMARTIST") albumArtist = value;
                else if (key == "ALBUM") tag.album = value;
                else if (key == "TRACKNUMBER") tag.trackNumber = std::atoi(value.c_str());
            }
        } else if (blockType == 6 && loadPicture) {
            // PICTURE — встроенная обложка.
            if (!file.readBytes(data, blockLen)) break;
            size_t pos = 0;
            auto nextBE32 = [&](uint32_t& val) {
                if (pos + 4 > data.size()) return false;
                val = readBE32(data.data() + pos);
                pos += 4;
                return true;
            };

            uint32_t picType = 0, len = 0;
            if (!nextBE32(picType) || !nextBE32(len) || (pos += len) > data.size() ||
                !nextBE32(len) || (pos += len) > data.size()) {
                continue;
            }
            pos += 16; // width, height, depth, colors
            if (!nextBE32(len) || pos + len > data.size()) continue;
            savePictureIfBetter(tag, hasFrontCover, static_cast<int>(picType), data.data() + pos, len);
        } else {
            if (!file.seek(blockLen, SEEK_CUR)) break;
        }
    }

    if (tag.artist.empty()) tag.artist = albumArtist;
    return true;
}

} // namespace

bool readAudioTags(const std::wstring& filePath, TagInfo& out, bool loadPicture) {
    BinaryFile file(filePath);
    if (!file.handle) return false;

    long long id3End = parseId3v2(file, out, loadPicture);
    if (!parseFlac(file, id3End, out, loadPicture)) {
        parseId3v1(file, out);
    }
    return true;
}
