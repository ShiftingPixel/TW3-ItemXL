"""The parts of tests/test_game.py that are the same in ItemXL and UIXL: the game's version, what our script
uses of the game's scripts, and comparing a snapshot with tests/game_baseline.txt."""
import ctypes
import difflib
import hashlib
import os
import re


def exe_version(game: str) -> str:
    """witcher3.exe's file version (not the patch number the game's menu shows)"""
    exe = os.path.join(game, "bin", "x64_dx12", "witcher3.exe")
    try:
        size = ctypes.windll.version.GetFileVersionInfoSizeW(exe, None)
        buf = ctypes.create_string_buffer(size)
        ctypes.windll.version.GetFileVersionInfoW(exe, 0, size, buf)
        p, n = ctypes.c_void_p(), ctypes.c_uint()
        ctypes.windll.version.VerQueryValueW(buf, "\\", ctypes.byref(p), ctypes.byref(n))
        ms, ls = ctypes.cast(p, ctypes.POINTER(ctypes.c_uint32))[2:4]
        return f"{ms >> 16}.{ms & 0xFFFF}.{ls >> 16}.{ls & 0xFFFF}"
    except (OSError, AttributeError, ValueError):
        return "unknown"


def script_texts(game: str) -> list[str]:
    """every .ws file of the game's scripts"""
    texts = []
    for d, _, files in os.walk(os.path.join(game, "content", "content0", "scripts")):
        for n in sorted(files):
            if n.endswith(".ws"):
                with open(os.path.join(d, n), encoding="utf-8", errors="replace") as f:
                    texts.append(f.read())
    return texts


def wraps(ws: str) -> list[tuple[str, str, str]]:
    """(class, function, its arguments) of every @wrapMethod in a script"""
    return re.findall(r"@wrapMethod\((\w+)\)\s*\n\s*(?:timer\s+)?function\s+(\w+)\s*\(([^)]*)\)", ws)


def arg_types(args: str) -> list[str]:
    return [a.split(":")[1].strip().lower() for a in args.split(",") if ":" in a]


