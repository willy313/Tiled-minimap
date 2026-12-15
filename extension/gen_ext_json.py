#!/usr/bin/env python3
"""Generates DarkExt.json, LinkIds.hpp and the Link... lines in Extension.cpp from the tables below, so ids, titles,
menus and C++ links stay in step. Run from anywhere:  python3 extension/gen_ext_json.py
The menu editor (tools/menu_editor/build.py) shows the same tables.

Words: a "map" is one Tiled map; the "world" is all the maps together; the "minimap" is what this object draws (its size,
view and background); "exploration" is what the player has found so far. A "marker" is a picture with a
name; its picture and settings come from the Markers window (double-click the object), or from actions. 'Add marker on
Tiled objects by class or name' picks Tiled objects by class or name; 'Change marker on one Tiled object' gives one object
another marker (e.g. "chest open"). Fusion (Active) objects can show markers too.

Choices in parameters are words, not numbers (e.g. "sight"), matched ignoring letter case and spaces at the ends.

Rules once released: never renumber (only append to the end of a list), never change the identifier, never add
or rename editor properties (objects already placed in frames would break)."""
import json, os, re

I, F, T, OBJ = "Integer", "Float", "Text", "Object"
MAP = (T, "Map name (the Tiled map's file name, with or without folder and extension)")

ACT, CON, EXP = [], [], []
LABELS = {}   # fn -> menu name
def act(menu, fn, label, title, *params): ACT.append((menu, fn, title, params)); LABELS[fn] = label
def con(menu, fn, label, title, *params, triggered=False): CON.append((menu, fn, title, params, triggered)); LABELS[fn] = label
def exp(menu, fn, label, title, returns, *params): EXP.append((menu, fn, title, returns, params)); LABELS[fn] = label

# ---------------------------------------------------------------- actions (ids = order in these lists)
act("World", "LoadWorld", "Load world file", "Load world file %0", (T, "Path to the Tiled .world file (map files are found next to it)"))
act("World", "SetCurrentMap", "Set current map", "Set current map to %0", (T, "Map name, or blank = this frame holds the whole world. Without this action, the map named like the frame is shown"))

act("Markers", "SetMarkerImage", "Set marker image", "Set marker %0 image from %1",
    (T, "Marker name (e.g. chest)"), (OBJ, "Active object: its current image and hot spot are copied (replaces the picture from the Markers window)"))
act("Markers", "SetMarkerVisibility", "Set marker visibility", "Set visibility of marker %0 to %1", (T, "Marker name"),   # replaced by Make marker invisible / reappear
    (I, "0 = always, 1 = when its map is discovered, 2 = when its spot is discovered (default), 3 = always, kept at the edge of the minimap, 4 = hidden"))
act("Markers", "ShowTiledObjects", "Add marker on Tiled objects by class or name", "Add marker %2 on Tiled objects whose %0 is %1",
    (T, "Match by: \"class\" or \"name\""), (T, "Class or name to match (e.g. chest), in every map of the world"),
    (T, "Marker name (its picture comes from the Markers window). Running it again for the same class or name replaces the marker; blank = remove"))
act("Markers", "SetTiledObjectMarker", "Change marker on one Tiled object", "Change marker on Tiled object %0 in map %2 to %1", (I, "Tiled object ID (e.g. from an alterable value, or TiledObjectAt)"),
    (T, "Marker name (e.g. chest open; blank = no marker). Saved with the exploration"), (T, "Map name (blank = the current map)"))
act("Markers", "SetPlayerObject", "Set player object", "Set player object to %0, marker %1", (OBJ, "Active object: its position drives the reveal, every frame"), (T, "Marker name for the player (e.g. player; blank = no marker)"))
act("Markers", "ShowMarkerAtObject", "Add marker on Fusion object", "Add marker %0 on %1", (T, "Marker name"), (OBJ, "Active object: one marker per instance, following it"))
act("Markers", "RemoveMarkerAtObject", "Remove marker from Fusion object", "Remove marker from %0", (OBJ, "Active object"))

