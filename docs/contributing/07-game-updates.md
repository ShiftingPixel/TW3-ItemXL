# After a game update

`tests/game_baseline.txt` records everything ItemXL relies on in the game version it was last checked with.
`tests/test_game.py` compares the installed game with it. `run_all` runs it as the step `game`.

ItemXL has to keep working for every item mod after an update. For the game's data this means two things:

- ItemXL must still read and write every definition XML of the game. The test suite checks this on all of them.
- Mod authors must learn which definition files the game changed, since a record their mod changes, or bases a new
  item on, may be different now.

Only the plugin in the running game depends on TW3SE. The command-line tool, the tests and all changes to the code do
not, so steps 1 to 4 can be done before the update of TW3SE.

## 1. What changed?

```
python tests/test_game.py
```

If it says `nothing ItemXL relies on changed`, run `python tests/test_game.py --update`, commit the new baseline and go
on with step 5. Small patches usually end here, without a new version of ItemXL.

Otherwise it prints one line for each part that changed, with what to do:

| Part | What changed | What to do |
|---|---|---|
| `[witcherscript]` | A game function that `itemxl.ws` wraps or uses has a new declaration or no longer exists. The game cannot compile its scripts with ItemXL until this is fixed. | Change `itemxl.ws` in `plugin/src/script.cpp` to match the new declaration and check that it still does what ItemXL needs. |
| `[witcherscript]`, only `{body ...}` differs | The game changed what the function does. The scripts still compile. | Read the function in the game's scripts and check that `itemxl.ws` still fits. |
| `[definitions]` | Definition XMLs of the game changed, are new or are gone. | Run the full test suite (below). Copy the list of files from `WORK\game\definitions.txt` into `CHANGELOG.md`, so that mod authors can see whether a file with records they change was patched. |

The full diff is in `WORK\game\game.diff`.

When you change `itemxl.ws` so that it uses something else of the game, the test asks you to add it to `USES` in
`tests/test_game.py`.

## 2. Testing

```
python tests/run_all.py --build
```

This reads and writes every definition XML of the game and builds the examples against it. The step `game` fails until
the baseline is new (step 3).

## 3. Make the new game the baseline

```
python tests/test_game.py --update
```

Commit the new baseline together with the fixes and note the game version in `CHANGELOG.md`.

## 4. Release the command-line tool

If the code changed, raise the version in `plugin/src/version.hpp` and push. GitHub then releases `itemxl-cli.exe`, and
mod authors can check their mods against the new game with it. Keep the `ItemXL.dll` of the same commit for step 5.

If the code did not change, there is nothing to release: the last `itemxl-cli.exe` works with the new game too.

## 5. When TW3SE has updated

Nearly every patch changes `witcher3.exe`, and TW3SE then needs an update. TW3SE only ever adds to its plugin interface,
so `ItemXL.dll` normally runs with the new version without a rebuild. Install TW3SE and `ItemXL.dll`, then check in the
game:

- ItemXL's log: its first line names ItemXL's version, the TW3SE version and the game build
- the report: no errors
- the items the example mods change
- live changes: change a value in a YAML file while the game runs, once in a normal game and once in New Game Plus. For
  New Game Plus, `MOUNT_LUA` in `plugin/src/plugin.cpp` uses a function and an offset inside `witcher3.exe`, which no
  test can check. If they moved, the game can crash
- everything in [Game behavior](05-game-behavior.md) that a changed part affects

If ItemXL does not load, rebuild the plugin against the new TW3SE SDK (`plugin\build.bat`). Then publish the DLL you
tested, if it is a new one.

Next: back to the [documentation index](../README.md).