def strip_comments(code: str) -> str:
    return re.sub(r'("(?:\\.|[^"\\\n])*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or " ", code, flags=re.S)


def body_hash(code: str) -> str:
    """a hash of the {...} that code begins with, without comments and line layout; "" when there is none"""
    code = strip_comments(code).lstrip()
    if not code.startswith("{"):
        return ""
    depth = 0
    for m in re.finditer(r'"(?:\\.|[^"\\\n])*"|[{}]', code):
        depth += {"{": 1, "}": -1}.get(m.group(), 0)
        if depth == 0:
            return hashlib.sha1(" ".join(code[:m.end()].split()).encode()).hexdigest()[:12]
    return ""


def declaration(texts: list[str], cls: str, name: str) -> tuple[str, str] | None:
    """the declaration of cls.name inside class or struct cls (name alone, at the start of a line, when cls is ""), on
    one line, and the hash of a function's body. name: a function, an event or a variable"""
    fn = (r"((?:\w+[ \t]+)*(?:event|function)\s+" + name + r"\s*\([^)]*\)[^{;\n]*"
          r"|(?:\w+[ \t]+)*var\s+" + name + r"\s*:[^;\n]*)")
    for t in texts:
        if not cls:
            d, end = re.search(r"^" + fn, t, re.M), len(t)
        else:
            m = re.search(r"^[^\n/]*\b(?:class|struct)\s+" + cls + r"\b", t, re.M)
            if not m:
                continue
            after = re.search(r"\n(?:\w+\s+)*(?:class|struct|state)\s+\w+", t[m.end():])
            end = m.end() + after.start() if after else len(t)
            d = re.compile(fn).search(t, m.start(), end)
        if d:
            return " ".join(strip_comments(d.group(1)).split()), body_hash(t[d.end():end])
    return None


def unlisted(script: str, ws: str, uses: list[tuple[str, str]]) -> list[str]:
    """what ws calls or reads of the game without being in uses. A name that begins like the script is its own: the
    build writes some of its functions"""
    code = re.sub(r'"(?:\\.|[^"\\\n])*"|\'[^\'\n]*\'', '""', strip_comments(ws))
    own = set(re.findall(r"\b(?:function|event)\s+(\w+)", code))
    for names in re.findall(r"\bvar\s+([\w\s,]+):", code):
        own.update(n.strip() for n in names.split(","))
    language = {"if", "while", "for", "switch", "return", "array", "wrappedMethod", "wrapMethod", "addMethod",
                "addField", "Size", "PushBack", "Clear", "Contains"}
    used = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", code)) | set(re.findall(r"\.([A-Za-z_]\w*)", code))
    used |= set(re.findall(r"\bm_\w+", code))
    casts = set(re.findall(r"\(\s*([A-Z]\w*)\s*\)\s*\w", code))
    prefix = script.split(".")[0]
    return sorted(n for n in used - own - language - casts - {n for _, n in uses}
                  if not n.lower().startswith(prefix))


def check_script(script: str, ws: str, uses: list[tuple[str, str]], texts: list[str],
                 problems: list[str]) -> list[str]:
    """a line for everything of the game that ws (the script named script) wraps or uses, as the game declares it, with
    the hash of the function's body. What the game no longer has or declares differently in a wrap is a problem."""
    lines = []
    wrapped = wraps(ws)
    for kind, cls, name, args in [("wraps", *w) for w in wrapped] + [("uses", *u, None) for u in uses]:
        where = f"{cls or '(global)'}.{name}"
        found = declaration(texts, cls, name)
        if found is None:
            problems.append(f"{script} {kind} {where}, which the game's scripts no longer have")
            lines.append(f"{kind} {where}: (missing)")
            continue
        decl, body = found
        if args is not None and arg_types(re.search(r"\(([^)]*)\)", decl).group(1)) != arg_types(args):
            problems.append(f"{script} wraps {where}({args.strip()}), the game now declares {decl}")
        lines.append(f"{kind} {where}: {decl}" + (f" {{body {body}}}" if body else ""))
    known = uses + [(cls, name) for cls, name, _ in wrapped]
    problems += [f"{script} uses {n}, which is missing in USES (tests/test_game.py)" for n in unlisted(script, ws, known)]
    return sorted(set(lines))


def sections(text: str) -> dict[str, list[str]]:
    out, cur = {}, None
    for line in text.splitlines():
        if line.startswith("[") and line.endswith("]"):
            cur = line[1:-1]
            out[cur] = []
        elif cur and line.strip():
            out[cur].append(line)
    return out


def compare(project: str, baseline: str, now: str, problems: list[str], work: str, update: bool,
            what: dict[str, str], listed: tuple[str, str, str]) -> tuple[list[str], str]:
    """now against the baseline file. what: section -> what to do when it changed. listed: (section, file in work,
    what to do) for a section of "<name> <value>" lines, whose changed, new and gone names go to that file."""
    os.makedirs(work, exist_ok=True)
    with open(os.path.join(work, "game_now.txt"), "w", encoding="utf-8") as f:
        f.write(now)
    if update or not os.path.isfile(baseline):
        with open(baseline, "w", encoding="utf-8", newline="\n") as f:
            f.write(now)
        return problems, "baseline written: " + os.path.join("tests", os.path.basename(baseline))
    with open(baseline, encoding="utf-8") as f:
        old = f.read()
    if old == now and not problems:
        return [], f"nothing {project} relies on changed"
    diff = list(difflib.unified_diff(old.splitlines(), now.splitlines(), "game_baseline.txt", "game_now.txt", lineterm=""))
    with open(os.path.join(work, "game.diff"), "w", encoding="utf-8") as f:
        f.write("\n".join(diff) + "\n")
    a, b = sections(old), sections(now)
    for name, todo in what.items():
        before, after = a.get(name, []), b.get(name, [])
        if before != after:
            detail = "; ".join(l.strip() for l in difflib.unified_diff(before, after, lineterm="", n=0)
                               if l[:1] in "+-" and not l.startswith(("+++", "---")))[:600]
            problems.append(f"[{name}] changed: {detail}. To do: {todo}")
    section, file, todo = listed
    ob = {l.split()[0]: l for l in a.get(section, [])}
    nb = {l.split()[0]: l for l in b.get(section, [])}
    changed = sorted(k for k in set(ob) & set(nb) if ob[k] != nb[k])
    new, gone = sorted(set(nb) - set(ob)), sorted(set(ob) - set(nb))
    if changed or new or gone:
        listing = os.path.join(work, file)
        with open(listing, "w", encoding="utf-8") as f:
            for title, names in (("changed", changed), ("new", new), ("gone", gone)):
                if names:
                    f.write(f"{title}:\n" + "".join(f"  {n}\n" for n in names))
        problems.append(f"[{section}] {len(changed)} changed, {len(new)} new, {len(gone)} gone. To do: "
                        + todo.format(listing=listing))
    only_version = not problems
    problems.append(f"full diff: {os.path.join(work, 'game.diff')}; once everything is done: "
                    "python tests/test_game.py --update")
    if only_version:
        return problems, f"nothing {project} relies on changed, only the game's version"
    return problems, "the game changed"
