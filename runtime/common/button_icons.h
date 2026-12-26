#pragma once
// Button icons in place of the keyboard keys the game draws (it is the PC version: Enter, Esc, 1, 2, 3, 4...).
// The game's files stay as they are: a key image is recognised by its content when the game uploads it (bridge), and
// the renderer binds our picture instead when it is drawn (d3d9_gles.cpp, applyTextures). Which button stands for a key
// follows runtime/sdl_gamepad.h; tests/runtime/test_button_icons.cpp holds the two together.
#include "button_icon_art.h"
#include <cstddef>
#include <string>
#include <vector>

namespace button_icons {

enum Key : int { kNoKey = 0, kKeyEnter, kKeyEsc, kKeyEscFrench, kKey1, kKey2, kKey3, kKey4, kKeyM, kKeyQ, kKeyT,
                 kKeys90, kKeysUpDown, kKeysLeftRight, kKeyCount };
enum Style : int { kConsole = 0, kXbox = 1, kPlayStation = 2, kKeyboard = 3 };   // choices of NFSMW_BUTTON_ICONS

inline bool wide(Key key) { return key >= kKeys90; }
constexpr int kIconH = 64;                                   // twice the game's image: 64x64, or 128x64 for two keys
inline int iconWidth(Key key) { return wide(key) ? 128 : 64; }

// The key a DXT3 image shows: by its first level, byte for byte (64-bit FNV-1a). Any other image is kNoKey.
inline Key identify(uint32_t width, uint32_t height, const uint8_t* data, size_t size) {
    if (height != 32 || (width != 32 && width != 64) || size != size_t(width) * height) return kNoKey;
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < size; ++i) h = (h ^ data[i]) * 0x100000001b3ull;
    switch (h) {
    case 0xe45ccf13d34d96deull: return kKeyEnter;
    case 0xa8985579557f6fceull: return kKeyEsc;
    case 0xd9a9203a73e8ff2cull: return kKeyEscFrench;
    case 0x9db9f3efbf51fb80ull: return kKey1;
    case 0x3dd0f66ea91ce986ull: return kKey2;
    case 0xb41d27c27fa51b81ull: return kKey3;
    case 0x6a602506f75c7bf3ull: return kKey4;
    case 0x6849190ed3a9d6a0ull: return kKeyM;
    case 0xc4b387917c32495bull: return kKeyQ;
    case 0x71788e3a1167ddecull: return kKeyT;
    case 0xda3d2a2009bf6850ull: return kKeys90;
    case 0x8845c43755853eb1ull: return kKeysUpDown;
    case 0xaed0ac87591597d1ull: return kKeysLeftRight;
    default: return kNoKey;
    }
}

struct Icon { int art[2] = {-1, -1}; };   // art[0] < 0: no button for the key here, the game's image stays

// driving, paused: guestDrivingControls and guestPauseOpen, which choose the pad's layout.
inline Icon iconFor(Key key, Style style, bool driving, bool paused) {
    auto pick = [&](int console, int xbox, int playStation) {
        Icon i; i.art[0] = style == kXbox ? xbox : style == kPlayStation ? playStation : console; return i;
    };
    if (style == kKeyboard || key == kNoKey) return {};
    if (driving && !paused) {
        switch (key) {
        case kKeyEnter: return pick(kDpadUp, kDpadUp, kDpadUp);
        case kKeyEsc: case kKeyEscFrench: return pick(kStart, kStart, kStart);
        case kKeyM: return pick(kDpadLeft, kDpadLeft, kDpadLeft);
        default: return {};
        }
    }
    switch (key) {
    case kKeyEnter: return pick(kB, kA, kCross);
    case kKeyEsc: case kKeyEscFrench: return pick(kA, kB, kCircle);
    case kKey1: return pick(kX, kY, kTriangle);
    case kKey2: return pick(kY, kX, kSquare);
    case kKey3: return pick(kR1, kRB, kR1);
    case kKey4: return driving ? Icon{} : pick(kStart, kStart, kStart);   // in the pause menu Start resumes
    case kKeyM: return pick(kL1, kLB, kL1);
    case kKeyT: return pick(kL3, kLS, kL3);
    case kKeyQ: return pick(kSelectStart, kSelectStart, kSelectStart);    // the shortcut that leaves the game
    case kKeys90: { Icon i = pick(kL2, kLT, kL2); i.art[1] = style == kXbox ? kRT : kR2; return i; }
    case kKeysUpDown: return pick(kDpadUpDown, kDpadUpDown, kDpadUpDown);
    case kKeysLeftRight: return pick(kDpadLeftRight, kDpadLeftRight, kDpadLeftRight);
    default: return {};
    }
}

