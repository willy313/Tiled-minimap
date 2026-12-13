"""Proposed, simpler set of actions, conditions, expressions and properties (not built into the extension yet).
Same table format as extension/gen_ext_json.py, plus menu names (LABELS) and menu layouts (MENUS), so
tools/menu_editor/build.py can show it in the menu editor.

Words: a "map" is one Tiled map of the world (one room); the "minimap" is what this object draws. A "marker" is a picture
with a name. 'Show Tiled objects as marker' picks Tiled objects by class or name; a
Tiled object's "state" (from a Tiled property, changed by the game) can pick another picture. Fusion (Active) objects can show markers too."""
I, F, T, OBJ = "Integer", "Float", "Text", "Object"
MAP = (T, "Map name (the Tiled map's file name, with or without folder and extension)")
XY_INFO = "(inside the current map, or in the world; see the 'Fusion coordinates' property)"

ACT, CON, EXP = [], [], []
LABELS = {}   # fn -> menu name
def act(menu, fn, label, title, *params): ACT.append((menu, fn, title, params)); LABELS[fn] = label
def con(menu, fn, label, title, *params, triggered=False): CON.append((menu, fn, title, params, triggered)); LABELS[fn] = label
def exp(menu, fn, title, returns, *params): EXP.append((menu, fn, title, returns, params))

# ---------------------------------------------------------------- actions
act("World", "LoadWorld", "Load world file", "Load world file %0", (T, "Path to the Tiled .world file (map files are found next to it)"))
act("World", "SetCurrentMap", "Set current map", "Set current map to %0", (T, "Map name (only needed when the 'Current map' property is 'Set by action', or to override the frame name)"))

act("Markers", "SetMarkerImage", "Set marker image", "Set marker %0, state %1, image from %2",
    (T, "Marker name (e.g. chest)"),
    (T, "State (blank = the normal picture, used for any state without its own picture)"), (OBJ, "Active object: its current image and hot spot are copied"))
act("Markers", "SetMarkerVisibility", "Set marker visibility", "Set visibility of marker %0 to %1", (T, "Marker name"),
    (I, "0 = always, 1 = when its map is discovered, 2 = when its spot is discovered (default), 3 = always, kept at the edge of the minimap, 4 = hidden"))
act("Markers", "ShowTiledObjects", "Show Tiled objects as marker", "Show Tiled objects whose %0 is %1 as marker %2",
    (I, "Match by: 0 = class, 1 = name"), (T, "Class or name to match (e.g. chest), in every map of the world"), (T, "Marker name (its picture comes from 'Set marker image')"))
act("Markers", "SetTiledObjectState", "Set Tiled object state", "Set state of Tiled object %0 in map %2 to %1", (I, "Tiled object ID (e.g. from an alterable value, or TiledObjectAt)"),
    (T, "State (e.g. open): picks the marker picture for that state; it does not affect sight"), (T, "Map name (blank = the current map)"))
act("Markers", "SetPlayerObject", "Set player object", "Set player object to %0", (OBJ, "Active object: its position drives the reveal, every frame; shown with marker \"player\""))
act("Markers", "ShowMarkerAtObject", "Show marker at Fusion object", "Show marker %0 at %1", (T, "Marker name"), (OBJ, "Active object: one marker per instance, following it"))
act("Markers", "RemoveMarkerAtObject", "Remove marker at Fusion object", "Remove marker at %0", (OBJ, "Active object"))

act("Reveal", "RevealMap", "Reveal map", "Reveal map %0", MAP)
act("Reveal", "RevealSection", "Reveal section", "Reveal section %0", (T, "Section name (the map property set by 'section')"))
act("Reveal", "RevealAll", "Reveal whole world", "Reveal whole world")
act("Reveal", "ResetMap", "Reset discovered map", "Reset discovered map")
act("Reveal", "SetDoorOpen", "Set door open", "Set door %0 in map %2 open: %1", (I, "Tiled object ID of the door (an object with the door property)"),
    (I, "1 = open (sight passes, sight mode), 0 = closed"), (T, "Map name (blank = the current map)"))

act("Style", "SetColors", "Set colours", "Set colours for %0 places: fill %1, outline %2", (I, "0 = visited (seen by the player), 1 = known (revealed by an action)"), (I, "Fill colour"), (I, "Outline colour"))
act("Style", "SetColorsFromProperty", "Use map property for colour", "Use map property %0 as the %1 colour", (T, "Map property name in Tiled (a colour, e.g. area_color; blank = stop using it)"),
    (I, "0 = fill, 1 = outline"))
act("Style", "SetSectionColors", "Set section colours", "Set colours of section %0: fill %1, outline %2", (T, "Section name"), (I, "Fill colour"), (I, "Outline colour"))
act("Style", "SetMapColors", "Set map colours", "Set colours of map %0: fill %1, outline %2", MAP, (I, "Fill colour"), (I, "Outline colour"))
act("Style", "SetMapShape", "Set map shape", "Set map shape to %0, detail %1", (I, "0 = simple cells, 1 = collision shape"), (I, "Collision shape: tiles per dot, each way (1 = full detail)"))
act("Style", "SetFill", "Set fill and outline", "Set filled %0, outline width %1", (I, "1 = filled, 0 = outlines only"), (I, "Outline width in screen pixels (0 = no outline)"))
act("Style", "SetBackground", "Set background", "Set background colour to %0, opacity %1", (I, "Colour"), (I, "Opacity 0 to 100 (0 = no background)"))

