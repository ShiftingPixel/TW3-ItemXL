# After a game update

`tests/game_baseline.txt` records everything ItemXL relies on in the game version it was last checked with.
`tests/test_game.py` compares the installed game with it; `run_all` runs it as the step `game`.

ItemXL has to keep working for every item mod after an update. For the game's data this means two things:

- ItemXL must still read and write every definition XML of the game. The test suite checks this on all of them.
- Mod authors must learn which definition files the game changed, since a record their mod changes, or bases a new
  item on, may be different now.

## 1. Does ItemXL still load?

Nearly every patch changes `witcher3.exe`, and TW3SE then needs an update. Install the TW3SE version for the new game,
start the game and check ItemXL's log. Its first line names ItemXL's version, the TW3SE version and the game build. If
ItemXL still does not load, rebuild the plugin against the new TW3SE SDK (`plugin\build.bat`).

## 2. What changed?

```
python tests/test_game.py
```

If it says `nothing ItemXL relies on changed`, run `python tests/test_game.py --update`, commit the new baseline, and
you are done. Small patches usually end here.

Otherwise it prints one line for each part that changed, with what to do:

| Part | What changed | What to do |
|---|---|---|
| `[witcherscript]` | A game function that `itemxl.ws` wraps or calls has a new declaration or no longer exists. The game cannot compile its scripts with ItemXL until this is fixed. | Change `itemxl.ws` in `plugin/src/script.cpp` to match the new declaration, and check that the script still does what ItemXL needs. |
| `[definitions]` | Definition XMLs of the game changed, are new, or are gone. | Run the full test suite (below). Copy the list of files from `WORK\game\definitions.txt` into `CHANGELOG.md`, so that mod authors can see whether a file with records they change was patched. |

The full diff is in `WORK\game\game.diff`.

## 3. Test everything

```
python tests/run_all.py --build
```

This reads and writes every definition XML of the game and builds the examples against it. In the game, check the
items the example mods change and the report for errors. If a changed part affects something in
[Game behavior](05-game-behavior.md), check that too.

## 4. Make the new game the baseline

```
python tests/test_game.py --update
```

Commit the new baseline together with the fixes, and note the game version in `CHANGELOG.md`.

Next: back to the [documentation index](../README.md).
