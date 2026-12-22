r"""All ItemXL tests in one run.

    python tests/run_all.py            uses plugin/out/itemxl-cli.exe as it is
    python tests/run_all.py --build    builds the plugin and the CLI first (plugin/build.bat)

Steps:
  1. version   itemxl-cli and the version resource of both files report the version from plugin/src/version.hpp
  2. YAML      the C++ reader against PyYAML, every YAML file of the tests
  3. browse, schema, script, appearance   see tests/test_*.py
  4. cases     every tests/cases/*.json: the mods are put together in the work folder (tools/paths.py: WORK), built
               by itemxl-cli, and checked against the case's expectations (report and written files)
  5. load order, local paths, check, output, live   see the functions of the same names
  6. roundtrip every definition XML of the game read and written again; the written text must read back the same
  7. game      what ItemXL relies on in the game against tests/game_baseline.txt (test_game.py)

Everything a case needs is in the project or made from the game's own files. The sources of a mod or DLC folder:
  {"own": "Mods/modX"}        a folder of the case (tests/cases/<case>/...)
  {"project": "examples/..."} a folder of the project
  {"pack": "dlc/dlcx"}        loose files of the case, packed into content\blob0.bundle (a DLC folder of a mod)
  {"override": [...]}         a mod that replaces whole files of the game: each entry names a file of the game, an
                              item in it and the attribute to set; packed into content\blob0.bundle
"""
import ctypes
import glob
import json
import os
import re
import shutil
import stat
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)

from tools import paths  # noqa: E402
import w3files  # noqa: E402
import test_schema  # noqa: E402
import test_script  # noqa: E402
import test_appearance  # noqa: E402
import test_yaml  # noqa: E402
import test_game  # noqa: E402

WORK = paths.WORK


def locked(path: str):
    """the file open so that others can read it, but neither write nor replace it; closed with CloseHandle"""
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.CreateFileW.restype = ctypes.c_void_p
    h = k.CreateFileW(path, 0x80000000, 1, None, 3, 0, None)   # GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING
    if h in (None, ctypes.c_void_p(-1).value):
        raise ctypes.WinError(ctypes.get_last_error())
    return lambda: k.CloseHandle(ctypes.c_void_p(h))


def rmtree(p: str) -> None:
    """Removes a folder, also read-only files (copies can keep that flag)."""
    def unlock(func, path, _exc):
        os.chmod(path, stat.S_IWRITE)
        func(path)
    if os.path.isdir(p):
        shutil.rmtree(p, onexc=unlock)


results: list[tuple[str, list[str], str]] = []    # (step, problems, note)
_last = [time.time()]


def step(name: str, problems: list[str], note: str = "") -> None:
    results.append((name, problems, note))
    now = time.time()
    took, _last[0] = now - _last[0], now
    print(f"{'ok  ' if not problems else 'FAIL'} {name}" + (f"  ({note})" if note else "") + f"  [{took:.1f}s]")
    for p in problems:
        print("     " + p.replace("\n", "\n     "))


# ----------------------------------------------------------------- cases ----

