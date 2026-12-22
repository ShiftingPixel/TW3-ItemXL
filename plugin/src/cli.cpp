// itemxl-cli.exe: the same core outside the game, for tests and for looking at a build without starting the game.
//
//   itemxl-cli build --game <W3> [--mods <Mods folder>] [--dlc <dlc folder>] [--settings <mods.settings>]
//                    [--out <mod folder>] [--force]
//                    [--live <loaded blob0.bundle> [--delta <file.xml>]]   the live build and what it would mount
//   itemxl-cli check <mod folder> [--settings <mods.settings>]   the build with the mods next to it, nothing written
//   itemxl-cli import <.bundle> --game <W3>       the delta of a mod's whole-file overrides, as JSON
//   itemxl-cli yaml <file.yaml>                    a YAML file as JSON (to compare with PyYAML)
//   itemxl-cli reddlc <out> <id> <class> <path>...  a DLC definition (.reddlc)
//   itemxl-cli roundtrip <out folder>              every definition XML of the game read and written again
//   itemxl-cli unpack <.bundle> <out folder>       every file of a bundle (tests)
//   itemxl-cli pack <folder> <content folder>      a folder of loose files as blob0.bundle + metadata.store (tests)
//   itemxl-cli extract <out folder> <depot path>... files of the game's own bundles (tests)
//   itemxl-cli version                             ItemXL's version
//
// For writing YAML files (the game's own records, no mods):
//   itemxl-cli show <name> [--tag item] [--lang de]       a record as the game has it, every copy with its file
//   itemxl-cli search <text> [--tag item] [--lang de]     records whose name or in-game name contains the text
//   itemxl-cli new <name> --base <record> [--tag item] [--out file.yaml]   a YAML file to start a new record from
//   itemxl-cli schema [--out itemxl.schema.json]          JSON schema for VS Code: completion and checks while typing
//
// GAME comes from --game, local_paths.json, a folder above this program, GOG or Steam (folders.cpp).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>

#include "browse.hpp"
#include "itemxl.hpp"
#include "version.hpp"

using namespace itemxl;

static std::string arg(int argc, char** argv, const char* name, const std::string& def = "") {
    for (int i = 1; i + 1 < argc; i++)
        if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
    return def;
}

// The bundles in <game>\content and, with dlc, after them those of the game's DLC folders; sorted.
static std::vector<std::string> game_bundles(const std::string& game, bool dlc = true) {
    std::vector<std::string> out;
    auto add = [&](const std::string& dir) {
        for (auto& f : scan_files(dir, ".bundle", true)) out.push_back(f.path);
    };
    for (auto& d : list_dirs(game + "\\content")) add(game + "\\content\\" + d);
    if (dlc) for (auto& d : list_dirs(game + "\\dlc")) add(game + "\\dlc\\" + d + "\\content");
    return out;
}

static const char* USAGE =
    "usage: itemxl-cli <command> [--game <game folder>]\n"
    "  search <text> [--tag item] [--lang de]\n"
    "  show <name> [--tag item] [--lang de]\n"
    "  new <name> --base <record> [--tag item] [--out file.yaml]\n"
    "  schema [--out itemxl.schema.json] [--vscode <folder>]\n"
    "  build [--mods <folder>] [--dlc <folder>] [--settings <mods.settings>] [--out <folder>] [--force]\n"
    "        [--tw3se-items <tw3se_items.xml>]\n"
    "  check <mod folder> [--dlc <folder>] [--settings <mods.settings>] [--tw3se-items <tw3se_items.xml>]\n"
    "  import <.bundle>\n"
    "  retarget <in> <out> <old path>=<new path> ...\n"
    "  version\n";

static bool flag(int argc, char** argv, const char* name) {
    for (int i = 1; i < argc; i++)
        if (std::strcmp(argv[i], name) == 0) return true;
    return false;
}

