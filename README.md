# Tiled Minimap

A Clickteam Fusion 2.5 extension (Windows, DarkEdif SDK) that draws an overview map of a world made in [Tiled](https://www.mapeditor.org/).
It does not load levels or run gameplay: your game loads its levels and tells the extension where the player is. The extension
knows the world layout (from the `.world` file), remembers what the player has discovered, and draws the map with pan and zoom.

## Install

Download the `TiledMinimap-mfx` artifact from the latest successful run under the repository's **Actions** tab. Close Fusion, then copy
`MFX/Extensions/Unicode/Tiled Minimap.mfx` into Fusion's `Extensions/Unicode` folder and `MFX/Data/Runtime/Unicode/Tiled Minimap.mfx`
into `Data/Runtime/Unicode`.

The map is drawn straight into the frame (manual display). Direct3D 9 or 11 display mode is the intended setup.

## Quick start

1. Place a **Tiled Minimap** object and resize it: its rectangle is the map area. Put it on a layer that does not scroll (a HUD layer
   with X/Y coefficient 0) to keep it on screen.
2. In its properties, set **World file** to your `.world` file (the maps are found next to it), or use the *Load world file* action.
3. Every frame, tell it where the player is:
   - one Tiled map per Fusion frame: `Set marker "player" position to (X("Player"), Y("Player")) in room CurrentLevel$`
   - the whole world in one frame: `Set marker "player" position to world (X("Player"), Y("Player"))`
4. Give the player an icon: `Set icon image of type "player" from <an Active object>` (its current frame is copied).

A marker shows the icon type of its own name, so the `player` marker uses the `player` icon unless you set another one.

## Your Tiled project

The extension reads these by default. Every name can be changed with *Set Tiled property name* or *Set collision tile layers*, so it
fits an existing project. Names are matched ignoring letter case, and a blank name switches that feature off.

| Role (action number) | Default name | Where | Meaning |
| --- | --- | --- | --- |
| section (0) | `section` | map property, string | Groups rooms; reveal or colour a whole section |
| map colour (1) | `map_color` | map property, color | Fill colour of this room (half brightness while only known) |
| outline colour (2) | `outline_color` | map property, color | Outline colour of this room |
| secret room (3) | `secret` | map property, bool | Not drawn until revealed by an action |
| blocker (4) | `blocks_vision` | object property, bool | Stops sight while closed (doors); open with *Set blocker open* |
| icon (5) | `map_icon` | object property, string | Draws that icon type at the object |
| icon always visible (6) | `map_icon_always` | object property, bool | Draw the icon even where nothing is discovered |
| solid object (7) | `Collision` | object property, bool | The object's area is solid when the property is true (the object's Class is ignored) |
| collision layers | `Collision` | tile layer names, comma-separated | Non-empty tiles are solid |

Maps must be finite. Tile layers can be CSV or base64 (uncompressed, zlib or gzip); `.tmx` and `.tmj` both work, and layers inside
groups are found. Tilesets and images are never read.

## Concepts

- **Rooms** are the maps of the `.world` file, placed by their world position. A room's map is read only when it is needed.
- **Reveal state** per tile: hidden, *known* (revealed by an action, drawn dimmed) or *visited* (full colour).
- **Reveal mode**:
  *As visited* reveals everything inside the visible area (the Fusion window, or *Set visible area*), walls or not, while the
  player is in a room.
  *Sight* reveals what the player can see: a flood fill from the player's tile through tiles that are not solid and not closed
  blockers, inside the visible area (the Fusion window, or *Set visible area*). It crosses room borders and also reveals the walls
  it touches.
  *By action only* leaves it to *Reveal room / section / whole world*, which work in every mode.
- **Map shape**: *Simple cells* draws each room as cells (outlined around the room, not each cell); *Collision shape* draws the
  walkable area from the collision layers (*Set shape resolution* merges N x N tiles into one dot).
- **Coordinates**: the *Fusion coordinates* property says whether the Fusion frame shows one room at a time (local) or the whole world.
  It decides how the Fusion window becomes the visible area for sight reveal.
- **Map positions** (`MapXFromWorld(`, `MapXFromRoom(`, `WorldXFromMap(`, `RoomAtMap$(` ...) are Fusion frame coordinates on the
  layer of the minimap object. Put your own Fusion object on the same layer at `MapXFromWorld(x)`, `MapYFromWorld(y)` to show it on the
  map; use `WorldXFromMap(XMouse)` to find what was clicked.

## Saving

`State$(` returns one line of text with the discovered tiles, which rooms were entered or revealed, and which blockers are open. Rooms
are stored by name and blockers by Tiled object ID, so the text still loads after you add rooms. Put it back with *Load discovered map*.
Markers and icons added by actions are not saved: set them again after loading.

## Errors

Actions with a bad argument, and maps that cannot be read, fire **On error**; `Error$(` gives the message. `DebugInfo$(` shows the
build, what was loaded, the view, and draw counters, which helps when something does not appear.

## Building and testing

The Windows build runs in GitHub Actions (`.github/workflows/build.yml`): it fetches the DarkEdif SDK at a pinned commit, assembles
the project with `ci/assemble.ps1`, and builds the *Edittime Unicode* and *Runtime Unicode* configurations.

Everything that does not need Fusion lives in `core/` (plain C++17) and is tested on Linux:

```bash
tests/run.sh
```

```bash
tests/run_ext.sh
```

`run.sh` tests the core against a generated world (`tests/gen_data.py`). `run_ext.sh` compiles the real `extension/*.cpp` against a
small DarkEdif mock (`tests/mock/`), checks every C++ signature against `DarkExt.json`, and draws into a mock frame.
`extension/DarkExt.json`, `extension/LinkIds.hpp` and the `Link...` lines in `extension/Extension.cpp` are generated: edit the tables in
`extension/gen_ext_json.py` and run it. Once released, only append actions, conditions and expressions, and don't add editor properties.

## Layout

| Folder | What |
| --- | --- |
| `core/tiled_map` | Reads the parts of a `.tmx` / `.tmj` map the minimap needs |
| `core/world` | Rooms from the `.world` file (static data) and their reveal state |
| `core/reveal` | Reveal modes, sight flood fill, reveal actions |
| `core/save_state` | Save / load as one line of text |
| `core/render` | Room shapes cached as merged rectangles; view (pan, zoom) |
| `core/overlay` | Icons and tracked markers: what is visible, and where |
| `extension/` | DarkEdif glue: actions, conditions, expressions, drawing |

## Menu editor

`tools/menu_editor/Menu_editor.html` shows the extension's action, condition and expression menus and its properties as Fusion
draws them. Move and rename entries, write notes, then copy the list of changes. It currently shows the proposed simpler layout in
`tools/menu_editor/proposal.py` (not built into the extension yet): `python3 tools/menu_editor/build.py` rebuilds it, and
`python3 tools/menu_editor/build.py current` builds it from the extension's own tables in `extension/gen_ext_json.py` instead.