def fetch(spec: dict, case_dir: str, target: str) -> str | None:
    """Copies one mod or DLC folder into target. Returns a problem text or None."""
    if "own" in spec:
        src = os.path.join(case_dir, spec["own"])
    elif "project" in spec:
        src = os.path.join(ROOT, spec["project"])
    elif "pack" in spec:
        src = os.path.join(case_dir, spec["pack"])
        if not os.path.isdir(src):
            return f"not found: {src}"
        files = {}
        for r, _d, fs in os.walk(src):
            for f in fs:
                fp = os.path.join(r, f)
                files[os.path.relpath(fp, src)] = open(fp, "rb").read()
        w3files.pack(files, os.path.join(target, "content"))
        return None
    elif "override" in spec:
        files = {}
        game = w3files.extract(*{o["file"] for o in spec["override"]})
        for o in spec["override"]:
            key = o["file"].lower()
            if key not in game:
                return f"the game has no {o['file']}"
            text = files.get(o["file"]) or game[key].decode("utf-8")
            if "drop_item" in o:
                # Simulate an outdated mod built against an older game patch that lacks a record added later
                pat = r'<item\s+name\s*=\s*"' + re.escape(o["drop_item"]) + r'"[^>]*>.*?</item>\s*'
                if not re.search(pat, text, flags=re.S):
                    return f"{o['file']}: no item {o['drop_item']} to drop"
                files[o["file"]] = re.sub(pat, "", text, count=1, flags=re.S)
                continue
            # (the game's files pad "=" with tabs)
            tag = re.search(r'<item\s+name\s*=\s*"' + re.escape(o["item"]) + r'"[^>]*>', text)
            attr = r'\b' + o["attr"] + r'\s*=\s*"[^"]*"'
            if not tag or not re.search(attr, tag.group(0)):
                return f"{o['file']}: no item {o['item']} with {o['attr']}"
            new = re.sub(attr, f'{o["attr"]}="{o["value"]}"', tag.group(0), count=1)
            files[o["file"]] = text.replace(tag.group(0), new, 1)
        enc = spec.get("encoding", "utf-8")
        w3files.pack({k: v.encode(enc) for k, v in files.items()}, os.path.join(target, "content"))
        return None
    else:
        return f"unknown source {spec}"
    if not os.path.isdir(src):
        return f"not found: {src}"
    shutil.copytree(src, target)
    return None


def run_case(path: str) -> None:
    name = os.path.splitext(os.path.basename(path))[0]
    with open(path, encoding="utf-8") as f:
        case = json.load(f)
    case_dir = os.path.join(HERE, "cases", name)
    w = os.path.join(WORK, name)
    rmtree(w)
    problems = []
    for kind, folder in (("mods", "Mods"), ("dlc", "dlc")):
        for mod, spec in case.get(kind, {}).items():
            p = fetch(spec, case_dir, os.path.join(w, folder, mod))
            if p:
                problems.append(p)
    if problems:
        step(f"case {name}", problems, "inputs missing")
        return
    settings = os.path.join(w, "mods.settings")
    with open(settings, "w", encoding="utf-8") as f:
        for mod, (enabled, prio) in case.get("settings", {}).items():
            f.write(f"[{mod}]\nEnabled={enabled}\nPriority={prio}\n\n")
    dlc = os.path.join(w, "dlc") if case.get("dlc") else ""

    cpp = os.path.join(w, "out")
    args = [paths.CLI, "build", "--game", paths.GAME, "--mods", os.path.join(w, "Mods"), "--settings", settings,
            "--out", cpp, "--force"]
    if dlc:
        args += ["--dlc", dlc]
    if case.get("tw3se_items"):                      # TW3SE's own items (w3.items), a file of the case
        args += ["--tw3se-items", os.path.join(case_dir, case["tw3se_items"])]
    r = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
    rep_path = os.path.join(cpp, "itemxl_report.txt")
    rep = open(rep_path, encoding="utf-8").read() if os.path.isfile(rep_path) else ""
    if not rep:
        step(f"case {name}", [f"itemxl-cli wrote no report: {r.stderr[-500:]}"])
        return
    sections = report_sections(rep)
    conflicts, errors = sections.get("CONFLICTS", []), sections.get("ERRORS", [])
    # the warnings of the mods; the ones about the game's own files depend on the installed game version
    warnings = [x for x in sections.get("WARNINGS", []) if not x.startswith("vanilla ") and "duplicate attribute" not in x]

    exp = case.get("expect", {})
    if "conflicts" in exp and len(conflicts) != exp["conflicts"]:
        problems.append(f"conflicts: {conflicts}, expected {exp['conflicts']}")
    if "errors" in exp:
        if len(errors) != exp["errors"]:
            problems.append(f"errors: {errors}, expected {exp['errors']}")
    elif errors:
        problems.append(f"errors in the build: {errors}")
    for e_ in exp.get("errors_contain_cpp", []):
        if e_.replace("/", chr(92)) not in rep:
            problems.append(f"the report lacks the error: {e_}")
    if "warnings" in exp and len(warnings) != exp["warnings"]:
        problems.append(f"warnings: {warnings}, expected {exp['warnings']}")
    for t_ in exp.get("report_contains", []):
        if t_.replace("/", chr(92)) not in rep:
            problems.append(f"the report lacks: {t_}")
    for w_ in exp.get("warnings_contain", []):
        if w_ not in warnings and w_ not in [x.replace(chr(92), "/") for x in warnings]:
            problems.append(f"missing warning: {w_}")
    b = os.path.join(cpp, "content", "blob0.bundle")
    out = {k: v.decode("utf-8-sig", "replace") for k, v in w3files.unpack(b).items()} if os.path.isfile(b) else {}

    def key(f):                       # cases write depot paths with / for readability
        return f.replace("/", chr(92)).lower()
    for f, text in exp.get("contains", []):
        if text not in out.get(key(f), ""):
            problems.append(f"{f} should contain {text}")
    for f, text in exp.get("absent", []):
        if text in out.get(key(f), ""):
            problems.append(f"{f} should not contain {text}")
    for lang, text in exp.get("texts", []):
        tp = os.path.join(cpp, "tw3se", "strings", lang + ".txt")
        body = open(tp, encoding="utf-8").read() if os.path.isfile(tp) else ""
        if text not in body:
            problems.append(f"texts {lang} should contain {text!r}")
    for lang, text in exp.get("absent_texts", []):
        tp = os.path.join(cpp, "tw3se", "strings", lang + ".txt")
        if os.path.isfile(tp) and text in open(tp, encoding="utf-8").read():
            problems.append(f"texts {lang} should not contain {text!r}")
    for f in exp.get("written", []):
        if key(f) not in out:
            problems.append(f"{f} should be written")
    for f in exp.get("not_written", []):
        if key(f) in out:
            problems.append(f"{f} should not be written")
    step(f"case {name}", problems, f"{len(out)} files, {len(conflicts)} conflicts")


