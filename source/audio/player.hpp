#pragma once

#include "miniaudio.h"
#include <filesystem>

// Простая обёртка над miniaudio для воспроизведения одного трека.
class AudioPlayer {
public:
    bool init();
    void shutdown();

    bool playFile(const std::filesystem::path& path);
    void stop();
    void togglePause();

    double positionSeconds() const;
    double lengthSeconds() const;
    void seekSeconds(double targetSeconds, double fallbackLength);
    bool isFinished() const;

    void setVolumePercent(int volumePercent);

    bool isLoaded() const { return loaded; }
    bool isPaused() const { return paused; }

private:
    ma_engine engine{};
    mutable ma_sound sound{};
    bool loaded = false;
    bool paused = false;
};
