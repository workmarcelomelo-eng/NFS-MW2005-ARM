#pragma once
// Where each file of the game is on the card, by its lower-case path inside the game folder. The game asks for names in
// any case, and finding one means listing every folder on the way: 15-20 ms on the console's exFAT card with the game
// stopped, each time a new car's file is first opened during a race. fill() reads the folders once, at the start.
//
// Only what exists is kept, so creating files cannot make an entry wrong; deleting or moving one must call forget().
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

class PathIndex {
    std::mutex m_;
    std::unordered_map<std::string, std::filesystem::path> paths_;
public:
    static std::string lowerCase(std::string s) {
        for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        return s;
    }
    std::optional<std::filesystem::path> find(const std::string& lowerRelative) {
        std::lock_guard<std::mutex> l(m_);
        const auto at = paths_.find(lowerRelative);
        if (at == paths_.end()) return std::nullopt;
        return at->second;
    }
    void add(const std::string& lowerRelative, const std::filesystem::path& real) {
        std::lock_guard<std::mutex> l(m_);
        paths_.emplace(lowerRelative, real);
    }
    // The path itself and everything inside it.
    void forget(const std::filesystem::path& real) {
        const std::string name = real.string(), inside = name + "/";
        std::lock_guard<std::mutex> l(m_);
        for (auto at = paths_.begin(); at != paths_.end();) {
            const std::string& p = at->second.native();
            if (p == name || p.compare(0, inside.size(), inside) == 0) at = paths_.erase(at);
            else ++at;
        }
    }
    size_t size() { std::lock_guard<std::mutex> l(m_); return paths_.size(); }
    // Every file and folder below `root`, except the folder where the game writes (`skip`, lower case) and symbolic links,
    // which are left to the caller's own search. Of two names that differ only in case the first listed wins, as there.
    void fill(const std::filesystem::path& root, const std::string& skip) {
        std::error_code e;
        const auto real = std::filesystem::weakly_canonical(root, e);
        if (!e) walk(real, "", skip);
    }
private:
    void walk(const std::filesystem::path& folder, const std::string& prefix, const std::string& skip) {
        std::error_code e;
        for (std::filesystem::directory_iterator it(folder, e), end; !e && it != end; it.increment(e)) {
            const std::string key = prefix + lowerCase(it->path().filename().string());
            std::error_code ignored;
            if (key == skip || it->is_symlink(ignored) || find(key)) continue;
            it->file_size(ignored);   // the file's own record too: the first open then finds it in memory
            add(key, it->path());
            if (it->is_directory(ignored)) walk(it->path(), key + "/", skip);
        }
    }
};
