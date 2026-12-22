// Mod folders, load order, mods.settings and the build stamp.
//
// Load order: as the game reads Mods\ and mods.settings (see mod_order and parse_mods_settings).
#include <windows.h>

#include "itemxl.hpp"

#include <algorithm>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

namespace itemxl {

static std::string u8(const fs::path& p) { return p.u8string(); }

std::vector<std::string> list_dirs(const std::string& dir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto it = fs::directory_iterator(fs::u8path(dir), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code entry;
        if (it->is_directory(entry)) out.push_back(u8(it->path().filename()));
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool order_after(std::vector<std::string>& order, const std::map<std::string, std::set<std::string>>& after) {
    // a mod moves again only when one it names has moved past it, so without a contradiction this many moves are enough
    const size_t limit = after.size() * (after.size() + 1) / 2;
    std::vector<std::string> names;
    for (auto& m : order) names.push_back(lower(m));
    for (size_t moves = 0; moves <= limit; moves++) {
        bool moved = false;
        for (size_t i = 0; i < order.size() && !moved; i++) {
            auto it = after.find(order[i]);
            if (it == after.end()) continue;
            size_t last = i;
            for (size_t j = i + 1; j < order.size(); j++)
                if (it->second.count(names[j])) last = j;
            if (last == i) continue;
            std::rotate(order.begin() + i, order.begin() + i + 1, order.begin() + last + 1);
            std::rotate(names.begin() + i, names.begin() + i + 1, names.begin() + last + 1);
            moved = true;
        }
        if (!moved) return true;
    }
    return false;
}

std::string own_binary_stamp() {
    HMODULE h = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&own_binary_stamp), &h))
        return "";
    wchar_t path[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(h, path, MAX_PATH * 4);
    if (!n || n >= MAX_PATH * 4) return "";
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a)) return "";
    return std::to_string(((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow) + " " +
           std::to_string(((uint64_t)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime);
}

std::vector<Found> scan_files(const std::string& dir, const char* ext, bool recursive) {
    std::vector<Found> out;
    std::error_code ec;
    const bool bundles = !std::strcmp(ext, ".bundle");
    auto take = [&](const fs::directory_entry& e) {
        if (!e.is_regular_file(ec)) return;
        if (*ext && !ends_with(lower(u8(e.path().filename())), ext)) return;
        Found f;
        f.path = u8(e.path());
        f.size = e.file_size(ec);
        f.time = (long long)e.last_write_time(ec).time_since_epoch().count();
        out.push_back(std::move(f));
    };
    if (recursive) {
        for (auto it = fs::recursive_directory_iterator(fs::u8path(dir), ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            take(*it);
            // the game's scripts are most of its folders, and no bundle is there
            if (bundles && lower(u8(it->path().filename())) == "scripts") it.disable_recursion_pending();
        }
    } else {
        for (auto it = fs::directory_iterator(fs::u8path(dir), ec);
             !ec && it != fs::directory_iterator(); it.increment(ec)) take(*it);
    }
    std::sort(out.begin(), out.end(), [](const Found& a, const Found& b) { return a.path < b.path; });
    return out;
}

// mods.settings as the game reads it. The rules come from Smooth UI Remastered's merger
// (https://github.com/exscape/SmoothUIRemastered, MIT), used with its author's permission:
// - a line starting with [ starts a section, named by the text up to ]; a line key=value sets a key in the section
//   above it. Only Enabled and Priority, spelled so, count. A section that appears twice keeps its first values.
// - Enabled: "true..." enables, "fals..." disables (any case), else a number disables it if it is 0; no key or no
//   number: enabled. Priority: an optional sign and digits (5abc is 5); none, a negative number or one past
//   2147483647: no priority.
// - the game stops reading at a header without ] or whose name is empty or has a space or a non-ASCII character,
//   at a line starting with =, and at any text before the first header. The sections below are ignored and noted.
static std::string skip_start(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && (unsigned char)s[i] <= 0x20) i++;
    return s.substr(i);
}
static bool number_of(const std::string& value, long long& out) {
    std::string v = skip_start(value);
    size_t i = 0;
    bool neg = false;
    if (i < v.size() && (v[i] == '+' || v[i] == '-')) neg = v[i++] == '-';
    size_t d = i;
    long long n = 0;
    for (; i < v.size() && v[i] >= '0' && v[i] <= '9'; i++)
        if (n < 10000000000LL) n = n * 10 + (v[i] - '0');   // past the limit it stays past it
    if (i == d) return false;
    out = neg ? -n : n;
    return true;
}
static bool means_enabled(const std::string* value) {
    if (!value) return true;
    std::string v = skip_start(*value);
    std::string start = lower(v.substr(0, 4));
    if (start == "true") return true;
    if (start == "fals") return false;
    long long n;
    return !number_of(v, n) || n != 0;
}
static long priority_of(const std::string* value) {
    long long n;
    if (!value || !number_of(*value, n) || n < 0 || n > 2147483647LL) return -1;
    return (long)n;
}

// UTF-16 with a byte order mark becomes UTF-8; UTF-8 (with or without one) stays.
static std::string settings_text(const Bytes& b) {
    if (b.size() >= 2 && ((b[0] == 0xFF && b[1] == 0xFE) || (b[0] == 0xFE && b[1] == 0xFF))) {
        bool le = b[0] == 0xFF;
        std::wstring w;
        for (size_t i = 2; i + 1 < b.size(); i += 2)
            w.push_back(le ? (wchar_t)(b[i] | (b[i + 1] << 8)) : (wchar_t)((b[i] << 8) | b[i + 1]));
        return to_utf8(w);
    }
    std::string s(b.begin(), b.end());
    return starts_with(s, "\xEF\xBB\xBF") ? s.substr(3) : s;
}

ModSettings parse_mods_settings(const std::string& file_text) {
    ModSettings ms;
    std::map<std::string, std::map<std::string, std::string>> merged;   // lower-case name: {key: its first value}
    std::istringstream in(file_text);
    std::string line, section;
    bool have = false;
    int n = 0;
    while (std::getline(in, line)) {
        n++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string text = skip_start(line);
        bool stop = false;
        if (!text.empty() && text[0] == '[') {
            size_t close = text.find(']');
            std::string name = close == std::string::npos ? "" : text.substr(1, close - 1);
            for (unsigned char c : name) stop |= c <= 0x20 || c >= 0x80;
            stop |= name.empty();
            if (!stop) { section = lower(name); have = true; merged[section]; continue; }
        } else if (!text.empty() && (text[0] == '=' || !have)) {
            stop = true;
        }
        if (stop) {
            ms.notes.push_back("mods.settings: the game stops reading at line " + std::to_string(n) + " (" + text +
                               "), so it ignores everything below it. Fix or remove that line");
            break;
        }
        size_t eq = text.find('=');
        if (!have || eq == std::string::npos) continue;
        std::string key = text.substr(0, eq);
        if (key == "Enabled" || key == "Priority") merged[section].emplace(key, text.substr(eq + 1));
    }
    for (auto& kv : merged) {
        auto get = [&](const char* k) -> const std::string* {
            auto it = kv.second.find(k);
            return it == kv.second.end() ? nullptr : &it->second;
        };
        ms.by_name[kv.first] = {means_enabled(get("Enabled")), priority_of(get("Priority"))};
    }
    return ms;
}

ModSettings read_mods_settings(const std::string& path) {
    Bytes b;
    if (path.empty() || !read_file(path, b)) return {};   // a missing file is an empty one
    return parse_mods_settings(settings_text(b));
}

// Folders the game loads: "mod" and at least one character more, any case
bool is_mod_folder(const std::string& name) {
    return name.size() > 3 && lower(name.substr(0, 3)) == "mod";
}

// One listing for all of it: under Mod Organizer every look at a folder or file goes through its virtual file system
ModContent mod_content(const std::string& mod_dir) {
    ModContent out;
    bool store = false;
    for (auto& f : scan_files(mod_dir + "\\content", "", false)) {
        std::string l = lower(f.path);
        if (ends_with(l, "\\metadata.store")) store = true;
        else if (ends_with(l, ".bundle")) out.bundles.push_back(std::move(f));
        else if (ends_with(l, ".w3strings")) out.texts.push_back(std::move(f));
    }
    if (!store) out.bundles.clear();   // the game skips them
    return out;
}

std::vector<Found> mod_bundles(const std::string& mod_dir) { return mod_content(mod_dir).bundles; }

// The files in an output's content folder with their sizes: the end of its stamp. When one is gone or cut short (moved
// by a mod manager, removed by a virus scanner), the stamp no longer matches and the next start builds again.
std::string output_stamp(const std::string& out_mod) {
    std::string out;
    for (auto& f : scan_files(out_mod + "\\content", "", true))
        out += "out " + lower(f.path.substr(out_mod.size())) + "|" + std::to_string(f.size) + "\n";
    return out;
}

const ModSettings::Entry* settings_of(const std::string& mod, const ModSettings& ms) {
    auto it = ms.by_name.find(lower(mod));
    return it == ms.by_name.end() ? nullptr : &it->second;
}

// The game's comparison: mods with a section first, then the priorities if both have one and they differ, then the
// lower-case names
bool loads_before(const std::string& a, const std::string& b, const ModSettings& ms) {
    const ModSettings::Entry* ea = settings_of(a, ms);
    const ModSettings::Entry* eb = settings_of(b, ms);
    if (!!ea != !!eb) return ea != nullptr;
    if (ea && eb && ea->priority >= 0 && eb->priority >= 0 && ea->priority != eb->priority) return ea->priority < eb->priority;
    return lower(a) < lower(b);
}

// A mod with a section but no valid Priority compares with every mod by name, the others by priority, so among mods
// with sections the winner may depend on the game's sorting algorithm.
bool order_undetermined(const std::vector<std::string>& shippers, const ModSettings& ms) {
    int with_section = 0;
    bool unordered = false;
    for (auto& m : shippers)
        if (const ModSettings::Entry* e = settings_of(m, ms)) {
            with_section++;
            unordered |= e->priority < 0;
        }
    return with_section >= 2 && unordered;
}

// The game's order (the first wins): the enabled mod folders, sorted with loads_before. The own output and Script
// Merger's folder are left out.
std::vector<std::string> mod_order(const std::string& mods_dir, const ModSettings& ms) {
    const std::string own = lower(OUTPUT_MOD);
    std::vector<std::string> mods;
    for (auto& d : list_dirs(mods_dir)) {
        std::string l = lower(d);
        if (!is_mod_folder(d)) continue;
        if (l == own || l == own + ".tmp" || l == own + ".old" || l == "mod0000_mergedfiles") continue;
        const ModSettings::Entry* e = settings_of(d, ms);
        if (e && !e->enabled) continue;
        mods.push_back(d);
    }
    std::stable_sort(mods.begin(), mods.end(), [&](const std::string& a, const std::string& b) { return loads_before(a, b, ms); });
    std::reverse(mods.begin(), mods.end());
    return mods;
}

std::string now_text() {
    std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return buf;
}

}  // namespace itemxl