// Prints rows with every column as wide as its longest entry (in characters, not UTF-8 bytes), the last one as it is.
static void print_table(const std::vector<std::vector<std::string>>& rows) {
    auto chars = [](const std::string& s) {
        return (size_t)std::count_if(s.begin(), s.end(), [](char c) { return ((unsigned char)c & 0xC0) != 0x80; });
    };
    std::vector<size_t> width;
    for (auto& r : rows) {
        if (width.size() < r.size()) width.resize(r.size());
        for (size_t i = 0; i < r.size(); i++) width[i] = std::max(width[i], chars(r[i]));
    }
    for (auto& r : rows) {
        std::string line;
        for (size_t i = 0; i < r.size(); i++)
            line += i + 1 < r.size() ? r[i] + std::string(width[i] - chars(r[i]) + 2, ' ') : r[i];
        std::printf("%s\n", line.c_str());
    }
}

// check <mod folder>: the build of the game with every mod next to that one, because changes and conflicts only show
// with all of them. Nothing is written. Exit code 1: an error or a conflict of this mod, or the build does not use it.
static int cmd_check(int argc, char** argv, const std::string& game) {
    std::error_code ec;
    auto dir = std::filesystem::absolute(std::filesystem::u8path(argv[2]), ec).lexically_normal();
    if (!dir.has_filename()) dir = dir.parent_path();
    if (!std::filesystem::is_directory(dir, ec)) { std::fprintf(stderr, "no folder %s\n", argv[2]); return 2; }
    std::string mod = dir.filename().u8string();
    BuildOptions opt;
    opt.game = game;
    opt.mods_dir = dir.parent_path().u8string();
    opt.out_mod = opt.mods_dir + "\\" OUTPUT_MOD;   // only its list of items is read
    opt.mods_settings = arg(argc, argv, "--settings");
    opt.dlc_dir = arg(argc, argv, "--dlc");
    opt.tw3se_items = arg(argc, argv, "--tw3se-items");
    opt.dry_run = true;
    BuildResult r = build(opt);
    std::printf("%s\n", r.report.c_str());
    if (!std::filesystem::is_directory(dir / "itemxl", ec)) {
        std::printf("%s has no itemxl folder\n", mod.c_str());
        return 1;
    }
    if (!is_mod_folder(mod)) {
        std::printf("%s was not checked: the game loads only folders whose names start with mod\n", mod.c_str());
        return 1;
    }
    ModSettings ms = read_mods_settings(opt.mods_settings);
    if (const ModSettings::Entry* e = settings_of(mod, ms); e && !e->enabled) {
        std::printf("%s was not checked: it is disabled in mods.settings\n", mod.c_str());
        return 1;
    }
    auto mine = [&](const std::string& m) { return lower(m) == lower(mod); };
    size_t errors = 0, conflicts = 0;
    for (auto& e : r.error_list) {
        auto named = error_mods(e);
        errors += std::any_of(named.begin(), named.end(), mine);
    }
    for (auto& c : r.conflict_list) conflicts += mine(c.mod_a) || mine(c.mod_b);
    if (errors || conflicts) std::printf("%s: %zu error(s), %zu conflict(s)\n", mod.c_str(), errors, conflicts);
    else std::printf("%s: OK\n", mod.c_str());
    return errors || conflicts ? 1 : 0;
}

// Writes a file of a bundle below folder; false for a name that leads out of it (a bundle can hold any name).
static bool write_below(const std::string& folder, const std::string& name, const Bytes& data) {
    auto path = std::filesystem::u8path(name);
    bool inside = !path.empty() && !path.has_root_path() &&
                  std::none_of(path.begin(), path.end(), [](const std::filesystem::path& p) { return p == ".."; });
    std::string to = folder + "\\" + name;
    if (inside) make_dirs(to.substr(0, to.find_last_of("\\/")));
    if (inside && write_file(to, data.data(), data.size())) return true;
    std::fprintf(stderr, "cannot write %s%s\n", name.c_str(), inside ? "" : ": the path leads out of the folder");
    return false;
}

static bool load_game(GameData& g, int argc, char** argv, const std::string& game) {
    if (g.load(game, arg(argc, argv, "--dlc"), arg(argc, argv, "--lang", "en"))) return true;
    std::fprintf(stderr, "no definition files under %s\n", game.c_str());
    return false;
}

