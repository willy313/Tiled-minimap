"""Proposed, simpler set of actions, conditions, expressions and properties (not built into the extension yet).
Same table format as extension/gen_ext_json.py, plus menu names (LABELS) and menu layouts (MENUS), so
tools/menu_editor/build.py can show it in the menu editor.

Words: a "map" is one Tiled map of the world (one room); the "minimap" is what this object draws. A "marker type" is a
named picture with a visibility rule; markers are the places where a type is drawn (from Active objects, Tiled objects,
or the player)."""
I, F, T, OBJ = "Integer", "Float", "Text", "Object"
MAP = (T, "Map name (the Tiled map's file name, with or without folder and extension)")
TYPE = (T, "Marker type name (e.g. chest)")
OBJECT = (OBJ, "Active object")
XY_INFO = "(inside the current map, or in the world; see the 'Fusion coordinates' property)"

ACT, CON, EXP = [], [], []
LABELS = {}   # fn -> menu name
def act(menu, fn, label, title, *params): ACT.append((menu, fn, title, params)); LABELS[fn] = label
def con(menu, fn, label, title, *params, triggered=False): CON.append((menu, fn, title, params, triggered)); LABELS[fn] = label
def exp(menu, fn, title, returns, *params): EXP.append((menu, fn, title, returns, params))

# ---------------------------------------------------------------- actions
act("World", "LoadWorld", "Load world file...", "Load world file %0", (T, "Path to the Tiled .world file (map files are found next to it)"))
act("World", "SetCurrentMap", "Set current map...", "Set current map to %0", MAP)

act("Marker types", "AddMarkerType", "Add marker type...", "Add marker type %0 with image from %1", TYPE, (OBJ, "Active object: its current image and hot spot are copied"))
act("Marker types", "SetMarkerTypeVisibility", "Set marker type visibility...", "Set visibility of marker type %0 to %1", TYPE,
    (I, "0 = always, 1 = only where discovered, 2 = always and kept at the edge of the minimap, 3 = hidden"))
act("Marker types", "RemoveMarkerType", "Remove marker type...", "Remove marker type %0 and all its markers", TYPE)

act("Player", "SetPlayerObject", "Set player object...", "Set player object to %0, marker type %1", (OBJ, "Active object: its position drives the reveal, every frame"),
    (T, "Marker type for the player (blank = use the object's own image)"))
act("Player", "SetPlayerPosition", "Set player position...", "Set player position to (%0, %1)", (I, "X " + XY_INFO), (I, "Y"))

act("Active objects", "AddMarkerAtObject", "Add marker at object...", "Add marker of type %0 at %1", TYPE,
    (OBJ, "Active object: one marker per instance; it follows the object and stays at its last place when the object is gone"))
act("Active objects", "RemoveMarkerAtObject", "Remove marker at object...", "Remove marker at %0", (OBJ, "Active object"))

act("Tiled objects", "ShowTiledObjects", "Show Tiled objects as markers...", "Show Tiled objects whose %0 is %1 as marker type %2",
    (I, "Match by: 0 = ID, 1 = name, 2 = class, 3 = property (the value is the property's name; true or non-empty matches)"),
    (T, "Value to match"), TYPE)
act("Tiled objects", "RemoveTiledObjectMarker", "Remove marker of Tiled object...", "Remove marker of Tiled object %1 in map %0", MAP, (I, "Tiled object ID"))

act("Reveal", "RevealMap", "Reveal map...", "Reveal map %0", MAP)
act("Reveal", "RevealSection", "Reveal section...", "Reveal section %0", (T, "Section name (the map property set by 'section')"))
act("Reveal", "RevealAll", "Reveal whole world", "Reveal whole world")
act("Reveal", "ResetMap", "Reset discovered map", "Reset discovered map")
act("Reveal", "SetDoorOpen", "Set door open...", "Set door %1 in map %0 open: %2", MAP, (I, "Tiled object ID of the door"), (I, "1 = open (sight passes), 0 = closed"))

