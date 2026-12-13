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
act("World", "SetFusionCoordinates", "Set Fusion coordinates", "Set Fusion coordinates to %0", (I, "0 = local to the current map, 1 = world (overrides the property)"))
act("World", "SetCurrentMap", "Set current map", "Set current map to %0", (T, "Map name (overrides the 'Current map' property, e.g. when frame names differ from map names)"))
act("World", "SetKeepBetweenFrames", "Set keep between frames", "Set keep between frames to %0", (I, "1 = keep the minimap's data when the frame changes, 0 = start fresh (overrides the property)"))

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
act("Reveal", "SetRevealMode", "Set reveal mode", "Set reveal mode to %0", (I, "0 = as visited, 1 = sight, 2 = by action only (overrides the property)"))
act("Reveal", "SetTiledObjectSolid", "Set Tiled object solid", "Set Tiled object %0 in map %2 solid: %1", (I, "Tiled object ID (an object marked with the solid object property, e.g. a door)"),
    (I, "1 = solid (blocks sight, drawn as wall), 0 = open (sight passes, drawn as open space)"), (T, "Map name (blank = the current map)"))

act("Style", "SetShowWalls", "Set show walls", "Set show walls to %0", (I, "1 = draw walls (collision layers and solid objects), 0 = plain blocks (overrides the property)"))
act("Style", "SetBlockSize", "Set block size", "Set block size to %0 tiles", (I, "Block size in tiles, each way (1 = full detail, 0 = the Fusion window size) (overrides the property)"))
act("Style", "SetColors", "Set colours", "Set colours of %0 %1: fill %2, outline %3", (I, "Where: 0 = everywhere (overrides the Fill and Outline colour properties), 1 = section, 2 = map"),
    (T, "Section or map name (ignored for everywhere)"), (I, "Fill colour (-1 = no fill)"), (I, "Outline colour (-1 = no outline)"))
act("Style", "SetOutlineWidth", "Set outline width", "Set outline width to %0", (I, "Outline width in screen pixels (overrides the property)"))
act("Style", "SetKnownOpacity", "Set known opacity", "Set known opacity to %0", (I, "Opacity 0 to 100 of places revealed by an action but not seen yet (overrides the property)"))
act("Style", "SetBackground", "Set background", "Set background colour to %0, opacity %1", (I, "Background colour (overrides the property)"), (I, "Background opacity 0 to 100 (0 = no background)"))

act("Tiled properties", "SetCollisionLayers", "Set collision layers", "Set collision layers to %0", (T, "Tile layer names, separated by commas (overrides the property)"))
act("Tiled properties", "SetSolidObjectProperty", "Set solid object property", "Set solid object property to %0", (T, "Object property name (bool) (overrides the property)"))
act("Tiled properties", "SetSectionProperty", "Set section property", "Set section property to %0", (T, "Map property name (string) (overrides the property)"))
act("Tiled properties", "SetFillColourProperty", "Set fill colour property", "Set fill colour property to %0", (T, "Map property name (colour) (overrides the property)"))
act("Tiled properties", "SetOutlineColourProperty", "Set outline colour property", "Set outline colour property to %0", (T, "Map property name (colour) (overrides the property)"))
act("Tiled properties", "SetStateProperty", "Set state property", "Set state property to %0", (T, "Object property name (string) (overrides the property)"))

