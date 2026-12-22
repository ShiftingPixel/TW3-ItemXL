// Small helpers: strings, hashes, files.
#include <windows.h>

#include "itemxl.hpp"

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

namespace itemxl {

std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string trim(const std::string& s) {
    // Python str.strip(): ASCII whitespace and Unicode spaces (such as U+00A0 NBSP and U+2000..U+200A in the game's XMLs)
    auto ws_len = [&](size_t i) -> size_t {
        unsigned char c = (unsigned char)s[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v') return 1;
        if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xA0) return 2;
        if (c == 0xE2 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80) {
            unsigned char b2 = (unsigned char)s[i + 2];
            if ((b2 >= 0x80 && b2 <= 0x8A) || b2 == 0xA8 || b2 == 0xA9 || b2 == 0xAF) return 3;
        }
        if (c == 0xE3 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80 && (unsigned char)s[i + 2] == 0x80) return 3;
        return 0;
    };
    size_t a = 0, b = s.size();
    for (;;) {
        size_t n = a < b ? ws_len(a) : 0;
        if (!n) break;
        a += n;
    }
    while (b > a) {
        size_t n = 0;
        if (ws_len(b - 1) == 1) n = 1;
        else if (b - a >= 2 && ws_len(b - 2) == 2) n = 2;
        else if (b - a >= 3 && ws_len(b - 3) == 3) n = 3;
        if (!n) break;
        b -= n;
    }
    return s.substr(a, b - a);
}

bool starts_with(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }

bool ends_with(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t a = 0;
    for (;;) {
        size_t b = s.find(sep, a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

std::string to_utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring to_wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

uint64_t fnv1a64(const std::string& s) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (unsigned char c : s) h = (h ^ c) * 0x100000001B3ull;
    return h;
}

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc) {
    // slicing-by-8: eight tables, eight bytes per step (bundles of hundreds of MB); the same result as byte by byte
    struct Table { uint32_t v[8][256]; };
    static const Table table = [] {   // made once; thread-safe (a function-local static)
        Table t;
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t.v[0][i] = c;
        }
        for (uint32_t i = 0; i < 256; i++)
            for (int s = 1; s < 8; s++) t.v[s][i] = (t.v[s - 1][i] >> 8) ^ t.v[0][t.v[s - 1][i] & 0xFF];
        return t;
    }();
    const auto& T = table.v;
    crc = ~crc;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint32_t a = crc ^ ((uint32_t)data[i] | (uint32_t)data[i + 1] << 8 | (uint32_t)data[i + 2] << 16 |
                            (uint32_t)data[i + 3] << 24);
        crc = T[7][a & 0xFF] ^ T[6][(a >> 8) & 0xFF] ^ T[5][(a >> 16) & 0xFF] ^ T[4][a >> 24] ^
              T[3][data[i + 4]] ^ T[2][data[i + 5]] ^ T[1][data[i + 6]] ^ T[0][data[i + 7]];
    }
    for (; i < n; i++) crc = T[0][(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

std::string fmt_double(double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.6f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s.empty() || s == "-0") return "0";
    return s;
}

static std::filesystem::path u8path(const std::string& p) {
    return std::filesystem::u8path(p);
}

bool read_file(const std::string& path, Bytes& out) {
    std::ifstream f(u8path(path), std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    auto n = f.tellg();
    if (n < 0) return false;
    f.seekg(0);
    out.resize((size_t)n);
    if (n > 0) f.read((char*)out.data(), n);
    return (bool)f;
}

bool write_file(const std::string& path, const void* data, size_t n) {
    std::ofstream f(u8path(path), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char*)data, (std::streamsize)n);
    f.close();   // writes the rest: a full disk may only show here
    return (bool)f;
}

void make_dirs(const std::string& dir) {
    std::error_code ec;
    std::filesystem::create_directories(u8path(dir), ec);
}

// every logical processor: the build runs while the game's main thread waits for it (plugin load, before the engine
// starts), and that thread works along in parallel_for. Measured (10 cores, 16 logical): 1 thread 17 s, 8 threads
// 2.7 s, 16 threads 2.2 s
unsigned build_threads() {
    unsigned n = std::thread::hardware_concurrency();
    return n == 0 ? 1 : n;
}

void parallel_for(size_t n, const std::function<void(size_t)>& fn, unsigned threads) {
    if (threads <= 1 || n < 2) {
        for (size_t i = 0; i < n; i++) fn(i);
        return;
    }
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i; (i = next.fetch_add(1)) < n;) fn(i);
    };
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < threads && t < n; t++) pool.emplace_back(work);
    work();
    for (auto& t : pool) t.join();
}

}  // namespace itemxl
