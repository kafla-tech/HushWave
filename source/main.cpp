// Hushwave — консольный музыкальный плеер.
// Запуск: hushwave.exe [папка_с_музыкой]

#include "app/app.hpp"
#include "audio/library.hpp"
#include "audio/player.hpp"
#include "terminal/canvas.hpp"
#include "terminal/terminal.hpp"
#include "terminal/utf8.hpp"
#include "ui/folder_picker.hpp"

#include <shellapi.h>
#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

namespace fs = std::filesystem;

static std::atomic<bool> g_shouldQuit{false};

static BOOL WINAPI onConsoleCtrl(DWORD) {
    g_shouldQuit = true;
    return TRUE;
}

static fs::path getFolderFromCommandLine() {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    fs::path folder;
    if (argv && argc > 1) {
        folder = argv[1];
    }
    if (argv) LocalFree(argv);
    return folder;
}

int main() {
    if (!GetConsoleWindow()) AllocConsole();
    SetConsoleOutputCP(CP_UTF8);

    Terminal terminal;
    if (!terminal.init()) {
        Terminal::showFatalMessage(L"Не удалось включить режим терминала (нужна Windows 10+ / Windows Terminal).");
        return 1;
    }
    SetConsoleCtrlHandler(onConsoleCtrl, TRUE);

    Canvas canvas;
    MusicLibrary library;

    // 1. Если передали папку аргументом — пробуем открыть сразу.
    bool libraryReady = false;
    std::string initialError;
    fs::path cliFolder = getFolderFromCommandLine();

    if (!cliFolder.empty()) {
        std::error_code ec;
        cliFolder = fs::absolute(cliFolder, ec);
        if (!fs::is_directory(cliFolder, ec)) {
            initialError = "Папка не найдена: " + utf8::fromWide(cliFolder.wstring());
        } else if (library.scanFolder(cliFolder)) {
            FolderPicker::saveLastFolder(cliFolder);
            libraryReady = true;
        } else {
            initialError = "В папке нет .mp3 / .flac / .wav: " + utf8::fromWide(cliFolder.wstring());
        }
    }

    // 2. Иначе показываем интерактивный выбор папки.
    if (!libraryReady) {
        if (!FolderPicker::run(terminal, canvas, library, g_shouldQuit, initialError)) {
            terminal.restore();
            return 0;
        }
    }

    // 3. Инициализируем звук и запускаем плеер.
    AudioPlayer player;
    if (!player.init()) {
        terminal.restore();
        Terminal::showFatalMessage(L"Не удалось открыть аудиоустройство.");
        return 1;
    }

    library.startTagScanner();

    auto app = std::make_unique<App>(terminal, canvas, library, player, g_shouldQuit);
    int exitCode = app->run();

    g_shouldQuit = true;
    library.stopTagScanner();
    player.shutdown();
    terminal.restore();
    return exitCode;
}
