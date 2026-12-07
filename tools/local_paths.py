"""local_paths.json and the game folder, the same in ItemXL and UIXL (tools/paths.py names the project's paths).

A value in local_paths.json may be a list (one file for several machines): the first path that exists counts. An
environment variable <PREFIX>_<NAME> wins over the file.
"""
import json
import os
import re


def find_game() -> str:
    """The game folder from the registry: Steam (its libraries) or GOG. "" when not found."""
    try:
        import winreg
    except ImportError:
        return ""
    found = []
    for key in (r"SOFTWARE\WOW6432Node\Valve\Steam", r"SOFTWARE\Valve\Steam"):
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key) as k:
                steam = winreg.QueryValueEx(k, "InstallPath")[0]
        except OSError:
            continue
        libs = [steam]
        try:
            with open(os.path.join(steam, "steamapps", "libraryfolders.vdf"), encoding="utf-8") as f:
                libs += [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', f.read())]
        except OSError:
            pass
        found += [os.path.join(lib, "steamapps", "common", "The Witcher 3") for lib in libs]
    for gog_id in ("1495134320", "1207664663", "1207664643"):   # Game of the Year Edition, base game
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\GOG.com\Games\\" + gog_id) as k:
                found.append(winreg.QueryValueEx(k, "path")[0])
        except OSError:
            pass
    for p in found:
        if os.path.isdir(os.path.join(p, "content", "content0")):
            return p
    return ""


def load(root: str, prefix: str, defaults: dict) -> dict:
    """defaults, then <root>/local_paths.json, then the environment; GAME found when still empty"""
    p = dict(defaults)
    local = os.path.join(root, "local_paths.json")
    if os.path.isfile(local):
        with open(local, encoding="utf-8") as f:
            p.update(json.load(f))
    for k in p:
        if isinstance(p[k], list):
            p[k] = next((one for one in p[k] if os.path.exists(one)), p[k][0] if p[k] else "")
        p[k] = os.environ.get(prefix + "_" + k, p[k])
    p["GAME"] = p.get("GAME") or find_game()
    return p


def show(root: str, p: dict, keys: list, template: dict, hint: str = "") -> None:
    """py tools\\paths.py: prints what was found; without local_paths.json, writes one from template (GAME filled in)"""
    width = max(len(k) for k in keys)
    for k in keys:
        v = p.get(k, "")
        print(f"{k:{width}} {v or '(not set)'}{'' if not v or os.path.exists(v) else '  (does not exist)'}")
    local = os.path.join(root, "local_paths.json")
    if not os.path.isfile(local):
        with open(local, "w", encoding="utf-8") as f:
            json.dump({**template, "GAME": p["GAME"]}, f, indent=2)
            f.write("\n")
        print(f"\nwrote {local}" + ("" if p["GAME"] else ": the game was not found, set GAME there") + hint)