act("Exploration", "RevealMap", "Reveal map", "Reveal map %0", MAP)
act("Exploration", "RevealSection", "Reveal section", "Reveal section %0", (T, "Section name (the map property set by 'section')"))
act("Exploration", "RevealAll", "Reveal whole world", "Reveal whole world")
act("Exploration", "ResetExploration", "Reset exploration", "Reset exploration (forget everything discovered)")
act("Exploration", "SetRevealMode", "Set reveal mode", "Set reveal mode to %0", (T, "Reveal mode: \"as visited\", \"sight\" or \"by action only\""))

act("Style", "SetShowWalls", "Set show walls", "Set show walls to %0", (I, "1 = draw walls (collision layers and solid objects), 0 = plain blocks; screen-sized blocks have no walls (overrides Minimap detail)"))
act("Style", "SetBlockSize", "Set block size", "Set block size to %0 tiles", (I, "Block size in tiles, each way (1 = full detail, 0 = the Fusion window size) (overrides Minimap detail)"))
act("Style", "SetColors", "Set colours everywhere", "Set colours everywhere: fill %0, outline %1", (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("Style", "SetOutlineWidth", "Set outline width", "Set outline width to %0", (I, "Outline width in screen pixels"))
act("Style", "SetKnownOpacity", "Set unexplored opacity", "Set unexplored opacity to %0", (I, "Opacity 0 to 100 of places revealed by an action that the player hasn't explored yet"))
act("Style", "SetMinimapBackground", "Set minimap background", "Set minimap background colour to %0, opacity %1", (I, "Background colour, behind the maps"), (I, "Background opacity 0 to 100 (0 = no background)"))

act("Tiled properties", "SetCollisionLayers", "Assign Tiled layers as solid", "Assign Tiled layers as solid: %0", (T, "Tile layer names, separated by commas"))
act("Tiled properties", "SetSolidObjectProperty", "Assign Tiled objects as solid", "Assign Tiled objects as solid by property %0", (T, "Object property name (bool)"))
act("Tiled properties", "SetTiledObjectSolid", "Make Tiled object solid", "Make Tiled object %0 in map %1 solid", (I, "Tiled object ID (an object marked with the solid object property, e.g. a door)"),
    (T, "Map name (blank = the current map)"))
act("Tiled properties", "SetSectionProperty", "Assign Tiled section property", "Assign Tiled section property: %0", (T, "Map property name (string)"))
act("Tiled properties", "SetFillColourProperty", "Assign Tiled fill colour property", "Assign Tiled fill colour property: %0", (T, "Map property name (colour)"))
act("Tiled properties", "SetOutlineColourProperty", "Assign Tiled outline colour property", "Assign Tiled outline colour property: %0", (T, "Map property name (colour)"))

act("View", "SetZoom", "Set zoom", "Set zoom to %0", (F, "Minimap pixels per world pixel (e.g. 0.1)"))
act("View", "ZoomBy", "Zoom by", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("View", "PanBy", "Pan by", "Pan by (%0, %1) pixels", (I, "Minimap pixels to the right"), (I, "Minimap pixels down"))
act("View", "CenterOn", "Centre view on", "Centre view on (%0, %1)", (I, "X pos"), (I, "Y pos"))
act("View", "FollowPlayer", "Keep view centred on the player", "Keep view centred on the player")
act("View", "FitWorld", "Fit whole world in view", "Fit whole world in view")
act("View", "SetMinimapSize", "Set minimap size", "Set minimap size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))

act("Save and load", "SaveExploration", "Save exploration", "Save exploration to file %0", (T, "File path"))
act("Save and load", "LoadExploration", "Load exploration", "Load exploration from file %0", (T, "File path written by 'Save exploration'"))
act("Save and load", "LoadExplorationText", "Load exploration from text", "Load exploration from text %0", (T, "Text from the ExplorationText$ expression (for games with their own save system); same contents as the file"))
# Added later: at the end, so the ids above stay
act("Style", "SetRoomBackground", "Show Tiled layers as room background", "Show Tiled layers %0 as room background",
    (T, "Tile and image layer names, separated by commas (blank = every visible tile and image layer)"))
act("Style", "SetOpacity", "Set opacity", "Set fill opacity to %0, outline opacity to %1",
    (I, "Fill opacity 0 to 100 (0 = no fill)"), (I, "Outline opacity 0 to 100 (0 = no outline)"))
act("Style", "SetMinimapDetail", "Set minimap detail", "Set minimap detail to %0",
    (T, "Minimap detail: \"tiles with walls\", \"tiles without walls\" or \"screens\""))
act("View", "SetViewLimits", "Set view limits", "Set view limits: zoom from %0 to %1, keep view inside %2",
    (F, "Minimum zoom, in minimap pixels per world pixel (0 = no limit)"), (F, "Maximum zoom (0 = no limit)"),
    (T, "Keep view inside: \"nothing\", \"world\" or \"explored area\". When the area is smaller than the minimap, it is centred"))
act("Markers", "MakeMarkerInvisible", "Make marker invisible", "Make marker %0 invisible",
    (T, "Marker name. The marker is hidden everywhere until 'Make marker reappear'; saved with the exploration"))
act("Markers", "MakeMarkerReappear", "Make marker reappear", "Make marker %0 reappear",
    (T, "Marker name. The marker is drawn again, with its visibility from the Markers window"))
act("Style", "SetSectionColors", "Set section colours", "Set colours of section %0: fill %1, outline %2",
    (T, "Section name"), (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("Style", "SetMapColors", "Set map colours", "Set colours of map %0: fill %1, outline %2",
    (T, "Map name (blank = the current map)"), (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("Tiled properties", "MakeTiledObjectOpen", "Make Tiled object open", "Make Tiled object %0 in map %1 open",
    (I, "Tiled object ID (an object marked with the solid object property, e.g. a door). Sight passes and it is drawn as open space"),
    (T, "Map name (blank = the current map)"))
act("Style", "ShowFillColourOnly", "Show fill colour only as room background", "Show fill colour only as room background")
act("View", "StopFollowingPlayer", "Stop centring view on player", "Stop centring view on player")

# ---------------------------------------------------------------- conditions
con("", "OnError", "On error", "%o : On error", triggered=True)
con("", "IsMapVisited", "Map has been discovered", "%o : Map %0 has been discovered", (T, "Map name (blank = the current map)"))
con("", "IsSectionRevealed", "All maps in section have been discovered", "%o : All maps in section %0 have been discovered", (T, "Section name (blank = the current map's section)"))
con("", "IsDiscoveredAt", "Position has been discovered", "%o : Position (%0, %1) has been discovered", (I, "X pos"), (I, "Y pos"))
# Added later
con("", "OnMapEntered", "On map entered", "%o : On map entered", triggered=True)
con("", "OnMapDiscovered", "On map discovered", "%o : On map discovered", triggered=True)
con("", "ObjectOverlapsMarker", "Object overlaps marker on minimap", "%o : %0 overlaps marker %1 on the minimap",
    (OBJ, "Object to test (e.g. a mouse pointer or cursor object); the instances that overlap a marker stay selected"),
    (T, "Marker name (blank = any marker). Only markers drawn on the minimap count"))
con("", "OnSectionDiscovered", "On section discovered", "%o : On section discovered", triggered=True)
con("", "OnSectionEntered", "On section entered", "%o : On section entered", triggered=True)
con("", "IsSectionDiscovered", "Section has been discovered", "%o : Section %0 has been discovered", (T, "Section name (blank = the current map's section)"))
con("", "IsWorldDiscovered", "All maps in world have been discovered", "%o : All maps in the world have been discovered")

# ---------------------------------------------------------------- expressions
exp("World", "CurrentMap", "Get current map", "CurrentMap$(", T)
exp("Exploration", "ExploredPercent", "Get total explored percent", "ExploredPercent(", F)
exp("View", "Zoom", "Get current zoom", "Zoom(", F)
exp("Save", "ExplorationText", "Get explored area as text", "ExplorationText$(", T)
exp("Markers", "TiledObjectAt", "Get Tiled object ID at map position", "TiledObjectAt(", I, (I, "X pos"), (I, "Y pos"))
exp("Markers", "TiledObjectMarker", "Get marker name from Tiled object ID", "TiledObjectMarker$(", T, (I, "Tiled object ID"), (T, "Map name (blank = current)"))
exp("Positions", "MinimapXOf", "Get minimap X pos from map", "MinimapXOf(", I, (I, "X pos"))
exp("Positions", "MinimapYOf", "Get minimap Y pos from map", "MinimapYOf(", I, (I, "Y pos"))
exp("Positions", "MapXAt", "Get map X pos from minimap", "MapXAt(", I, (I, "X pos on minimap"))
exp("Positions", "MapYAt", "Get map Y pos from minimap", "MapYAt(", I, (I, "Y pos on minimap"))
exp("Positions", "MapAt", "Get map name from minimap X/Y pos", "MapAt$(", T, (I, "X pos on minimap"), (I, "Y pos on minimap"))
exp("Debug", "Error", "Get last error", "Error$(", T)
exp("Debug", "DebugInfo", "Get debug info", "DebugInfo$(", T)
# Added later
exp("Markers", "MarkerOnMinimapAt", "Get marker name at minimap position", "MarkerOnMinimapAt$(", T, (I, "X pos on minimap"), (I, "Y pos on minimap"))
exp("Markers", "TiledObjectOnMinimapAt", "Get Tiled object ID at minimap position", "TiledObjectOnMinimapAt(", I, (I, "X pos on minimap"), (I, "Y pos on minimap"))
exp("Markers", "TiledObjectX", "Get Tiled object X pos from ID", "TiledObjectX(", I, (I, "Tiled object ID"), (T, "Map name (blank = current)"))
exp("Markers", "TiledObjectY", "Get Tiled object Y pos from ID", "TiledObjectY(", I, (I, "Tiled object ID"), (T, "Map name (blank = current)"))
exp("World", "CurrentWorld", "Get current world", "CurrentWorld$(", T)
exp("Exploration", "MapExploredPercent", "Get map explored percent", "MapExploredPercent(", F, (T, "Map name (blank = current)"))
exp("Exploration", "SectionExploredPercent", "Get section explored percent", "SectionExploredPercent(", F, (T, "Section name (blank = current)"))
exp("Positions", "SectionAt", "Get section name from minimap X/Y pos", "SectionAt$(", T, (I, "X pos on minimap"), (I, "Y pos on minimap"))
exp("Exploration", "LastDiscoveredMap", "Get name of last discovered map", "LastDiscoveredMap$(", T)
exp("Exploration", "LastDiscoveredSection", "Get name of last discovered section", "LastDiscoveredSection$(", T)
exp("World", "CurrentSection", "Get current section", "CurrentSection$(", T)

# ---------------------------------------------------------------- menus: function names, "---" separator, "(Text)" greyed heading, {"sub": name, "items": [...]}
MENUS = {
    # Each menu starts and ends with a separator, setting the extension's entries apart from Fusion's own
    "actions": [
        "---",
        {"sub": "World", "items": ["LoadWorld", "SetCurrentMap"]},
        # SetMarkerImage is left out (the Markers window sets pictures); it stays in the action list so old events still run
        {"sub": "Markers", "items": [
            "(Marker visibility)", "MakeMarkerInvisible", "MakeMarkerReappear", "---",
            "(Markers on Tiled objects)", "ShowTiledObjects", "SetTiledObjectMarker", "---",
            "(Markers on Fusion objects)", "SetPlayerObject", "ShowMarkerAtObject", "RemoveMarkerAtObject"]},
        {"sub": "Exploration", "items": ["RevealMap", "RevealSection", "RevealAll", "---", "ResetExploration", "---", "SetRevealMode"]},
        # SetShowWalls and SetBlockSize are left out (Set minimap detail does both, like the property); kept for old events
        # SetMarkerVisibility is left out too (Make marker invisible / reappear; the Markers window sets the visibility)
        {"sub": "Style", "items": ["SetMinimapDetail", "SetRoomBackground", "ShowFillColourOnly", "---", "SetColors", "SetSectionColors", "SetMapColors", "SetOpacity", "SetOutlineWidth", "SetKnownOpacity", "---", "SetMinimapBackground"]},
        {"sub": "Tiled properties", "items": ["(Solids are the collisions/walls)", "SetCollisionLayers", "SetSolidObjectProperty", "SetTiledObjectSolid", "MakeTiledObjectOpen", "---", "(Assign Tiled properties)", "SetSectionProperty", "SetFillColourProperty", "SetOutlineColourProperty"]},
        {"sub": "View", "items": ["SetZoom", "ZoomBy", "PanBy", "---", "CenterOn", "FollowPlayer", "StopFollowingPlayer", "FitWorld", "---", "SetViewLimits", "SetMinimapSize"]},
        {"sub": "Save and load", "items": ["SaveExploration", "LoadExploration", "---", "LoadExplorationText"]},
        "---",
    ],
    "conditions": ["---",
                   {"sub": "Markers", "items": ["ObjectOverlapsMarker"]},
                   {"sub": "Exploration", "items": [
                       "(First time discovering area)", "OnSectionDiscovered", "OnMapDiscovered", "---",
                       "(Entering area)", "OnSectionEntered", "OnMapEntered", "---",
                       "(Check if area is discovered)", "IsSectionDiscovered", "IsMapVisited", "IsWorldDiscovered", "IsSectionRevealed", "IsDiscoveredAt"]},
                   "---", "OnError", "---"],
    "expressions": ["---",
                    {"sub": "World", "items": ["CurrentWorld", "CurrentMap", "CurrentSection"]},
                    {"sub": "Markers", "items": ["(Tiled objects)", "TiledObjectAt", "TiledObjectMarker", "TiledObjectX", "TiledObjectY", "---",
                                                 "(Minimap)", "MarkerOnMinimapAt", "TiledObjectOnMinimapAt"]},
                    {"sub": "Exploration", "items": ["ExploredPercent", "SectionExploredPercent", "MapExploredPercent", "---", "LastDiscoveredSection", "LastDiscoveredMap"]},
                    {"sub": "View", "items": ["Zoom"]},
                    {"sub": "Positions", "items": ["(Get minimap position from map)", "MinimapXOf", "MinimapYOf", "---",
                                                   "(Get map position from minimap)", "MapXAt", "MapYAt", "---",
                                                   "(Get name from minimap)", "SectionAt", "MapAt"]},
                    {"sub": "Save", "items": ["ExplorationText"]},
                    {"sub": "Debug", "items": ["Error", "DebugInfo"]}, "---"],
}

# ---------------------------------------------------------------- properties
def group(title, info=""): return {"Title": title, "Type": "Group", "Info": info}
def prop(title, kind, info, default, **extra): return {"Title": title, "Type": kind, "Info": info, "DefaultState": default, **extra}
def bgr(rgb): return ((rgb & 0xFF) << 16) | (rgb & 0xFF00) | (rgb >> 16)   # Fusion colours are 0x00BBGGRR

PROPS = [
    group("General", "World, reveal and minimap detail. The actions of the same name change them while the game runs."),
    prop("World file", "Editbox String", "Tiled .world file to load when the object is created. Leave blank to load it later with the 'Load world file' action, or to keep the world of the previous frame.", ""),
    prop("Reveal mode", "Combo Box", "As visited: everything inside the Fusion window appears. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything.", "As visited", Items=["As visited", "Sight", "By action only"]),
    prop("Unexplored opacity (%)", "Editbox Number", "Places revealed by an action that the player hasn't explored yet are drawn at this opacity (100 = no difference).", 50),
    prop("Minimap detail", "Combo Box", "How maps are drawn on the minimap. Tiles with walls: every tile, with the walls (solid Tiled layers and objects) left out and outlined, so rooms show their shape. Tiles without walls: every tile of the discovered area as one plain shape. Screens: one block per Fusion window-sized part of a map, the classic room grid. 'Set minimap detail' changes it while the game runs.", "Tiles with walls", Items=["Tiles with walls", "Tiles without walls", "Screens"]),
    group("Style", "Start values; the actions of the same name in the Style submenu change them while the game runs."),
    {"Title": "Room background", "Type": "Folder", "Info": "Inside the walls: what discovered places are filled with."},
    prop("Show Tiled layers as room background", "Checkbox", "Fills rooms with the colours of the map's own tiles, over the fill colour. Ship the tileset images with the game.", False),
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


if __name__ == "__main__":   # the menu editor imports the tables above without writing anything
    main()
