#include "audio/player.hpp"

#include <algorithm>

bool AudioPlayer::init() {
    return ma_engine_init(nullptr, &engine) == MA_SUCCESS;
}

void AudioPlayer::shutdown() {
    stop();
    ma_engine_uninit(&engine);
}

bool AudioPlayer::playFile(const std::filesystem::path& path) {
    stop();

    ma_uint32 flags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;
    ma_result res = ma_sound_init_from_file_w(
        &engine, path.wstring().c_str(), flags, nullptr, nullptr, &sound
    );
    if (res != MA_SUCCESS) return false;

    loaded = true;
    paused = false;
    ma_sound_start(&sound);
    return true;
}

void AudioPlayer::stop() {
    if (loaded) {
        ma_sound_uninit(&sound);
    }
    loaded = false;
    paused = false;
}

void AudioPlayer::togglePause() {
    if (!loaded) return;

    if (paused) ma_sound_start(&sound);
    else ma_sound_stop(&sound);
    paused = !paused;
}

double AudioPlayer::positionSeconds() const {
    if (!loaded) return 0.0;
    float cursor = 0.0f;
    ma_sound_get_cursor_in_seconds(&sound, &cursor);
    return cursor;
}

double AudioPlayer::lengthSeconds() const {
    if (!loaded) return 0.0;
    float length = 0.0f;
    ma_sound_get_length_in_seconds(&sound, &length);
    return length;
}

void AudioPlayer::seekSeconds(double targetSeconds, double fallbackLength) {
    if (!loaded) return;

    ma_uint32 sampleRate = 0;
    ma_sound_get_data_format(&sound, nullptr, nullptr, &sampleRate, nullptr, 0);
    if (sampleRate == 0) return;

    if (fallbackLength > 0.0) {
        targetSeconds = std::min(targetSeconds, fallbackLength - 0.5);
    }
    targetSeconds = std::max(0.0, targetSeconds);

    ma_uint64 targetFrame = static_cast<ma_uint64>(targetSeconds * sampleRate);
    ma_sound_seek_to_pcm_frame(&sound, targetFrame);
}

bool AudioPlayer::isFinished() const {
    return loaded && !paused && ma_sound_at_end(&sound);
}

void AudioPlayer::setVolumePercent(int volumePercent) {
    // Квадратичная кривая ощущается ухом естественнее, чем линейная.
    float normalized = volumePercent / 100.0f;
    ma_engine_set_volume(&engine, normalized * normalized);
}
