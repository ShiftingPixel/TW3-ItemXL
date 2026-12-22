# Troubleshooting

Start with the [report](09-report-and-console.md): most problems are named there. The TW3SE log
(`<game>\bin\x64_dx12\tw3se\tw3se.log`) has ItemXL's `[ItemXL]` lines and the script compiler's messages.

## Nothing seems to happen at game start

- Is `ItemXL.dll` in `<game>\bin\x64_dx12\tw3se\plugins\` and TW3SE installed? The TW3SE log lists loaded plugins.
- If nothing changed, ItemXL keeps the last output on purpose. To force a build, delete the folder
  `Mods\mod00000_ItemXL` and start the game.
- Does the TW3SE log say `cannot write ...`? ItemXL could not write its output: it has no permission to write to the
  game folder, the disk is full or a program blocks it (a virus scanner, Windows' controlled folder access). The game
  then starts with the last good output. If that is no longer complete, ItemXL turns it off and writes this to the log.

## My YAML file is not in the report

- Is the YAML file in `Mods\<mod>\itemxl\` and does it end in `.yaml` or `.yml`?
- Is the mod enabled in `mods.settings`?
- A syntax error skips the whole file: look under `ERRORS` for the file name and line. A typical one is a colon too
  many or a key indented under the wrong record.
- A `$requires` that does not hold skips the file with an error; an `$if` that does not hold shows as `[if]`.

## A change does not show in the game

- Check the record with `/itemxl show <name>` in the TW3SE console: it shows what ItemXL wrote.
- Does the report list the key under `ERRORS`? A misspelt key with `$` is left out (`unknown key '...'`), while the rest
  of the record is changed.
- Another mod may set the same field later: look for the record under `CONFLICTS`.
- A mod listed in `mods.settings` that replaces the whole definition file may win over ItemXL's result. The report warns
  about it. See
  [The output mod and `mods.settings`](08-load-order-and-compatibility.md#the-output-mod-and-modssettings).
- A DLC copy with `on_conflict="extend"` or `"replace"` may win in the game. ItemXL handles them, see
  [XML override](08-load-order-and-compatibility.md#xml-override). Look under "stacked / overridden changes".
- A script may change the value at runtime, which ItemXL cannot see.
- `$base` copies the game's record, not what other mods made of it. A balance mod's change to the original does not
  reach your copy. Set the value yourself or use [`$if`](06-rules.md#example-a-patch-inside-your-own-mod).

## A change made while the game runs does not show

- Is TW3SE 1.4.0 or later installed? The TW3SE log says "TW3SE 1.4.0 or later is needed" otherwise.
- A new YAML file or a mod added after the game started is not watched. Use `/itemxl reload`.
- After saving, the TW3SE log has `live:` lines: the records that were loaded and what waits for the next start
  (removed records, models, textures, icons).
- An item already in an inventory may keep what it had (rune slots, for example, only ever grow). Look at a new one.
- New Game Plus changes are only loaded in a New Game Plus game.
- `/itemxl live off` may have turned the watching off. `/itemxl live on` turns it on again. If a look at the files
  ever took too long, the log says the watching stopped for the session.

## A new item is missing or nameless

- Not at the merchant: is the loot list name right (`itemxl-cli search _store_ --tag loot`)?
- No name: `$text` needs at least `en`. Warnings like "new item … has no localisation_key_name" point to it.
- The report warns when a `$where` rule matches nothing. Check its filter.

## An item looks wrong

- Invisible model: the `.buffer` file next to the `.w2mesh` is missing from `itemxl\files\`.
- Old look with gloves on: set `gloves` in [`$appearance`](07-appearance.md).
- No scabbard on a sword moved between slots: the bound scabbard has the category of the old slot
  (`silver_scabbards` / `steel_scabbards`). Bind one of the right kind through `player_override`.
- Icon blank or missing: a DXT5 `.dds` of 64×128 (weapons, armor) or 64×64, set with `icon`.

## The game ends right after loading scripts

A script does not compile. The TW3SE log has "compiler ERROR" with the file and line. Common causes:

- An event wrapped with a return type. Events always return `bool` implicitly. Write
  `@wrapMethod(CR4Player) function OnHolsteredItem(category : name, slotName : name)` without `: bool`.
- An event without a `return` on every path or with an empty `return;`.
- A write through a call's result (`GetSomething().field = x`) or an array method on it (`GetList().Size()`):
  WitcherScript needs a local variable first.
- A name literal with brackets or other signs, such as `'My Sword (Steel)'`. See
  [Scripts](12-scripts.md#item-names-in-scripts).
- Two mods define the same field or method.

## The game crashes

See [After a crash](09-report-and-console.md#after-a-crash). Disable ItemXL mods one by one to find the one that
causes it, or remove `ItemXL.dll` and `mod00000_ItemXL` together to test without ItemXL.

Next: [Examples](14-examples.md).
