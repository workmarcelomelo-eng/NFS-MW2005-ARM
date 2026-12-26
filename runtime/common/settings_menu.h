#pragma once
// The in-game settings menu (Select + the top button): what it offers, and how a change reaches the settings file that
// the launcher reads (graficos.cfg on the console, nfsmw.cfg in the package). Input is in main.cpp, drawing in
// d3d9_gles.cpp (drawSettingsMenu).
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>
#include "picture_look.h"
#include "render_size.h"

namespace settings_menu {

// Who made the port and which version this is: the last line of the menu. "(teste)" goes away when the version is published.
constexpr const char* kPortAuthor = "workmarcelomelo-eng";
constexpr const char* kPortVersion = "1.3 (teste)";

struct Choice { const char* value; const char* label; };
enum Page : int { kMainPage = 0, kAdvancedPage = 1, kPicturePage = 2, kPages = 3 };
struct Setting {
    const char* key;        // the variable the game reads
    const char* label;
    bool live;              // applies at once; the others when the game is opened again
    int byDefault;          // choice in effect when the variable is not set
    std::vector<Choice> choices;
    Page page = kMainPage;
};

// The sizes offered, first the one that fits this console's screen (the launcher finds it) when it is not one of them.
inline std::vector<Choice> resolutions(const char* panel) {
    std::vector<Choice> all = {{"1280x720", "1280x720"}, {"960x540", "960x540"}, {"854x480", "854x480"}, {"640x480", "640x480"}};
    uint32_t w = 0, h = 0;
    if (parseRenderSize(panel, w, h) && std::none_of(all.begin(), all.end(), [&](const Choice& c) { return !std::strcmp(c.value, panel); }))
        all.insert(all.begin(), {panel, panel});
    return all;
}

inline const std::vector<Setting>& settings() {
    static const std::vector<Setting> all = {
        {"NFSMW_SHOW_FPS", "Contador de FPS", true, 0, {{"0", "Desligado"}, {"1", "Ligado"}}},
        {"NFSMW_SMOKE_LIGHT", "Fumaça dos pneus", true, 0, {{"0", "Normal"}, {"1", "Reduzida"}}, kAdvancedPage},
        {"NFSMW_FPS", "Limite de FPS", true, 1, {{"0", "Sem limite"}, {"30", "30 FPS"}}},
        {"NFSMW_DISTANT", "Objetos distantes", true, 0, {{"0", "Original"}, {"1", "Menos"}, {"2", "Mínimo"}}, kAdvancedPage},
        {"NFSMW_BUTTON_ICONS", "Ícones dos botões", true, 0, {{"0", "Console"}, {"1", "Xbox"}, {"2", "PlayStation"}, {"3", "Teclado (original)"}}},
        // The picture's colours and light (picture_look.h).
        {"NFSMW_COLORS", "Paleta de cores", true, 1, {{"0", "Original"}, {"1", "Moderna"}, {"2", "Fria"}, {"3", "Vibrante"}}, kPicturePage},
        {"NFSMW_LIGHTS", "Luzes fortes", true, 1, {{"0", "Original"}, {"1", "Suaves"}, {"2", "Mais suaves"}}, kPicturePage},
        {"NFSMW_TEMPERATURE", "Temperatura", true, 2, {{"-2", "Bem fria"}, {"-1", "Fria"}, {"0", "Normal"}, {"1", "Quente"}, {"2", "Bem quente"}}, kPicturePage},
        {"NFSMW_SATURATION", "Intensidade das cores", true, 2, {{"-2", "-2"}, {"-1", "-1"}, {"0", "Normal"}, {"1", "+1"}, {"2", "+2"}}, kPicturePage},
        {"NFSMW_CONTRAST", "Contraste", true, 2, {{"-2", "-2"}, {"-1", "-1"}, {"0", "Normal"}, {"1", "+1"}, {"2", "+2"}}, kPicturePage},
        {"NFSMW_BRIGHTNESS", "Brilho da imagem", true, 2, {{"-2", "-2"}, {"-1", "-1"}, {"0", "Normal"}, {"1", "+1"}, {"2", "+2"}}, kPicturePage},
        {"NFSMW_CAR_SHADOW_TONE", "Sombra do carro", true, 3, {{"original", "Original do jogo"}, {"0", "Escura"}, {"1", "Mais clara"}, {"2", "Clara"}, {"3", "Bem clara"}}, kPicturePage},   // car_shadow.h
        {"NFSMW_ANTIALIAS", "Suavização de serrilhado", true, 0, {{"0", "Desligada"}, {"2", "2x"}, {"4", "4x"}}},   // scene_msaa in d3d9_gles.cpp
        {"NFSMW_DYNAMIC_RES", "Resolução automática", true, 1, {{"0", "Desligada"}, {"1", "Ligada"}}},   // scene_scale.h
        {"NFSMW_DYNAMIC_RES_MIN", "Resolução mínima", true, 4, {{"95", "95%"}, {"90", "90%"}, {"85", "85%"}, {"80", "80%"}, {"75", "75%"}, {"70", "70%"}, {"65", "65%"}, {"60", "60%"}, {"55", "55%"}, {"50", "50%"}}},
        {"NFSMW_EDGE_BLUR", "Desfoque de velocidade", true, 1, {{"0", "Desligado"}, {"1", "Normal"}, {"2", "Forte"}}},   // picture_look.h
        {"NFSMW_ROAD_FILTER", "Nitidez do asfalto", true, 2, {{"0", "Original"}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}}},   // road_texture.h
        {"NFSMW_CAR_SHINE", "Brilho da lataria", false, 0, {{"0", "Suave"}, {"1", "Original"}}, kPicturePage},
        {"NFSMW_TEXTS", "Textos e legendas", false, 0, {{"pt", "Português"}, {"en", "Inglês (original)"}}},
        {"NFSMW_RENDER", "Resolução", false, 0, resolutions(std::getenv("NFSMW_PANEL_RENDER"))},
        {"NFSMW_GRAPHICS", "Nível gráfico", false, 0, {{"1", "1 (mais leve)"}, {"2", "2"}, {"3", "3"}}},
        {"NFSMW_REFLECTION", "Reflexo no carro e no chão", false, 1, {{"0", "Desligado"}, {"1", "Ligado"}, {"2", "Desligado (original)"}}, kAdvancedPage},
        // The game's advanced video screen (graphics_level.h, kAdvancedOptions), less what only the file has: fine tuning of
        // the reflection, motion blur (costs 10% of the frames), and the visual treatment, whose low end undoes the colours page.
        {"NFSMW_TEXTURE_FILTER", "Filtro de texturas", false, 0, {{"", "Do nível"}, {"0", "Baixo"}, {"1", "Médio"}, {"2", "Alto"}}, kAdvancedPage},
        {"NFSMW_WORLD_DETAIL", "Detalhe do cenário", false, 0, {{"", "Do nível"}, {"0", "Mínimo"}, {"1", "Baixo"}, {"2", "Médio"}, {"3", "Alto"}}, kAdvancedPage},
        {"NFSMW_ROAD_REFLECTION", "Reflexo no asfalto", false, 0, {{"", "Do nível"}, {"0", "Desligado"}, {"1", "Baixo"}, {"2", "Médio"}, {"3", "Alto"}}, kAdvancedPage},
        {"NFSMW_CAR_DETAIL", "Detalhe dos carros", false, 0, {{"", "Do nível"}, {"0", "Baixo"}, {"1", "Alto"}}, kAdvancedPage},
        {"NFSMW_RAIN", "Chuva", false, 0, {{"", "Do nível"}, {"0", "Desligada"}, {"1", "Ligada"}}, kAdvancedPage},
    };
    return all;
}
constexpr int kMaxSettings = 32;
enum Row : int { kFpsCounter = 0, kLightSmoke = 1, kFrameCap = 2, kDistantObjects = 3, kButtonIcons = 4,
                 kColors = 5, kLights = 6, kTemperature = 7, kSaturation = 8, kContrast = 9, kBrightness = 10, kCarShadow = 11, kAntialias = 12, kDynamicRes = 13, kDynamicResMin = 14, kEdgeBlur = 15, kRoadFilter = 16 };   // the live ones (main.cpp applies the cap and the distant objects)