def load_order() -> None:
    """mods.settings and the Mods folder as the game reads them (modlist.cpp; the rules of Smooth UI Remastered's
    mods_settings.py). modAlpha and modBeta replace def_item_bolts.xml with another price of Bodkin Bolt: the price
    in ItemXL's output names the mod that won."""
    w = os.path.join(WORK, "load_order")
    rmtree(w)
    mods = os.path.join(w, "Mods")
    problems = []
    for mod, price in (("modAlpha", "7"), ("modBeta", "8"), ("_modAaa", "9"), ("modAaa", "9")):
        p = fetch({"override": [{"file": "gameplay\\items\\def_item_bolts.xml", "item": "Bodkin Bolt",
                                 "attr": "price", "value": price}]}, "", os.path.join(mods, mod))
        if p:
            step("load order", [p])
            return
    # a folder not named mod*, and bundles without metadata.store: the game loads neither
    os.remove(os.path.join(mods, "modAaa", "content", "metadata.store"))
    settings = os.path.join(w, "mods.settings")
    out = os.path.join(w, "out")

    def build(text: str) -> tuple[str, str]:
        with open(settings, "w", encoding="utf-8") as f:
            f.write(text)
        subprocess.run([paths.CLI, "build", "--game", paths.GAME, "--mods", mods, "--settings", settings, "--out", out,
                        "--force"], capture_output=True)
        b = os.path.join(out, "content", "blob0.bundle")
        files = w3files.unpack(b) if os.path.isfile(b) else {}
        xml = files.get("gameplay\\items\\def_item_bolts.xml", b"").decode("utf-8-sig", "replace")
        m = re.search(r'<item\s+name\s*=\s*"Bodkin Bolt"[^>]*\bprice\s*=\s*"(\d+)"', xml)
        rep_path = os.path.join(out, "itemxl_report.txt")
        rep = open(rep_path, encoding="utf-8").read() if os.path.isfile(rep_path) else ""
        winner = {"7": "modAlpha", "8": "modBeta", "9": "a mod the game does not load"}.get(m.group(1) if m else "", "?")
        return winner, rep

    for text, winner, why in [
        ("", "modAlpha", "without mods.settings the names decide"),
        ("[modAlpha]\nEnabled=false\n", "modBeta", "Enabled=false disables"),
        ("[modAlpha]\nEnabled=0\n", "modBeta", "Enabled=0 disables"),
        ("[modBeta]\nEnabled=1\n", "modBeta", "a section without Priority loads before mods without one"),
        ("[modAlpha]\nPriority=0\n[modBeta]\nPriority=-1\n", "modAlpha", "a negative Priority is no priority"),
        ("[modBeta]\nPriority=0\n[modAlpha]\nPriority=5\n[modBeta]\nPriority=9\n", "modBeta",
         "a section twice: the first value counts"),
        ("[modAlpha]\nPriority=5\n[bad name]\n[modBeta]\nPriority=0\n", "modAlpha",
         "the game stops reading at a header with a space"),
        ("; a comment\n[modBeta]\nPriority=0\n", "modAlpha", "a line before the first header: the file is ignored"),
        ("[modBeta]\npriority=0\n[modAlpha]\nPriority=5\n", "modAlpha",
         "only Priority spelled so counts (then the names decide)"),
    ]:
        got, rep = build(text)
        if got != winner:
            problems.append(f"mods.settings, {why}: {got} won, expected {winner}")
    # the report: sections the game ignores, an unclear order, a mod listed before ItemXL's output
    _, rep = build("[modAlpha]\nPriority=5\n[bad name]\n[modBeta]\nPriority=0\n")
    if "mods.settings: the game stops reading at line 3" not in rep:
        problems.append("no warning about the sections the game ignores")
    _, rep = build("[modAlpha]\nEnabled=1\n[modBeta]\nPriority=0\n")
    if "it is not known whether the game reads ItemXL's result" not in rep:
        problems.append("no warning about an unclear load order")
    if "modBeta replaces gameplay\\items\\def_item_bolts.xml and is listed in mods.settings before" not in rep:
        problems.append("no warning about a mod that loads before ItemXL's output")
    _, rep = build("[mod00000_ItemXL]\nPriority=0\n[modAlpha]\nPriority=1\n[modBeta]\nPriority=2\n")
    if "WARNINGS: 0" not in rep:
        problems.append("warnings although ItemXL's output loads first: " + rep[rep.find("WARNINGS"):][:300])
    _, rep = build("[mod00000_ItemXL]\nEnabled=false\n")
    if "mod00000_ItemXL is disabled in mods.settings" not in rep:
        problems.append("no warning about ItemXL's output disabled with Enabled=false")
    step("load order", problems, "mods.settings rules, folders not named mod*, bundles without metadata.store")