static int cmd_yaml(int argc, char** argv, const std::string&) {
    Bytes b;
    if (!read_file(argv[2], b)) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
    std::string err;
    auto docs = yaml_load_all(std::string(b.begin(), b.end()), err);
    if (!err.empty()) { std::printf("ERROR %s\n", err.c_str()); return 1; }
    std::string out = "[";
    for (size_t k = 0; k < docs.size(); k++) out += (k ? ", " : "") + to_json(docs[k]);
    std::printf("%s]\n", out.c_str());
    return 0;
}

static int cmd_reddlc(int argc, char** argv, const std::string&) {
    // reddlc <out file> <dlc id> <class> <path> [<class> <path> ...]: a DLC definition (tests compare it)
    std::vector<std::pair<std::string, std::string>> m;
    for (int i = 4; i + 1 < argc; i += 2) m.emplace_back(argv[i], argv[i + 1]);
    Bytes b = build_reddlc(argv[3], m);
    return write_file(argv[2], b.data(), b.size()) ? 0 : 1;
}

static int cmd_roundtrip(int argc, char** argv, const std::string& game) {
    // every vanilla definition XML parsed and written again, into <out>\<depot path>; the written text read and
    // written once more must give the same text (a reader/writer pair that loses nothing)
    std::string out = argv[2];
    int n = 0, bad = 0, unstable = 0;
    for (auto& bpath : game_bundles(game)) {
        for (auto& e : bundle_entries(bpath)) {
            if (!is_definition_xml(e.name)) continue;
            Bytes data;
            std::string err;
            DefFile df;
            df.path = e.name;
            if (!bundle_read(e, data) || !is_definition_data(e.name, data)) continue;
            df.root = xml_parse(std::string(data.begin(), data.end()), err);
            if (!df.root) { std::printf("not parsed: %s (%s)\n", e.name.c_str(), err.c_str()); bad++; continue; }
            std::string s = serialize_def(df);
            DefFile again;
            again.path = e.name;
            again.root = xml_parse(s, err);
            if (!again.root || serialize_def(again) != s) { std::printf("not stable: %s\n", e.name.c_str()); unstable++; }
            if (write_below(out, e.name, Bytes(s.begin(), s.end()))) n++;
            else bad++;
        }
    }
    std::printf("%d files written, %d not parsed, %d not stable\n", n, bad, unstable);
    return bad || unstable ? 1 : 0;
}

static int cmd_unpack(int argc, char** argv, const std::string&) {
    int n = 0;
    for (auto& e : bundle_entries(argv[2])) {
        Bytes data;
        if (!bundle_read(e, data)) { std::fprintf(stderr, "cannot read %s\n", e.name.c_str()); return 1; }
        if (!write_below(argv[3], e.name, data)) return 1;
        n++;
    }
    std::printf("%d files\n", n);
    return n ? 0 : 1;
}

static int cmd_pack(int argc, char** argv, const std::string&) {
    std::map<std::string, Bytes> files;
    std::error_code ec;
    auto root = std::filesystem::u8path(argv[2]);
    for (auto& f : std::filesystem::recursive_directory_iterator(root, ec)) {
        if (!f.is_regular_file(ec)) continue;
        std::string rel = std::filesystem::relative(f.path(), root, ec).u8string();
        std::replace(rel.begin(), rel.end(), '/', '\\');
        Bytes b;
        if (read_file(f.path().u8string(), b)) files[rel] = std::move(b);
    }
    std::string err;
    if (files.empty() || !write_content(argv[3], files, err)) { std::fprintf(stderr, "pack: %s\n", files.empty() ? "no files" : err.c_str()); return 1; }
    std::printf("%zu files\n", files.size());
    return 0;
}

static int cmd_extract(int argc, char** argv, const std::string& game) {
    // the first copy of each depot path in the game's bundle order (base game before DLC)
    std::map<std::string, std::string> wanted;
    for (int i = 3; i < argc; i++) {
        if (std::strcmp(argv[i], "--game") == 0) { i++; continue; }
        wanted[lower(argv[i])] = argv[i];
    }
    for (auto& bpath : game_bundles(game)) {
        for (auto& e : bundle_entries(bpath)) {
            auto w = wanted.find(lower(e.name));
            if (w == wanted.end()) continue;
            Bytes data;
            if (!bundle_read(e, data)) continue;
            if (!write_below(argv[2], w->second, data)) return 1;
            wanted.erase(w);
        }
        if (wanted.empty()) break;
    }
    for (auto& w : wanted) std::printf("not found: %s\n", w.second.c_str());
    return wanted.empty() ? 0 : 1;
}

