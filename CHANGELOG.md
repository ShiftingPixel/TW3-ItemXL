# Changelog

## 1.2.1 (unreleased)

- The load order follows the game's rules: only folders starting with "mod" count, mods with a section in mods.settings come first, Enabled=false and a line the game cannot read are handled as the game does
- Bundles without a metadata.store next to them are ignored, as the game ignores them
- The report warns about a broken line in mods.settings, and when it is not known whether the game reads ItemXL's result because a mod there has no valid Priority
- `$where`: records a change does not fit are left out and listed in the report; it is an error only when the change fits none of them
- itemxl-cli reads the game folder from local_paths.json; `tools/paths.py` writes this file
- `build.bat cli` builds only itemxl-cli.exe; without the TW3SE SDK only the CLI is built
- itemxl-cli.exe is on every GitHub release, built there with a checksum and a build attestation
- New check after game updates: `tests/test_game.py` compares the game's definition XMLs and the functions itemxl.ws uses with a baseline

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