// A yes-or-no setting that only the file has: one value was right for everybody, so it is not on the menu.
inline bool fileSetting(const char* key, bool byDefault) {
    const char* e = std::getenv(key);
    return e && *e ? *e == '1' : byDefault;
}

// What a page lists: indices of settings(), and last the ways to other pages (the main page to each, each to the main page).
constexpr int linkTo(int page) { return -1 - page; }
constexpr bool isLink(int row) { return row < 0; }
constexpr int linkedPage(int row) { return -1 - row; }
inline const std::vector<int>& pageRows(int page) {
    static const std::array<std::vector<int>, kPages> pages = [] {
        std::array<std::vector<int>, kPages> p;
        for (size_t i = 0; i < settings().size(); ++i) p[settings()[i].page].push_back(static_cast<int>(i));
        p[kMainPage].push_back(linkTo(kPicturePage));
        p[kMainPage].push_back(linkTo(kAdvancedPage));
        for (int i = 1; i < kPages; ++i) p[i].push_back(linkTo(kMainPage));
        return p;
    }();
    return pages[page];
}

// Frames per second of a choice of the frame cap (0 = no cap).
inline unsigned framesPerSecond(const Setting& s, int index) {
    return index < 0 ? 0u : static_cast<unsigned>(std::atoi(s.choices[index].value));
}

