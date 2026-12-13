#!/usr/bin/env python3
"""Builds Menu_editor.html from template.html and a table of actions, conditions, expressions and properties.
    python3 tools/menu_editor/build.py            the proposed simpler layout (proposal.py)
    python3 tools/menu_editor/build.py current    what the extension has now (extension/gen_ext_json.py)"""
import json, os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
if sys.argv[1:] == ["current"]:
    sys.path.insert(0, os.path.join(here, "..", "..", "extension"))
    import gen_ext_json as g   # tables only; it writes nothing when imported
    PROPERTIES = g.doc["UK English"]["Properties"]
else:
    sys.path.insert(0, here)
    import proposal as g
    PROPERTIES = g.PROPS


def label(title):   # menu text: the title with "..." where the parameters go
    return re.sub(r"%\d", "...", title.replace("%o : ", ""))

KINDS = {"Editbox String": "text", "Combo Box": "list", "Checkbox": "checkbox", "Editbox Number": "number", "Color": "color"}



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


props = []
for p in PROPERTIES:
    if p["Type"] == "Group":
        props.append({"kind": "heading", "title": p["Title"], "info": p.get("Info", "")})
    else:
        props.append({"kind": KINDS.get(p["Type"], p["Type"]), "title": p["Title"], "info": p.get("Info", "")})

data = {
    "actions": [entry(fn, t, ps, m) for m, fn, t, ps in g.ACT],
    "conditions": [entry(fn, t, ps, m, trigger=trig) for m, fn, t, ps, trig in g.CON],
    "expressions": [entry(fn, t, ps, m, ret=r) for m, fn, t, r, ps in g.EXP],
    "menus": getattr(g, "MENUS", None) or {"actions": spec(g.ACT), "conditions": spec(g.CON), "expressions": spec(g.EXP)},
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
