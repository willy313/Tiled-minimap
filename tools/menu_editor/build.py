#!/usr/bin/env python3
"""Builds Menu_editor.html from template.html and the extension's tables of actions, conditions, expressions and
properties (extension/gen_ext_json.py).
    python3 tools/menu_editor/build.py"""
import json, os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, "..", "..", "extension"))
import gen_ext_json as g   # tables only; it writes nothing when imported
PROPERTIES = g.PROPS


def label(title):   # menu text: the title with "..." where the parameters go
    return re.sub(r"%\d", "...", title.replace("%o : ", ""))

KINDS = {"Editbox String": "text", "Combo Box": "list", "Checkbox": "checkbox", "Editbox Number": "number", "Color": "color", "Edit button": "button", "Image List": "images", "Folder": "folder"}

LABELS = getattr(g, "LABELS", {})   # menu names given by the table, else made from the event text


def entry(fn, title, params, menu, **extra):
    return {"fn": fn, "label": LABELS.get(fn) or label(title), "title": title, "params": [list(p) for p in params], "group": menu, **extra}


def spec(table):   # the editor's menu format: function names, "---", "(heading)" and {"sub": name, "items": [...]}
    root, subs = [], {}
    for row in table:
        menu, fn = row[0], row[1]
        if not menu:
            root.append(fn)
            continue
        if menu not in subs:
            subs[menu] = {"sub": menu, "items": []}
            root.append(subs[menu])
        subs[menu]["items"].append(fn)
    return root


def in_menu(items):   # every function name in a menu, submenus included
    out = set()
    for it in items:
        out |= in_menu(it["items"]) if isinstance(it, dict) else {it}
    return out


props = []
for p in PROPERTIES:
    if p["Type"] == "FolderEnd":   # closes the folder above; nothing to show
        continue
    if p["Type"] == "Group":
        props.append({"kind": "heading", "title": p["Title"], "info": p.get("Info", "")})
    else:
        props.append({"kind": KINDS.get(p["Type"], p["Type"]), "title": p["Title"], "info": p.get("Info", "")})

data = {
    "actions": [entry(fn, t, ps, m) for m, fn, t, ps in g.ACT],
    "conditions": [entry(fn, t, ps, m, trigger=trig) for m, fn, t, ps, trig in g.CON],
    "expressions": [entry(fn, t, ps, m, ret=r) for m, fn, t, r, ps in g.EXP],
    "menus": getattr(g, "MENUS", None) or {"actions": spec(g.ACT), "conditions": spec(g.CON), "expressions": spec(g.EXP)},
    # Kept for old events but left out of the menu (see MENUS in gen_ext_json.py)
    "hidden": {k: [fn for fn in g.FNS[k] if fn not in in_menu(g.MENUS[k])] for k in ("actions", "conditions", "expressions")},
    "props": props,
}
# Suggestions not yet in the extension (proposals.json): the editor opens with them as pending changes
proposals_path = os.path.join(here, "proposals.json")
proposals = json.load(open(proposals_path, encoding="utf-8")) if os.path.exists(proposals_path) else {}
for part in ("labels", "params", "titles"):
    for kind, entries in proposals.get(part, {}).items():
        found = {e["fn"]: e for e in data[kind]}
        for fn, value in entries.items():
            if fn not in found:
                raise SystemExit(f"proposals.json: no {kind} entry called {fn}")
            if part == "params" and len(value) != len(found[fn]["params"]):
                raise SystemExit(f"proposals.json: {fn} has {len(found[fn]['params'])} parameters")
titles = {p["title"] for p in data["props"]}
for t in proposals.get("props", {}):
    if t not in titles:
        raise SystemExit(f"proposals.json: no property called {t}")
data["proposed"] = {k: proposals.get(k, {}) for k in ("labels", "params", "titles", "props", "notes", "menus")}
data["proposed"]["general"] = proposals.get("general", "")

template = open(os.path.join(here, "template.html"), encoding="utf-8").read()
marker = "const DATA = /*DATA*/null;"
if marker not in template:
    raise SystemExit("template.html has no '" + marker + "' line")
text = json.dumps(data, ensure_ascii=False).replace("</", "<\\/")
open(os.path.join(here, "Menu_editor.html"), "w", encoding="utf-8").write(template.replace(marker, "const DATA = " + text + ";"))
print(f"Menu_editor.html: {len(data['actions'])} actions, {len(data['conditions'])} conditions, {len(data['expressions'])} expressions, {len(props)} properties")