static int cmd_new(int argc, char** argv, const std::string& game) {
    std::string base = arg(argc, argv, "--base"), out = arg(argc, argv, "--out");
    if (base.empty()) {
        std::fprintf(stderr, "usage: itemxl-cli new <name> --base <record> [--tag item] [--out file.yaml]\n");
        return 2;
    }
    GameData g;
    if (!load_game(g, argc, argv, game)) return 1;
    std::string err, y = new_yaml(g, argv[2], base, arg(argc, argv, "--tag"), err);
    if (y.empty()) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    if (out.empty()) { std::printf("%s", y.c_str()); return 0; }
    Bytes old;
    if (read_file(out, old)) { std::fprintf(stderr, "%s exists, not changed\n", out.c_str()); return 1; }
    if (!write_file(out, y.data(), y.size())) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    std::printf("written: %s\n", out.c_str());
    return 0;
}

static int cmd_show(int argc, char** argv, const std::string& game) {
    GameData g;
    if (!load_game(g, argc, argv, game)) return 1;
    std::string tag = arg(argc, argv, "--tag"), s = show(g, argv[2], tag);
    if (s.empty()) {
        std::printf("no record '%s'%s (try: itemxl-cli search)\n", argv[2], tag.empty() ? "" : (" of " + tag).c_str());
        return 1;
    }
    std::printf("%s", s.c_str());
    return 0;
}

static int cmd_search(int argc, char** argv, const std::string& game) {
    GameData g;
    if (!load_game(g, argc, argv, game)) return 1;
    std::vector<std::vector<std::string>> rows;
    for (auto& f : search(g, argv[2], arg(argc, argv, "--tag"))) rows.push_back({f.tag, f.name, f.shown, f.category, f.file});
    print_table(rows);
    std::printf("%zu found\n", rows.size());
    return 0;
}

// schema [--vscode <folder>]: the schema into <folder>\.vscode, and settings that use it for every itemxl\*.yaml there
static int cmd_schema(int argc, char** argv, const std::string& game) {
    GameData g;
    if (!load_game(g, argc, argv, game)) return 1;
    std::string vscode = arg(argc, argv, "--vscode");
    std::string out = arg(argc, argv, "--out", vscode.empty() ? "itemxl.schema.json" : vscode + "\\.vscode\\itemxl.schema.json");
    if (!vscode.empty()) make_dirs(vscode + "\\.vscode");
    std::string s = schema(g);
    if (!write_file(out, s.data(), s.size())) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    std::printf("written: %s (%zu KB)\n", out.c_str(), s.size() / 1024);
    if (!vscode.empty()) {
        std::string fwd = std::filesystem::absolute(std::filesystem::u8path(out)).u8string();
        std::replace(fwd.begin(), fwd.end(), '\\', '/');
        std::string st = "{\n  \"yaml.schemas\": {\"" + fwd + "\": [\"**/itemxl/*.yaml\", \"**/itemxl/*.yml\"]},\n"
                         "  \"yaml.customTags\": [";
        bool first = true;
        for (const char* t : {"append", "append-once", "prepend", "prepend-once", "remove", "set", "append-from", "prepend-from"})
            for (const char* kind : {"scalar", "sequence", "mapping"}) {
                st += std::string(first ? "" : ", ") + "\"!" + t + " " + kind + "\"";
                first = false;
            }
        st += ", \"!scale scalar\", \"!offset scalar\"],\n  \"yaml.maxItemsComputed\": 20000\n}\n";
        std::string sp = vscode + "\\.vscode\\settings.json";
        Bytes old;
        if (read_file(sp, old)) {
            std::printf("%s exists, not changed. Add this to it:\n%s", sp.c_str(), st.c_str());
        } else {
            write_file(sp, st.data(), st.size());
            std::printf("written: %s\n", sp.c_str());
        }
    }
    return 0;
}

