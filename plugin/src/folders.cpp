// Folders and settings files: the game folder, this program's folder, Documents, local_paths.json, an .ini file.
//
// The game folder, when no one gives it: a folder above this program, GOG's registry entry, Steam's libraries.
#include <windows.h>
#include <shlobj.h>

#include "itemxl.hpp"

#include <filesystem>

namespace fs = std::filesystem;

namespace itemxl {

static std::string u8(const fs::path& p) { return p.u8string(); }

static fs::path exe_path() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    return fs::path(std::wstring(buf, n));
}

// ----- the game folder -----

bool is_game(const std::string& dir) {
    std::error_code ec;
    return !dir.empty() && fs::is_directory(fs::u8path(dir + "\\content\\content0"), ec);
}

static std::string reg_text(HKEY root, const char* key, const char* value) {
    char buf[1024];
    DWORD size = sizeof buf - 1;
    if (RegGetValueA(root, key, value, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6432KEY, nullptr, buf, &size) != ERROR_SUCCESS &&
        RegGetValueA(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return "";
    buf[sizeof buf - 1] = 0;
    return buf;
}

std::string find_game() {
    for (auto p = exe_path().parent_path(); !p.empty(); p = p.parent_path()) {
        if (is_game(u8(p))) return u8(p);
        if (p == p.root_path()) break;
    }
    for (const char* id : {"1495134320", "1207664663", "1207664643"}) {            // GOG: Game of the Year, base game
        std::string p = reg_text(HKEY_LOCAL_MACHINE, (std::string("SOFTWARE\\GOG.com\\Games\\") + id).c_str(), "path");
        if (is_game(p)) return p;
    }
    std::string steam = reg_text(HKEY_LOCAL_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath");
    if (steam.empty()) steam = reg_text(HKEY_CURRENT_USER, "SOFTWARE\\Valve\\Steam", "SteamPath");
    std::vector<std::string> libs;
    if (!steam.empty()) libs.push_back(steam);
    Bytes vdf;
    if (!steam.empty() && read_file(steam + "\\steamapps\\libraryfolders.vdf", vdf)) {
        // lines like:   "path"   "D:\\SteamLibrary"
        for (auto& line : split(std::string(vdf.begin(), vdf.end()), '\n')) {
            size_t k = line.find("\"path\"");
            if (k == std::string::npos) continue;
            size_t a = line.find('"', k + 6), b = a == std::string::npos ? a : line.find('"', a + 1);
            if (b == std::string::npos) continue;
            std::string p;
            for (size_t i = a + 1; i < b; i++) {
                if (line[i] == '\\' && i + 1 < b && line[i + 1] == '\\') i++;      // a doubled backslash is one
                p += line[i];
            }
            libs.push_back(p);
        }
    }
    for (auto& l : libs) {
        std::string p = l + "\\steamapps\\common\\The Witcher 3";
        if (is_game(p)) return p;
    }
    return "";
}

std::string game_of_process() {
    fs::path p = exe_path();   // <game>\bin\x64_dx12\witcher3.exe
    return u8(p.parent_path().parent_path().parent_path());
}

// ----- local_paths.json -----

std::string local_path(const std::string& name) {
    fs::path dir = exe_path().parent_path();
    std::vector<fs::path> places = {fs::current_path(), dir, dir.parent_path(), dir.parent_path().parent_path()};
    for (auto& place : places) {
        Bytes b;
        if (!read_file(u8(place / "local_paths.json"), b)) continue;
        std::string t(b.begin(), b.end());
        size_t k = t.find("\"" + name + "\"");
        if (k == std::string::npos) continue;
        size_t p = t.find(':', k);
        if (p == std::string::npos) continue;
        p = t.find_first_not_of(" \t\r\n", p + 1);
        if (p == std::string::npos) continue;
        size_t end = t[p] == '[' ? t.find(']', p) : t.find_first_of(",}", p);
        std::string value = t.substr(p, end == std::string::npos ? std::string::npos : end - p);
        std::vector<std::string> paths;
        for (size_t q = value.find('"'); q != std::string::npos; q = value.find('"', q + 1)) {
            std::string one;
            for (q++; q < value.size() && value[q] != '"'; q++) {
                if (value[q] == '\\' && q + 1 < value.size()) q++;
                one += value[q];
            }
            paths.push_back(one);
        }
        for (auto& one : paths)
            if (fs::exists(fs::u8path(one))) return one;
        if (!paths.empty()) return paths.front();
    }
    return "";
}

// ----- the plugin's folders and settings -----

std::string module_folder() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&module_folder), &self);
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(self, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    return u8(fs::path(std::wstring(buf, n)).parent_path());
}

std::string documents_folder() {
    PWSTR path = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path))) out = u8(fs::path(path));
    CoTaskMemFree(path);
    return out;
}

std::string ini_value(const std::string& file, const std::string& section, const std::string& key,
                      const std::string& def) {
    Bytes b;
    if (!read_file(file, b)) return def;
    std::string all(b.begin(), b.end()), at;
    const std::string want = "[" + lower(section) + "]";
    size_t p = 0;
    while (p < all.size()) {
        size_t e = all.find('\n', p);
        if (e == std::string::npos) e = all.size();
        std::string line = trim(all.substr(p, e - p));
        p = e + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') { at = lower(line); continue; }
        size_t eq = line.find('=');
        if (at != want || eq == std::string::npos) continue;
        if (lower(trim(line.substr(0, eq))) == lower(key)) return trim(line.substr(eq + 1));
    }
    return def;
}

}  // namespace itemxl
