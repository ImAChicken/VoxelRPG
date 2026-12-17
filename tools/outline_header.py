#!/usr/bin/env python3
"""Move a header's big function bodies into a .cpp next to it, leaving declarations behind.

The engine is mostly header-only, so whatever includes a header compiles every function in it. main.cpp includes
nearly all of them, and main.obj grew past what MSVC's linker reads (LNK1430, 2026-12-16). Moving a header's big
functions to its own .cpp compiles them once, there.

    python tools/outline_header.py src/ui/CharacterScreen.h [more headers] [--min-lines 6] [--dry-run]

For each header it writes <header>.cpp (src/ui/CharacterScreen.cpp) holding the moved functions, in the order they
were in, and rewrites the header with a declaration where each one was. Moved:
  - member functions written inside a class or struct (not one nested in another class), constructors with their
    initializer lists, destructors, static and virtual ones (the .cpp drops 'static', 'virtual', 'override', 'final'
    and default arguments, which stay on the declaration);
  - 'inline' functions in a namespace or at the top level ('inline' comes off the declaration);
  - 'inline T Class::f()' definitions written after their class.
Left in the header: templates, constexpr/consteval, functions returning a deduced 'auto', operators, friends,
anything in an anonymous namespace or a class template or inside an #if block, 'static' free functions, and bodies
shorter than
--min-lines (small ones stay inline: they're the hot ones). Comments stay with the declaration.
(An include guard '#ifndef X_H' counts as an #if block: use '#pragma once', as the engine does.)

The .cpp's definitions use trailing return types ('auto ns::Class::f(int a) const -> Ret'), so a return type
named inside the class or namespace needs no qualifying. Run it again on a header and only what's still inline
moves (appended to the .cpp). A header whose includes reach OpenGL, GLFW or miniaudio: its .cpp belongs to the
game (CMake picks up src/**/*.cpp); otherwise list it in CORE_SOURCES so the server and the tests link it.
"""
import os
import re
import sys

KEYWORDS_SKIP = {"template", "constexpr", "consteval", "friend", "operator", "#"}
SPECIFIERS = ("static", "virtual", "inline", "explicit")


def mask_source(s):
    """The text with comments, string and char literals and preprocessor lines blanked (newlines kept), so
    braces and parentheses can be matched on it. Positions are the same as the original's."""
    out = list(s)
    i, n = 0, len(s)
    line_start = True

    def blank(a, b):
        for k in range(a, b):
            if out[k] != "\n":
                out[k] = " "

    while i < n:
        c = s[i]
        if line_start and c in " \t":
            i += 1
            continue
        if line_start and c == "#":   # a preprocessor line (with \ continuations)
            j = i
            while j < n:
                if s[j] == "\n" and s[j - 1] != "\\":
                    break
                j += 1
            blank(i, j)
            i = j
            continue
        line_start = c == "\n"
        if s.startswith("//", i):
            j = s.find("\n", i)
            j = n if j < 0 else j
            blank(i, j)
            i = j
            continue
        if s.startswith("/*", i):
            j = s.find("*/", i + 2)
            j = n if j < 0 else j + 2
            blank(i, j)
            i = j
            continue
        m = re.match(r'(u8|u|U|L)?R"([^\s()\\]{0,16})\(', s[i:i + 24])
        if m and (i == 0 or not (s[i - 1].isalnum() or s[i - 1] == "_")):
            end = s.find(")" + m.group(2) + '"', i + m.end())
            end = n if end < 0 else end + len(m.group(2)) + 2
            blank(i + 1, end - 1)
            i = end
            continue
        if c == '"' or (c == "'" and not (i > 0 and s[i - 1].isalnum())):   # (1'000'000: digit separators)
            j = i + 1
            while j < n and s[j] != c:
                j += 2 if s[j] == "\\" else 1
            blank(i + 1, j)
            i = j + 1
            continue
        i += 1
    return "".join(out)


