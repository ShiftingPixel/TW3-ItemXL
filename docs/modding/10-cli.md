# Command-line tool

`itemxl-cli.exe` has the same core as `ItemXL.dll`, as a program for the terminal. It reads the game's files without
starting the game. It is the tool for looking up records, starting a YAML file and checking a mod. Run it without
arguments for the list of commands.

Run it from PowerShell or the Command Prompt. Double-clicking it only flashes a window. In PowerShell, start it from its
own folder with `.\itemxl-cli`.

It is on every [GitHub release](https://github.com/ShiftingPixel/TW3-ItemXL/releases), built there from the release's
source, or you build it yourself with `plugin\build.bat cli` ([Getting the CLI](01-getting-started.md#getting-the-cli)).
The `ItemXL.dll` on Nexus Mods is only for players.

## The game folder

Every command that reads the game takes `--game <folder>`. Without it, the CLI looks in `local_paths.json`, then in the
folders above the tool, then for GOG or Steam.

## Looking up records

### `search`

```
itemxl-cli search <text> [--tag <kind>] [--lang <language>]
```

Records whose name or in-game name contains the text, with kind, name, in-game name, category and file:

```powershell
itemxl-cli search "Bodkin Bolt"
```

```
item       Bodkin Bolt            Bolts                 bolt                gameplay\items\def_item_bolts.xml
item       Bodkin Bolt schematic  Diagram: Bodkin bolt  crafting_schematic  gameplay\items\def_item_crafting_recipes_bolts.xml
...
```

`--tag` limits the kind and `--lang` sets the language of the in-game names (default `en`):

```powershell
itemxl-cli search _store_ --tag loot
itemxl-cli search "Scherben-Schwert" --lang de
```

### `show`

```
itemxl-cli show <name> [--tag <kind>] [--lang <language>]
```

Every copy of a record as the game files have it, each with its file. This is the quickest way to see field names
and current values before writing a change:

```powershell
itemxl-cli show "bodkin_bolt _Stats" --tag ability
```

## Making a mod

### `new`

```
itemxl-cli new <name> --base <record> [--tag <kind>] [--out <file.yaml>]
```

A YAML file to start from: `$base`, `$text`, the base's main values as comments and a `$sell` example. Without
`--out` it is printed. An existing file is never overwritten.

```powershell
itemxl-cli new "My Steel Sword" --base "Long Steel Sword" --out Mods\modMySword\itemxl\my_sword.yaml
```

### `check`

```
itemxl-cli check <mod folder> [--settings <mods.settings>] [--tw3se-items <file.xml>]
```

Builds the mod together with the game and all mods next to it and prints the [report](09-report-and-console.md), without
writing anything. The last line is the result for this mod:

```powershell
itemxl-cli check "C:\path\to\Mods\modMySword"
```

```
modMySword: 1 error(s), 0 conflict(s)
```

The exit code is 1 if the mod has an error or a conflict, or if it has no `itemxl` folder, so the command also works in
a build script. It is also 1 if the game would not load the mod, because its folder name does not start with `mod` or
because it is disabled in the `mods.settings` you name. Warnings do not count, but they are in the report. The options
are those of [`build`](#build).

### `schema`

```
itemxl-cli schema [--out <file.json>] [--vscode <folder>]
```

Writes the JSON schema for [VS Code](11-vscode.md): every record name, attribute and stat of the game. With
`--vscode`, it goes into `<folder>\.vscode` together with a `settings.json` that uses it, unless one exists.

### `import`

```
itemxl-cli import <.bundle>
```

Shows what ItemXL makes of a mod that replaces whole definition files: the changes it found, as JSON.

JSON is valid YAML, so this converts such a mod into an ItemXL mod in one step:

```powershell
itemxl-cli import "C:\path\to\Mods\modOld\content\blob0.bundle" | Set-Content -Encoding utf8 "C:\path\to\Mods\modNew\itemxl\converted.yaml"
```

In PowerShell, write the file with `Set-Content -Encoding utf8` as above, because a plain `>` writes UTF-16. The result
works as it is, written in JSON's compact style on one line.

Only the definition files are converted. Scripts, models and other files of the old mod are not. Records the old mod
added in files of its own (not replacing a game file) are not part of the output either.

### `retarget`

```
itemxl-cli retarget <in> <out> <old path>=<new path> ...
```

A copy of a resource whose references point elsewhere, also inside an entity template's compiled data. Use it to make
your own template from one of the game's for [`$appearance`](07-appearance.md#way-2-your-own-template):

```powershell
itemxl-cli retarget in.w2ent out.w2ent "old\path\model.w2mesh=mymod\armor\my_armor.w2mesh"
```

## The whole build

### `build`

```
itemxl-cli build --mods <folder> --out <folder> [--settings <mods.settings>] [--tw3se-items <file.xml>] [--force]
```

Runs the same build as ItemXL does when the game starts, but without starting the game. It prints the report and writes
the output with the report into the `--out` folder. Use it to look at the finished files or to test a set of mods. For
a single mod, [`check`](#check) is quicker to read:

```powershell
itemxl-cli build --mods "C:\path\to\Mods" --out "C:\path\to\test-output" --force
```

| Option | Effect |
|---|---|
| `--mods <folder>` | the mods folder to read (default `<game>\Mods`) |
| `--out <folder>` | where the output goes (default `mod00000_ItemXL` in the mods folder) |
| `--settings <mods.settings>` | the `mods.settings` that sets the load order. Without it, the mods are sorted by name |
| `--tw3se-items <file.xml>` | TW3SE's `tw3se_items.xml`, to check names against TW3SE Lua mods. In the game, ItemXL finds it on its own |
| `--force` | builds even when nothing changed |

`--live` makes the build that ItemXL runs while the game is running:

```powershell
itemxl-cli build --mods "C:\path\to\Mods" --out "C:\path\to\test-output" --live "C:\path\to\mod00000_ItemXL\content\blob0.bundle" --delta changes.xml --delta-plus changes_plus.xml
```

It writes nothing but the report and the text files, and compares its result with the output you name (the one the game
loaded). It prints the records that changed and what waits for the next start. `--delta` and `--delta-plus` write the
XML files ItemXL would load into the game, for the normal game and for New Game Plus.

## Other commands

### `version`

```
itemxl-cli version
```

Prints ItemXL's version.

### Commands for tests

`yaml`, `roundtrip`, `cr2w`, `xbm`, `reddlc`, `unpack`, `pack` and `extract` exist for the test suite. See
[Building and testing](../contributing/01-building-and-testing.md).

Next: [VS Code](11-vscode.md).