act("View", "SetZoom", "Set zoom", "Set zoom to %0", (F, "Minimap pixels per world pixel (e.g. 0.1)"))
act("View", "ZoomBy", "Zoom by", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("View", "PanBy", "Pan by", "Pan by (%0, %1) pixels", (I, "Minimap pixels to the right"), (I, "Minimap pixels down"))
act("View", "CenterOn", "Center view on", "Center view on (%0, %1)", (I, "X " + XY_INFO), (I, "Y"))
act("View", "FollowPlayer", "Keep view centred on player", "Keep view centred on the player: %0", (I, "1 = follow the player, 0 = stop following"))
act("View", "FitWorld", "Fit whole world in view", "Fit whole world in view")
act("View", "SetMinimapSize", "Set minimap size", "Set minimap size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))

act("Save", "SaveToFile", "Save discovered map", "Save discovered map to file %0", (T, "File path; saves discovered places, solid objects switched on or off, which Tiled objects are shown as which marker, object states and marker visibility"))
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
        {"sub": "World", "items": ["LoadWorld", "---", "SetFusionCoordinates", "SetCurrentMap", "SetKeepBetweenFrames"]},
        {"sub": "Markers", "items": [
            "(Marker pictures)", "SetMarkerImage", "SetMarkerVisibility", "---",
            "(Tiled objects)", "ShowTiledObjects", "SetTiledObjectState", "---",
            "(Fusion objects)", "SetPlayerObject", "ShowMarkerAtObject", "RemoveMarkerAtObject"]},
        {"sub": "Reveal", "items": ["RevealMap", "RevealSection", "RevealAll", "---", "ResetMap", "---", "SetRevealMode", "SetTiledObjectSolid"]},
        {"sub": "Style", "items": ["SetShowWalls", "SetBlockSize", "---", "SetColors", "SetOutlineWidth", "SetKnownOpacity", "---", "SetBackground"]},
        {"sub": "Tiled properties", "items": ["SetCollisionLayers", "SetSolidObjectProperty", "---", "SetSectionProperty", "SetFillColourProperty", "SetOutlineColourProperty", "---", "SetStateProperty"]},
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
    group("World", "Everything here can also be changed while the game runs, with the action of the same name in the World submenu (it overrides the property)."),
    prop("World file", "Editbox String", "Tiled .world file to load when the object is created. Leave blank to load it later with the 'Load world file' action."),
    prop("Fusion coordinates", "Combo Box", "Local to the current map: one Tiled map per Fusion frame, positions start at 0,0 of the map (use 'Set current map'). World: the whole world in one frame, at the .world positions."),
    prop("Current map", "Combo Box", "Frame name: the Tiled map with the same name as the Fusion frame (frame \"map1\" = map1.tmx). Set by action: use 'Set current map'. Not used with world coordinates."),
    prop("Keep between frames", "Checkbox", "On (default): the world, marker pictures, discovered map and object states stay in memory when the frame changes, as long as the next frame's minimap uses the same world file. Off: every frame starts fresh."),
    group("Reveal", "Change while the game runs with 'Set reveal mode'."),
    prop("Reveal mode", "Combo Box", "As visited: everything inside the Fusion window appears. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything."),
    group("Style", "Start values; the actions of the same name in the Style submenu change them while the game runs."),
    prop("Show walls", "Checkbox", "On: walls (collision layers and solid objects) are drawn, so rooms show their shape. Off: discovered areas are drawn as plain blocks."),
    prop("Block size (tiles)", "Editbox Number", "Size of one block of the minimap, in tiles each way. 1 = full detail; 0 = the Fusion window size (screen-sized blocks)."),
    prop("Fill colour", "Color", "Fill of discovered places, unless a section or map has its own (Set colours, or the fill colour property)."),
    prop("Outline colour", "Color", "Outline of discovered places, unless a section or map has its own."),
    prop("Outline width", "Editbox Number", "Outline width in screen pixels (0 = no outline)."),
    prop("Known opacity (%)", "Editbox Number", "Places revealed by an action but not seen yet use the same colours at this opacity (100 = no difference)."),
    prop("Background colour", "Color", "Drawn behind the minimap."),
    prop("Background opacity (%)", "Editbox Number", "0 = no background, 100 = solid."),
    group("Tiled properties", "Names in your Tiled project. Matched ignoring letter case; blank switches the feature off. The actions of the same name in the Tiled properties submenu change them while the game runs."),
    prop("Collision layers", "Editbox String", "Tile layer names, separated by commas: their non-empty tiles are walls that never change."),
    prop("Solid object property", "Editbox String", "Object property (bool): objects where it is true are walls. Use objects for walls that can change, like doors ('Set Tiled object solid'); static walls can stay in the collision layers."),
    prop("Section property", "Editbox String", "Map property (string) grouping maps, for 'Reveal section' and its condition."),
    prop("Fill colour property", "Editbox String", "Map property (colour): that map's fill colour on the minimap."),
    prop("Outline colour property", "Editbox String", "Map property (colour): that map's outline colour on the minimap."),
    prop("State property", "Editbox String", "Object property (string): the object's starting state (e.g. open), which picks its marker picture. Only affects markers, not walls or sight."),
]
