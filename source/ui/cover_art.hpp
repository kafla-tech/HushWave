#pragma once

#include "terminal/canvas.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

// Загружает обложку из тегов трека (или из cover.jpg рядом) и рисует её полублоками.
class CoverArt {
public:
    void draw(Canvas& canvas, int x, int y, int width, int height,
              int trackIndex, const std::filesystem::path* trackPath);

private:
    void loadImageForTrack(int trackIndex, const std::filesystem::path* trackPath);
    void rescaleToCells(int pixelWidth, int pixelHeight);

    int loadedTrack = -2;
    int imgWidth = 0;
    int imgHeight = 0;
    std::vector<uint8_t> rgbPixels;

    int scaledTrack = -3;
    int scaledWidth = -1;
    int scaledHeight = -1;
    std::vector<uint32_t> scaledPixels;
};
