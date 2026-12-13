"""Proposed, simpler set of actions, conditions, expressions and properties (not built into the extension yet).
Same table format as extension/gen_ext_json.py, so tools/menu_editor/build.py can show it in the menu editor."""
I, F, T, OBJ = "Integer", "Float", "Text", "Object"
ROOM = (T, "Room name (the map's file name, with or without folder and extension)")
NAME = (T, "Marker name (e.g. player)")

ACT, CON, EXP = [], [], []
def act(menu, fn, title, *params): ACT.append((menu, fn, title, params))
def con(menu, fn, title, *params, triggered=False): CON.append((menu, fn, title, params, triggered))
def exp(menu, fn, title, returns, *params): EXP.append((menu, fn, title, returns, params))

# ---------------------------------------------------------------- actions
act("World", "LoadWorld", "Load world file %0", (T, "Path to the Tiled .world file (map files are found next to it)"))
act("World", "SetCurrentRoom", "Set current room to %0", ROOM)
act("Player", "SetMarkerPosition", "Set marker %0 position to (%1, %2)", NAME, (I, "X (in the current room, or in the world; see the 'Fusion coordinates' property)"), (I, "Y"))
act("Player", "SetMarkerVisibility", "Set marker %0 visibility to %1", NAME, (I, "0 = always, 1 = only where discovered, 2 = always and kept inside the map, 3 = hidden"))
act("Player", "RemoveMarker", "Remove marker %0", NAME)
act("Icons", "SetIconImage", "Set icon image of type %0 from %1", (T, "Icon type (e.g. door_locked, player)"), (OBJ, "Active object: its current image is copied"))
act("Icons", "AddIcon", "Add icon %0 of type %1 at (%2, %3)", (T, "Icon ID (to remove it later)"), (T, "Icon type"), (I, "X (same coordinates as the markers)"), (I, "Y"))
act("Icons", "RemoveIcon", "Remove icon %0", (T, "Icon ID"))
act("Reveal", "RevealRoom", "Reveal room %0", ROOM)
act("Reveal", "RevealSection", "Reveal section %0", (T, "Section name (the map property set by 'section')"))
act("Reveal", "RevealAll", "Reveal whole world")
act("Reveal", "ResetMap", "Reset discovered map")
act("Reveal", "SetDoorOpen", "Set door %1 in room %0 open: %2", ROOM, (I, "Tiled object ID of the door"), (I, "1 = open (sight passes), 0 = closed"))
act("View", "SetZoom", "Set zoom to %0", (F, "Map pixels per world pixel (e.g. 0.1)"))
act("View", "ZoomBy", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("View", "PanBy", "Pan by (%0, %1) pixels", (I, "Map pixels to the right"), (I, "Map pixels down"))
act("View", "CenterOn", "Center view on (%0, %1)", (I, "X (same coordinates as the markers)"), (I, "Y"))
act("View", "FollowMarker", "Keep view centred on marker %0", (T, "Marker name (blank = stop following)"))
act("View", "FitWorld", "Fit whole world in view")
act("View", "SetMapSize", "Set map size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))
act("Save", "LoadState", "Load discovered map from %0", (T, "Text from the State$ expression"))

# ---------------------------------------------------------------- conditions
con("", "OnError", "%o : On error", triggered=True)
con("", "IsRoomVisited", "%o : Room %0 has been visited", ROOM)
con("", "IsSectionRevealed", "%o : Section %0 is fully revealed", (T, "Section name"))

# ---------------------------------------------------------------- expressions
exp("", "CurrentRoom", "CurrentRoom$(", T)
exp("", "ExploredPercent", "ExploredPercent(", F)
exp("", "Zoom", "Zoom(", F)
exp("", "State", "State$(", T)
exp("Positions", "MapX", "MapX(", I, (I, "X (same coordinates as the markers)"))
exp("Positions", "MapY", "MapY(", I, (I, "Y (same coordinates as the markers)"))
exp("Positions", "FrameXFromMap", "FrameXFromMap(", I, (I, "Frame X on the map"))
exp("Positions", "FrameYFromMap", "FrameYFromMap(", I, (I, "Frame Y on the map"))
exp("Positions", "RoomAtMap", "RoomAtMap$(", T, (I, "Frame X on the map"), (I, "Frame Y on the map"))
exp("Debug", "Error", "Error$(", T)
exp("Debug", "DebugInfo", "DebugInfo$(", T)

# ---------------------------------------------------------------- properties (editor property types as in DarkExt.json)
def group(title, info=""): return {"Title": title, "Type": "Group", "Info": info}
def prop(title, kind, info): return {"Title": title, "Type": kind, "Info": info}

PROPS = [
    group("Start-up"),
    prop("World file", "Editbox String", "Tiled .world file to load when the object is created. Leave blank to load it later with the 'Load world file' action."),
    prop("Fusion coordinates", "Combo Box", "Local to the current room: one Tiled map per Fusion frame, positions start at 0,0 of the room (use 'Set current room'). World: the whole world in one frame, at the .world positions."),
    prop("Reveal mode", "Combo Box", "As visited: everything inside the Fusion window appears. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything."),
    group("Look"),
    prop("Map shape", "Combo Box", "Simple cells: each room is drawn as blocks of the cell size. Collision shape: rooms are drawn from their walls."),
    prop("Shape detail (tiles per dot)", "Editbox Number", "Collision shape only: how many tiles, each way, make one dot of the map (1 = full detail)."),
    prop("Cell width", "Editbox Number", "Simple cells only: cell width in pixels (0 = Fusion window width)."),
    prop("Cell height", "Editbox Number", "Simple cells only: cell height in pixels (0 = Fusion window height)."),
    prop("Filled", "Checkbox", "Fill the discovered areas; otherwise only their outlines are drawn."),
    prop("Outline width", "Editbox Number", "Outline width in screen pixels (0 = no outline)."),
    prop("Visited fill colour", "Color", "Fill of places the player has seen."),
    prop("Visited outline colour", "Color", "Outline of places the player has seen."),
    prop("Known fill colour", "Color", "Fill of places revealed by an action but not seen yet."),
    prop("Known outline colour", "Color", "Outline of places revealed by an action but not seen yet."),
    prop("Background colour", "Color", "Drawn behind the map."),
    prop("Background opacity (%)", "Editbox Number", "0 = no background, 100 = solid."),
    group("Tiled names", "Names in your Tiled project. Matched ignoring letter case; blank switches the feature off."),
    prop("Collision layers", "Editbox String", "Tile layer names, separated by commas: their non-empty tiles are walls."),
    prop("Solid object property", "Editbox String", "Bool object property: objects where it is true are walls."),
    prop("Section property", "Editbox String", "Map property (string) grouping rooms, for 'Reveal section' and its condition."),
    prop("Map colour property", "Editbox String", "Map property (colour): fill colour of that room."),
    prop("Outline colour property", "Editbox String", "Map property (colour): outline colour of that room."),
    prop("Secret room property", "Editbox String", "Map property (bool): the room is not drawn until revealed by an action."),
    prop("Door property", "Editbox String", "Object property (bool): the object stops sight while closed ('Set door open')."),
    prop("Icon property", "Editbox String", "Object property (string): draws that icon type at the object."),
    prop("Icon always visible property", "Editbox String", "Object property (bool): draw the icon even where nothing is discovered."),
]