def local_paths() -> None:
    """A fresh copy of the repository: tools/paths.py writes local_paths.json with the game it found, and
    itemxl-cli reads GAME from there (a list: the first path that exists; a wrong one gives the usual message)."""
    w = os.path.join(WORK, "local_paths")
    rmtree(w)
    os.makedirs(os.path.join(w, "tools"))
    os.makedirs(os.path.join(w, "plugin", "out"))
    for f in ("__init__.py", "paths.py", "local_paths.py"):
        shutil.copy(os.path.join(ROOT, "tools", f), os.path.join(w, "tools", f))
    cli = os.path.join(w, "plugin", "out", "itemxl-cli.exe")
    shutil.copy(paths.CLI, cli)
    problems = []
    env = {k: v for k, v in os.environ.items() if not k.startswith("ITEMXL_")}
    r = subprocess.run([sys.executable, os.path.join(w, "tools", "paths.py")], capture_output=True, text=True, env=env)
    lp = os.path.join(w, "local_paths.json")
    if not os.path.isfile(lp):
        problems.append("tools/paths.py wrote no local_paths.json: " + r.stdout[-300:] + r.stderr[-300:])
    elif paths.GAME and os.path.normcase(os.path.normpath(json.load(open(lp, encoding="utf-8")).get("GAME") or "")) != \
            os.path.normcase(os.path.normpath(paths.GAME)):
        problems.append(f"local_paths.json has another game folder: {open(lp, encoding='utf-8').read()}")
    if "GAME" not in r.stdout:
        problems.append("tools/paths.py printed nothing: " + r.stdout[-300:])

    def show(game) -> subprocess.CompletedProcess:
        with open(lp, "w", encoding="utf-8") as f:
            json.dump({"GAME": game}, f)
        return subprocess.run([cli, "show", "Bodkin Bolt"], capture_output=True, text=True, cwd=w)
    r = show(os.path.join(w, "no game here"))
    if r.returncode == 0 or "the game folder was not found" not in r.stderr:
        problems.append(f"a wrong GAME in local_paths.json: {r.returncode} {r.stderr[-300:]}")
    r = show([os.path.join(w, "no game here"), paths.GAME])
    if r.returncode != 0 or "Bodkin Bolt" not in r.stdout:
        problems.append(f"a list in local_paths.json: {r.returncode} {r.stderr[-300:]}")
    step("local paths", problems, "tools/paths.py writes local_paths.json, itemxl-cli reads GAME from it")