def match_close(m, i):
    """Index of the bracket closing the one at i (on masked text)."""
    open_c = m[i]
    close_c = {"(": ")", "{": "}", "[": "]"}[open_c]
    depth = 0
    for j in range(i, len(m)):
        if m[j] == open_c:
            depth += 1
        elif m[j] == close_c:
            depth -= 1
            if depth == 0:
                return j
    raise ValueError("unbalanced %s at %d" % (open_c, i))


def split_top(s, sep=","):
    """Split at top-level separators (outside (), [], {} and template <>)."""
    parts, depth, angle, cur = [], 0, 0, ""
    i = 0
    while i < len(s):
        c = s[i]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == "<" and depth == 0:
            prev = s[:i].rstrip()
            if prev and (prev[-1].isalnum() or prev[-1] in "_:") and not s.startswith("<<", i) and not s.startswith("<=", i):
                angle += 1
        elif c == ">" and angle > 0 and depth == 0 and not s.startswith(">=", i):
            angle -= 1
        if c == sep and depth == 0 and angle == 0:
            parts.append(cur)
            cur = ""
        else:
            cur += c
        i += 1
    parts.append(cur)
    return parts


def strip_defaults(params_orig, params_mask):
    """The parameter list without default arguments (decided on the masked text, cut from the original)."""
    if not params_mask.strip():
        return params_orig
    out, pos = [], 0
    for pm in split_top(params_mask):
        po = params_orig[pos:pos + len(pm)]
        pos += len(pm) + 1
        eq = None
        depth = angle = 0
        for k, c in enumerate(pm):
            if c in "([{":
                depth += 1
            elif c in ")]}":
                depth -= 1
            elif c == "=" and depth == 0 and pm[k + 1:k + 2] != "=" and pm[k - 1:k] not in ("=", "!", "<", ">"):
                eq = k
                break
        out.append(po[:eq].rstrip() if eq is not None else po)
    return ",".join(out)


SUFFIX_RE = re.compile(r"^\s*((const|volatile|noexcept\s*(\([^)]*\))?|override|final|&&|&)\s*)*(->.*)?$", re.S)


class Func:
    pass


def conditional_depth(text):
    """For each line start: how many #if / #ifdef / #ifndef blocks it's inside (a function in one stays put:
    the .cpp would lose the condition)."""
    depth, at = 0, {}
    pos = 0
    for line in text.split("\n"):
        at[pos] = depth
        d = re.match(r"\s*#\s*(if|ifdef|ifndef|endif)\b", line)
        if d:
            depth += -1 if d.group(1) == "endif" else 1
        pos += len(line) + 1
    starts = sorted(at)
    def inside(i):
        import bisect
        k = bisect.bisect_right(starts, i) - 1
        return at[starts[k]] > 0
    return inside