// The usual colours of the face buttons in the Xbox and PlayStation sets; the rest is white, as the game's keys.
inline const uint8_t* tint(int art, Style style) {
    static const uint8_t white[3] = {255, 255, 255}, green[3] = {110, 220, 80}, red[3] = {255, 95, 85}, blue[3] = {90, 165, 255},
                         yellow[3] = {255, 205, 60}, cross[3] = {135, 175, 255}, circle[3] = {255, 110, 110},
                         square[3] = {240, 140, 215}, triangle[3] = {90, 220, 180};
    switch (art) {
    case kCross: return cross;   case kCircle: return circle;   case kSquare: return square;   case kTriangle: return triangle;
    default: break;
    }
    if (style != kXbox) return white;
    return art == kA ? green : art == kB ? red : art == kX ? blue : art == kY ? yellow : white;
}

// RGBA8, iconWidth(key) x kIconH, each cell over the key it replaces; empty when the game's image stays.
inline std::vector<uint8_t> compose(Key key, Style style, bool driving, bool paused) {
    const Icon icon = iconFor(key, style, driving, paused);
    if (icon.art[0] < 0) return {};
    const int width = iconWidth(key), top = 14;
    std::vector<uint8_t> out(size_t(width) * kIconH * 4);
    auto put = [&](int art, int left) {
        const uint8_t* color = tint(art, style);
        for (int y = 0; y < kCellH; ++y)
            for (int x = 0; x < kCellW; ++x) {
                const uint8_t t = kArt[art][y * kCellW + x];
                uint8_t* p = &out[(size_t(top + y) * width + left + x) * 4];
                for (int c = 0; c < 3; ++c) p[c] = static_cast<uint8_t>(color[c] * (t >> 4) / 15);
                p[3] = static_cast<uint8_t>((t & 15) * 17);
            }
    };
    // Where the game's image has its key, or the first of its two keys 44 texels apart.
    const int first = key == kKeysLeftRight ? 2 : wide(key) ? 40 : 12;
    if (icon.art[1] >= 0) { put(icon.art[0], first); put(icon.art[1], first + 44); }
    else put(icon.art[0], wide(key) ? first + 22 : first);
    return out;
}

// Names of the face buttons for the port's own texts (menu footer, virtual keyboard), by position.
enum Position : int { kBottom = 0, kRight, kLeft, kTop };
inline const char* name(Position p, Style style) {
    static const char* const names[3][4] = {{"B", "A", "Y", "X"}, {"A", "B", "X", "Y"}, {"X", "O", "Quadrado", "Triângulo"}};
    return names[style == kXbox || style == kPlayStation ? style : kConsole][p];
}

// The title screen asks for a mouse click ("CLICK to continue"): the same line with the accept button. A text that is not
// the game's own (a mod, another translation) stays. Bytes in the encoding of the game's language files.
inline std::string titlePrompt(const std::string& original, Style style) {
    static const char* const lines[][3] = {   // original, before the button, after it
        {"CLICK to continue", "Press ", " to continue"},
        {"CLIQUE para continuar", "Aperte ", " para continuar"},   // text/pt_br.txt
        {"Haz CLICK para continuar", "Pulsa ", " para continuar"},
        {"CLIQUER pour continuer", "Appuyez sur ", " pour continuer"},
        {"KLICKEN zum Fortfahren", "", " dr\xfc" "cken zum Fortfahren"},
        {"Fai click per continuare", "Premi ", " per continuare"},
        {"KLIKNIJ, aby kontynuowa\x82", "", ", aby kontynuowa\x82"},
        {"KLICKA f\xf6r att forts\xe4tta", "Tryck ", " f\xf6r att forts\xe4tta"},
        {"Jatka painamalla jotain n\xe4pp\xe4int\xe4", "Jatka painamalla ", ""},
    };
    if (style != kKeyboard)
        for (const auto& l : lines) if (original == l[0]) return std::string(l[1]) + name(kBottom, style) + l[2];
    return original;
}

// The line under it: who made the port. '^' starts a new line in the game's texts.
inline std::string titleSigned(const std::string& prompt, const char* author) {
    std::string line = author;
    for (char& c : line) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return prompt + "^BY " + line;
}

}  // namespace button_icons
