#!/usr/bin/env python3
"""Module dependency graph from #include/#import directives (python3 stdlib only).
Scans engine/, editor/, platform/ios, scripting/. Emits JSON, Graphviz .dot and a markdown table, and detects cycles (Tarjan SCC).
Usage: depgraph.py [--root DIR] [--out DIR] [--quiet]"""
import argparse, json, os, re, sys
SCAN = ["engine", "editor", "platform/ios", "scripting"]
EXTS = {".h", ".hpp", ".cpp", ".cc", ".mm", ".m", ".metal"}
INC = re.compile(r'^\s*#\s*(?:include|import)\s*"([^"]+)"')
def module_of(rel):
    p = rel.split("/")
    if p[0] == "engine" and len(p) > 2: return p[1]
    if p[0] == "engine": return "engine(root)"
    if p[0] == "editor": return "editor"
    if p[0] == "platform" and len(p) > 1: return "platform/" + p[1]
    if p[0] == "scripting": return "scripting-managed"
    return None
def collect(root):
    files = []
    for s in SCAN:
        for d, _, fs in os.walk(os.path.join(root, s)):
            for f in fs:
                if os.path.splitext(f)[1] in EXTS: files.append(os.path.relpath(os.path.join(d, f), root).replace(os.sep, "/"))
    return sorted(files)
def build(root):
    files = collect(root); fset = set(files)
    # include search roots (CMake: engine, editor; iOS targets: platform/ios/App, platform/ios/Editor; repo root)
    roots = ["engine", "editor", "platform/ios/App", "platform/ios/Editor", ""]
    fedges, unresolved = [], []
    for f in files:
        with open(os.path.join(root, f), encoding="utf-8", errors="replace") as fh:
            for ln, line in enumerate(fh, 1):
                m = INC.match(line)
                if not m: continue
                inc = m.group(1); cands = [os.path.normpath(os.path.join(os.path.dirname(f), inc))] + [os.path.normpath(os.path.join(r, inc)) for r in roots]
                t = next((c.replace(os.sep, "/") for c in cands if c.replace(os.sep, "/") in fset), None)
                if t is None and any(os.path.normpath(os.path.join(os.path.dirname(f), inc)).replace(os.sep, "/").startswith("third_party/") or inc.startswith("third_party/") for _ in [0]): continue
                if t is None: unresolved.append({"from": f, "line": ln, "include": inc}); continue
                fedges.append({"from": f, "to": t, "line": ln})
    mods = sorted({module_of(f) for f in files})
    medges = {}
    for e in fedges:
        a, b = module_of(e["from"]), module_of(e["to"])
        if a != b: medges.setdefault((a, b), []).append(e)
    return files, mods, fedges, medges, unresolved
def test_modules(root):
    """tests/*.cpp -> set of modules directly included, plus ctest names parsed from CMakeLists.txt (add_test NAME x COMMAND target)."""
    files = set(collect(root)); res = {}
    td = os.path.join(root, "tests")
    for f in sorted(os.listdir(td)) if os.path.isdir(td) else []:
        if not f.endswith(".cpp"): continue
        mods = set()
        for line in open(os.path.join(td, f), encoding="utf-8", errors="replace"):
            m = INC.match(line)
            if not m: continue
            inc = m.group(1)
            for c in [os.path.normpath(os.path.join("tests", inc))] + [os.path.normpath(os.path.join(r, inc)) for r in ("engine", "editor", "")]:
                c = c.replace(os.sep, "/")
                if c in files: mods.add(module_of(c)); break
        res["tests/" + f] = sorted(mods)
    names = {}
    cm = os.path.join(root, "CMakeLists.txt")
    if os.path.exists(cm):
        for m in re.finditer(r"add_test\(NAME\s+(\S+)\s+COMMAND\s+([^\s)]+)", open(cm).read()): names[m.group(2)] = m.group(1)
    return res, names
