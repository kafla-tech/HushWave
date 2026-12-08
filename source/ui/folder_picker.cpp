#include "ui/folder_picker.hpp"
#include "ui/theme.hpp"
#include "terminal/utf8.hpp"

#include <shlobj.h>
#include <algorithm>
#include <cstdio>
#include <vector>

namespace fs = std::filesystem;

static fs::path configFilePath() {
    wchar_t* appData = _wgetenv(L"LOCALAPPDATA");
    return fs::path(appData ? appData : L".") / L"hushwave_last.txt";
}

fs::path FolderPicker::loadLastFolder() {
    FILE* file = _wfopen(configFilePath().c_str(), L"rb");
    if (!file) return {};

    std::string content;
    char buf[512];
    while (size_t n = fread(buf, 1, sizeof(buf), file)) {
        content.append(buf, n);
    }
    fclose(file);

    while (!content.empty() && (content.back() == '\r' || content.back() == '\n')) {
        content.pop_back();
    }
    return content.empty() ? fs::path{} : fs::path(utf8::toWide(content));
}

void FolderPicker::saveLastFolder(const fs::path& folder) {
    FILE* file = _wfopen(configFilePath().c_str(), L"wb");
    if (!file) return;

    std::string text = utf8::fromWide(folder.wstring());
    fwrite(text.data(), 1, text.size(), file);
    fclose(file);
}

static fs::path openWindowsFolderDialog() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    BROWSEINFOW bi{};
    bi.hwndOwner = GetConsoleWindow();
    bi.lpszTitle = L"Выбери папку с музыкой";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_NONEWFOLDERBUTTON;

    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    fs::path selected;
    if (pidl) {
        wchar_t pathBuf[MAX_PATH]{};
        if (SHGetPathFromIDListW(pidl, pathBuf)) {
            selected = pathBuf;
        }
        CoTaskMemFree(pidl);
    }

    if (SUCCEEDED(hr)) CoUninitialize();
    return selected;
}

