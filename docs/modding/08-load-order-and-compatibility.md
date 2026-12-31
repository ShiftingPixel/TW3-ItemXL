# Load order and compatibility

ItemXL exists so that item mods can work side by side. This page explains how changes of several mods combine, how
ItemXL takes in mods that replace whole files, what the output mod needs from `mods.settings`, how it works with and
without a mod manager, what happens when two mods cannot work together, and what happens after a game update.

## The load order

When two mods change the same value, one of them has to win. ItemXL decides this the same way the game decides
between two mods that bring the same file, so the result matches what players expect from their mod order. ItemXL
reads the order. It never writes or changes it.

- Only folders whose names start with `mod` are mods. A mod manager that disables a mod by renaming it (`~modFoo`)
  disables it for ItemXL too. The same goes for any other name that does not start with `mod` (`_modFoo`). A bundle
  without a `metadata.store` next to it is not read.
- Mods with a section in `mods.settings` (`Documents\The Witcher 3\mods.settings`) come first. `Enabled=0` or
  `Enabled=false` leaves out the mod.
- Among them, a lower `Priority` comes first when both mods have one; otherwise the folder names decide. A
  section without a valid `Priority` (none or a negative number) still counts as listed.
- Mods without a section follow, sorted by folder name, as the game does without `mods.settings`.
- Standalone files in `<game>\bin\itemxl\` come after all mods.
- Within a mod, its files are applied in the order of their paths.

These rules come from [Smooth UI Remastered](https://github.com/exscape/SmoothUIRemastered), used with the author's
permission.

ItemXL reads `mods.settings` the way the game does: only the keys spelled `Enabled` and `Priority` count; when a
section appears twice, its first values count; and the game stops reading the file at a line it cannot parse (a
header without `]` or with a space in the name, a line starting with `=` or text before the first header), so
the game ignores everything below such a line. ItemXL does the same, and the report warns so that you can fix
the line.

In the game's order, the mod at the **top** of the list wins: the lowest `Priority` or the first folder name.
ItemXL turns this list around and applies the changes from the bottom up, so the mod that wins in the game is applied
**last** and wins in ItemXL too.

## The output mod and `mods.settings`

The game has to read ItemXL's result (`Mods\mod00000_ItemXL`) instead of the files it was built from. Without
`mods.settings`, the game sorts the mods by name, case ignored:

| Place | Mod | Made by |
|---|---|---|
| 0 | `mod00000_ItemXL` | ItemXL |
| 1 | `mod00000_TW3SE_Files` | TW3SE, only when you use its loose files (`tw3se\files\`) |
| 2 | `mod00000_UIXL` | [UIXL](https://github.com/ShiftingPixel/TW3-UIXL), if you use it |
| 3 | `mod0000_MergedFiles` | Script Merger |
| 4+ | every other mod | |

- **Script Merger** can merge everything it finds, but delete `Mods\mod00000_ItemXL` before every run. Otherwise Script
  Merger tries to merge ItemXL's output like a normal mod. ItemXL creates the folder again at the next start. It does
  not read `mod0000_MergedFiles`, because it merges the definition files of the original mods itself, field by field.
- **TW3SE's loose files** (`mod00000_TW3SE_Files`) are read like any other mod, so a definition file put there is
  merged too.
- **TW3SE's own items** are made by Lua mods with `w3.items` (TW3SE 1.4.0 and later). TW3SE keeps them in a DLC of
  its own, `dlctw3se`. If a Lua mod and an ItemXL mod both add an item or ability with the same name, the game loads two
  definitions for it, and it is not certain which one applies. The report lists each such name. Rename one of the two.

This order is enough when no mod is listed in `mods.settings`. But a mod that **is** listed comes before the mods that
are not. When such a mod replaces a definition file that ItemXL writes and `mod00000_ItemXL` is not listed before it,
the game reads that mod's file, and ItemXL's changes to it are missing. The report warns and names the mod:

```
modOtherSwords replaces gameplay\items\def_item_weapons.xml and is listed in mods.settings
before mod00000_ItemXL: the game reads that mod's file, not ItemXL's result. ...
```

When a listed mod with the same file has no valid `Priority`, it is not known which of the two the game reads, and the
report warns as well.

ItemXL does not change `mods.settings`. The fix is an entry for the output mod with a `Priority` below every other mod's
and a `Priority` for every mod listed there:

```
[mod00000_ItemXL]
Enabled=1
Priority=0
```

A mod manager that writes `mods.settings` itself must give `mod00000_ItemXL` the same place. At the very first start the
output mod does not exist yet, so the mod manager cannot list it. Close the game once after the first start, check the
load order and start the game again.

## With and without a mod manager

ItemXL needs nothing from a mod manager. It reads what the game itself sees when it starts: the folders in
`<game>\Mods` and `Documents\The Witcher 3\mods.settings`. It writes its result into `<game>\Mods\mod00000_ItemXL`.

- **Without a mod manager,** mods are folders in `<game>\Mods`, and `mods.settings` is written by hand or not at all.
  Nothing else is needed.
- **A mod manager that copies or links the mods into `<game>\Mods`** works the same way: ItemXL sees the deployed
  folders.
- **A mod manager with a virtual file system** shows the game and ItemXL a `Mods` folder put together from its mods.
  ItemXL reads that folder like a real one. Where the files ItemXL writes end up is up to the manager. They must be
  there again at the next start, or ItemXL builds them again.

In every case the game has to read `mod00000_ItemXL` before the mods it was built from (above). Reading through a
virtual file system can be slow. See [Changes while the game runs](09-report-and-console.md#changes-while-the-game-runs).

## Conflicts

A conflict is two mods setting the same field of the same record to different values. The report lists each one and
names the winner:

```
CONFLICTS: 1
  item/Bodkin Bolt/price: modA = '5'  vs  modB = '7'  -> modB wins
