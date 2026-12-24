#pragma once
// The in-game settings menu (Select + the top button): what it offers, and how a change reaches the settings file that
// the launcher reads (graficos.cfg on the console, nfsmw.cfg in the package). Input is in main.cpp, drawing in
// d3d9_gles.cpp (drawSettingsMenu).
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>

namespace settings_menu {

struct Choice { const char* value; const char* label; };
enum Page : int { kMainPage = 0, kAdvancedPage = 1 };
struct Setting {
    const char* key;        // the variable the game reads
    const char* label;
    bool live;              // applies at once; the others when the game is opened again
    int byDefault;          // choice in effect when the variable is not set
    std::vector<Choice> choices;
    Page page = kMainPage;
};

inline const std::vector<Setting>& settings() {
    static const std::vector<Setting> all = {
        {"NFSMW_SHOW_FPS", "Contador de FPS", true, 0, {{"0", "Desligado"}, {"1", "Ligado"}}},
        {"NFSMW_SMOKE_LIGHT", "Fumaça dos pneus", true, 0, {{"0", "Normal"}, {"1", "Reduzida"}}},
        {"NFSMW_FPS", "Limite de FPS", true, 1, {{"0", "Sem limite"}, {"30", "30 FPS"}}},
        {"NFSMW_DISTANT", "Objetos distantes", true, 0, {{"0", "Original"}, {"1", "Menos"}, {"2", "Mínimo"}}},
        {"NFSMW_BUTTON_ICONS", "Ícones dos botões", true, 0, {{"0", "Console"}, {"1", "Xbox"}, {"2", "PlayStation"}, {"3", "Teclado (original)"}}},
        {"NFSMW_PACE", "Ritmo dos quadros", true, 1, {{"0", "Livre"}, {"1", "Junto com a tela"}}},
        {"NFSMW_FSR", "Ampliação da imagem", true, 0, {{"0", "Simples"}, {"1", "FSR 1"}}},
        {"NFSMW_TEXTS", "Textos e legendas", false, 0, {{"pt", "Português"}, {"en", "Inglês (original)"}}},
        {"NFSMW_RENDER", "Resolução", false, 0, {{"1280x720", "1280x720"}, {"960x540", "960x540"}, {"854x480", "854x480"}, {"640x480", "640x480"}}},
        {"NFSMW_GRAPHICS", "Nível gráfico", false, 0, {{"1", "1 (mais leve)"}, {"2", "2"}, {"3", "3"}}},
        {"NFSMW_REFLECTION", "Reflexo no carro e no chão", false, 1, {{"0", "Desligado"}, {"1", "Ligado"}}},
        {"NFSMW_CAR_SHINE", "Brilho da lataria", false, 0, {{"0", "Suave"}, {"1", "Original"}}},
        {"NFSMW_GL_THREAD", "Vídeo em núcleo separado", false, 1, {{"0", "Desligado"}, {"1", "Ligado"}}},
        {"NFSMW_SOUND_PARALLEL", "Som em paralelo", false, 1, {{"0", "Desligado"}, {"1", "Ligado"}}},
        // The game's advanced video screen (graphics_level.h, kAdvancedOptions).
        {"NFSMW_TEXTURE_FILTER", "Filtro de texturas", false, 0, {{"", "Do nível"}, {"0", "Baixo"}, {"1", "Médio"}, {"2", "Alto"}}, kAdvancedPage},
        {"NFSMW_WORLD_DETAIL", "Detalhe do cenário", false, 0, {{"", "Do nível"}, {"0", "Mínimo"}, {"1", "Baixo"}, {"2", "Médio"}, {"3", "Alto"}}, kAdvancedPage},
        {"NFSMW_ROAD_REFLECTION", "Reflexo no asfalto", false, 0, {{"", "Do nível"}, {"0", "Desligado"}, {"1", "Baixo"}, {"2", "Médio"}, {"3", "Alto"}}, kAdvancedPage},
        {"NFSMW_CAR_DETAIL", "Detalhe dos carros", false, 0, {{"", "Do nível"}, {"0", "Baixo"}, {"1", "Alto"}}, kAdvancedPage},
        {"NFSMW_CAR_REFLECTION_DETAIL", "Detalhe do reflexo no carro", false, 0, {{"", "Do nível"}, {"0", "Baixo"}, {"1", "Alto"}}, kAdvancedPage},
        {"NFSMW_CAR_REFLECTION_RATE", "Atualização do reflexo", false, 0, {{"", "Do nível"}, {"0", "Desligado"}, {"1", "Baixa"}, {"2", "Média"}, {"3", "Alta"}}, kAdvancedPage},
        {"NFSMW_RAIN", "Chuva", false, 0, {{"", "Do nível"}, {"0", "Desligada"}, {"1", "Ligada"}}, kAdvancedPage},
        {"NFSMW_MOTION_BLUR", "Desfoque de movimento", false, 0, {{"", "Do nível"}, {"0", "Desligado"}, {"1", "Ligado"}}, kAdvancedPage},
        {"NFSMW_VISUAL_TREATMENT", "Tratamento de cor", false, 0, {{"", "Do nível"}, {"0", "Baixo"}, {"1", "Alto"}}, kAdvancedPage},
    };
    return all;
}
constexpr int kMaxSettings = 24;
enum Row : int { kFpsCounter = 0, kLightSmoke = 1, kFrameCap = 2, kDistantObjects = 3, kButtonIcons = 4, kPace = 5, kUpscale = 6 };   // the live ones (main.cpp applies the cap and the distant objects)

// What a page lists: indices of settings(), and last the way to the other page.
constexpr int kOtherPage = -1;
inline const std::vector<int>& pageRows(int page) {
    static const std::array<std::vector<int>, 2> pages = [] {
        std::array<std::vector<int>, 2> p;
        for (size_t i = 0; i < settings().size(); ++i) p[settings()[i].page].push_back(static_cast<int>(i));
        for (auto& rows : p) rows.push_back(kOtherPage);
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
    }
    bool on(Row r) const { return value[r].load(std::memory_order_relaxed) == 1; }
    bool needsReopening() const {
        for (size_t i = 0; i < settings().size(); ++i) if (!settings()[i].live && value[i] != atStart[i]) return true;
        return false;
    }
};
inline State& state() { static State s; return s; }

inline void moveRow(int d) {
    const int n = static_cast<int>(pageRows(state().page).size());
    state().row = (state().row + d + n) % n;
}
// The setting under the cursor, or kOtherPage.
inline int currentSetting() { return pageRows(state().page)[state().row]; }
// The page opens at its top; back on the main page the cursor returns to the entry that led away.
inline void openPage(int page) {
    const bool back = page == kMainPage && state().page == kAdvancedPage && state().visible;
    state().row = 0;
    state().page = page;
    if (back) state().row = static_cast<int>(pageRows(page).size()) - 1;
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
