#!/usr/bin/env python3
"""Builds Menu_editor.html from template.html and the tables in extension/gen_ext_json.py, so the editor always shows the
extension's current menus, texts and properties. Run from anywhere:  python3 tools/menu_editor/build.py"""
import json, os, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, "..", "..", "extension"))
import gen_ext_json as g   # tables only; it writes nothing when imported

KINDS = {"Editbox String": "text", "Combo Box": "list", "Checkbox": "checkbox", "Editbox Number": "number", "Color": "color"}


def entry(fn, title, params, menu, **extra):
    return {"fn": fn, "label": g.label(title), "title": title, "params": [list(p) for p in params], "group": menu, **extra}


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


props = []
for p in g.doc["UK English"]["Properties"]:
    if p["Type"] == "Group":
        props.append({"kind": "heading", "title": p["Title"], "info": p.get("Info", "")})
    else:
        props.append({"kind": KINDS.get(p["Type"], p["Type"]), "title": p["Title"], "info": p.get("Info", "")})

data = {
    "actions": [entry(fn, t, ps, m) for m, fn, t, ps in g.ACT],
    "conditions": [entry(fn, t, ps, m, trigger=trig) for m, fn, t, ps, trig in g.CON],
    "expressions": [entry(fn, t, ps, m, ret=r) for m, fn, t, r, ps in g.EXP],
    "menus": {"actions": spec(g.ACT), "conditions": spec(g.CON), "expressions": spec(g.EXP)},
    "hidden": {"actions": []},
    "props": props,
}
for e in data["expressions"]:   # expressions show their Fusion name in the menu
    e["label"] = e["title"].rstrip("(")

template = open(os.path.join(here, "template.html"), encoding="utf-8").read()
marker = "const DATA = /*DATA*/null;"
if marker not in template:
    raise SystemExit("template.html has no '" + marker + "' line")
text = json.dumps(data, ensure_ascii=False).replace("</", "<\\/")
open(os.path.join(here, "Menu_editor.html"), "w", encoding="utf-8").write(template.replace(marker, "const DATA = " + text + ";"))
print(f"Menu_editor.html: {len(data['actions'])} actions, {len(data['conditions'])} conditions, {len(data['expressions'])} expressions, {len(props)} properties")