def tarjan(nodes, adj):
    idx, low, on, st, out, c = {}, {}, set(), [], [], [0]
    sys.setrecursionlimit(10000)
    def sc(v):
        idx[v] = low[v] = c[0]; c[0] += 1; st.append(v); on.add(v)
        for w in sorted(adj.get(v, ())):
            if w not in idx: sc(w); low[v] = min(low[v], low[w])
            elif w in on: low[v] = min(low[v], idx[w])
        if low[v] == idx[v]:
            comp = []
            while True:
                w = st.pop(); on.discard(w); comp.append(w)
                if w == v: break
            out.append(sorted(comp))
    for v in nodes:
        if v not in idx: sc(v)
    return out
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--root", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    ap.add_argument("--out", default=None); ap.add_argument("--quiet", action="store_true"); a = ap.parse_args()
    root = os.path.abspath(a.root); out = a.out or os.path.join(root, "tools", "arch", "out"); os.makedirs(out, exist_ok=True)
    files, mods, fedges, medges, unres = build(root)
    adj = {}
    for (x, y) in medges: adj.setdefault(x, set()).add(y)
    sccs = [s for s in tarjan(mods, adj) if len(s) > 1]
    tmods, tnames = test_modules(root)
    nfiles = {m: sum(1 for f in files if module_of(f) == m) for m in mods}
    data = {"modules": [{"name": m, "files": nfiles[m]} for m in mods],
            "edges": [{"from": x, "to": y, "count": len(v), "examples": [f'{e["from"]}:{e["line"]} -> {e["to"]}' for e in v[:3]]} for (x, y), v in sorted(medges.items())],
            "file_edges": fedges, "cycles": sccs, "tests": {"direct_modules": tmods, "ctest_names": tnames}, "unresolved_includes": unres}
    json.dump(data, open(os.path.join(out, "depgraph.json"), "w"), indent=1)
    cyc = {m for s in sccs for m in s}
    with open(os.path.join(out, "depgraph.dot"), "w") as d:
        d.write("digraph nexus {\n rankdir=BT; node [shape=box,fontsize=10];\n")
        for m in mods: d.write(f' "{m}"{" [color=red]" if m in cyc else ""};\n')
        for (x, y), v in sorted(medges.items()):
            red = x in cyc and y in cyc and any(x in s and y in s for s in sccs)
            d.write(f' "{x}" -> "{y}" [label="{len(v)}"{",color=red" if red else ""}];\n')
        d.write("}\n")
    with open(os.path.join(out, "depgraph.md"), "w") as m:
        m.write("| Module | Files | Includes (module (#include lines)) | Included by |\n|---|---|---|---|\n")
        rev = {}
        for (x, y) in medges: rev.setdefault(y, []).append(x)
        for mod in mods:
            deps = ", ".join(f"{y} ({len(medges[(mod, y)])})" for y in sorted(adj.get(mod, ())) ) or "-"
            by = ", ".join(sorted(rev.get(mod, []))) or "-"
            m.write(f"| {mod} | {nfiles[mod]} | {deps} | {by} |\n")
        m.write("\nCycles (strongly connected components): " + ("; ".join(" <-> ".join(s) for s in sccs) if sccs else "none") + "\n")
        m.write(f"\nScanned {len(files)} files, {len(fedges)} resolved project includes, {len(unres)} unresolved.\n")
    with open(os.path.join(out, "tests_by_module.md"), "w") as t:
        t.write("| Module | ctest names of tests that directly include its headers |\n|---|---|\n")
        for mod in mods:
            ts = sorted(tnames.get(os.path.basename(f)[:-4], os.path.basename(f)[:-4]) for f, ms in tmods.items() if mod in ms)
            t.write(f"| {mod} | {', '.join(ts) if len(ts) <= 8 else 'all ' + str(len(ts)) + ' (' + ', '.join(ts[:4]) + ', ...)'} |\n" if ts else f"| {mod} | - |\n")
    if not a.quiet:
        print(open(os.path.join(out, "depgraph.md")).read())
    return 0
if __name__ == "__main__": sys.exit(main())
