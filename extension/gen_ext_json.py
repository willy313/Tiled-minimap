#!/usr/bin/env python3
"""Generates DarkExt.json, LinkIds.hpp and the Link... lines in Extension.cpp from the tables below, so ids, titles,
menus and C++ links stay in step. Run from anywhere:  python3 extension/gen_ext_json.py
The menu editor (tools/menu_editor/build.py) shows the same tables.

The tables are written in menu order: sub() starts a submenu, heading() adds a greyed heading, sep() a separator. Each
entry's C++ function (and, for expressions, the name typed in the expression editor) follows its menu name.

IDs: events in an MFA refer to actions, conditions and expressions by number, so the numbers of a released version must
never change. released_ids.json holds them; entries that are not in it get the next numbers, in menu order. Removing or
renaming a released entry stops the generator. Release a version with:  python3 extension/gen_ext_json.py --freeze

Words: a "map" is one Tiled map; the "world" is all the maps together; the "minimap" is what this object draws (its size,
view and background); "exploration" is what the player has found so far; a "room" is the open space inside the walls. A
"marker" is a picture with a name; its picture and settings come from the Markers window (double-click the object), or
from actions. Choices in parameters are words, not numbers (e.g. "sight"), matched ignoring letter case.

Never rename or reorder editor properties once released (objects already placed in frames would break)."""
import json, os, re, sys

I, F, T, OBJ = "Integer", "Float", "Text", "Object"
MAP = (T, "Map name (blank = the current map)")
SECTION = (T, "Section name (blank = the current map's section)")
MAP_EXP = (T, "Map name (blank = current)")
TILED_ID = (I, "Tiled object ID")
XY = ((I, "X pos"), (I, "Y pos"))
MINIMAP_XY = ((I, "X pos on minimap"), (I, "Y pos on minimap"))

ACT, CON, EXP = [], [], []   # (submenu, fn, title, params[, triggered | returns]), in menu order until ids are applied
LABELS = {}                  # fn -> menu name
MENUS = {"actions": ["---"], "conditions": ["---"], "expressions": ["---"]}   # each menu is set apart from Fusion's own by separators
_menu = {"kind": None, "items": None, "sub": "", "top": None}


def menu(kind):
    _menu.update(kind=kind, items=MENUS[kind], sub="")


def sub(name, inside=False):
    """Starts a submenu of the menu; with inside=True, a submenu of the last top-level submenu instead."""
    s = {"sub": name, "items": []}
    if inside:
        _menu["top"]["items"].append(s)
        _menu.update(items=s["items"])   # entries keep the top-level submenu as their group
    else:
        MENUS[_menu["kind"]].append(s)
        _menu.update(items=s["items"], sub=name, top=s)


def heading(text): _menu["items"].append("(" + text + ")")
def sep(): _menu["items"].append("---")


def end():
    MENUS[_menu["kind"]].append("---")


def _add(fn, label):
    if fn in LABELS:
        raise SystemExit(f"{fn} is listed twice")
    LABELS[fn] = label
    _menu["items"].append(fn)


def act(fn, label, title, *params): _add(fn, label); ACT.append((_menu["sub"], fn, title, params))
def con(fn, label, title, *params, triggered=False): _add(fn, label); CON.append((_menu["sub"], fn, title, params, triggered))
def exp(fn, label, returns, *params):   # the name typed in the expression editor is the function's, with $ for text
    _add(fn, label)
    EXP.append((_menu["sub"], fn, fn + ("$(" if returns == T else "("), returns, params))


# ---------------------------------------------------------------- actions
menu("actions")
sub("World")
act("LoadWorldFile", "Load world file", "Load world file %0", (T, "Path to a Tiled .world file (map files are found next to it), or to a single .tmx or .tmj map"))
act("SetCurrentMap", "Set current map", "Set current map to %0", (T, "Map name, or blank = this frame holds the whole world. Without this action, the map named like the frame is shown"))

sub("Markers")
heading("Marker visibility")
act("MakeMarkerInvisible", "Make marker invisible", "Make marker %0 invisible",
    (T, "Marker name. The marker is hidden everywhere until 'Make marker reappear'; saved with the exploration"))
act("MakeMarkerReappear", "Make marker reappear", "Make marker %0 reappear",
    (T, "Marker name. The marker is drawn again, with its visibility from the Markers window"))