def parse(text):
    """Find the functions that can move. Returns a list of Func (positions in text)."""
    m = mask_source(text)
    in_conditional = conditional_depth(text)
    funcs = []

    def skip_ws(i):
        while i < len(m) and m[i].isspace():
            i += 1
        return i

    def scope(i, kind, path, cls):
        """Walk members from i to this scope's closing brace; kind: 'ns', 'class', 'nested', 'anon'."""
        start = i
        paren = 0
        while i < len(m):
            c = m[i]
            if c == "(":
                paren += 1
            elif c == ")":
                paren -= 1
            elif paren == 0 and c == ";":
                start = i + 1
            elif paren == 0 and c == "}":
                return i
            elif paren == 0 and c == "{":
                head_start = skip_ws(start)
                head = m[head_start:i]
                # access specifiers ("public:") start the member after them
                acc = re.match(r"\s*((public|private|protected)\s*:\s*)+", head)
                if acc:
                    head_start += acc.end()
                    head_start = skip_ws(head_start)
                    head = m[head_start:i]
                h = head.strip()
                if re.match(r"(inline\s+)?namespace\b", h):
                    nm = re.match(r"(?:inline\s+)?namespace\s+([\w:]+)", h)
                    end = scope(i + 1, "ns" if nm and kind == "ns" else "anon",
                                path + (nm.group(1).split("::") if nm else []), None)
                    i = end + 1
                    start = i
                    continue
                cm = re.match(r"(?:template\s*<.*>\s*)?(class|struct|union)\s+(?:alignas\s*\([^)]*\)\s*)?(\w+)", h, re.S)
                if cm and "(" not in h[:cm.start(2)] and not re.search(r"=", h):
                    templ = h.startswith("template")
                    sub = "class" if kind == "ns" and not templ else ("anon" if templ else "nested")
                    end = scope(i + 1, sub, path, cm.group(2))
                    i = end + 1
                    start = i          # (the declarators after '}' end at the next ';')
                    continue
                if re.match(r"(typedef\s+)?(enum|union)\b", h) or h.startswith("extern"):
                    i = match_close(m, i) + 1
                    continue
                f = function_at(head_start, i, kind, path, cls)
                if f is None:      # an initializer, a lambda in a member's initializer ...: past it
                    i = match_close(m, i) + 1
                    continue
                funcs.append(f)
                i = f.body_end + 1
                start = i
                continue
            i += 1
        return i

    def function_at(hs, brace, kind, path, cls):
        if kind in ("anon", "nested") or in_conditional(hs):
            return None
        head_m = m[hs:brace]
        if "(" not in head_m:
            return None
        # the name: the identifier (maybe qualified, maybe ~) before the first top-level '('
        p = head_m.find("(")
        nm = re.search(r"(~?[A-Za-z_]\w*(?:\s*::\s*~?[A-Za-z_]\w*)*)\s*$", head_m[:p])
        if not nm:
            return None
        name = re.sub(r"\s+", "", nm.group(1))
        base = name.split("::")[-1]
        if base in ("decltype", "alignas", "__attribute__", "operator", "sizeof", "if", "for", "while", "switch", "return"):
            return None
        prefix_m = head_m[:nm.start(1)]
        if any(k in re.findall(r"[A-Za-z_]\w*|#", prefix_m) for k in KEYWORDS_SKIP) or "operator" in name:
            return None
        if "=" in prefix_m or "[" in prefix_m:
            return None
        pclose = match_close(m, hs + p)
        if pclose >= brace:
            return None
        suffix_m = m[pclose + 1:brace]
        ctor_init = None
        is_ctor = kind == "class" and (base == cls or base == "~" + cls) and "::" not in name
        if is_ctor:
            colon = re.match(r"^\s*(noexcept\s*)?:", suffix_m)
            if colon and ":" in suffix_m:
                ctor_init = pclose + 1 + suffix_m.index(":")
                # the body brace comes after the initializers: x(a), y{b}
                j = ctor_init + 1
                while True:
                    j = skip_ws(j)
                    mm = re.match(r"[\w:<>, ]+?(?=[({])", m[j:j + 200])
                    if not mm:
                        return None
                    j += mm.end()
                    j = match_close(m, j) + 1
                    j = skip_ws(j)
                    if m[j] == ",":
                        j += 1
                        continue
                    if m[j] == "{":
                        brace = j
                        break
                    return None
                suffix_m = m[pclose + 1:ctor_init]
        if not SUFFIX_RE.match(suffix_m):
            return None
        tokens = re.findall(r"\[\[.*?\]\]|[A-Za-z_]\w*|\S", prefix_m)
        specs = [t for t in tokens if t in SPECIFIERS]
        ret_m = prefix_m
        for sp in SPECIFIERS:
            ret_m = re.sub(r"\b%s\b" % sp, " ", ret_m)
        ret_m = re.sub(r"\[\[.*?\]\]", " ", ret_m).strip()
        trailing = "->" in suffix_m
        qualified = "::" in name
        if kind == "ns":
            if "static" in specs:
                return None
            if not qualified and "inline" not in specs:
                return None   # (a plain function in a header: an error already; leave it)
        if not is_ctor and not ret_m:
            return None
        if re.fullmatch(r"(const\s+)?(auto|decltype\s*\(\s*auto\s*\))\s*[&*]*", ret_m) and not trailing:
            return None
        body_end = match_close(m, brace)
        f = Func()
        f.kind, f.path, f.cls, f.name = kind, path, cls, name
        f.hs, f.brace, f.body_end = hs, brace, body_end
        f.pname_start, f.popen, f.pclose = hs + nm.start(1), hs + p, pclose
        f.ctor_init, f.is_ctor, f.qualified = ctor_init, is_ctor, qualified
        f.ret_m, f.trailing = ret_m, trailing
        f.lines = text.count("\n", brace, body_end)
        return f

    scope(0, "ns", [], None)
    return funcs


