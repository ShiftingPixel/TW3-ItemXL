# Building and testing

## Requirements

- Windows. `build.bat` is a Windows batch file, the plugin is a Windows DLL and the tests need an installed game.
- Python 3 with the packages `ziglang` (the C++ compiler), `pyyaml` and `jsonschema` (tests):

  ```powershell
  python -m pip install --user ziglang pyyaml jsonschema
  ```

- The TW3SE SDK, unpacked into `third_party\TW3SE-SDK` (not part of this repository): the SDK that comes with TW3SE or
  the source of the [TW3SE repository](https://github.com/MaximdeWinter/TW3SE), which has the same `include` and `tools`
  folders. Only the plugin needs its header (`include\tw3se\tw3se.h`). The tests use its CR2W and texture tools
  (`tools`).
- An installed Witcher 3 for the tests. The tests look for it in the Steam and GOG install locations. If yours is
  elsewhere, set the environment variable `ITEMXL_GAME` to the game folder, or create a file `local_paths.json` in
  the repository root with this content:

  ```json
  {"GAME": "D:/Games/The Witcher 3"}
  ```

  A value may be a list of paths. The first that exists counts, so one file serves several machines. `.gitignore`
  excludes the file, so your paths are not committed by accident. `py tools\paths.py` prints what it found. If there is
  no `local_paths.json` yet, it also writes one, with the game it found. `itemxl-cli` reads `GAME` from the same file.

## Build

```powershell
plugin\build.bat
```

This builds two programs from the same sources into `plugin\out\`:

| File | Use |
|---|---|
| `ItemXL.dll` | the TW3SE plugin |
| `itemxl-cli.exe` | the [command-line tool](../modding/10-cli.md), also used by the tests |
| `*.pdb` | debug information. Keep the ones of every released build to read crash reports |

The version is set only in `plugin\src\version.hpp`; `version.rc` takes it from there into the version resource of
both programs, which Windows shows under Properties → Details.

`plugin\build.bat cli` builds only the CLI. When the SDK is missing, `build.bat` builds only the CLI too.

## Releases

Versions have the form `X.Y.Z`. Between releases the version in `version.hpp` ends in `-dev` (`X.Y.Z-dev`), and
`CHANGELOG.md` collects the changes under `## X.Y.Z (unreleased)`, where `X.Y.Z` is the next release.

To release, remove `-dev` in `version.hpp` and ` (unreleased)` in the changelog, and push to `main`. The workflow
`.github\workflows\release.yml` then tags the commit (`vX.Y.Z`), builds `itemxl-cli.exe` with `build.bat cli` and
publishes a GitHub release with the exe, its SHA-256, a build attestation and the version's part of the changelog.

The workflow runs only for pushes that change `version.hpp` (or by hand: Actions → release → Run workflow). It does
nothing for a `-dev` version or one that already has a tag and fails when the changelog has no section for the version.
It runs no tests, so run them before the release. `ItemXL.dll` goes to Nexus Mods by hand.

## Test

```powershell
python tests\run_all.py --build
```

`--build` runs `build.bat` first. A run takes about half a minute plus the build:

| Step | Checks |
|---|---|
| `version` | `itemxl-cli version` reports the version of `version.hpp`, and the version resource of `ItemXL.dll` and `itemxl-cli.exe` has it too |
| `yaml` | the C++ YAML reader against PyYAML (with ItemXL's tags, and merge keys as the YAML spec has them: PyYAML 6.0.4 differs there) for every YAML file of the tests and examples, plus broken and hostile input |
| `browse` | `itemxl-cli search` (also its columns), `show` and `new` |
| `schema` | the VS Code schema accepts every valid test YAML and catches the typos of the `typos` case |
| `script` | the generated `itemxl.ws`, its notices (English only, the mods whose changes failed, at most three names) and the warning for items that disappeared |
| `appearance` | the resource formats against the game's own files (templates, models, textures, icons) and a build of the look example |
| `case …` | every `tests\cases\*.json` (see below) |
| `output` | a rebuild replaces the output in place, removes stale files and keeps unchanged output |
| `live` | a live build (`--live`) of the examples with one price changed: one changed record with `on_conflict="replace"` in the normal and the New Game Plus XML, nothing written to the game's files, nothing against the same build |
| `load order` | the winner of a file by the game's rules: `mods.settings` sections, priorities, `Enabled`, broken lines, folders without `mod` or without `metadata.store`, and the report's warnings |
| `local paths` | `tools\paths.py` writes `local_paths.json`, and `itemxl-cli` takes the game folder from it (also from a list of folders) |
| `check` | `itemxl-cli check`: errors and conflicts of one mod among others, mods the game does not load, exit codes, nothing written |
| `game` | what ItemXL relies on in the game against `tests\game_baseline.txt`. See [After a game update](07-game-updates.md) |
| `roundtrip` | every definition XML of the game read and written again; the written text reads back the same |

The tests work in `%TEMP%\itemxl-tests`.

Passing tests do not prove that the game reads a file as intended. Whatever touches how the game loads data needs
a check in the game as well. [Game behavior](05-game-behavior.md) lists what was confirmed there.

## Test cases

A case is a JSON file in `tests\cases\` plus a folder of the same name with its mods. `run_all.py` puts the mods
together in the work folder, builds them with `itemxl-cli build` and checks the expectations.

```json
{
  "about": "what the case shows",
  "mods": {
    "modA": {"own": "Mods/modA"},
    "modB": {"project": "examples/modItemXLExampleBlade"},
    "modC": {"pack": "Mods/modC"},
    "modD": {"override": [{"file": "gameplay/items/def_item_bolts.xml", "item": "Bodkin Bolt", "attr": "price", "value": "7"}]}
  },
  "dlc": {"dlcx": {"pack": "dlc/dlcx"}},
  "settings": {"modA": [1, 0], "modB": [1, 1]},
  "tw3se_items": "tw3se_items.xml",
  "expect": {
    "conflicts": 0,
    "errors": 0,
    "warnings": 0,
    "contains": [["gameplay/items/def_item_bolts.xml", "price=\"7\""]],
    "absent": [["gameplay/items/def_item_bolts.xml", "price=\"9\""]],
    "report_contains": ["[where]  modA: item 'Every bolt'"]
  }
}
```

Sources of a mod or DLC folder:

| Source | Meaning |
|---|---|
| `own` | a folder of the case |
| `project` | a folder of this repository |
| `pack` | loose files of the case, packed into `content\blob0.bundle` |
| `override` | a mod that replaces whole game files, made at test time from the game's own files with one attribute changed (game files are not shipped) |

`settings` holds `[Enabled, Priority]` per mod. `tw3se_items` names a file of the case that stands for TW3SE's
`tw3se_items.xml` (items of TW3SE Lua mods). Expectations: `conflicts`, `errors`, `warnings` (counts; warnings
about the game's own files are not counted), `errors_contain_cpp`, `warnings_contain`, `report_contains`, `contains`
and `absent` (text in a written file), `written` and `not_written` (files), `texts` and `absent_texts` (language,
text).

The case `examples` builds all example mods together and checks what they show. It covers the everyday features in
one build. Every new feature gets either a check there (when an example shows it) or a small case of its own (edge
cases, conflicts, errors). Keep cases small: the fewest records that show the feature. Each step prints its time. A
whole run should stay well under a minute.

Next: [Architecture](02-architecture.md).
