"""Paths the tests and tools need. Nothing here belongs to one machine.

Needed by everything:
  GAME        the game folder; found through Steam or GOG, else set it

Set a path in local_paths.json in the project root (not in git), or as ITEMXL_<NAME>, e.g.

  {"GAME": "D:/SteamLibrary/steamapps/common/The Witcher 3"}

A value may be a list (one file for several machines): the first path that exists counts (tools/local_paths.py).
"""
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import local_paths  # noqa: E402

find_game = local_paths.find_game
P = local_paths.load(ROOT, "ITEMXL", {
    "GAME": "",
    "TW3SE_SDK": os.path.join(ROOT, "third_party", "TW3SE-SDK"),   # not in git (third-party code)
    "WORK": os.path.join(tempfile.gettempdir(), "itemxl-tests"),   # the tests' work folder
})

GAME = P["GAME"]
TW3SE_SDK = P["TW3SE_SDK"]
WORK = P["WORK"]
CLI = os.path.join(ROOT, "plugin", "out", "itemxl-cli.exe")
DLL = os.path.join(ROOT, "plugin", "out", "ItemXL.dll")


if __name__ == "__main__":
    local_paths.show(ROOT, P, ["GAME", "TW3SE_SDK", "WORK"], {"GAME": ""})
