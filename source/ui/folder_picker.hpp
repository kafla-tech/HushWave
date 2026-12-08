#pragma once

#include "audio/library.hpp"
#include "terminal/canvas.hpp"
#include "terminal/terminal.hpp"

#include <atomic>
#include <filesystem>
#include <string>

// Интерактивный экран выбора папки при старте (последняя папка, Проводник Windows, быстрые папки, ручной ввод).
class FolderPicker {
public:
    static std::filesystem::path loadLastFolder();
    static void saveLastFolder(const std::filesystem::path& folder);

    static bool run(Terminal& terminal, Canvas& canvas, MusicLibrary& library,
                    std::atomic<bool>& shouldQuit, const std::string& initialError);
};