def check() -> None:
    """itemxl-cli check: a mod with the mods next to it. modCheckA and modCheckB set the same price (a conflict of
    both), modCheckAB only starts with the name of another mod, modCheckBad has an unknown key. Nothing is written."""
    w = os.path.join(WORK, "check")
    rmtree(w)
    mods = os.path.join(w, "Mods")
    for mod, text in (("modCheckA", "item:\n  Bodkin Bolt:\n    price: 5\n"),
                      ("modCheckB", "item:\n  Bodkin Bolt:\n    price: 7\n"),
                      ("modCheckAB", "item:\n  Bodkin Bolt:\n    weight: 0.07\n"),
                      ("modCheckBad", "item:\n  Blunt Bolt:\n    $bogus: 1\n    price: 6\n"),
                      ("~modCheckOff", "item:\n  Blunt Bolt:\n    $bogus: 1\n"),
                      ("modCheckNone", None)):
        os.makedirs(os.path.join(mods, mod, "itemxl" if text else "content"))
        if text:
            with open(os.path.join(mods, mod, "itemxl", "x.yaml"), "w", encoding="utf-8") as f:
                f.write(text)
    settings = os.path.join(w, "mods.settings")
    with open(settings, "w", encoding="utf-8") as f:
        f.write("[modCheckBad]\nEnabled=0\n")

    def tree():
        return sorted((r, tuple(d), tuple(f)) for r, d, f in os.walk(w))
    before = tree()
    problems = []
    for mod, extra, code, last in [
        ("modCheckA", [], 1, "modCheckA: 0 error(s), 1 conflict(s)"),
        ("modCheckB\\", [], 1, "modCheckB: 0 error(s), 1 conflict(s)"),
        ("modCheckAB", [], 0, "modCheckAB: OK"),
        ("modCheckBad", [], 1, "modCheckBad: 1 error(s), 0 conflict(s)"),
        ("modCheckBad", ["--settings", settings], 1, "modCheckBad was not checked: it is disabled in mods.settings"),
        ("~modCheckOff", [], 1, "~modCheckOff was not checked: the game loads only folders whose names start with mod"),
        ("modCheckNone", [], 1, "modCheckNone has no itemxl folder"),
    ]:
        r = subprocess.run([paths.CLI, "check", os.path.join(mods, mod), "--game", paths.GAME] + extra,
                           capture_output=True, text=True, encoding="utf-8", errors="replace")
        lines = r.stdout.strip().splitlines() or [r.stderr]
        if r.returncode != code or lines[-1] != last:
            problems.append(f"check {mod} {extra}: exit code {r.returncode}, {lines[-1]!r}, expected {code}, {last!r}")
        if "CONFLICTS: 1" not in lines or "packed: no, only checked" not in lines:
            problems.append(f"check {mod}: the report of the whole build is missing")
    r = subprocess.run([paths.CLI, "check", os.path.join(mods, "modNotThere"), "--game", paths.GAME], capture_output=True)
    if r.returncode != 2:
        problems.append(f"check of a missing folder: exit code {r.returncode}, expected 2")
    if tree() != before:
        problems.append("check wrote or removed files")
    step("check", problems, "one mod with its neighbours: errors, conflicts, mods the game does not load; nothing written")


