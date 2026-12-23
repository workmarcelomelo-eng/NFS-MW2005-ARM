#pragma once
#include <cstdint>

// The keys' names on the game's controls screen, by DirectInput code. That screen drops accented letters: ASCII only.
// nullptr: a key without a name.
inline const char* key_name(uint32_t dik, bool portuguese) {
    static const char* const same[] = {nullptr, "Esc", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=",
        "Backspace", "Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]", "Enter", nullptr, "A", "S", "D",
        "F", "G", "H", "J", "K", "L", ";", "'", "`", nullptr, "\\", "Z", "X", "C", "V", "B", "N", "M", ",", ".", "/",
        nullptr, "* (num)", nullptr, nullptr, "Caps Lock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10",
        "Num Lock", "Scroll Lock", "7 (num)", "8 (num)", "9 (num)", "- (num)", "4 (num)", "5 (num)", "6 (num)",
        "+ (num)", "1 (num)", "2 (num)", "3 (num)", "0 (num)", ". (num)"};
    if (dik < sizeof same / sizeof same[0] && same[dik]) return same[dik];
    switch (dik) {
    case 0x1d: return portuguese ? "Ctrl esq." : "Left Ctrl";
    case 0x2a: return portuguese ? "Shift esq." : "Left Shift";
    case 0x36: return portuguese ? "Shift dir." : "Right Shift";
    case 0x38: return portuguese ? "Alt esq." : "Left Alt";
    case 0x39: return portuguese ? "Barra esp." : "Space";
    case 0x57: return "F11";
    case 0x58: return "F12";
    case 0x9c: return "Enter (num)";
    case 0x9d: return portuguese ? "Ctrl dir." : "Right Ctrl";
    case 0xb5: return "/ (num)";
    case 0xb8: return portuguese ? "Alt dir." : "Right Alt";
    case 0xc5: return portuguese ? "Pausa" : "Pause";
    case 0xc7: return "Home";
    case 0xc8: return portuguese ? "Cima" : "Up";
    case 0xc9: return "Page Up";
    case 0xcb: return portuguese ? "Esquerda" : "Left";
    case 0xcd: return portuguese ? "Direita" : "Right";
    case 0xcf: return "End";
    case 0xd0: return portuguese ? "Baixo" : "Down";
    case 0xd1: return "Page Down";
    case 0xd2: return "Insert";
    case 0xd3: return "Delete";
    }
    return nullptr;
}