```

Operations that add up (`!append`, `!remove`, `!scale`, `!offset`) are never conflicts. See
[Operations](04-operations.md#what-adds-up-and-what-conflicts). To make a patch win regardless of the player's
order, use [`$after`](06-rules.md#after).

## Mods that replace whole files

Many mods ship complete definition files in their `content\*.bundle`. ItemXL compares each such file with the game's
and turns the difference into changes, which then go through the same load order and conflict check as YAML. The
report lists them as `[import]`.

If such a file lacks records the game has (often a mod made for an older game version), ItemXL keeps the game's
records and warns, instead of letting the old file delete them. Two cases are clearly meant that way, so ItemXL
leaves the records out as well and lists them in the report as `[remove]`:

- **Gwent cards:** the mod gives the `index` of a missing card to another card. The game tells cards apart by their
  `index`, and two cards with the same one break the deck selection.
- **An empty file:** the mod's file has no records at all, for example to turn off a file of another mod's DLC.

A change another mod makes to such a record has no effect.

## XML override

The Witcher 3 Remastered (patch 5.0) added a way for DLCs to redefine single records. A record in a DLC's definition
file can carry an `on_conflict` attribute:

| `on_conflict` | What the game does when the record exists already |
|---|---|
| not set | according to CD PROJEKT RED, a redefinition is an error. The game's own DLCs use such copies to add entries, for example more goods for a merchant. |
| `replace` | the new definition replaces the old one completely |
| `extend` | the elements of the new definition replace the matching ones of the old definition; the rest stays. In the game, tags of both are joined, while `base_abilities` of the new definition replace the old ones. |

The game merges these copies itself. ItemXL does not manage them. It only makes sure that **ItemXL's own changes** still
arrive in the game when such copies exist:

- **`replace` copies** always get the same change as the game's record, so it is there whichever copy the game uses.
- **`extend` copies** get the change too if they set the same field. Otherwise the copy would put its own value back.
  Fields the copy does not set stay out of it.
- **Lists in `extend` copies:** For tags, only removals (and a completely new list) go to the copy, since the game
  joins the tags anyway. For `base_abilities`, the whole change goes to the copy, since the copy's list is the one
  that counts. Other lists in `extend` copies are left as they are, and the report warns that the change may not
  arrive.

The report lists every such case under "stacked / overridden changes".

DLCs count wherever they are: in `<game>\dlc\` or inside a mod's bundle in `Mods\` (the game finds a `.reddlc` in
any bundle).

## Mods that cannot work together

ItemXL combines what it can. Two mods that change the same value are a [conflict](#conflicts), and the report names
the winner. An author who knows that a change of theirs does not fit another mod leaves it out when that mod is
there, with [`$if: {not: {mod: modOther}}`](06-rules.md#if): for the whole file, one document or one record.

## mod.io

Mods installed through the game's own mod browser (mod.io) are not supported. ItemXL does not read them, so their
records are not merged, and they can hide or replace what ItemXL builds.

## Game updates

ItemXL's changes are applied to the game's records as the installed game has them, so a patch that changes other
values of a record is taken along. A record or field a YAML file names that no longer exists is reported (see
[Report and console](09-report-and-console.md#the-report)). The other changes still go in.

## Script mods

ItemXL changes data, not scripts. Its own script `itemxl.ws` only uses annotations, so it needs no script merging and
works next to mods that replace vanilla scripts. Values that scripts change while the game runs are outside ItemXL's
merge and report. See [Scripts](12-scripts.md).

## Mods that build on other mods

- A YAML file can change the new records of another mod like the game's own. The order of the two mods does not
  matter for that, because new records are created first.
- Name the other mod in [`$requires`](06-rules.md#requires) when your file makes no sense without it, and use
  [`$if`](06-rules.md#if) for parts that only apply when it is installed.
- Prefer tags and [`$where`](06-rules.md#where) over long lists of the other mod's record names: a renamed record
  then does not break your mod.
- If the other mod changes a value you set, decide who wins with [`$after`](06-rules.md#after) instead of telling
  players to sort their mods.

Next: [Report and console](09-report-and-console.md).
