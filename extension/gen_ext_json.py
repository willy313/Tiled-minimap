#!/usr/bin/env python3
"""Generates DarkExt.json, LinkIds.hpp and the Link... lines in Extension.cpp from the tables below, so ids, titles,
menus and C++ links stay in step. Run from anywhere:  python3 extension/gen_ext_json.py

Rules once released: never renumber (only append to the end of a list), never change the identifier, never add
or rename editor properties (objects already placed in frames would break)."""
import json, os, re

I, F, T, OBJ = "Integer", "Float", "Text", "Object"
ROOM = (T, "Room name (the map's file name, with or without folder and extension)")
NAME = (T, "Marker name (e.g. player)")
COLOR = (I, "Colour")
STATE = (I, "State: 0 = known (revealed by an action), 1 = visited")

ACT, CON, EXP = [], [], []
def act(menu, fn, title, *params): ACT.append((menu, fn, title, params))
def con(menu, fn, title, *params, triggered=False): CON.append((menu, fn, title, params, triggered))
def exp(menu, fn, title, returns, *params): EXP.append((menu, fn, title, returns, params))

# ---------------------------------------------------------------- actions (ids = order; append only)
act("World", "LoadWorld", "Load world file %0", (T, "Path to the Tiled .world file (map files are found next to it)"))
act("World", "ResetMap", "Reset discovered map")
act("World", "UnloadWorld", "Unload world")
act("Tiled names", "SetPropertyName", "Set Tiled property name for %0 to %1",
    (I, "Role: 0 = section, 1 = map colour, 2 = outline colour, 3 = secret room, 4 = blocker, 5 = icon, 6 = icon always visible, 7 = solid object"),
    (T, "Property name in your Tiled project (blank = don't use this feature)"))
act("Tiled names", "SetCollisionLayers", "Set collision tile layers to %0", (T, "Tile layer names, separated by commas (non-empty tiles are solid)"))
act("Reveal", "SetRevealMode", "Set reveal mode to %0", (I, "0 = as visited (everything in the visible area), 1 = sight (what the player can see), 2 = by action only"))
act("Reveal", "SetCellSize", "Set cell size to %0 x %1", (I, "Cell width in pixels for the simple cells shape (0 = Fusion window width)"), (I, "Cell height in pixels for the simple cells shape (0 = Fusion window height)"))
act("Reveal", "RevealRoom", "Reveal room %0", ROOM)
act("Reveal", "RevealSection", "Reveal section %0", (T, "Section name (the map property set by 'section')"))
act("Reveal", "RevealAll", "Reveal whole world")
act("Reveal", "SetBlockerOpen", "Set blocker %1 in room %0 open: %2", ROOM, (I, "Tiled object ID of the blocker"), (I, "1 = open (sight passes), 0 = closed"))
act("Reveal", "SetCoordinateMode", "Set Fusion coordinates to %0", (I, "0 = local to the current room (one Tiled map per frame), 1 = world coordinates"))
act("Reveal", "SetVisibleArea", "Set visible area to (%0, %1) size %2 x %3", (I, "World X"), (I, "World Y"), (I, "Width"), (I, "Height"))
act("Reveal", "UseFusionCamera", "Use the Fusion window as the visible area")
act("Markers", "SetMarkerRoomPosition", "Set marker %0 position to (%2, %3) in room %1", NAME, ROOM, (I, "X inside the room"), (I, "Y inside the room"))
act("Markers", "SetMarkerWorldPosition", "Set marker %0 position to world (%1, %2)", NAME, (I, "World X"), (I, "World Y"))
act("Markers", "SetMarkerIcon", "Set marker %0 icon to %1", NAME, (T, "Icon type (see 'Set icon image')"))
act("Markers", "SetMarkerVisibility", "Set marker %0 visibility to %1", NAME, (I, "0 = always, 1 = only where discovered, 2 = always and kept inside the map, 3 = hidden"))
act("Markers", "RemoveMarker", "Remove marker %0", NAME)
act("Icons", "SetIconImage", "Set icon image of type %0 from %1", (T, "Icon type (e.g. door_locked, player)"), (OBJ, "Active object: its current image is copied"))
act("Icons", "AddIconWorld", "Add icon %0 of type %1 at world (%2, %3), always visible: %4", (T, "Icon ID (to remove it later)"), (T, "Icon type"), (I, "World X"), (I, "World Y"), (I, "1 = always visible, 0 = only where discovered"))
act("Icons", "AddIconRoom", "Add icon %0 of type %1 at (%3, %4) in room %2, always visible: %5", (T, "Icon ID (to remove it later)"), (T, "Icon type"), ROOM, (I, "X inside the room"), (I, "Y inside the room"), (I, "1 = always visible, 0 = only where discovered"))
act("Icons", "RemoveIcon", "Remove icon %0", (T, "Icon ID"))
act("Icons", "SetObjectIconType", "Set icon of Tiled object %1 in room %0 to %2", ROOM, (I, "Tiled object ID"), (T, "Icon type (blank = hide the icon)"))
act("Style", "SetMapShape", "Set map shape to %0", (I, "0 = simple cells, 1 = collision shape"))
act("Style", "SetShapeResolution", "Set shape resolution to %0 tiles per dot", (I, "Tiles per map dot, each way (1 = full detail)"))
act("Style", "SetFillMode", "Set fill mode to %0", (I, "0 = outlines only, 1 = filled"))
act("Style", "SetOutlineWidth", "Set outline width to %0", (I, "Outline width in screen pixels"))
act("Style", "SetColors", "Set %0 colours for state %1: fill %2, outline %3", (I, "0 = simple cells, 1 = collision shape"), STATE, (I, "Fill colour"), (I, "Outline colour"))
act("Style", "SetSectionColors", "Set section %0 colours for state %1: fill %2, outline %3", (T, "Section name"), STATE, (I, "Fill colour"), (I, "Outline colour"))
act("Style", "SetBackground", "Set background colour to %0, opacity %1", COLOR, (I, "Opacity 0 to 100 (0 = no background)"))
act("View", "SetZoom", "Set zoom to %0", (F, "Map pixels per world pixel (e.g. 0.1)"))
act("View", "ZoomBy", "Zoom by %0", (F, "Factor (2 = twice as big, 0.5 = half)"))
act("View", "PanBy", "Pan by (%0, %1) pixels", (I, "Map pixels to the right"), (I, "Map pixels down"))
act("View", "CenterOnWorld", "Center view on world (%0, %1)", (I, "World X"), (I, "World Y"))
act("View", "CenterOnMarker", "Center view on marker %0", NAME)
act("View", "FollowMarker", "Keep view centred on marker %0", (T, "Marker name (blank = stop following)"))
act("View", "FitWorld", "Fit whole world in view")
act("View", "SetMapSize", "Set map size to %0 x %1", (I, "Width in pixels"), (I, "Height in pixels"))
act("Save", "LoadState", "Load discovered map from %0", (T, "Text from the State$ expression"))