// "Objetos distantes": the game's minimum size on screen for a scenery object, in sixteenths (x1, x1.5, x2).
inline unsigned sceneryScale(int index) { return index == 1 ? 24u : index == 2 ? 32u : 16u; }

// "Sombra do carro": the tone for car_shadow_tone; -1 = the shadow as the game draws it, without car_shadow.h.
inline int carShadowTone(int index) { return (index < 0 ? settings()[kCarShadow].byDefault : index) - 1; }

// The choice a value stands for; -1 when the menu does not offer it (set by hand in the file).
inline int choiceIndex(const Setting& s, const char* value) {
    if (!value || !*value) return s.byDefault;
    for (size_t i = 0; i < s.choices.size(); ++i) if (!std::strcmp(s.choices[i].value, value)) return static_cast<int>(i);
    return -1;
}
inline int stepChoice(const Setting& s, int index, int direction) {
    const int n = static_cast<int>(s.choices.size());
    return index < 0 ? 0 : (index + direction + n) % n;
}

// The settings file with the setting's line(s) changed and everything else as it was; appended when it has none.
inline std::string withSetting(const std::string& text, const Setting& s, const std::string& value) {
    std::string out;
    bool found = false;
    for (size_t pos = 0; pos < text.size();) {
        const size_t nl = text.find('\n', pos);
        const size_t next = nl == std::string::npos ? text.size() : nl + 1;
        std::string line = text.substr(pos, next - pos);
        const std::string start = std::string(s.key) + "=";
        if (!line.compare(0, start.size(), start)) {
            const size_t ending = line.find_first_of("\r\n");
            line = start + value + (ending == std::string::npos ? "" : line.substr(ending));
            found = true;
        }
        out += line;
        pos = next;
    }
    if (found) return out;
    if (!out.empty() && out.back() != '\n') out += '\n';
    return out + s.key + "=" + value + "\n";
}

// Writes a new file and puts it in the place of the old one, so a power cut never leaves half a file.
inline bool saveSetting(const std::string& path, const Setting& s, const std::string& value) {
    std::FILE* in = std::fopen(path.c_str(), "rb");
    if (!in) return false;
    std::string text;
    char buf[1024];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, in)) > 0;) text.append(buf, n);
    const bool readOk = !std::ferror(in);
    std::fclose(in);
    if (!readOk) return false;
    text = withSetting(text, s, value);
    const std::string fresh = path + ".novo";
    std::FILE* out = std::fopen(fresh.c_str(), "wb");
    if (!out) return false;
    bool ok = std::fwrite(text.data(), 1, text.size(), out) == text.size();
    ok = std::fflush(out) == 0 && fsync(fileno(out)) == 0 && ok;
    ok = std::fclose(out) == 0 && ok;
    if (ok) ok = std::rename(fresh.c_str(), path.c_str()) == 0;
    if (!ok) std::remove(fresh.c_str());
    return ok;
}

// NFSMW_SETTINGS_FILE, else the launcher's settings file next to the game data folder.
inline std::string settingsFile(const std::string& gameDir) {
    if (const char* e = std::getenv("NFSMW_SETTINGS_FILE")) return e;
    for (const char* name : {"graficos.cfg", "nfsmw.cfg"}) {
        const std::string path = gameDir + "/../" + name;
        if (access(path.c_str(), F_OK) == 0) return path;
    }
    return "";
}

// Shared by the input (writes) and the drawing (reads). Values follow settings().
struct State {
    std::atomic<bool> visible{false};
    std::atomic<bool> saveFailed{false};
    std::atomic<int> page{kMainPage}, row{0};   // row: position in pageRows(page)
    std::array<std::atomic<int>, kMaxSettings> value{};
    std::array<int, kMaxSettings> atStart{};
    State() {
        for (size_t i = 0; i < settings().size() && i < value.size(); ++i) {
            const Setting& s = settings()[i];
            const char* e = std::getenv(s.key);
            atStart[i] = choiceIndex(s, e);
            value[i] = atStart[i];
        }
        visible = std::getenv("NFSMW_MENU_SHOW") != nullptr;   // pictures of the menu, with NFSMW_DIAG_FRAMES
    }
    bool on(Row r) const { return value[r].load(std::memory_order_relaxed) == 1; }
    bool needsReopening() const {
        for (size_t i = 0; i < settings().size(); ++i) if (!settings()[i].live && value[i] != atStart[i]) return true;
        return false;
    }
};
inline State& state() { static State s; return s; }

