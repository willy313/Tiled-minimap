#!/usr/bin/env python3
"""Generates DarkExt.json, LinkIds.hpp and the Link... lines in Extension.cpp from the tables below, so ids, titles,
menus and C++ links stay in step. Run from anywhere:  python3 extension/gen_ext_json.py
The menu editor (tools/menu_editor/build.py) shows the same tables.

Words: a "map" is one Tiled map; the "world" is all the maps together; the "minimap" is what this object draws (its size,
view and background); "exploration" is what the player has found so far. A "marker" is a picture with a
name; its picture and settings come from the Markers window (double-click the object), or from actions. 'Show Tiled
objects as marker' picks Tiled objects by class or name; 'Set Tiled object marker' gives one object another marker (e.g.
"chest open"). Fusion (Active) objects can show markers too.

Rules once released: never renumber (only append to the end of a list), never change the identifier, never add
or rename editor properties (objects already placed in frames would break)."""
import json, os, re

I, F, T, OBJ = "Integer", "Float", "Text", "Object"
MAP = (T, "Map name (the Tiled map's file name, with or without folder and extension)")
XY_INFO = "(inside the current map, or in the world when the current map is 'Whole world')"

ACT, CON, EXP = [], [], []
LABELS = {}   # fn -> menu name
def act(menu, fn, label, title, *params): ACT.append((menu, fn, title, params)); LABELS[fn] = label
def con(menu, fn, label, title, *params, triggered=False): CON.append((menu, fn, title, params, triggered)); LABELS[fn] = label
def exp(menu, fn, title, returns, *params): EXP.append((menu, fn, title, returns, params))

# ---------------------------------------------------------------- actions (ids = order in these lists)
act("World", "LoadWorld", "Load world file", "Load world file %0", (T, "Path to the Tiled .world file (map files are found next to it)"))
act("World", "SetCurrentMap", "Set current map", "Set current map to %0", (T, "Map name, or blank = this frame holds the whole world. Without this action, the map named like the frame is shown"))

act("Markers", "SetMarkerImage", "Set marker image", "Set marker %0 image from %1",
    (T, "Marker name (e.g. chest)"), (OBJ, "Active object: its current image and hot spot are copied (replaces the picture from the Markers window)"))
act("Markers", "SetMarkerVisibility", "Set marker visibility", "Set visibility of marker %0 to %1", (T, "Marker name"),
    (I, "0 = always, 1 = when its map is discovered, 2 = when its spot is discovered (default), 3 = always, kept at the edge of the minimap, 4 = hidden"))
act("Markers", "ShowTiledObjects", "Show Tiled objects as marker", "Show Tiled objects whose %0 is %1 as marker %2",
    (I, "Match by: 0 = class, 1 = name"), (T, "Class or name to match (e.g. chest), in every map of the world"), (T, "Marker name (its picture comes from the Markers window)"))
act("Markers", "SetTiledObjectMarker", "Set Tiled object marker", "Set Tiled object %0 in map %2 to marker %1", (I, "Tiled object ID (e.g. from an alterable value, or TiledObjectAt)"),
    (T, "Marker name (e.g. chest open; blank = no marker). Replaces the marker 'Show Tiled objects' gives it; saved with the exploration"), (T, "Map name (blank = the current map)"))
act("Markers", "SetPlayerObject", "Set player object", "Set player object to %0, marker %1", (OBJ, "Active object: its position drives the reveal, every frame"), (T, "Marker name for the player (e.g. player; blank = no marker)"))
act("Markers", "ShowMarkerAtObject", "Show marker at Fusion object", "Show marker %0 at %1", (T, "Marker name"), (OBJ, "Active object: one marker per instance, following it"))
act("Markers", "RemoveMarkerAtObject", "Remove marker at Fusion object", "Remove marker at %0", (OBJ, "Active object"))

act("Reveal", "RevealMap", "Reveal map", "Reveal map %0", MAP)
act("Reveal", "RevealSection", "Reveal section", "Reveal section %0", (T, "Section name (the map property set by 'section')"))
act("Reveal", "RevealAll", "Reveal whole world", "Reveal whole world")
act("Reveal", "ResetExploration", "Reset exploration", "Reset exploration (forget everything discovered)")
act("Reveal", "SetRevealMode", "Set reveal mode", "Set reveal mode to %0", (I, "0 = as visited, 1 = sight, 2 = by action only (overrides the property)"))