# ---------------------------------------------------------------- conditions
con("World", "IsWorldLoaded", "%o : World is loaded")
con("World", "OnError", "%o : On error", triggered=True)
con("Reveal", "IsRoomVisited", "%o : Room %0 has been visited", ROOM)
con("Reveal", "IsRoomKnown", "%o : Room %0 is on the map (visited or revealed)", ROOM)
con("Reveal", "IsCellVisited", "%o : Cell (%1, %2) of room %0 has been visited", ROOM, (I, "Cell column (from 0)"), (I, "Cell row (from 0)"))
con("Reveal", "IsSectionRevealed", "%o : Section %0 is fully revealed", (T, "Section name"))

# ---------------------------------------------------------------- expressions
exp("World", "RoomCount", "RoomCount(", I)
exp("World", "RoomName", "RoomName$(", T, (I, "Room index (from 0)"))
exp("World", "CurrentRoom", "CurrentRoom$(", T)
exp("World", "RoomAtWorld", "RoomAtWorld$(", T, (I, "World X"), (I, "World Y"))
exp("Explored", "VisitedTiles", "VisitedTiles(", I)
exp("Explored", "TotalTiles", "TotalWalkableTiles(", I)
exp("Explored", "ExploredPercent", "ExploredPercent(", F)
exp("View", "Zoom", "Zoom(", F)
exp("View", "ViewCenterX", "ViewCenterX(", I)
exp("View", "ViewCenterY", "ViewCenterY(", I)
exp("Save", "State", "State$(", T)
exp("Positions", "MapXFromRoom", "MapXFromRoom(", I, ROOM, (I, "X inside the room"))
exp("Positions", "MapYFromRoom", "MapYFromRoom(", I, ROOM, (I, "Y inside the room"))
exp("Positions", "MapXFromWorld", "MapXFromWorld(", I, (I, "World X"))
exp("Positions", "MapYFromWorld", "MapYFromWorld(", I, (I, "World Y"))
exp("Positions", "WorldXFromMap", "WorldXFromMap(", I, (I, "Frame X on the map"))
exp("Positions", "WorldYFromMap", "WorldYFromMap(", I, (I, "Frame Y on the map"))
exp("Positions", "RoomAtMap", "RoomAtMap$(", T, (I, "Frame X on the map"), (I, "Frame Y on the map"))
exp("World", "RoomX", "RoomWorldX(", I, ROOM)
exp("World", "RoomY", "RoomWorldY(", I, ROOM)
exp("World", "RoomWidth", "RoomPixelWidth(", I, ROOM)
exp("World", "RoomHeight", "RoomPixelHeight(", I, ROOM)
exp("World", "RoomSection", "RoomSection$(", T, ROOM)
exp("Markers", "MarkerX", "MarkerWorldX(", I, NAME)
exp("Markers", "MarkerY", "MarkerWorldY(", I, NAME)
exp("Debug", "Error", "Error$(", T)
exp("Debug", "DebugInfo", "DebugInfo$(", T)