act("View", "SetZoom", "Set zoom...", "Set zoom to %0", (F, "Minimap pixels per world pixel (e.g. 0.1)"))
act("View", "ZoomBy", "Zoom by...", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("View", "PanBy", "Pan by...", "Pan by (%0, %1) pixels", (I, "Minimap pixels to the right"), (I, "Minimap pixels down"))
act("View", "CenterOn", "Center view on...", "Center view on (%0, %1)", (I, "X " + XY_INFO), (I, "Y"))
act("View", "FollowPlayer", "Keep view centred on player...", "Keep view centred on the player: %0", (I, "1 = follow the player, 0 = stop following"))
act("View", "FitWorld", "Fit whole world in view", "Fit whole world in view")
act("View", "SetMinimapSize", "Set minimap size...", "Set minimap size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))

act("Save", "LoadState", "Load discovered map...", "Load discovered map from %0", (T, "Text from the State$ expression (discovered places and markers)"))

# ---------------------------------------------------------------- conditions
con("", "OnError", "On error", "%o : On error", triggered=True)
con("", "IsMapVisited", "Map has been visited...", "%o : Map %0 has been visited", MAP)
con("", "IsSectionRevealed", "Section is fully revealed...", "%o : Section %0 is fully revealed", (T, "Section name"))
con("", "IsDiscoveredAt", "Position is discovered...", "%o : Position (%0, %1) is discovered", (I, "X " + XY_INFO), (I, "Y"))

# ---------------------------------------------------------------- expressions
exp("", "CurrentMap", "CurrentMap$(", T)
exp("", "ExploredPercent", "ExploredPercent(", F)
exp("", "Zoom", "Zoom(", F)
exp("", "State", "State$(", T)
exp("Positions", "MinimapX", "MinimapX(", I, (I, "X " + XY_INFO))
exp("Positions", "MinimapY", "MinimapY(", I, (I, "Y " + XY_INFO))
exp("Positions", "XFromMinimap", "XFromMinimap(", I, (I, "Frame X on the minimap"))
exp("Positions", "YFromMinimap", "YFromMinimap(", I, (I, "Frame Y on the minimap"))
exp("Positions", "MapAtMinimap", "MapAtMinimap$(", T, (I, "Frame X on the minimap"), (I, "Frame Y on the minimap"))
exp("Debug", "Error", "Error$(", T)
exp("Debug", "DebugInfo", "DebugInfo$(", T)

# ---------------------------------------------------------------- menu layouts (editor format: fn, "---", "(heading)", {"sub", "items"})
MENUS = {
    "actions": [
        {"sub": "World", "items": ["LoadWorld", "SetCurrentMap"]},
        {"sub": "Markers", "items": [
            "(Marker types)", "AddMarkerType", "SetMarkerTypeVisibility", "RemoveMarkerType", "---",
            "(Player)", "SetPlayerObject", "SetPlayerPosition", "---",
            {"sub": "Active objects", "items": ["AddMarkerAtObject", "RemoveMarkerAtObject"]},
            {"sub": "Tiled objects", "items": ["ShowTiledObjects", "RemoveTiledObjectMarker"]}]},
        {"sub": "Reveal", "items": ["RevealMap", "RevealSection", "RevealAll", "---", "ResetMap", "---", "SetDoorOpen"]},
        {"sub": "View", "items": ["SetZoom", "ZoomBy", "PanBy", "---", "CenterOn", "FollowPlayer", "FitWorld", "---", "SetMinimapSize"]},
        {"sub": "Save", "items": ["LoadState"]},
    ],
    "conditions": ["OnError", "---", "IsMapVisited", "IsSectionRevealed", "IsDiscoveredAt"],
    "expressions": ["CurrentMap", "ExploredPercent", "Zoom", "---", "State", "---",
                    {"sub": "Positions", "items": ["MinimapX", "MinimapY", "---", "XFromMinimap", "YFromMinimap", "MapAtMinimap"]},
                    {"sub": "Debug", "items": ["Error", "DebugInfo"]}],
}

# ---------------------------------------------------------------- properties (editor property types as in DarkExt.json)
def group(title, info=""): return {"Title": title, "Type": "Group", "Info": info}
def prop(title, kind, info): return {"Title": title, "Type": kind, "Info": info}

PROPS = [
    group("Start-up"),
    prop("World file", "Editbox String", "Tiled .world file to load when the object is created. Leave blank to load it later with the 'Load world file' action."),
    prop("Fusion coordinates", "Combo Box", "Local to the current map: one Tiled map per Fusion frame, positions start at 0,0 of the map (use 'Set current map'). World: the whole world in one frame, at the .world positions."),
    prop("Reveal mode", "Combo Box", "As visited: everything inside the Fusion window appears. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything."),
    group("Look"),
    prop("Map shape", "Combo Box", "Simple cells: each map is drawn as blocks of the cell size. Collision shape: maps are drawn from their walls."),
    prop("Shape detail (tiles per dot)", "Editbox Number", "Collision shape only: how many tiles, each way, make one dot of the minimap (1 = full detail)."),
    prop("Cell width", "Editbox Number", "Simple cells only: cell width in pixels (0 = Fusion window width)."),
    prop("Cell height", "Editbox Number", "Simple cells only: cell height in pixels (0 = Fusion window height)."),
    prop("Filled", "Checkbox", "Fill the discovered areas; otherwise only their outlines are drawn."),
    prop("Outline width", "Editbox Number", "Outline width in screen pixels (0 = no outline)."),
    prop("Visited fill colour", "Color", "Fill of places the player has seen."),
    prop("Visited outline colour", "Color", "Outline of places the player has seen."),
    prop("Known fill colour", "Color", "Fill of places revealed by an action but not seen yet."),
    prop("Known outline colour", "Color", "Outline of places revealed by an action but not seen yet."),
    prop("Background colour", "Color", "Drawn behind the minimap."),
    prop("Background opacity (%)", "Editbox Number", "0 = no background, 100 = solid."),
    group("Tiled names", "Names in your Tiled project. Matched ignoring letter case; blank switches the feature off."),
    prop("Collision layers", "Editbox String", "Tile layer names, separated by commas: their non-empty tiles are walls."),
    prop("Solid object property", "Editbox String", "Bool object property: objects where it is true are walls."),
    prop("Section property", "Editbox String", "Map property (string) grouping maps, for 'Reveal section' and its condition."),
    prop("Map colour property", "Editbox String", "Map property (colour): fill colour of that map on the minimap."),
    prop("Outline colour property", "Editbox String", "Map property (colour): outline colour of that map on the minimap."),
    prop("Secret map property", "Editbox String", "Map property (bool): the map is not drawn until revealed by an action."),
    prop("Door property", "Editbox String", "Object property (bool): the object stops sight while closed ('Set door open')."),
]
