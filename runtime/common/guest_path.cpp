#include "guest_path.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string lower_ascii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Splits on '/' or '\\', drops a leading drive letter ("C:"), empty and "." parts. Returns false on "..".
bool split_guest(const std::string& guest, std::vector<std::string>& parts) {
    std::string s = guest;
    if (s.size() >= 2 && std::isalpha(static_cast<unsigned char>(s[0])) && s[1] == ':') s.erase(0, 2);
    std::string cur;
    auto flush = [&]() -> bool {
        if (cur.empty() || cur == ".") {
            cur.clear();
            return true;
        }
        if (cur == "..") return false;
        parts.push_back(cur);
        cur.clear();
        return true;
    };
    for (char c : s) {
        if (c == '/' || c == '\\') {
            if (!flush()) return false;
        } else {
            cur.push_back(c);
        }
    }
    return flush();
}

// Finds the entry in dir whose name equals want ignoring ASCII case. Exact match wins.
std::optional<fs::path> find_entry(const fs::path& dir, const std::string& want) {
    const fs::path exact = dir / want;
    std::error_code ec;
    if (fs::exists(exact, ec)) return exact;

    const std::string wanted = lower_ascii(want);
    fs::directory_iterator it(dir, ec);
    if (ec) return std::nullopt;
    for (const fs::directory_entry& e : it) {
        if (lower_ascii(e.path().filename().string()) == wanted) return e.path();
    }
    return std::nullopt;
}

}  // namespace

std::optional<std::string> resolve_guest_path(const std::string& root, const std::string& guest_path) {
    std::vector<std::string> parts;
    if (!split_guest(guest_path, parts)) {
        std::fprintf(stderr, "[guest-path] rejected '%s' (parent reference)\n", guest_path.c_str());
        return std::nullopt;
    }

    fs::path cur = root;
    for (const std::string& part : parts) {
        std::optional<fs::path> next = find_entry(cur, part);
        if (!next) {
            std::fprintf(stderr, "[guest-path] missing '%s' (under %s)\n", guest_path.c_str(), root.c_str());
            return std::nullopt;
        }
        cur = *next;
    }

    std::error_code ec;
    if (!fs::exists(cur, ec)) {
        std::fprintf(stderr, "[guest-path] missing '%s' (under %s)\n", guest_path.c_str(), root.c_str());
        return std::nullopt;
    }
    return cur.string();
}
