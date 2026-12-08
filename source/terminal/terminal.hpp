#pragma once

#include <string>
#include <vector>

struct KeyEvent {
    unsigned short vk = 0;
    wchar_t ch = 0;
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
};

// Возвращает символ команды независимо от раскладки (работает и на русской).
char keyToCommandChar(const KeyEvent& key);

// Обёртка над консолью Windows: переключение в альтернативный экран, ввод клавиш, вывод.
class Terminal {
public:
    bool init();
    void restore();

    void getSize(int& width, int& height) const;
    void writeRaw(const std::string& data) const;
    void pollKeys(int timeoutMs, std::vector<KeyEvent>& outKeys) const;

    // Показать сообщение об ошибке в обычной консоли и дождаться Enter.
    static void showFatalMessage(const std::wstring& message);

private:
    void* inputHandle = nullptr;
    void* outputHandle = nullptr;
    unsigned long oldInputMode = 0;
    unsigned long oldOutputMode = 0;
    unsigned int oldCodePage = 0;
    bool isActive = false;
};