sep()
heading("Markers on Tiled objects")
act("AddMarkerOnTiledObjects", "Add marker on Tiled objects by class or name", "Add marker %2 on Tiled objects whose %0 is %1",
    (T, "Match by: \"class\" or \"name\""), (T, "Class or name to match (e.g. chest), in every map of the world"),
    (T, "Marker name (its picture comes from the Markers window). Running it again for the same class or name replaces the marker; blank = remove"))
act("ChangeTiledObjectMarker", "Change marker on one Tiled object", "Change marker on Tiled object %0 in map %2 to %1",
    (I, "Tiled object ID (e.g. from an alterable value, or TiledObjectIDAtMapPos)"),
    (T, "Marker name (e.g. chest open; blank = no marker). Saved with the exploration"), MAP)
sep()
heading("Markers on Fusion objects")
act("SetPlayerObject", "Set player object", "Set player object to %0, marker %1",
    (OBJ, "Active object: its position drives the reveal, every frame"), (T, "Marker name for the player (e.g. player; blank = no marker)"))
act("AddMarkerOnFusionObject", "Add marker on Fusion object", "Add marker %0 on %1", (T, "Marker name"), (OBJ, "Active object: one marker per instance, following it"))
act("RemoveMarkerFromFusionObject", "Remove marker from Fusion object", "Remove marker from %0", (OBJ, "Active object"))

sub("Exploration")
act("RevealMap", "Reveal map", "Reveal map %0", MAP)
act("RevealSection", "Reveal section", "Reveal section %0", (T, "Section name (the map property set by 'section')"))
act("RevealWholeWorld", "Reveal whole world", "Reveal whole world")
sep()
act("ResetExploration", "Reset exploration", "Reset exploration (forget everything discovered)")
sep()
act("SetRevealMode", "Set reveal mode", "Set reveal mode to %0", (T, "Reveal mode: \"as visited\", \"sight\" or \"by action only\""))

sub("Style")
act("SetMinimapDetail", "Set minimap detail", "Set minimap detail to %0",
    (T, "Minimap detail: \"tiles with walls\", \"tiles without walls\" or \"screens\""))
act("ShowTiledLayersAsRoomBackground", "Show Tiled layers as room background", "Show Tiled layers %0 as room background",
    (T, "Tile and image layer names, separated by commas (blank = every visible tile and image layer)"))
