# Changelog

## 1.3.1

- Gwent mods that replace the game's cards now work correctly: a card whose `index` the mod gives to another card is left out. Before, ItemXL added it again, and two cards with the same `index` broke the deck selection
- A definition file that a mod empties on purpose stays empty. Before, ItemXL put the game's records back
- The report lists the records left out this way under `[remove]`
- `$appearance`: `colors: off` now drops the template's color shift. Before, it did nothing unless `off` was in quotes
- The notice about entries changed while the game runs shows any name as plain text. Before, a name with certain characters could run as Lua code
- A definition file with an invalid character reference (such as `&#0;`) is reported as not parsed. Before, the invalid character went into the merged file
- `plugin\build.bat` works when the path of the user folder has spaces

## 1.3.0

- `itemxl-cli check <mod folder>` checks a mod together with the game and the mods next to it and prints the report, without writing anything. The exit code is 1 when the mod has an error or a conflict
- A key with `$` that ItemXL does not know, or that is in the wrong place, is now an error in the report with the file, the record and the key. The rest of the record is still changed. Before, such a key in a record was ignored silently
- The notice in the game about changes that could not be applied names at most three mods, then `and N more`
- `itemxl-cli search` makes its columns as wide as their longest entry
- Clearer wording in some messages of the report, the log and the console
- `$after`: several mods in a chain, each after another, are now always put in the right order. Before, long chains could be reported as contradicting each other
- YAML: a text written as a block (`|` or `>`) keeps its blank lines and everything after a `#`
- `itemxl-cli` also finds the game when the path of its folder has characters outside the Windows language of the computer
- `itemxl-cli unpack` writes no file outside the given folder, whatever the names in the bundle are
- Docs: the command-line tool page now shows the syntax and options of every command, new sections on what the output mod needs to come first and what happens when a build fails, and clearer wording in many places

## 1.2.2

- When a file of `mod00000_ItemXL` is locked by another program, ItemXL keeps the last output as a whole. Before, it could leave a mix of new and old files
- Read-only files in `mod00000_ItemXL` are replaced correctly
- A full disk drive while ItemXL writes its output is now noticed correctly

## 1.2.1

- The load order follows the game's rules exactly: folders whose names do not start with `mod` (such as `~modFoo`, disabled by a mod manager) are ignored, `Enabled=false` disables a mod, a section without a valid `Priority` still counts as listed, and a repeated section keeps its first values. Before, a disabled mod could still change items
- Bundles without a `metadata.store` next to them are ignored, as the game does
- The report warns about `mods.settings` sections the game ignores, and when it is unknown whether the game reads ItemXL's result
- `$where`: a record the change does not fit is left out and listed in the report. It is an error only when the change fits none of the records. Before, one such record was enough for an error
- The game starts faster with many mods: ItemXL reads their folders and bundles only once and on several threads
- When a file of `mod00000_ItemXL` is missing, ItemXL builds again at the next start. Before, it only did so when a mod had changed
- When ItemXL cannot write its output, for example because a virus scanner blocks it, the log says so
- ItemXL no longer builds again without need at the start after UIXL wrote its output
- `itemxl-cli.exe` is on every GitHub release, built by GitHub from the release's source, with its SHA-256 and a build attestation
- `itemxl-cli` reads `GAME` from `local_paths.json`, for a game folder it does not find by itself
- `plugin\build.bat cli` builds only the CLI, which needs no TW3SE SDK
- `tests\test_game.py` compares what ItemXL relies on in the game (the item files and the script functions it uses) with the game version ItemXL was last checked with. After a game update, it says what to check
- Docs: how to get the CLI (Getting started), what to do after a game update (contributing), how a release is made, how the load order works in detail, what to check after the first start, `$where` with records a change does not fit, and more help when ItemXL seems to do nothing or a script does not compile

## 1.2.0

- Changes made while the game runs to a file that no mod had changed at the start no longer reload every entry of that file
- Watching for changes while the game runs turns off only when three looks in a row each cost more than 50 ms of CPU time, not after one slow look
- New ItemXL.ini next to ItemXL.dll: live=0 keeps the watching for changes off
- Building is faster: files are moved into the output instead of copied, faster checksums, all processor cores
- ItemXL.dll and itemxl-cli.exe show their version under Properties > Details
- With TW3SE 1.4.5 or later, names and descriptions (`$text`) changed while the game runs show in the game a few seconds later

## 1.1.0

- Changes to YAML files take effect while the game runs: ItemXL builds in the background and loads only the changed entries (needs TW3SE 1.4.0 or later)
- New TW3SE console commands: /itemxl reload loads changes at once, /itemxl live on|off turns the watching on or off
- New Game Plus entries are updated while the game runs as well, in a New Game Plus game
- Other mods are told about changes loaded while the game runs on the TW3SE channel itemxl.live
- Items and abilities that a TW3SE Lua mod (w3.items) makes under the same name as ItemXL are reported as a warning
- The notices in the game are shorter and in English only, and name the mods whose changes could not be applied
- Warnings no longer show a notice in the game, only errors do; warnings stay in the report
- Building is faster: the game's files, the mod folders and the texts are read on several threads, and mods are no longer searched for text files they do not have

## 1.0.2

- Files whose path is too long, contains non-ASCII characters or only differs in letter case from another are no longer packed and are reported as a warning

## 1.0.1

- New items with the tag NoShow (e.g. scabbards) are no longer reported for a missing icon or name, only for a missing category

## 1.0.0

- Initial Release