act("View", "SetZoom", "Set zoom", "Set zoom to %0", (F, "Minimap pixels per world pixel (e.g. 0.1)"))
act("View", "ZoomBy", "Zoom by", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("View", "PanBy", "Pan by", "Pan by (%0, %1) pixels", (I, "Minimap pixels to the right"), (I, "Minimap pixels down"))
act("View", "CenterOn", "Center view on", "Center view on (%0, %1)", (I, "X " + XY_INFO), (I, "Y"))
act("View", "FollowPlayer", "Keep view centred on player", "Keep view centred on the player: %0", (I, "1 = follow the player, 0 = stop following"))
act("View", "FitWorld", "Fit whole world in view", "Fit whole world in view")
act("View", "SetMinimapSize", "Set minimap size", "Set minimap size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))

act("Save", "SaveToFile", "Save discovered map", "Save discovered map to file %0", (T, "File path; saves discovered places, open doors, which Tiled objects are shown as which marker, object states and marker visibility"))
act("Save", "LoadFromFile", "Load discovered map", "Load discovered map from file %0", (T, "File path written by 'Save discovered map'"))
act("Save", "LoadState", "Load discovered map from text", "Load discovered map from text %0", (T, "Text from the State$ expression (for games with their own save system); same contents as the file"))

# ---------------------------------------------------------------- conditions
con("", "OnError", "On error", "%o : On error", triggered=True)
con("", "IsMapVisited", "Map has been visited", "%o : Map %0 has been visited", MAP)
con("", "IsSectionRevealed", "Section is fully revealed", "%o : Section %0 is fully revealed", (T, "Section name"))
con("", "IsDiscoveredAt", "Position is discovered", "%o : Position (%0, %1) is discovered", (I, "X " + XY_INFO), (I, "Y"))

# ---------------------------------------------------------------- expressions
exp("", "CurrentMap", "CurrentMap$(", T)
exp("", "ExploredPercent", "ExploredPercent(", F)
exp("", "Zoom", "Zoom(", F)
exp("", "State", "State$(", T)
exp("Markers", "TiledObjectAt", "TiledObjectAt(", I, (I, "X in the current map"), (I, "Y in the current map"))
exp("Markers", "TiledObjectState", "TiledObjectState$(", T, (I, "Tiled object ID"), (T, "Map name (blank = the current map)"))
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
            "(Marker pictures)", "SetMarkerImage", "SetMarkerVisibility", "---",
            "(Tiled objects)", "ShowTiledObjects", "SetTiledObjectState", "---",
            "(Fusion objects)", "SetPlayerObject", "ShowMarkerAtObject", "RemoveMarkerAtObject"]},
        {"sub": "Reveal", "items": ["RevealMap", "RevealSection", "RevealAll", "---", "ResetMap", "---", "SetDoorOpen"]},
        {"sub": "Style", "items": [
            "(Colours)", "SetColors", "SetColorsFromProperty", "SetSectionColors", "SetMapColors", "---",
            "(Shape)", "SetMapShape", "SetFill", "---", "SetBackground"]},
        {"sub": "View", "items": ["SetZoom", "ZoomBy", "PanBy", "---", "CenterOn", "FollowPlayer", "FitWorld", "---", "SetMinimapSize"]},
        {"sub": "Save", "items": ["SaveToFile", "LoadFromFile", "---", "LoadState"]},
    ],
    "conditions": ["OnError", "---", "IsMapVisited", "IsSectionRevealed", "IsDiscoveredAt"],
    "expressions": ["CurrentMap", "ExploredPercent", "Zoom", "---", "State", "---",
                    {"sub": "Markers", "items": ["(Tiled objects)", "TiledObjectAt", "TiledObjectState"]},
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
    prop("Current map", "Combo Box", "Frame name: the Tiled map with the same name as the Fusion frame (frame \"map1\" = map1.tmx). Set by action: use 'Set current map'. Not used with world coordinates."),
    prop("Keep between frames", "Checkbox", "On (default): the world, marker pictures, discovered map and object states stay in memory when the frame changes, as long as the next frame's minimap uses the same world file. Off: every frame starts fresh."),
    prop("Reveal mode", "Combo Box", "As visited: everything inside the Fusion window appears. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything."),
    group("Look", "Start values; the Style actions change them while the game runs. Colours: a map's own colour (Set map colours, or its map property) wins over its section's, which wins over these. Known places use a dimmed version."),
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
    prop("Secret map property", "Editbox String", "Map property (bool): the map is not drawn until revealed by an action."),
    prop("State property", "Editbox String", "Object property (string): the object's starting state (e.g. open), which picks its marker picture. Only affects markers, not sight."),
    prop("Door property", "Editbox String", "Object property (bool): the object stops sight in sight mode while closed; open it with 'Set door open'. Only affects sight, not markers."),
]