act("ShowFillColourOnly", "Show fill colour only as room background", "Show fill colour only as room background")
sep()
act("SetColoursEverywhere", "Set colours everywhere", "Set colours everywhere: fill %0, outline %1", (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("SetSectionColours", "Set section colours", "Set colours of section %0: fill %1, outline %2",
    (T, "Section name"), (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("SetMapColours", "Set map colours", "Set colours of map %0: fill %1, outline %2", MAP, (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("SetOpacity", "Set opacity", "Set fill opacity to %0, outline opacity to %1",
    (I, "Fill opacity 0 to 100 (0 = no fill)"), (I, "Outline opacity 0 to 100 (0 = no outline)"))
act("SetOutlineWidth", "Set outline width", "Set outline width to %0", (I, "Outline width in screen pixels"))
act("SetUnexploredOpacity", "Set unexplored opacity", "Set unexplored opacity to %0", (I, "Opacity 0 to 100 of places revealed by an action that the player hasn't explored yet"))
sep()
act("SetMinimapBackground", "Set minimap background", "Set minimap background colour to %0, opacity %1", (I, "Background colour, behind the maps"), (I, "Background opacity 0 to 100 (0 = no background)"))

sub("Tiled properties")
heading("Solids are the collisions/walls")
act("AssignTiledLayersAsSolid", "Assign Tiled layers as solid", "Assign Tiled layers as solid: %0", (T, "Tile layer names, separated by commas"))
act("AssignTiledObjectsAsSolid", "Assign Tiled objects as solid", "Assign Tiled objects as solid by property %0", (T, "Object property name (bool)"))
act("MakeTiledObjectSolid", "Make Tiled object solid", "Make Tiled object %0 in map %1 solid", (I, "Tiled object ID (an object marked with the solid object property, e.g. a door)"), MAP)
act("MakeTiledObjectOpen", "Make Tiled object open", "Make Tiled object %0 in map %1 open",
    (I, "Tiled object ID (an object marked with the solid object property, e.g. a door). Sight passes and it is drawn as open space"), MAP)
sep()
heading("Assign Tiled properties")
act("AssignSectionProperty", "Assign Tiled section property", "Assign Tiled section property: %0", (T, "Map property name (string)"))
act("AssignFillColourProperty", "Assign Tiled fill colour property", "Assign Tiled fill colour property: %0", (T, "Map property name (colour)"))
act("AssignOutlineColourProperty", "Assign Tiled outline colour property", "Assign Tiled outline colour property: %0", (T, "Map property name (colour)"))

sub("View")
act("SetZoom", "Set zoom", "Set zoom to %0", (F, "Minimap pixels per world pixel (e.g. 0.1)"))
act("ZoomBy", "Zoom by", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("PanBy", "Pan by", "Pan by (%0, %1) pixels", (I, "Minimap pixels to the right"), (I, "Minimap pixels down"))
sep()
act("CentreViewOn", "Centre view on", "Centre view on (%0, %1)", *XY)
act("KeepViewCentredOnPlayer", "Keep view centred on the player", "Keep view centred on the player")
act("StopCentringViewOnPlayer", "Stop centring view on player", "Stop centring view on player")
act("FitWholeWorldInView", "Fit whole world in view", "Fit whole world in view")
sep()
act("SetViewLimits", "Set view limits", "Set view limits: zoom from %0 to %1, keep view inside %2",
    (F, "Minimum zoom, in minimap pixels per world pixel (0 = no limit)"), (F, "Maximum zoom (0 = no limit)"),
    (T, "Keep view inside: \"nothing\", \"world\" or \"explored area\". When the area is smaller than the minimap, it is centred"))
act("SetMinimapSize", "Set minimap size", "Set minimap size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))

sub("Save and load")
act("SaveExploration", "Save exploration", "Save exploration to file %0", (T, "File path"))
act("LoadExploration", "Load exploration", "Load exploration from file %0", (T, "File path written by 'Save exploration'"))
sep()
act("LoadExplorationFromText", "Load exploration from text", "Load exploration from text %0",
    (T, "Text from the ExploredAreaAsText$ expression (for games with their own save system); same contents as the file"))
end()

# ---------------------------------------------------------------- conditions
menu("conditions")
sub("Markers")
con("ObjectOverlapsMarker", "Object overlaps marker on minimap", "%o : %0 overlaps marker %1 on the minimap",
    (OBJ, "Object to test (e.g. a mouse pointer or cursor object); the instances that overlap a marker stay selected"),
    (T, "Marker name (blank = any marker). Only markers drawn on the minimap count"))
sub("Exploration")
heading("First time discovering area")
con("OnSectionDiscovered", "On section discovered", "%o : On section discovered", triggered=True)
con("OnMapDiscovered", "On map discovered", "%o : On map discovered", triggered=True)
sep()
heading("Entering area")
con("OnSectionEntered", "On section entered", "%o : On section entered", triggered=True)
con("OnMapEntered", "On map entered", "%o : On map entered", triggered=True)
sep()
heading("Check if area is discovered")
con("IsSectionDiscovered", "Section has been discovered", "%o : Section %0 has been discovered", SECTION)
con("IsMapDiscovered", "Map has been discovered", "%o : Map %0 has been discovered", MAP)
con("AreAllMapsInWorldDiscovered", "All maps in world have been discovered", "%o : All maps in the world have been discovered")
con("AreAllMapsInSectionDiscovered", "All maps in section have been discovered", "%o : All maps in section %0 have been discovered", SECTION)
con("IsPositionDiscovered", "Position has been discovered", "%o : Position (%0, %1) has been discovered", *XY)
sub("Debug minimap")
con("OnError", "On error", "%o : On error", triggered=True)
end()

# ---------------------------------------------------------------- expressions
menu("expressions")
sub("World")
sub("World, sections and maps", inside=True)
exp("CurrentWorld", "Get current world", T)
exp("CurrentSection", "Get current section", T)
exp("CurrentMap", "Get current map", T)
sep()
exp("SectionNameAtMinimapPos", "Get section name at minimap X/Y pos", T, *MINIMAP_XY)
exp("MapNameAtMinimapPos", "Get map name at minimap X/Y pos", T, *MINIMAP_XY)
sub("Map and minimap positions", inside=True)
heading("Get map position from minimap")
exp("MapXPosFromMinimapXPos", "Get map X pos from minimap X pos", I, (I, "X pos on minimap"))
exp("MapYPosFromMinimapYPos", "Get map Y pos from minimap Y pos", I, (I, "Y pos on minimap"))
sep()
heading("Get minimap position from map")
exp("MinimapXPosFromMapXPos", "Get minimap X pos from map X pos", I, (I, "X pos"))
exp("MinimapYPosFromMapYPos", "Get minimap Y pos from map Y pos", I, (I, "Y pos"))
sub("Markers")
heading("Object overlaps marker")   # valid in the frame where 'Object overlaps marker on minimap' was true
exp("OverlappedMarkerName", "Get overlapped marker's name", T)
exp("OverlappedMarkerTiledObjectID", "Get overlapped marker's Tiled object ID", I)
exp("OverlappedMarkerSectionName", "Get overlapped marker's section name", T)
exp("OverlappedMarkerMapName", "Get overlapped marker's map name", T)
exp("OverlappedMarkerXPosInItsMap", "Get overlapped marker's X pos in its map", I)
exp("OverlappedMarkerYPosInItsMap", "Get overlapped marker's Y pos in its map", I)
sep()
exp("MarkerNameAtMinimapPos", "Get marker name at minimap X/Y pos", T, *MINIMAP_XY)
sub("Tiled objects")
exp("TiledObjectIDAtMinimapPos", "Get Tiled object ID at minimap X/Y pos", I, *MINIMAP_XY)
exp("TiledObjectIDAtMapPos", "Get Tiled object ID at map X/Y pos", I, *XY)
sep()
exp("TiledObjectXPosInItsMap", "Get Tiled object X pos in its map", I, TILED_ID, MAP_EXP)
exp("TiledObjectYPosInItsMap", "Get Tiled object Y pos in its map", I, TILED_ID, MAP_EXP)
exp("MarkerNameOfTiledObject", "Get marker name of Tiled object", T, TILED_ID, MAP_EXP)
sub("Exploration")
exp("TotalExploredPercent", "Get total explored percent", F)
exp("SectionExploredPercent", "Get section explored percent", F, (T, "Section name (blank = current)"))
exp("MapExploredPercent", "Get map explored percent", F, MAP_EXP)
sep()
exp("LastDiscoveredSectionName", "Get last discovered section name", T)
exp("LastDiscoveredMapName", "Get last discovered map name", T)
sub("View")
exp("CurrentZoom", "Get current zoom", F)
exp("CurrentViewCentreXPos", "Get current view centre X pos", I)
exp("CurrentViewCentreYPos", "Get current view centre Y pos", I)
sub("Save")
exp("ExploredAreaAsText", "Get explored area as text", T)
sub("Debug minimap")
exp("LastError", "Get last error", T)
end()

# ---------------------------------------------------------------- ids: released ones keep their numbers, new ones follow in menu order
RELEASED_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "released_ids.json")
RELEASED = json.load(open(RELEASED_PATH)) if os.path.exists(RELEASED_PATH) else {}


def _apply_ids(kind, table):
    released = RELEASED.get(kind, [])
    by_fn = {row[1]: row for row in table}
    missing = [fn for fn in released if fn not in by_fn]
    if missing:
        raise SystemExit(f"released_ids.json: the released {kind} {', '.join(missing)} must stay (events in MFAs use their numbers)")
    table[:] = [by_fn[fn] for fn in released] + [row for row in table if row[1] not in released]


for _kind, _table in (("actions", ACT), ("conditions", CON), ("expressions", EXP)):
    _apply_ids(_kind, _table)

# ---------------------------------------------------------------- properties
def group(title, info=""): return {"Title": title, "Type": "Group", "Info": info}
def prop(title, kind, info, default, **extra): return {"Title": title, "Type": kind, "Info": info, "DefaultState": default, **extra}
def bgr(rgb): return ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | (rgb >> 16)   # Fusion colours are 0x00BBGGRR

PROPS = [
    group("General", "World, reveal and minimap detail. The actions of the same name change them while the game runs."),
    prop("World file", "Editbox String", "Tiled .world file, or a single .tmx or .tmj map, to load when the object is created. Leave blank to load it later with the 'Load world file' action, or to keep the world of the previous frame.", ""),
    prop("Reveal mode", "Combo Box", "As visited: everything inside the Fusion window appears. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything.", "As visited", Items=["As visited", "Sight", "By action only"]),
    prop("Unexplored opacity (%)", "Editbox Number", "Places revealed by an action that the player hasn't explored yet are drawn at this opacity (100 = no difference).", 50),
    prop("Minimap detail", "Combo Box", "How maps are drawn on the minimap. Tiles with walls: every tile, with the walls (solid Tiled layers and objects) left out and outlined, so rooms show their shape. Tiles without walls: every tile of the discovered area as one plain shape. Screens: one block per Fusion window-sized part of a map, the classic room grid. 'Set minimap detail' changes it while the game runs.", "Tiles with walls", Items=["Tiles with walls", "Tiles without walls", "Screens"]),
    group("Style", "Start values; the actions of the same name in the Style submenu change them while the game runs."),
    {"Title": "Room background", "Type": "Folder", "Info": "Inside the walls: what discovered places are filled with."},
    prop("Show Tiled layers as room background", "Checkbox", "Fills rooms with the colours of the map's own tiles, over the fill colour. Ship the tileset images with the game.", False),
    prop("Compress Tiled background (Use 256 colours)", "Checkbox", "Keeps the Tiled background in a quarter of the memory. Recommended for large worlds. Maps with up to 256 colours look exactly the same; maps with more use the 256 closest colours. This setting is applied when the world is loaded.", True),
    prop("Room background layers", "Editbox String", "Tile and image layer names, separated by commas (drawn in the map's order, bottom layer first). Blank = every visible tile and image layer. Fewer layers load faster.", ""),
    prop("Fill colour", "Color", "Fill of discovered places, unless a section or map has its own (Set section colours, Set map colours, or the fill colour property).", bgr(0x4070B0)),
    prop("Fill opacity (%)", "Editbox Number", "0 = no fill (with Tiled layers: only the tiles), 100 = solid.", 100),
    {"Type": "FolderEnd"},
    {"Title": "Outline", "Type": "Folder", "Info": "Drawn where open space meets a wall, and around the discovered area."},
    prop("Outline width", "Editbox Number", "Outline width in screen pixels (0 = no outline).", 1),
    prop("Outline colour", "Color", "Unless a section or map has its own (Set section colours, Set map colours, or the outline colour property).", bgr(0xE0E8FF)),
    prop("Outline opacity (%)", "Editbox Number", "0 = no outline, 100 = solid.", 100),
    {"Type": "FolderEnd"},
    {"Title": "Minimap background", "Type": "Folder", "Info": "Fills the whole minimap rectangle behind the maps: it shows between maps and where nothing is discovered."},
    prop("Background colour", "Color", "Drawn behind the minimap.", 0),
    prop("Background opacity (%)", "Editbox Number", "0 = no background, 100 = solid.", 0),
    {"Type": "FolderEnd"},
    group("View", "Limits for the zoom and the view. 'Set view limits' changes them while the game runs."),
    prop("Minimum zoom", "Editbox Float", "Smallest zoom, in minimap pixels per world pixel (0.1 = a tenth of the size). 0 = no limit.", 0.0),
    prop("Maximum zoom", "Editbox Float", "Largest zoom, in minimap pixels per world pixel. 0 = no limit.", 0.0),
    prop("Keep view inside", "Combo Box", "Panning, zooming, following the player and centring stop at the edge of this area. World: every map. Explored area: the discovered places. When the area is smaller than the minimap, it is centred.", "World", Items=["Nothing", "World", "Explored area"]),
    group("Tiled properties", "Names used in your Tiled project. Blank turns the feature off."),
    prop("Solid Tiled layers", "Editbox String", "Tile layer names, separated by commas: their non-empty tiles are walls that never change.", "Collision"),
    prop("Solid Tiled object property", "Editbox String", "True/false object property that makes an object a wall, e.g. a door that can open.", "Collision"),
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
        return LABELS[fn]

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


def prop_id(title):   # "Unexplored opacity (%)" -> UnexploredOpacity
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


def freeze():
    """Locks the current numbers: run when releasing a version."""
    with open(RELEASED_PATH, "w") as f:
        f.write(json.dumps(FNS, indent="\t") + "\n")
    print("released_ids.json written")


if __name__ == "__main__":   # the menu editor imports the tables above without writing anything
    main()
    if "--freeze" in sys.argv[1:]:
        freeze()