static int cmd_cr2w(int argc, char** argv, const std::string&) {
    // cr2w <in> <out>: read and write a resource again (tests: the same bytes)
    Bytes b;
    std::string err;
    Cr2w f;
    if (!read_file(argv[2], b) || !f.read(b, err)) { std::fprintf(stderr, "cannot read %s %s\n", argv[2], err.c_str()); return 1; }
    Bytes o = f.write();
    return write_file(argv[3], o.data(), o.size()) ? 0 : 1;
}

static int cmd_retarget(int argc, char** argv, const std::string&) {
    // retarget <in> <out> <old path>=<new path> ...: a resource whose imports point elsewhere (also in an
    // entity template's flatCompiledData); for mod authors who make their own template from the game's
    Bytes b;
    std::string err;
    if (!read_file(argv[2], b)) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
    std::map<std::string, std::string> paths;
    for (int i = 4; i < argc; i++) {
        std::string a = argv[i];
        size_t eq = a.find('=');
        if (eq == std::string::npos) { std::fprintf(stderr, "not old=new: %s\n", a.c_str()); return 2; }
        paths[lower(a.substr(0, eq))] = a.substr(eq + 1);
    }
    int changed = 0;
    Bytes o = cr2w_retarget(b, paths, changed, err);
    if (o.empty()) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::printf("%d import(s) changed\n", changed);
    return write_file(argv[3], o.data(), o.size()) ? 0 : 1;
}

