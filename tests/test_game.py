"""What ItemXL relies on in the game, against tests/game_baseline.txt (the game version ItemXL was last checked with).

After a game update this says what changed, sorted by what it means for ItemXL (docs/contributing/
07-game-updates.md says what to do for each part):

  [game]           witcher3.exe's file version (not the patch number the game's menu shows); informational
  [witcherscript]  the game's functions itemxl.ws wraps or calls, as the game declares them; a wrap whose arguments
                   no longer match the game's is an error on its own (the game's scripts would not compile)
  [definitions]    every definition XML of the game: a hash of its text as itemxl-cli roundtrip writes it

    python tests/test_game.py            compare; the new snapshot and a diff go to the work folder
    python tests/test_game.py --update   after checking a game update: make the current game the baseline
"""
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)
from tools import paths  # noqa: E402
import gamecheck  # noqa: E402

BASELINE = os.path.join(HERE, "game_baseline.txt")

# the game's functions itemxl.ws calls (plugin/src/script.cpp), with the class that declares them; "" for a global one
CALLS = [
    ("", "NameToString"),
    ("CDefinitionsManagerAccessor", "GetItemCategory"),
    ("CEntity", "AddTimer"),
    ("CGameplayEntity", "GetInventory"),
    ("CInventoryComponent", "GetAllItems"),
    ("CInventoryComponent", "GetItemName"),
    ("CR4Game", "GetGuiManager"),
    ("CCommonGame", "GetDefinitionsManager"),
    ("CR4GuiManager", "ShowNotification"),
    ("W3HorseManager", "GetInventoryComponent"),
    ("W3PlayerWitcher", "GetHorseManager"),
]


def itemxl_ws() -> str:
    """the fixed part of itemxl.ws, from its source"""
    with open(os.path.join(ROOT, "plugin", "src", "script.cpp"), encoding="utf-8") as f:
        src = f.read()
    m = re.search(r'R"WS\((.*?)\)WS"', src, re.S)
    return m.group(1) if m else ""


def witcherscript(problems: list[str]) -> list[str]:
    texts = gamecheck.script_texts(paths.GAME)
    lines = gamecheck.check_wraps("itemxl.ws", itemxl_ws(), texts, problems)
    for cls, name in CALLS:
        decl = gamecheck.declaration(texts, cls, name)
        if decl is None:
            problems.append(f"itemxl.ws calls {cls or '(global)'}.{name}, which the game's scripts no longer have")
        lines.append(f"calls {cls or '(global)'}.{name}: {decl or '(missing)'}")
    return sorted(set(lines))


def definitions(problems: list[str]) -> list[str]:
    out = os.path.join(paths.WORK, "game", "definitions")
    shutil.rmtree(out, ignore_errors=True)
    r = subprocess.run([paths.CLI, "roundtrip", out, "--game", paths.GAME], capture_output=True,
                       encoding="utf-8", errors="replace")
    if r.returncode != 0:
        problems.append("itemxl-cli roundtrip failed: " + " | ".join(r.stdout.strip().splitlines()[-5:]))
    lines = []
    for d, _, files in os.walk(out):
        for n in files:
            p = os.path.join(d, n)
            with open(p, "rb") as f:
                h = hashlib.sha1(f.read()).hexdigest()[:16]
            lines.append(f"{os.path.relpath(p, out).replace(os.sep, '/')} {h}")
    return sorted(lines)


def snapshot(problems: list[str]) -> str:
    out = ["# What ItemXL relies on in the game (tests/test_game.py). Made from the game alone, no mods.", "",
           "[game]", f"witcher3.exe {gamecheck.exe_version(paths.GAME)}", "",
           "[witcherscript]", *witcherscript(problems), "", "[definitions]", *definitions(problems)]
    return "\n".join(out) + "\n"


def run(update: bool = False) -> tuple[list[str], str]:
    if not paths.GAME:
        return [], "skipped: no game"
    problems: list[str] = []
    now = snapshot(problems)
    return gamecheck.compare(
        "ItemXL", BASELINE, now, problems, os.path.join(paths.WORK, "game"), update,
        {"witcherscript": "change itemxl.ws in plugin/src/script.cpp to the game's new declarations"},
        ("definitions", "definitions.txt",
         "python tests/run_all.py --build must pass (ItemXL reads and writes every definition XML); "
         "copy the list for mod authors from {listing} into CHANGELOG.md"))


if __name__ == "__main__":
    problems, summary = run("--update" in sys.argv)
    print(summary)
    print("\n".join(problems) or "ok")
    sys.exit(1 if problems else 0)
