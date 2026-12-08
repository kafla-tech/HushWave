#include "ui/cover_art.hpp"
#include "ui/theme.hpp"
#include "audio/tags.hpp"
#include "terminal/utf8.hpp"
#include "stb_image.h"

#include <algorithm>
#include <cstdio>
#include <cwctype>

namespace fs = std::filesystem;

static std::vector<uint8_t> readFolderCover(const fs::path& folder) {
    static const wchar_t* preferredNames[] = {L"cover", L"folder", L"front", L"albumart"};
    fs::path bestMatch;
    std::error_code ec;

    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::wstring ext = it->path().extension().wstring();
        std::wstring stem = it->path().stem().wstring();
        for (wchar_t& c : ext) c = static_cast<wchar_t>(std::towlower(c));
        for (wchar_t& c : stem) c = static_cast<wchar_t>(std::towlower(c));

        if (ext != L".jpg" && ext != L".jpeg" && ext != L".png") continue;

        bool isPreferred = false;
        for (const wchar_t* name : preferredNames) {
            if (stem == name) isPreferred = true;
        }
        if (isPreferred || bestMatch.empty()) bestMatch = it->path();
        if (isPreferred) break;
    }

    if (bestMatch.empty()) return {};

    FILE* file = _wfopen(bestMatch.c_str(), L"rb");
    if (!file) return {};

    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);

    std::vector<uint8_t> bytes;
    if (size > 0 && size < (64 << 20)) {
        bytes.resize(static_cast<size_t>(size));
        if (fread(bytes.data(), 1, bytes.size(), file) != bytes.size()) {
            bytes.clear();
        }
    }
    fclose(file);
    return bytes;
}

void CoverArt::loadImageForTrack(int trackIndex, const fs::path* trackPath) {
    loadedTrack = trackIndex;
    rgbPixels.clear();
    imgWidth = 0;
    imgHeight = 0;
    scaledTrack = -3;

    if (trackIndex < 0 || !trackPath) return;

    TagInfo tag;
    readAudioTags(trackPath->wstring(), tag, true);

    std::vector<uint8_t> imageBytes = std::move(tag.picture);
    if (imageBytes.empty()) {
        imageBytes = readFolderCover(trackPath->parent_path());
    }
    if (imageBytes.empty()) return;

    int channels = 0;
    unsigned char* decoded = stbi_load_from_memory(
        imageBytes.data(), static_cast<int>(imageBytes.size()),
        &imgWidth, &imgHeight, &channels, 3
    );
    if (!decoded) {
        imgWidth = 0;
        imgHeight = 0;
        return;
    }

    rgbPixels.assign(decoded, decoded + static_cast<size_t>(imgWidth) * imgHeight * 3);
    stbi_image_free(decoded);
}

void CoverArt::rescaleToCells(int pixelWidth, int pixelHeight) {
    scaledWidth = pixelWidth;
    scaledHeight = pixelHeight;
    scaledTrack = loadedTrack;
    scaledPixels.assign(static_cast<size_t>(pixelWidth) * pixelHeight, COLOR_DEFAULT);

    double scale = std::min(static_cast<double>(pixelWidth) / imgWidth,
                            static_cast<double>(pixelHeight) / imgHeight);
    int drawW = std::max(1, static_cast<int>(imgWidth * scale));
    int drawH = std::max(1, static_cast<int>(imgHeight * scale));
    int offsetX = (pixelWidth - drawW) / 2;

    for (int ty = 0; ty < drawH; ty++) {
        int sy0 = ty * imgHeight / drawH;
        int sy1 = std::max(sy0 + 1, (ty + 1) * imgHeight / drawH);

        for (int tx = 0; tx < drawW; tx++) {
            int sx0 = tx * imgWidth / drawW;
            int sx1 = std::max(sx0 + 1, (tx + 1) * imgWidth / drawW);

            unsigned long sumR = 0, sumG = 0, sumB = 0, count = 0;
            for (int sy = sy0; sy < sy1; sy++) {
                for (int sx = sx0; sx < sx1; sx++) {
                    const uint8_t* p = &rgbPixels[(static_cast<size_t>(sy) * imgWidth + sx) * 3];
                    sumR += p[0];
                    sumG += p[1];
                    sumB += p[2];
                    count++;
                }
            }

            uint32_t rgb = (static_cast<uint32_t>(sumR / count) << 16)
                         | (static_cast<uint32_t>(sumG / count) << 8)
                         |  static_cast<uint32_t>(sumB / count);
            scaledPixels[static_cast<size_t>(ty) * pixelWidth + offsetX + tx] = rgb;
        }
    }
}

void CoverArt::draw(Canvas& canvas, int x, int y, int width, int height,
                    int trackIndex, const fs::path* trackPath) {
    if (width <= 2 || height <= 1) return;

    if (trackIndex != loadedTrack) {
        loadImageForTrack(trackIndex, trackPath);
    }

    if (rgbPixels.empty()) {
        Style dim{theme::DIM};
        canvas.drawBox(x, y, width, height, dim);
        std::string label = (trackIndex < 0) ? "♪ Hushwave" : "♪ no cover";
        canvas.drawText(x + (width - utf8::displayWidth(label)) / 2, y + height / 2, label, dim);
        return;
    }

    int pixelWidth = width;
    int pixelHeight = height * 2;
    if (scaledWidth != pixelWidth || scaledHeight != pixelHeight || scaledTrack != loadedTrack) {
        rescaleToCells(pixelWidth, pixelHeight);
    }

    // В каждой ячейке терминала умещаем 2 вертикальных пикселя с помощью "▀" и "▄".
    for (int cy = 0; cy < height; cy++) {
        for (int cx = 0; cx < width; cx++) {
            uint32_t top = scaledPixels[static_cast<size_t>(cy * 2) * pixelWidth + cx];
            uint32_t bot = scaledPixels[static_cast<size_t>(cy * 2 + 1) * pixelWidth + cx];
            Cell* cell = canvas.at(x + cx, y + cy);
            if (!cell || (top == COLOR_DEFAULT && bot == COLOR_DEFAULT)) continue;

            if (top == COLOR_DEFAULT) {
                cell->glyph = "▄";
                cell->style = {bot, COLOR_DEFAULT, false};
            } else {
                cell->glyph = "▀";
                cell->style = {top, bot, false};
            }
        }
    }
}