static int cmd_xbm(int argc, char** argv, const std::string&) {
    // xbm <in.dds> <depot name.xbm> <cache key> <out.xbm> <out texture.cache> [<texture group>]: a texture as
    // ItemXL makes it (tests: the game's .xbm from the game's pixels)
    Bytes b, pixels;
    std::string err;
    TextureInfo info;
    if (!read_file(argv[2], b) || !read_dds(b, argv[3], info, pixels, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    uint32_t key = (uint32_t)std::strtoul(argv[4], nullptr, 10);
    if (argc > 7) info.group = argv[7];
    auto pieces = texture_pieces(info, pixels);
    Bytes x = make_xbm(info, key, pieces.back());
    Bytes c = write_texture_cache({{argv[3], key, info, pieces}});
    return write_file(argv[5], x.data(), x.size()) && write_file(argv[6], c.data(), c.size()) ? 0 : 1;
}

static int cmd_build(int argc, char** argv, const std::string& game) {
    BuildOptions opt;
    opt.game = game;
    opt.mods_dir = arg(argc, argv, "--mods", game + "\\Mods");
    opt.mods_settings = arg(argc, argv, "--settings");
    opt.out_mod = arg(argc, argv, "--out", opt.mods_dir + "\\mod00000_ItemXL");
    opt.dlc_dir = arg(argc, argv, "--dlc");
    opt.tw3se_items = arg(argc, argv, "--tw3se-items");
    opt.force = flag(argc, argv, "--force");
    opt.auto_import = !flag(argc, argv, "--no-auto-import");
    opt.log = [](const std::string& m) { std::fprintf(stderr, "[ItemXL] %s\n", m.c_str()); };
    // --live <blob0.bundle of the output the game loaded> [--delta <file.xml>]: the build the plugin makes while
    // the game runs, and the definitions XML it would mount
    std::string loaded = arg(argc, argv, "--live");
    if (!loaded.empty()) {
        opt.live = opt.force = true;
        BuildResult r = build(opt);
        LiveDelta d = live_delta(bundle_files(loaded), r.files, r.game_files);
        std::string out = arg(argc, argv, "--delta");
        if (!out.empty()) write_file(out, d.xml.data(), d.xml.size());
        std::printf("records: %d\n", d.records);
        for (auto& n : d.names) std::printf("  %s\n", n.c_str());
        std::printf("New Game Plus records: %d\n", d.records_plus);
        for (auto& n : d.names_plus) std::printf("  %s\n", n.c_str());
        std::string out_plus = arg(argc, argv, "--delta-plus");
        if (!out_plus.empty()) write_file(out_plus, d.xml_plus.data(), d.xml_plus.size());
        std::printf("next start: %zu\n", d.notes.size());
        for (auto& n : d.notes) std::printf("  %s\n", n.c_str());
        return r.ok ? 0 : 1;
    }
    BuildResult r = build(opt);
    if (r.built) std::printf("%s", r.report.c_str());
    return r.ok ? 0 : 1;
}

static int cmd_import(int argc, char** argv, const std::string& game) {
    // vanilla files of the game, then the diff of each overridden file in the bundle
    std::map<std::string, std::unique_ptr<DefFile>> vanilla;
    std::string bpath = argv[2];
    std::vector<std::pair<std::string, Value>> per_file;
    // read the vanilla XMLs the bundle overrides
    std::set<std::string> wanted;
    for (auto& e : bundle_entries(bpath))
        if (is_definition_xml(e.name)) wanted.insert(lower(e.name));
    for (auto& bundle : game_bundles(game, false))
        for (auto& e : bundle_entries(bundle)) {
            if (!wanted.count(lower(e.name))) continue;
            Bytes data;
            std::string err;
            if (!bundle_read(e, data)) continue;
            auto root = xml_parse(std::string(data.begin(), data.end()), err);
            if (!root) continue;
            auto df = std::make_unique<DefFile>();
            df->path = e.name;
            df->root = std::move(root);
            vanilla[lower(e.name)] = std::move(df);
        }
    for (auto& e : bundle_entries(bpath)) {
        auto v = vanilla.find(lower(e.name));
        if (v == vanilla.end()) continue;
        Bytes data;
        std::string err;
        if (!bundle_read(e, data)) continue;
        DefFile mf;
        mf.path = e.name;
        mf.root = xml_parse(std::string(data.begin(), data.end()), err);
        if (!mf.root) continue;
        Value d = diff_files(*v->second, mf);
        if (!d.map.empty()) per_file.emplace_back(v->second->path, d);
    }
    std::printf("%s\n", to_json(merge_file_deltas(per_file)).c_str());
    return 0;
}

struct Command {
    int (*run)(int, char**, const std::string& game);
    int args;                 // the fewest entries of argv; argv[2] is a value then, not an option
    bool needs_game;
};
static const std::map<std::string, Command> COMMANDS = {
    {"build", {cmd_build, 2, true}},          {"check", {cmd_check, 3, true}},
    {"import", {cmd_import, 3, true}},        {"show", {cmd_show, 3, true}},
    {"search", {cmd_search, 3, true}},        {"new", {cmd_new, 3, true}},
    {"schema", {cmd_schema, 2, true}},        {"roundtrip", {cmd_roundtrip, 3, true}},
    {"extract", {cmd_extract, 4, true}},      {"yaml", {cmd_yaml, 3, false}},
    {"reddlc", {cmd_reddlc, 4, false}},       {"unpack", {cmd_unpack, 4, false}},
    {"pack", {cmd_pack, 4, false}},           {"cr2w", {cmd_cr2w, 4, false}},
    {"retarget", {cmd_retarget, 5, false}},   {"xbm", {cmd_xbm, 7, false}},
};

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "%s", USAGE);
        return 2;
    }
    std::string cmd = argv[1];
    if (cmd == "version") { std::printf("ItemXL %s\n", ITEMXL_VERSION); return 0; }
    auto it = COMMANDS.find(cmd);
    if (it == COMMANDS.end()) {
        std::fprintf(stderr, "unknown command %s\n%s", cmd.c_str(), USAGE);
        return 2;
    }
    const Command& c = it->second;
    if (argc < c.args || (c.args > 2 && argv[2][0] == '-')) {
        std::fprintf(stderr, "%s: arguments missing\n%s", cmd.c_str(), USAGE);
        return 2;
    }
    std::string game;
    if (c.needs_game) {
        game = arg(argc, argv, "--game");
        if (game.empty()) game = local_path("GAME");
        if (game.empty()) game = find_game();
        if (!is_game(game)) {
            std::fprintf(stderr, "the game folder was not found. Add --game \"<game folder>\"\n");
            return 2;
        }
    }
    return c.run(argc, argv, game);
}