// Samples per pixel of the 3D scene: 0 (off), 2 or 4.
inline int antialiasSamples() {
    const int v = state().value[kAntialias].load(std::memory_order_relaxed);
    return std::atoi(settings()[kAntialias].choices[v < 0 ? settings()[kAntialias].byDefault : v].value);
}

// How much smaller the 3D scene may get, in percent of each side (scene_scale.h): 0 with the option off.
inline int largestSceneCut() {
    if (!state().on(kDynamicRes)) return 0;
    const int v = state().value[kDynamicResMin].load(std::memory_order_relaxed);
    return 100 - std::atoi(settings()[kDynamicResMin].choices[v < 0 ? settings()[kDynamicResMin].byDefault : v].value);
}

// "Nitidez do asfalto": samples along the slant for the ground's textures (1 = the plain filter).
inline int roadFilter() {
    const int v = state().value[kRoadFilter].load(std::memory_order_relaxed);
    return std::max(1, std::atoi(settings()[kRoadFilter].choices[v < 0 ? settings()[kRoadFilter].byDefault : v].value));
}

// What the "Cores e iluminação" page asks of the picture. A value the menu does not offer counts as the default.
inline picture_look::Values pictureLook() {
    const auto choice = [](Row r) { const int v = state().value[r].load(std::memory_order_relaxed); return v < 0 ? settings()[r].byDefault : v; };
    return picture_look::values(choice(kColors), choice(kLights), choice(kTemperature) - 2, choice(kSaturation) - 2,
                                choice(kContrast) - 2, choice(kBrightness) - 2);
}

inline void moveRow(int d) {
    const int n = static_cast<int>(pageRows(state().page).size());
    state().row = (state().row + d + n) % n;
}
// The setting under the cursor, or a link to a page.
inline int currentSetting() { return pageRows(state().page)[state().row]; }
// The page opens at its top; back on the main page the cursor returns to the entry that led away.
inline void openPage(int page) {
    const int from = page == kMainPage && state().visible ? state().page.load() : kMainPage;
    state().row = 0;
    state().page = page;
    const auto& rows = pageRows(page);
    if (from != kMainPage) state().row = static_cast<int>(std::find(rows.begin(), rows.end(), linkTo(from)) - rows.begin());
}
inline void change(int index, int direction, const std::string& file) {
    const Setting& s = settings()[index];
    const int to = stepChoice(s, state().value[index], direction);
    state().value[index] = to;
    const bool saved = saveSetting(file, s, s.choices[to].value);
    state().saveFailed = !saved;
    std::printf("[NFSMW] Setting %s=%s %s\n", s.key, s.choices[to].value, saved ? "saved" : "NOT saved");
}

// The overlay font has only ASCII: an accented letter is drawn as the letter plus a mark.
struct Glyph { char letter, mark; };
inline bool nextGlyph(const char*& p, Glyph& g) {
    const unsigned char c = static_cast<unsigned char>(*p);
    if (!c) return false;
    ++p;
    if (c < 128) { g = {static_cast<char>(c), 0}; return true; }
    g = {'?', 0};
    if (c != 0xC3 || !*p) return true;
    switch (static_cast<unsigned char>(*p++)) {
        case 0xA1: g = {'a', '\''}; break;  case 0xA2: g = {'a', '^'}; break;  case 0xA3: g = {'a', '~'}; break;
        case 0xA7: g = {'c', ','}; break;   case 0xA9: g = {'e', '\''}; break; case 0xAA: g = {'e', '^'}; break;
        case 0xAD: g = {'i', '\''}; break;  case 0xB3: g = {'o', '\''}; break; case 0xB4: g = {'o', '^'}; break;
        case 0xB5: g = {'o', '~'}; break;   case 0xBA: g = {'u', '\''}; break;
        case 0x83: g = {'A', '~'}; break;   case 0x87: g = {'C', ','}; break;   case 0x8D: g = {'I', '\''}; break;
        case 0x95: g = {'O', '~'}; break;
        default: break;
    }
    return true;
}

}  // namespace settings_menu
