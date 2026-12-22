# Architecture

ItemXL is one C++17 core compiled into two programs: the TW3SE plugin `ItemXL.dll` and the command-line tool
`itemxl-cli.exe`. Everything that changes data happens in `build()` (`build.cpp`). The plugin and the CLI only set its
options and show its result.

## Plugin start

TW3SE calls `TW3SE_PluginLoad` (`plugin.cpp`) before the game compiles its scripts and before it reads mods. The plugin
finds the game folder, the `Mods` folder and, if it exists, `mods.settings`, runs `build()`, logs one line with the
timings, and registers the console command `itemxl`. A failed build never stops the game. The report says what went
wrong.

## The build

```
stamp ─▶ game files ─▶ mods ─▶ rules ─▶ new records ─▶ changes ─▶ texts, appearances ─▶ checks ─▶ write
```

1. **Stamp:** `build()` lists the game's bundles, every mod folder (`content\*.bundle`, `content\*.w3strings`,
   `itemxl\**`) and the standalone YAML files, with sizes and times, plus `mods.settings` if there is one and ItemXL's
   own binary. The end of the stamp lists the files in the output's `content` folder with their sizes
   (`output_stamp`), so a missing or cut file is built again. If the result equals `itemxl.stamp` in the
   output, nothing changed and the build ends. `mod00000_UIXL` is left out, because it has no items and UIXL writes it
   after ItemXL's build. Each folder is listed once. The lists are reused below.
2. **Game files:** Every definition XML of the game's bundles and of `<game>\dlc` is read and parsed into a `DefFile`
   object each (`xml.cpp`), together with the definition files of DLCs inside mods' bundles. A second, untouched copy
   serves as the vanilla reference for imports and checks. `Index` maps (kind, name) to every copy of a record.
3. **Mods:** ItemXL goes through the mods in load order (`mod_order`). Bundles of a mod that replace game files are
   diffed against the vanilla copy (`diff_files`) and become deltas; the mod's YAML files are parsed (`yaml.cpp`) and
   expanded (`expand`: `$instances`, tags to operations). Standalone YAMLs follow.
4. **Rules:** `$requires`, `$after` and `$if` are resolved now that all mods and all new record names are known.
   `$after` reorders the pending deltas. Keys with `$` that ItemXL does not know are reported here (`dollar_key_problem`).
5. **New records:** `split_new` takes every `$base`/`$xml` record out of every delta and creates it first
   (`create`), so later changes can find records of any mod. A record whose `$base` is another new record waits
   until that one exists.
6. **Changes:** `apply_delta` applies each delta in order. For a named record it changes the copies `targets` picks
   (the first of each set plus `replace` copies) and then `apply_extends` (fields that `extend` copies set). A
   `$where` record goes through `apply_where`. Every write goes through the `Ledger`, which records conflicts.
7. **Texts and appearances:** `$text` entries become `tw3se\strings\<lang>.txt`. `$appearance` requests are built
   last, when each item has its final `equip_template` (`appearance.cpp`, `cr2w.cpp`, `texture.cpp`).
8. **Checks:** `check_new_items` and `validate` compare what the YAML files named with the game's catalog.
9. **Write:** The output is written into `<output>.tmp` first and then moved file by file into `mod00000_ItemXL`. It
   consists of `blob0.bundle` with the changed files (`dirty`) and ItemXL's DLC (`pack.cpp`), `buffers0.bundle` with
   geometry, `texture.cache` with textures, the report, the stamp and `itemxl.ws` (`script.cpp`). A file that cannot be
   moved is copied. If a file of the output is locked, none is replaced (`move_output`). Stale files of older builds are
   removed only after that succeeded.

Listing the mod folders, reading the file lists of the mods' bundles, reading and unpacking the game's definition files,
parsing them and loading the texts of all languages run on several threads (`parallel_for`, one per logical processor).
Each thread fills only its own slot. The results are taken in the same order as before, so the output stays the same
byte for byte.

## Changes while the game runs

With TW3SE 1.4.0 or later the plugin starts a thread at the lowest Windows priority (background mode) after the start's
build. It must never be felt in the game, so it lists no folder and only asks once a second for the size and date of
exactly the YAML files the start's build read (`BuildResult::yaml_files`). A new YAML file or mod is seen at the next
start or with `/itemxl reload`, which lists the folders once. Three looks in a row that each use more than 50 ms of the
thread's CPU time turn off the watching for the session. The time on the clock does not count, because a thread of the
lowest priority waits while the game is busy. `ItemXL.ini` `live=0` keeps the watching off from the start.

When a file changed and stayed the same for a second, the thread runs `build()` with `live` set. This is the same build
on one thread. It writes only the report and the text files and leaves the old stamp, so the next start builds as usual.
`live_delta` (`live.cpp`) compares its output with the one the game loaded (the output's `blob0.bundle`, later the last
live result; for a file that output does not have, the game's own version) and keeps only new and changed records, under
their element path. A record the game already has gets `on_conflict="replace"`. New Game Plus files (`items_plus`) go
into a second XML.

The main thread then runs a short Lua chunk through TW3SE: `w3.files.set` puts each XML into the depot as a new file
under `gameplay\items\`, `w3.items.mount` loads the normal one, and in a New Game Plus game a
`CR4DefinitionsNGPlusDLCMounter` loads the other. Earlier mounts stay, because unmounting would take their records out
of the game. Afterwards the plugin shows a notice, logs the records and sends them on the channel `itemxl.live`.

## Plugin and command-line tool

| | `ItemXL.dll` | `itemxl-cli.exe` |
|---|---|---|
| entry | `plugin.cpp` | `cli.cpp` |
| build | at game start, and again while the game runs | `itemxl-cli build`, `itemxl-cli build --live`, `itemxl-cli check` (writes nothing, `BuildOptions::dry_run`) |
| extra | console command, log through TW3SE, live changes | `show`, `search`, `new`, `schema` (`browse.cpp`), format helpers for tests |

Only `plugin.cpp` includes the TW3SE header. Everything else builds without the SDK.

## Shared code

These files are shared by ItemXL and UIXL:

| File | What |
|---|---|
| `util.cpp` | strings, hashes, files, threads |
| `bundle.cpp` | reading the game's bundles |
| `yaml.cpp` | YAML |
| `cr2w.cpp` | the CR2W resource format |
| `pack.cpp` | writing a bundle with its `metadata.store` |
| `modlist.cpp` | the mod folders and the load order as the game reads them |
| `folders.cpp` | the game folder, `local_paths.json`, Documents, `.ini` files, the finished build into the output |
| `tools/local_paths.py` | `local_paths.json` and finding the game, for the tests and tools |
| `tests/gamecheck.py` | the game's version and what our script uses of the game's, comparing with `tests/game_baseline.txt` |

They are kept the same in both repositories, comments included. Only the namespace and the project's header
(`itemxl.hpp`, `uixl.hpp`) differ. A change to one of them is made in both, word for word. Both test suites run before
it is committed.

Each project keeps its own plugin (`plugin.cpp`: the names, the console command, what it watches while the game
runs), its CLI commands, its tests and test cases, its documentation and its release workflow. These look alike in
both, and a change that fits both is made in both, but they are not kept word for word.

## Design rules

- The game's files and scripts are never changed; output goes only into `mod00000_ItemXL`.
- The result depends only on the inputs and their order; the same inputs give the same bytes.
- A broken mod must not break the others: errors are collected, the build goes on.
- What the game does with a file is confirmed in the game before code relies on it
  ([Game behavior](05-game-behavior.md)).

Next: [Source tour](03-source-tour.md).