def outline(path, min_lines, dry):
    text = open(path, encoding="utf-8").read()
    funcs = [f for f in parse(text) if f.lines >= min_lines]
    if not funcs:
        print("%s: nothing to move" % path)
        return 0
    m = mask_source(text)
    defs, new, pos = [], [], 0
    for f in funcs:
        qual = "::".join(f.path + ([f.cls] if f.kind == "class" else []))
        name = f.name if not qual else qual + "::" + f.name
        params_o = text[f.popen + 1:f.pclose]
        params = strip_defaults(params_o, m[f.popen + 1:f.pclose])
        suffix_end = f.ctor_init if f.ctor_init is not None else f.brace
        suffix = text[f.pclose + 1:suffix_end]
        suffix = re.sub(r"\b(override|final)\b", "", suffix)
        suffix = re.sub(r"\s+", " ", suffix).strip()
        body = text[f.brace:f.body_end + 1]
        if f.is_ctor:
            init = (" " + text[f.ctor_init:f.brace].strip()) if f.ctor_init is not None else ""
            sig = "%s(%s)%s%s " % (name, params, (" " + suffix) if suffix else "", init)
        elif f.trailing:
            sig = "auto %s(%s) %s " % (name, params, suffix)
        else:
            ret = text[f.hs:f.pname_start]
            for sp in SPECIFIERS:
                ret = re.sub(r"\b%s\b" % sp, " ", ret)
            ret = re.sub(r"\[\[.*?\]\]", " ", ret)
            ret = re.sub(r"\s+", " ", ret).strip()
            sig = "auto %s(%s)%s -> %s " % (name, params, (" " + suffix) if suffix else "", ret)
        defs.append(sig + body)
        # the header: the declaration (or nothing, for an out-of-class member definition)
        new.append(text[pos:f.hs])
        if f.kind == "ns" and f.qualified:
            decl = ""
        else:
            decl = text[f.hs:suffix_end].rstrip()
            decl = re.sub(r"^(\s*)inline\s+", r"\1", decl) if f.kind == "ns" else re.sub(r"\binline\s+", "", decl, count=1)
            decl += ";"
        new.append(decl)
        pos = f.body_end + 1
    new.append(text[pos:])
    header = "".join(new)
    cpp_path = os.path.splitext(path)[0] + ".cpp"
    inc = os.path.basename(path)
    if os.path.exists(cpp_path):
        cpp = open(cpp_path, encoding="utf-8").read().rstrip("\n") + "\n\n" + "\n\n".join(defs) + "\n"
    else:
        cpp = ("// %s's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,\n"
               "// rather than in everything that includes it). Declarations and the small inline ones are in the header.\n"
               '#include "%s"\n\n' % (inc, inc)) + "\n\n".join(defs) + "\n"
    print("%s: %d functions (%d lines) -> %s" % (path, len(funcs), sum(f.lines for f in funcs), cpp_path))
    if not dry:
        open(path, "w", encoding="utf-8", newline="\n").write(header)
        open(cpp_path, "w", encoding="utf-8", newline="\n").write(cpp)
    return len(funcs)


def main(argv):
    min_lines, dry, paths = 6, False, []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--min-lines":
            min_lines = int(argv[i + 1])
            i += 1
        elif a == "--dry-run":
            dry = True
        else:
            paths.append(a)
        i += 1
    for p in paths:
        outline(p, min_lines, dry)


if __name__ == "__main__":
    main(sys.argv[1:])