def report_sections(rep: str) -> dict:
    """The lists of the report: "CONFLICTS: n", "ERRORS: n", "WARNINGS: n", each followed by its indented lines."""
    out, cur = {}, None
    for line in rep.splitlines():
        m = re.match(r"([A-Z]+): \d+$", line)
        if m:
            cur = out.setdefault(m.group(1), [])
        elif cur is not None and line.startswith("  "):
            cur.append(line[2:])
        else:
            cur = None
    return out


# ------------------------------------------------------------- roundtrip ----

def roundtrip() -> None:
    out = os.path.join(WORK, "roundtrip")
    rmtree(out)
    r = subprocess.run([paths.CLI, "roundtrip", out, "--game", paths.GAME], capture_output=True, text=True)
    lines = r.stdout.strip().splitlines()
    problems = [] if r.returncode == 0 else lines[-20:]
    step("roundtrip", problems, lines[-1] if lines else "no output")


def output() -> None:
    """The output folder: a rebuild replaces it file by file and removes what an older build left; with nothing
    changed the CLI keeps it as it is."""
    w = os.path.join(WORK, "bolts")
    out = os.path.join(w, "out")
    problems = []
    if not os.path.isdir(out):
        step("output", ["the bolts case did not run"])
        return
    stale = os.path.join(out, "content", "old_build_leftover.bundle")
    open(stale, "wb").write(b"x")
    args = [paths.CLI, "build", "--game", paths.GAME, "--mods", os.path.join(w, "Mods"), "--settings",
            os.path.join(w, "mods.settings"), "--out", out]
    subprocess.run(args + ["--force"], capture_output=True)
    if os.path.exists(stale):
        problems.append("a file of an older build was not removed")
    if os.path.isdir(out + ".tmp"):
        problems.append("the staging folder was left behind")
    r = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if "nothing changed" not in (r.stdout + r.stderr):
        problems.append("a second build without changes did not keep the output: " + (r.stdout + r.stderr)[-300:])
    # UIXL's output is written after ItemXL's build at the same start: no reason to build again
    ui = os.path.join(w, "Mods", "mod00000_UIXL", "content")
    os.makedirs(ui, exist_ok=True)
    open(os.path.join(ui, "blob0.bundle"), "wb").write(b"x")
    open(os.path.join(ui, "metadata.store"), "wb").write(b"x")
    r = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if "nothing changed" not in (r.stdout + r.stderr):
        problems.append("a new mod00000_UIXL made ItemXL build again")
    rmtree(os.path.dirname(ui))
    # a file of the output is gone: built again, though the inputs are the same
    blob = os.path.join(out, "content", "blob0.bundle")
    os.remove(blob)
    subprocess.run(args, capture_output=True)
    if not os.path.isfile(blob):
        problems.append("a missing file of the output was not built again")
    # a locked file of the output: nothing is replaced, not even the files that could be
    content = os.path.join(out, "content")
    old = {n: os.stat(os.path.join(content, n)).st_mtime_ns for n in ("blob0.bundle", "metadata.store")}
    free = locked(os.path.join(content, "metadata.store"))
    r = subprocess.run(args + ["--force"], capture_output=True, text=True, encoding="utf-8", errors="replace")
    free()
    if r.returncode == 0 or "Nothing was changed" not in (r.stdout + r.stderr):
        problems.append(f"a locked file of the output is no error: {(r.stdout + r.stderr)[-300:]}")
    if old != {n: os.stat(os.path.join(content, n)).st_mtime_ns for n in old}:
        problems.append("a locked file left a mix of old and new files")
    # a read-only file is replaced
    os.chmod(os.path.join(content, "blob0.bundle"), stat.S_IREAD)
    r = subprocess.run(args + ["--force"], capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0 or old["blob0.bundle"] == os.stat(os.path.join(content, "blob0.bundle")).st_mtime_ns:
        problems.append(f"a read-only file of the output was not replaced: {(r.stdout + r.stderr)[-300:]}")
    # a locked report does not hold back the output, but the next start builds again
    free = locked(os.path.join(out, "itemxl_report.txt"))
    r = subprocess.run(args + ["--force"], capture_output=True, text=True, encoding="utf-8", errors="replace")
    free()
    if r.returncode != 0 or "cannot write 1 file" not in (r.stdout + r.stderr) or os.path.exists(os.path.join(out, "itemxl.stamp")):
        problems.append(f"a locked report: {(r.stdout + r.stderr)[-300:]}")
    subprocess.run(args + ["--force"], capture_output=True, text=True, encoding="utf-8", errors="replace")
    # an output folder that cannot be made (a file is in its way)
    blocked = os.path.join(w, "blocked")
    open(blocked, "wb").write(b"x")
    r = subprocess.run(args[:-1] + [os.path.join(blocked, "mod00000_ItemXL")], capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    if r.returncode == 0 or "cannot write" not in (r.stdout + r.stderr):
        problems.append("an output that cannot be written is no error")
    step("output", problems, "rebuild in place, stale files removed, unchanged inputs kept, missing files, locked and read-only files, not writable")


def live() -> None:
    """Live changes: the examples case built as at the start, then one price changed in a copy of its mods, and one
    price in a file the start's output did not have (Torch, def_item_misc.xml). The live build (--live) writes nothing
    but the report and texts, and its delta holds just those records, with on_conflict="replace" because the game
    already has them (not the other records of the new file); the New Game Plus copies go into the second XML; a delta
    against itself holds nothing."""
    w = os.path.join(WORK, "examples")
    out = os.path.join(w, "out")
    bundle = os.path.join(out, "content", "blob0.bundle")
    if not os.path.isfile(bundle):
        step("live", ["the examples case did not run"])
        return
    lw = os.path.join(WORK, "live")
    rmtree(lw)
    shutil.copytree(os.path.join(w, "Mods"), os.path.join(lw, "Mods"))
    y = os.path.join(lw, "Mods", "modItemXLExampleBlade", "itemxl", "example_blade.yaml")
    text = open(y, encoding="utf-8").read()
    open(y, "w", encoding="utf-8").write(text.replace("    price: 400", "    price: 777", 1))
    with open(os.path.join(os.path.dirname(y), "live_torch.yaml"), "w", encoding="utf-8") as f:
        f.write("item:\n  Torch:\n    price: 99\n")
    problems = []

    def run(mods: str, delta: str) -> str:
        args = [paths.CLI, "build", "--game", paths.GAME, "--mods", mods, "--settings", os.path.join(w, "mods.settings"),
                "--out", os.path.join(lw, "out"), "--live", bundle, "--delta", delta,
                "--delta-plus", delta + ".plus"]
        r = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if r.returncode:
            problems.append(f"live build failed: {r.stderr[-500:]}")
        return r.stdout

    def xml_of(p: str) -> str:
        return open(p, encoding="utf-8").read() if os.path.isfile(p) else ""

    delta = os.path.join(lw, "delta.xml")
    got = run(os.path.join(lw, "Mods"), delta)
    lines = got.splitlines()
    if "records: 2" not in lines or "item 'ItemXL Example Blade'" not in got or "item 'Torch'" not in got:
        problems.append(f"expected two changed records (the blade, Torch), got: {got[:500]}")
    if "New Game Plus records: 2" not in lines:
        problems.append(f"expected two changed New Game Plus records, got: {got[:500]}")
    plus = open(delta + ".plus", encoding="utf-8").read() if os.path.isfile(delta + ".plus") else ""
    if 'price="777"' not in plus or 'price="777"' not in xml_of(delta):
        problems.append("the normal or the New Game Plus delta lacks the new price")
    xml = open(delta, encoding="utf-8").read() if os.path.isfile(delta) else ""
    if 'price="777"' not in xml or 'on_conflict="replace"' not in xml:
        problems.append("the delta lacks the new price or on_conflict=\"replace\"")
    if not re.search(r'<item name="Torch"[^>]*price="99"[^>]*on_conflict="replace"', xml):
        problems.append("the delta lacks Torch with its new price and on_conflict=\"replace\"")
    if os.path.exists(os.path.join(lw, "out", "content")) or os.path.exists(os.path.join(lw, "out", "itemxl.stamp")):
        problems.append("a live build wrote the game's files or the stamp")
    same = run(os.path.join(w, "Mods"), os.path.join(lw, "same.xml"))
    if "records: 0" not in same.splitlines() or "New Game Plus records: 0" not in same.splitlines():
        problems.append(f"a delta against the same build is not empty: {same[:300]}")
    step("live", problems, "live build: changed records only, also of a file new in the output; replace; nothing written")


def version() -> None:
    with open(os.path.join(ROOT, "plugin", "src", "version.hpp"), encoding="utf-8-sig") as f:
        want = re.search(r'#define ITEMXL_VERSION "([^"]+)"', f.read()).group(1)
    out = subprocess.run([paths.CLI, "version"], capture_output=True, text=True).stdout.strip()
    p = [] if out == f"ItemXL {want}" else [f"itemxl-cli version says {out!r}, version.hpp says {want}"]
    # the version resource (Windows: Properties > Details): VS_FIXEDFILEINFO starts with the signature 0xFEEF04BD
    note = want
    for exe in ("ItemXL.dll", "itemxl-cli.exe"):
        if exe == "ItemXL.dll" and not os.path.isfile(paths.DLL):
            note += ", no ItemXL.dll (built without the TW3SE SDK)"   # build.bat cli: the tests need only the CLI
            continue
        with open(os.path.join(ROOT, "plugin", "out", exe), "rb") as f:
            data = f.read()
        at = data.find(struct.pack("<I", 0xFEEF04BD))
        if at < 0:
            p.append(f"{exe}: no version resource")
            continue
        ms, ls = struct.unpack_from("<II", data, at + 8)
        got = f"{ms >> 16}.{ms & 0xFFFF}.{ls >> 16}"
        if got != want.split("-")[0]:   # the resource has only the numbers ("1.2.1" for "1.2.1-dev")
            p.append(f"{exe}: version resource {got}, version.hpp says {want}")
    step("version", p, note)


def main() -> int:
    t0 = time.time()
    if "--build" in sys.argv:
        r = subprocess.run(["cmd", "/c", os.path.join(ROOT, "plugin", "build.bat")], capture_output=True, text=True)
        step("build", [] if r.returncode == 0 else [r.stdout[-1500:] + r.stderr[-1500:]])
    if not os.path.isfile(paths.CLI):
        step("cli", [f"{paths.CLI} is missing: run with --build"])
        return 1
    os.makedirs(WORK, exist_ok=True)
    version()
    step("yaml", test_yaml.run(), f"{len(test_yaml.files())} files")
    step("browse", test_schema.browse(), "show and search")
    step("schema", test_schema.run(), "VS Code schema against the test YAMLs")
    step("script", test_script.run(), "itemxl.ws, and new items that are gone")
    step("appearance", test_appearance.run(), "$appearance: CR2W, .xbm, texture.cache, templates, buffers0")
    for c in sorted(glob.glob(os.path.join(HERE, "cases", "*.json"))):
        run_case(c)
    load_order()
    local_paths()
    check()
    output()
    live()
    roundtrip()
    step("game", *test_game.run())
    bad = sum(1 for _n, p, _x in results if p)
    print(f"\n{len(results) - bad} of {len(results)} steps ok ({time.time() - t0:.0f}s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