act("Style", "SetShowWalls", "Set show walls", "Set show walls to %0", (I, "1 = draw walls (collision layers and solid objects), 0 = plain blocks; screen-sized blocks have no walls (overrides Minimap detail)"))
act("Style", "SetBlockSize", "Set block size", "Set block size to %0 tiles", (I, "Block size in tiles, each way (1 = full detail, 0 = the Fusion window size) (overrides Minimap detail)"))
act("Style", "SetColors", "Set colours", "Set colours of %0 %1: fill %2, outline %3", (I, "Where: 0 = everywhere (overrides the Fill and Outline colour properties), 1 = section, 2 = map"),
    (T, "Section or map name (ignored for everywhere)"), (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("Style", "SetOutlineWidth", "Set outline width", "Set outline width to %0", (I, "Outline width in screen pixels (overrides the property)"))
act("Style", "SetKnownOpacity", "Set known opacity", "Set known opacity to %0", (I, "Opacity 0 to 100 of places revealed by an action but not seen yet (overrides the property)"))
act("Style", "SetMinimapBackground", "Set minimap background", "Set minimap background colour to %0, opacity %1", (I, "Background colour, behind the maps (overrides the property)"), (I, "Background opacity 0 to 100 (0 = no background)"))

act("Tiled properties", "SetCollisionLayers", "Set Tiled layers as solid", "Set solid Tiled layers to %0", (T, "Tile layer names, separated by commas (overrides the property)"))
act("Tiled properties", "SetSolidObjectProperty", "Set Tiled objects as solid", "Set solid Tiled object property to %0", (T, "Object property name (bool) (overrides the property)"))
act("Tiled properties", "SetTiledObjectSolid", "Change Tiled object solid state", "Set Tiled object %0 in map %2 solid: %1", (I, "Tiled object ID (an object marked with the solid object property, e.g. a door)"),
    (I, "1 = solid (blocks sight, drawn as wall), 0 = open (sight passes, drawn as open space)"), (T, "Map name (blank = the current map)"))
act("Tiled properties", "SetSectionProperty", "Set section property", "Set section property to %0", (T, "Map property name (string) (overrides the property)"))
act("Tiled properties", "SetFillColourProperty", "Set fill colour property", "Set fill colour property to %0", (T, "Map property name (colour) (overrides the property)"))
act("Tiled properties", "SetOutlineColourProperty", "Set outline colour property", "Set outline colour property to %0", (T, "Map property name (colour) (overrides the property)"))

act("View", "SetZoom", "Set zoom", "Set zoom to %0", (F, "Minimap pixels per world pixel (e.g. 0.1)"))
act("View", "ZoomBy", "Zoom by", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("View", "PanBy", "Pan by", "Pan by (%0, %1) pixels", (I, "Minimap pixels to the right"), (I, "Minimap pixels down"))
act("View", "CenterOn", "Center view on", "Center view on (%0, %1)", (I, "X " + XY_INFO), (I, "Y"))
act("View", "FollowPlayer", "Keep view centred on player", "Keep view centred on the player: %0", (I, "1 = follow the player, 0 = stop following"))
act("View", "FitWorld", "Fit whole world in view", "Fit whole world in view")
act("View", "SetMinimapSize", "Set minimap size", "Set minimap size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))

act("Save", "SaveExploration", "Save exploration", "Save exploration to file %0", (T, "File path; saves discovered places, solid objects switched on or off, which Tiled objects are shown as which marker, Tiled object markers and marker visibility"))
act("Save", "LoadExploration", "Load exploration", "Load exploration from file %0", (T, "File path written by 'Save exploration'"))
act("Save", "LoadExplorationText", "Load exploration from text", "Load exploration from text %0", (T, "Text from the ExplorationText$ expression (for games with their own save system); same contents as the file"))
# Added later: at the end, so the ids above stay
act("Style", "SetRoomBackground", "Set room background", "Show Tiled layers as room background: %0, layers %1",
    (I, "1 = show Tiled layers over the fill (each tile as the average colour of its picture), 0 = the fill only (overrides the property)"),
    (T, "Tile and image layer names, separated by commas, for 1 (blank = every visible tile and image layer)"))
act("Style", "SetOpacity", "Set opacity", "Set fill opacity to %0, outline opacity to %1",
    (I, "Fill opacity 0 to 100 (0 = no fill) (overrides the property)"), (I, "Outline opacity 0 to 100 (0 = no outline) (overrides the property)"))
act("Style", "SetMinimapDetail", "Set minimap detail", "Set minimap detail to %0",
    (I, "0 = tiles with walls, 1 = tiles without walls, 2 = screens (overrides the property)"))

# ---------------------------------------------------------------- conditions
con("", "OnError", "On error", "%o : On error", triggered=True)
con("", "IsMapVisited", "Map has been visited", "%o : Map %0 has been visited", MAP)
con("", "IsSectionRevealed", "Section is fully revealed", "%o : Section %0 is fully revealed", (T, "Section name"))
con("", "IsDiscoveredAt", "Position is discovered", "%o : Position (%0, %1) is discovered", (I, "X " + XY_INFO), (I, "Y"))

# ---------------------------------------------------------------- expressions
exp("", "CurrentMap", "CurrentMap$(", T)
exp("", "ExploredPercent", "ExploredPercent(", F)
exp("", "Zoom", "Zoom(", F)
exp("Save", "ExplorationText", "ExplorationText$(", T)
exp("Markers", "TiledObjectAt", "TiledObjectAt(", I, (I, "X in the current map"), (I, "Y in the current map"))
exp("Markers", "TiledObjectMarker", "TiledObjectMarker$(", T, (I, "Tiled object ID"), (T, "Map name (blank = the current map)"))
exp("Positions", "MinimapXOf", "MinimapXOf(", I, (I, "Game X " + XY_INFO + ": gives the frame X where it appears on the minimap"))
exp("Positions", "MinimapYOf", "MinimapYOf(", I, (I, "Game Y: gives the frame Y where it appears on the minimap"))
exp("Positions", "GameXAt", "GameXAt(", I, (I, "Frame X of a point on the minimap: gives the game X there"))
exp("Positions", "GameYAt", "GameYAt(", I, (I, "Frame Y of a point on the minimap: gives the game Y there"))
exp("Positions", "MapAt", "MapAt$(", T, (I, "Frame X on the minimap"), (I, "Frame Y on the minimap"))
exp("Debug", "Error", "Error$(", T)
exp("Debug", "DebugInfo", "DebugInfo$(", T)

# ---------------------------------------------------------------- menus: function names, "---" separator, "(Text)" greyed heading, {"sub": name, "items": [...]}
MENUS = {
    # Each menu starts and ends with a separator, setting the extension's entries apart from Fusion's own
    "actions": [
        "---",
        {"sub": "World", "items": ["LoadWorld", "SetCurrentMap"]},
        # SetMarkerImage is left out (the Markers window sets pictures); it stays in the action list so old events still run
        {"sub": "Markers", "items": [
            "(Marker visibility)", "SetMarkerVisibility", "---",
            "(Markers on Tiled objects)", "ShowTiledObjects", "SetTiledObjectMarker", "---",
            "(Markers on Fusion objects)", "SetPlayerObject", "ShowMarkerAtObject", "RemoveMarkerAtObject"]},
        {"sub": "Reveal", "items": ["RevealMap", "RevealSection", "RevealAll", "---", "ResetExploration", "---", "SetRevealMode"]},
        # SetShowWalls and SetBlockSize are left out (Set minimap detail does both, like the property); kept for old events
        {"sub": "Style", "items": ["SetMinimapDetail", "SetRoomBackground", "---", "SetColors", "SetOpacity", "SetOutlineWidth", "SetKnownOpacity", "---", "SetMinimapBackground"]},
        {"sub": "Tiled properties", "items": ["(Solids are the collisions/walls)", "SetCollisionLayers", "SetSolidObjectProperty", "SetTiledObjectSolid", "---", "(Assign Tiled properties)", "SetSectionProperty", "SetFillColourProperty", "SetOutlineColourProperty"]},
        {"sub": "View", "items": ["SetZoom", "ZoomBy", "PanBy", "---", "CenterOn", "FollowPlayer", "FitWorld", "---", "SetMinimapSize"]},
        {"sub": "Save", "items": ["SaveExploration", "LoadExploration", "---", "LoadExplorationText"]},
        "---",
    ],
    "conditions": ["---", "OnError", "---", "IsMapVisited", "IsSectionRevealed", "IsDiscoveredAt", "---"],
    "expressions": ["---", "CurrentMap", "ExploredPercent", "Zoom", "---",
                    {"sub": "Markers", "items": ["(Tiled objects)", "TiledObjectAt", "TiledObjectMarker"]},
                    {"sub": "Positions", "items": ["(Game position to minimap)", "MinimapXOf", "MinimapYOf", "---", "(Point on the minimap to game)", "GameXAt", "GameYAt", "MapAt"]},
                    {"sub": "Save", "items": ["ExplorationText"]},
                    {"sub": "Debug", "items": ["Error", "DebugInfo"]}, "---"],
}

# ---------------------------------------------------------------- properties
def group(title, info=""): return {"Title": title, "Type": "Group", "Info": info}
def prop(title, kind, info, default, **extra): return {"Title": title, "Type": kind, "Info": info, "DefaultState": default, **extra}
def bgr(rgb): return ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | (rgb >> 16)   # Fusion colours are 0x00BBGGRR

PROPS = [
    group("General", "World, reveal and minimap detail. The actions of the same name change them while the game runs (they override the property)."),
    prop("World file", "Editbox String", "Tiled .world file to load when the object is created. Leave blank to load it later with the 'Load world file' action, or to keep the world of the previous frame.", ""),
    prop("Reveal mode", "Combo Box", "As visited: everything inside the Fusion window appears. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything.", "As visited", Items=["As visited", "Sight", "By action only"]),
    prop("Known opacity (%)", "Editbox Number", "Places revealed by an action but not seen yet are drawn at this opacity: their fill, tiles and outline (100 = no difference).", 50),
    prop("Minimap detail", "Combo Box", "How maps are drawn on the minimap. Tiles with walls: every tile, with the walls (solid Tiled layers and objects) left out and outlined, so rooms show their shape. Tiles without walls: every tile of the discovered area as one plain shape. Screens: one block per Fusion window-sized part of a map, the classic room grid. 'Set minimap detail' changes it while the game runs.", "Tiles with walls", Items=["Tiles with walls", "Tiles without walls", "Screens"]),
    group("Style", "Start values; the actions of the same name in the Style submenu change them while the game runs."),
    {"Title": "Room background", "Type": "Folder", "Info": "Inside the walls: what discovered places are filled with."},
    prop("Show Tiled layers as room background", "Checkbox", "Draws the map's own tile and image layers over the fill: each tile as one dot of the average colour of its picture, walls included. See-through tiles show the fill. The tileset images must be shipped with the game, next to the maps as in Tiled.", False),
    prop("Room background layers", "Editbox String", "Tile and image layer names, separated by commas (drawn in the map's order, bottom layer first). Blank = every visible tile and image layer. Fewer layers load faster.", ""),
    prop("Fill colour", "Color", "Fill of discovered places, unless a section or map has its own (Set colours, or the fill colour property).", bgr(0x4070B0)),
    prop("Fill opacity (%)", "Editbox Number", "0 = no fill (with Tiled layers: only the tiles), 100 = solid.", 100),
    {"Type": "FolderEnd"},
    {"Title": "Outline", "Type": "Folder", "Info": "Drawn where open space meets a wall, and around the discovered area."},
    prop("Outline width", "Editbox Number", "Outline width in screen pixels (0 = no outline).", 1),
    prop("Outline colour", "Color", "Unless a section or map has its own (Set colours, or the outline colour property).", bgr(0xE0E8FF)),
    prop("Outline opacity (%)", "Editbox Number", "0 = no outline, 100 = solid.", 100),
    {"Type": "FolderEnd"},
    {"Title": "Minimap background", "Type": "Folder", "Info": "Fills the whole minimap rectangle behind the maps: it shows between maps and where nothing is discovered."},
    prop("Background colour", "Color", "Drawn behind the minimap.", 0),
    prop("Background opacity (%)", "Editbox Number", "0 = no background, 100 = solid.", 0),
    {"Type": "FolderEnd"},
    group("Tiled properties", "Names in your Tiled project. Matched ignoring letter case; blank switches the feature off. A member of a class property is named class property.member, e.g. Minimap.fill_color. The actions of the same name in the Tiled properties submenu change them while the game runs. When the next frame keeps the same world, the values of the first frame stay."),
    prop("Solid Tiled layers", "Editbox String", "Tile layer names, separated by commas: their non-empty tiles are walls that never change.", "Collision"),
    prop("Solid Tiled object property", "Editbox String", "Object property (bool): objects where it is true are walls. Use objects for walls that can change, like doors ('Change Tiled object solid state'); static walls can stay in the collision layers.", "Collision"),
    prop("Section property", "Editbox String", "Map property (string) grouping maps, for 'Reveal section' and its condition.", "section"),
    prop("Fill colour property", "Editbox String", "Map property (colour): that map's fill colour on the minimap.", "fill_color"),
    prop("Outline colour property", "Editbox String", "Map property (colour): that map's outline colour on the minimap.", "outline_color"),
    group("Markers", "Named pictures drawn on the minimap, used by name in the event editor."),
    prop("Marker list", "Edit button", "Opens the Markers window, where you add markers and set their picture, visibility and the Tiled objects that show them. Double-clicking the object opens it too.", "Edit markers..."),
]

# ---------------------------------------------------------------- DarkExt.json
FNS = {"actions": [a[1] for a in ACT], "conditions": [c[1] for c in CON], "expressions": [e[1] for e in EXP]}


def fusion_menu(kind, items):
    """Menu in DarkExt.json form: [id, text], "Separator", [name, ...] submenus. A heading is a greyed [id, text, true]
    entry that borrows the id of the entry below it (it cannot be chosen)."""
    ids = {fn: i for i, fn in enumerate(FNS[kind])}

    def text(fn):
        return EXP[ids[fn]][2].rstrip("(") if kind == "expressions" else LABELS[fn]

    def first_id(rest):
        for it in rest:
            if isinstance(it, str) and it in ids:
                return ids[it]
            if isinstance(it, dict):
                found = first_id(it["items"])
                if found is not None:
                    return found
        return None

    out = []
    for n, it in enumerate(items):
        if isinstance(it, dict):
            out.append([it["sub"]] + fusion_menu(kind, it["items"]))
        elif it == "---":
            out.append("Separator")
        elif it.startswith("("):
            out.append([first_id(items[n + 1:]), it.strip("()"), True])
        else:
            out.append([ids[it], text(it)])
    return out


def params(ps): return [[kind, text] for kind, text in ps]

doc = {
    "Identifier": "TMNM",
    "Dependencies": [""],
    "UK English": {
        "About": {"Name": "Tiled Minimap", "Author": "Tiled Minimap", "Comment": "Draws an overview map of a Tiled world, revealed as the player explores",
                  "Copyright": "MIT", "Help": "", "URL": "https://www.mapeditor.org/"},
        "ActionMenu": fusion_menu("actions", MENUS["actions"]),
        "ConditionMenu": fusion_menu("conditions", MENUS["conditions"]),
        "ExpressionMenu": fusion_menu("expressions", MENUS["expressions"]),
        "Actions": [{"Title": t, **({"Parameters": params(p)} if p else {})} for _, _, t, p in ACT],
        "Conditions": [{"Title": t, "Triggered": trig, **({"Parameters": params(p)} if p else {})} for _, _, t, p, trig in CON],
        "Expressions": [{"Title": t, "Returns": r, **({"Parameters": params(p)} if p else {})} for _, _, t, r, p in EXP],
        "Properties": PROPS,
    },
}


def prop_id(title):   # "Known opacity (%)" -> KnownOpacity
    return "".join(w[:1].upper() + w[1:] for w in re.findall(r"[A-Za-z0-9]+", title))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "DarkExt.json"), "w") as f:
        f.write(json.dumps(doc, indent="\t") + "\n")

    with open(os.path.join(here, "LinkIds.hpp"), "w") as f:
        f.write("// Generated by gen_ext_json.py - do not edit. Condition ids for Runtime.GenerateEvent, property JSON indexes.\n#pragma once\nnamespace CondId {\n")
        for i, (_, fn, _, _, _) in enumerate(CON):
            f.write(f"\tconstexpr int {fn} = {i};\n")
        f.write("}\n")
        # Properties are read by JSON index: DarkEdif's read-by-name finds the wrong value for some properties (it treats a
        # JSON index as a position in the stored list), which goes wrong once the Markers list has more than one entry.
        # The titles are for the test mock.
        f.write("namespace PropId {\n")
        for i, p in enumerate(PROPS):
            if "Title" in p and p["Type"] not in ("Group", "Folder"):
                f.write(f"\tconstexpr int {prop_id(p['Title']) + ('Button' if p['Type'] == 'Edit button' else '')} = {i};\n")
        f.write("\tinline const char* const Titles[] = { " + ", ".join(json.dumps(p.get("Title", "")) for p in PROPS) + " };\n}\n")

    # DarkEdif's pre-build tool reads the Link lines from Extension.cpp, so they live there, between two marker comments.
    lines = ([f"\tLinkAction({i}, {fn});" for i, (_, fn, _, _) in enumerate(ACT)]
             + [f"\tLinkCondition({i}, {fn});" for i, (_, fn, _, _, _) in enumerate(CON)]
             + [f"\tLinkExpression({i}, {fn});" for i, (_, fn, _, _, _) in enumerate(EXP)])
    path = os.path.join(here, "Extension.cpp")
    ext = open(path).read()
    new = re.sub(r"(// BEGIN LINKS \(generated\)\n).*?(\t// END LINKS)", lambda m: m.group(1) + "\n".join(lines) + "\n" + m.group(2), ext, count=1, flags=re.S)
    if new == ext and "BEGIN LINKS" not in ext:
        raise SystemExit("Extension.cpp has no '// BEGIN LINKS (generated)' block")
    open(path, "w").write(new)
    print(f"{len(ACT)} actions, {len(CON)} conditions, {len(EXP)} expressions")


if __name__ == "__main__":   # the menu editor imports the tables above without writing anything
    main()