bool FolderPicker::run(Terminal& terminal, Canvas& canvas, MusicLibrary& library,
                       std::atomic<bool>& shouldQuit, const std::string& initialError) {
    enum class OptionKind { Path, BrowseDialog, ManualInput, Quit };
    struct Option {
        OptionKind kind;
        std::string label;
        std::string subtitle;
        fs::path path;
    };

    std::vector<Option> options;
    std::error_code ec;

    fs::path last = loadLastFolder();
    if (!last.empty() && fs::is_directory(last, ec)) {
        options.push_back({OptionKind::Path, "↻  Последняя папка", utf8::fromWide(last.wstring()), last});
    }

    options.push_back({
        OptionKind::BrowseDialog,
        "▸  Выбрать папку через Проводник (окно Windows)",
        "открыть системный выбор папки",
        {}
    });

    if (wchar_t* userProfile = _wgetenv(L"USERPROFILE")) {
        struct QuickDir { const wchar_t* subDir; const char* title; };
        QuickDir quicks[] = {
            {L"Music",     "♪  Музыка (Music)"},
            {L"Downloads", "↓  Загрузки (Downloads)"},
            {L"Desktop",   "▪  Рабочий стол (Desktop)"},
        };
        for (const QuickDir& q : quicks) {
            fs::path p = fs::path(userProfile) / q.subDir;
            if (fs::is_directory(p, ec) && p != last) {
                options.push_back({OptionKind::Path, q.title, utf8::fromWide(p.wstring()), p});
            }
        }
    }

    options.push_back({OptionKind::ManualInput, "✎  Ввести путь вручную", "можно вставить или перетащить папку", {}});
    options.push_back({OptionKind::Quit, "✕  Выход", "", {}});

    int selectedIndex = 0;
    bool manualMode = false;
    std::string manualInput;
    std::string statusMessage = initialError;
    bool statusIsError = !initialError.empty();

    auto draw = [&](bool clearScreen) {
        int w = 0, h = 0;
        terminal.getSize(w, h);
        if (canvas.width != w || canvas.height != h) {
            canvas.resize(w, h);
            clearScreen = true;
        }
        canvas.clear();

        int boxW = std::min(74, std::max(44, w - 4));
        int boxH = static_cast<int>(options.size()) * 2 + 8 + (manualMode ? 3 : 0);
        int x = std::max(0, (w - boxW) / 2);
        int y = std::max(0, (h - boxH) / 2);

        canvas.drawBox(x, y, boxW, boxH, {theme::ACCENT});

        std::string title = "♪  H U S H W A V E";
        canvas.drawText(x + (boxW - utf8::displayWidth(title)) / 2, y + 1, title, {theme::ORANGE, COLOR_DEFAULT, true});

        std::string subtitle = "Выбери папку с музыкой (.mp3 / .flac / .wav)";
        canvas.drawText(x + (boxW - utf8::displayWidth(subtitle)) / 2, y + 2, utf8::truncate(subtitle, boxW - 4), {theme::DIM});
        canvas.fillRect(x + 1, y + 3, boxW - 2, 1, "─", {theme::DIM});

        int rowY = y + 4;
        for (int i = 0; i < static_cast<int>(options.size()); i++) {
            bool isSelected = (!manualMode && i == selectedIndex);
            Style style = isSelected ? Style{theme::SELECTED_FG, theme::ACCENT, true} : Style{};
            if (isSelected) canvas.fillRect(x + 2, rowY, boxW - 4, 1, " ", style);

            std::string num = std::to_string(i + 1) + ". ";
            int textX = x + 3;
            textX += canvas.drawText(textX, rowY, num, isSelected ? style : Style{theme::ORANGE, COLOR_DEFAULT, true});
            canvas.drawText(textX, rowY, utf8::truncate(options[i].label, boxW - 10), style);

            if (!options[i].subtitle.empty()) {
                canvas.drawText(x + 6, rowY + 1, utf8::truncate(options[i].subtitle, boxW - 9), {theme::DIM});
            }
            rowY += 2;
        }

        if (manualMode) {
            canvas.fillRect(x + 2, rowY, boxW - 4, 1, "─", {theme::DIM});
            canvas.drawText(x + 3, rowY + 1, "Путь: ", {theme::ORANGE, COLOR_DEFAULT, true});

            int maxInputW = boxW - 13;
            std::string visibleText = manualInput;
            while (utf8::displayWidth(visibleText) > maxInputW && !visibleText.empty()) {
                size_t p = 0;
                utf8::nextCodepoint(visibleText, p);
                visibleText.erase(0, p);
            }

            int inputX = x + 9;
            inputX += canvas.drawText(inputX, rowY + 1, visibleText, {COLOR_DEFAULT, COLOR_DEFAULT, true});
            canvas.drawText(inputX, rowY + 1, "█", {theme::ACCENT});
        }

        if (!statusMessage.empty()) {
            Style st = statusIsError ? Style{theme::RED, COLOR_DEFAULT, true}
                                     : Style{theme::ORANGE, COLOR_DEFAULT, true};
            canvas.drawText(x + 3, y + boxH - 3, utf8::truncate(statusMessage, boxW - 6), st);
        }

        int hintY = y + boxH - 2;
        int hx = x + 3;
        if (manualMode) {
            hx += canvas.drawText(hx, hintY, "Enter", {theme::ACCENT, COLOR_DEFAULT, true});
            hx += canvas.drawText(hx, hintY, " Открыть   ", {theme::DIM});
            hx += canvas.drawText(hx, hintY, "Esc", {theme::ORANGE, COLOR_DEFAULT, true});
            canvas.drawText(hx, hintY, " Назад к списку", {theme::DIM});
        } else {
            hx += canvas.drawText(hx, hintY, "↑/↓", {theme::ACCENT, COLOR_DEFAULT, true});
            hx += canvas.drawText(hx, hintY, " Выбор  ", {theme::DIM});
            hx += canvas.drawText(hx, hintY, "Enter", {theme::ACCENT, COLOR_DEFAULT, true});
            hx += canvas.drawText(hx, hintY, " Открыть  ", {theme::DIM});
            hx += canvas.drawText(hx, hintY, "1-" + std::to_string(options.size()), {theme::ACCENT, COLOR_DEFAULT, true});
            hx += canvas.drawText(hx, hintY, " Быстро  ", {theme::DIM});
            hx += canvas.drawText(hx, hintY, "q/Esc", {theme::ORANGE, COLOR_DEFAULT, true});
            canvas.drawText(hx, hintY, " Выход", {theme::DIM});
        }

        terminal.writeRaw((clearScreen ? "\x1b[2J" : "") + canvas.renderToAnsi());
    };

    auto tryOpenFolder = [&](const fs::path& folder) -> bool {
        std::error_code dirEc;
        fs::path abs = fs::absolute(folder, dirEc);
        if (!fs::is_directory(abs, dirEc)) {
            statusMessage = "Папка не найдена: " + utf8::fromWide(abs.wstring());
            statusIsError = true;
            return false;
        }

        statusMessage = "Сканирование " + utf8::fromWide(abs.wstring()) + " ...";
        statusIsError = false;
        draw(false);

        if (library.scanFolder(abs)) {
            saveLastFolder(abs);
            return true;
        }

        statusMessage = "В папке нет .mp3 / .flac / .wav файлов";
        statusIsError = true;
        return false;
    };

    draw(true);

    while (!shouldQuit) {
        std::vector<KeyEvent> keys;
        terminal.pollKeys(50, keys);
        if (keys.empty()) continue;

        for (const KeyEvent& key : keys) {
            if (key.ctrl && key.vk == 'C') {
                shouldQuit = true;
                return false;
            }

            if (manualMode) {
                if (key.vk == VK_ESCAPE) {
                    manualMode = false;
                    statusMessage.clear();
                    continue;
                }
                if (key.vk == VK_BACK) {
                    utf8::popBack(manualInput);
                    continue;
                }
                if (key.vk == VK_RETURN) {
                    std::string trimmed = manualInput;
                    while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
                    while (!trimmed.empty() && trimmed.front() == ' ') trimmed.erase(0, 1);
                    if (trimmed.size() >= 2 && trimmed.front() == '"' && trimmed.back() == '"') {
                        trimmed = trimmed.substr(1, trimmed.size() - 2);
                    }
                    if (trimmed.empty()) {
                        statusMessage = "Введи путь к папке";
                        statusIsError = true;
                        continue;
                    }
                    if (tryOpenFolder(fs::path(utf8::toWide(trimmed)))) return true;
                    continue;
                }
                if (key.ch >= 32 && !key.ctrl) {
                    if (key.ch >= 0xD800 && key.ch <= 0xDFFF) continue;
                    manualInput += utf8::encode(key.ch);
                }
                continue;
            }

            char cmd = keyToCommandChar(key);
            if (key.vk == VK_ESCAPE || cmd == 'q') return false;

            int total = static_cast<int>(options.size());
            if (key.vk == VK_UP || cmd == 'k') {
                selectedIndex = (selectedIndex + total - 1) % total;
                statusMessage.clear();
                continue;
            }
            if (key.vk == VK_DOWN || cmd == 'j') {
                selectedIndex = (selectedIndex + 1) % total;
                statusMessage.clear();
                continue;
            }

            int picked = -1;
            if (key.vk == VK_RETURN || cmd == ' ') {
                picked = selectedIndex;
            } else if (cmd >= '1' && cmd <= '9' && (cmd - '1') < total) {
                picked = selectedIndex = cmd - '1';
            }

            if (picked < 0) continue;

            const Option& opt = options[picked];
            if (opt.kind == OptionKind::Quit) return false;

            if (opt.kind == OptionKind::ManualInput) {
                manualMode = true;
                manualInput.clear();
                statusMessage.clear();
                continue;
            }

            if (opt.kind == OptionKind::BrowseDialog) {
                statusMessage = "Выбери папку в открывшемся окне Проводника...";
                statusIsError = false;
                draw(false);

                fs::path chosen = openWindowsFolderDialog();
                if (chosen.empty()) {
                    statusMessage = "Выбор отменён";
                    statusIsError = true;
                    continue;
                }
                if (tryOpenFolder(chosen)) return true;
                continue;
            }

            if (opt.kind == OptionKind::Path) {
                if (tryOpenFolder(opt.path)) return true;
            }
        }

        draw(false);
    }

    return false;
}