# ---------------------------------------------------------------- menus: grouped by the first field
def menu(items):
    root, subs = [], {}
    for menu_name, entry in items:
        if not menu_name:
            root.append(entry)
            continue
        if menu_name not in subs:
            subs[menu_name] = [menu_name]
            root.append(subs[menu_name])
        subs[menu_name].append(entry)
    return root

def label(title):   # menu text: the title with "..." where the parameters go
    return re.sub(r"%\d", "...", title.replace("%o : ", ""))

ACTION_MENU = menu([(m, [i, label(t)]) for i, (m, _, t, _) in enumerate(ACT)])
CONDITION_MENU = menu([(m, [i, label(t)]) for i, (m, _, t, _, _) in enumerate(CON)])
EXPRESSION_MENU = menu([(m, [i, t]) for i, (m, _, t, _, _) in enumerate(EXP)])

def params(ps): return [[kind, text] for kind, text in ps]

actions = [{"Title": t, **({"Parameters": params(p)} if p else {})} for _, _, t, p in ACT]
conditions = [{"Title": t, "Triggered": trig, **({"Parameters": params(p)} if p else {})} for _, _, t, p, trig in CON]
expressions = [{"Title": t, "Returns": r, **({"Parameters": params(p)} if p else {})} for _, _, t, r, p in EXP]

doc = {
    "Identifier": "TMNM",
    "Dependencies": [""],
    "UK English": {
        "About": {"Name": "Tiled Minimap", "Author": "Tiled Minimap", "Comment": "Draws an overview map of a Tiled world, revealed as the player explores",
                  "Copyright": "MIT", "Help": "", "URL": "https://www.mapeditor.org/"},
        "ActionMenu": ACTION_MENU,
        "ConditionMenu": CONDITION_MENU,
        "ExpressionMenu": EXPRESSION_MENU,
        "Actions": actions,
        "Conditions": conditions,
        "Expressions": expressions,
        "Properties": [
            {"Title": "Start-up", "Type": "Group"},
            {"Title": "World file", "Info": "Tiled .world file to load when the object is created. Leave blank to load it later with the 'Load world file' action.", "Type": "Editbox String", "DefaultState": ""},
            {"Title": "Reveal mode", "Info": "As visited: everything inside the Fusion window appears, walls or not. Sight: what the player can see appears, tile by tile. By action only: only the reveal actions show anything.", "Type": "Combo Box", "DefaultState": "As visited", "Items": ["As visited", "Sight", "By action only"]},
            {"Title": "Map shape", "Info": "Simple cells: each room is drawn as screen-sized cells. Collision shape: rooms are drawn from their collision layer.", "Type": "Combo Box", "DefaultState": "Simple cells", "Items": ["Simple cells", "Collision shape"]},
            {"Title": "Fusion coordinates", "Info": "Local to the current room: each Tiled map is loaded at 0,0 of the Fusion frame. World: the whole world is laid out in one Fusion frame at the .world positions.", "Type": "Combo Box", "DefaultState": "Local to the current room", "Items": ["Local to the current room", "World"]},
        ],
    },
}

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "DarkExt.json"), "w") as f:
        f.write(json.dumps(doc, indent="\t") + "\n")

    with open(os.path.join(here, "LinkIds.hpp"), "w") as f:
        f.write("// Generated by gen_ext_json.py - do not edit. Condition ids for Runtime.GenerateEvent.\n#pragma once\nnamespace CondId {\n")
        for i, (_, fn, _, _, _) in enumerate(CON):
            f.write(f"\tconstexpr int {fn} = {i};\n")
        f.write("}\n")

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
