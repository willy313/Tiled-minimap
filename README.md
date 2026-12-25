# Tiled Minimap

A Clickteam Fusion 2.5 extension (Windows, DarkEdif SDK) that draws an overview map of a world made in [Tiled](https://www.mapeditor.org/).
It does not load levels or run gameplay: your game loads its levels and tells the extension which object is the player. The
extension knows the world layout (from the `.world` file), remembers what the player has discovered, and draws the minimap with
markers, pan and zoom.

## Install

Download the `TiledMinimap-mfx` artifact from the latest successful run under the repository's **Actions** tab. Close Fusion, then copy
`MFX/Extensions/Unicode/Tiled Minimap.mfx` into Fusion's `Extensions/Unicode` folder and `MFX/Data/Runtime/Unicode/Tiled Minimap.mfx`
into `Data/Runtime/Unicode`.

The map is drawn straight into the frame (manual display). Direct3D 9 or 11 display mode is the intended setup.

## Quick start

1. Place a **Tiled Minimap** object and resize it: its checkered rectangle (only shown in the editor) is the minimap. Put it on a layer that does not scroll (a HUD layer
   with X/Y coefficient 0) to keep it on screen.
2. In its properties, set **World file** to your `.world` file (the maps are found next to it), or use *Load world file*.
   A game with only one map can give its `.tmx` or `.tmj` file instead: it is a world of that one map, and it is the current
   map whatever the frame is called. Files embedded in the built game (*Binary Data*) work too.
3. Under **Assign Tiled properties**, type the names your Tiled project uses, at least the collision layers (see Your Tiled
   project below).
4. Name each frame like its Tiled map (frame `map1` shows `map1.tmx`, the usual setup with one map per frame). Otherwise use
   *World > Set current map* with a map name, or a blank name when one frame holds every map at its `.world` position.
5. At the start of each frame: *Exploration > Set player object* with your player's Active object and a marker name such as `player`.
   Its position reveals the map every frame.
6. Set up markers in the **Markers window** (double-click the object, see below).

The world and everything discovered stay between frames as long as the frames use the same world file (or leave **World file**
blank). A new game starts with *Exploration > Reset exploration* (it also draws markers made invisible again). When the
application ends or restarts (*Restart the application*), the world is freed and the game starts with nothing discovered.

## Words

The extension's names keep to four words:

- A **map** is one Tiled map (`map1.tmx`). The **current map** is the one this Fusion frame shows: map positions (of the player,
  of *Centre view on*, of the position expressions and conditions) are inside it, or world positions when it is the whole world.
- The **world** is all the maps together, as placed by the `.world` file.
- The **minimap** is what this object draws: its size, view and background.
- **Exploration** is what the player has found so far, and what the save actions keep. A **discovered** place is shown on the
  minimap (seen by the player or revealed by an action); an **explored** place is one the player has visited. The explored
  percentages count explored places.

Other words:

- A **room** is the open space inside the collisions; the *Room background* fills it.
- A **marker** is a named picture (a map pin until it is given one). Markers show Tiled objects (*Add marker on Tiled objects by
  class or name*, in every map), Fusion objects (*Add marker on Fusion object*, one marker per instance, following it) and the
  player. *Add marker on Tiled objects by class or name* is a rule: it also covers maps not read yet; running it again for the
  same class or name replaces the marker, and a blank marker name removes the rule. An object that matches a rule by name and
  one by class shows the marker of its name.
- *Change marker on one Tiled object* gives one Tiled object (by its ID) another marker: a chest shown as `chest closed` becomes
  `chest open`, and a blank name hides it. `MarkerNameOfTiledObject$(` gives the marker an object shows.
- **Collisions** stop sight and are drawn as the rooms' edges. Fixed collisions come from the collision Tiled layers; ones that can
  change (doors) are Tiled objects with the collision object property, switched with *Turn on Tiled object collision* and
  *Turn off Tiled object collision*.

## Markers

The **Markers window** sets markers up without events. Open it by double-clicking the object in the frame editor, or with
**Edit markers...** in the Markers group of the Properties panel. The list on the left holds up to 64 markers (*Add*,
*Duplicate*, *Delete*, and the arrows to reorder); the right side edits the selected one. Every field has an **i** button whose
tip explains it, and a sentence under the fields says what the marker will do.

| Field | Meaning |
| --- | --- |
| Name | The name used in the event editor (matched ignoring letter case, so every marker needs its own) |
| Picture | Drawn unscaled with its hot spot (the blue cross) on the marker's position. New markers start with a red map pin; *Edit picture...* opens Fusion's picture editor |
| Visibility | Always, When its map is discovered, When its position is discovered (the default), Always, kept at the edge (of the minimap), or Hidden |
| Match | *By Tiled class* or *By Tiled object name*: Tiled objects with the class or name below show this marker, in every map |
| Class / Object name | The class or object name to match (letter case ignored) |

OK refuses a list with a blank or repeated name, a match without text, or two markers matching the same class or name; the
problem is shown in red at the bottom of the window. The list is saved with the object (in the MFA and the built game), and
its pictures are kept in the application's image bank. Each marker has its own copy of its picture (*Duplicate* copies it), so
editing one never changes another.

Each marker is set up by the first object created with it; minimap objects in later frames do not change a marker that is already
known, so changes made by actions stay. The actions (*Add marker on Tiled objects by class or name*, *Make marker invisible*)
change markers while the game runs, including ones that are not in the list. *Make marker invisible* hides a marker whatever its
visibility; *Make marker reappear* draws it again with the visibility from the Markers window. Both are saved with the
exploration.

Objects saved before the Markers window existed (when the markers were a list in the Properties panel) open with an empty list:
add their markers again in the window.

## Your Tiled project

Tell the extension which names your Tiled project uses, in the object's property group *Assign Tiled properties*. Each has an
action of the same name. Names are matched ignoring letter case. They start blank, and a blank one is not used: without
collision names, a map is one open room without inner outlines.

| Property | For example | Where in Tiled | Meaning |
| --- | --- | --- | --- |
| Collision Tiled layers | `Collision` | tile layer names, comma-separated | Non-empty tiles are collisions that never change |
| Collision Tiled object property | `Collision` | object property, bool | Objects where it is true are collisions (the object's class is ignored) |
| Section property | `section` | map property, string | Groups maps, for *Reveal section*, the section conditions and events |
| Fill colour property | `fill_color` | map property, color | That map's fill colour |
| Outline colour property | `outline_color` | map property, color | That map's outline colour |

Properties can also be members of a Tiled class property (custom types, Tiled 1.8+): name them `class property.member`. A map
property `Minimap` of a class with the members `fill_color` and `outline_color` is used with the names `Minimap.fill_color` and
`Minimap.outline_color`; deeper classes add more parts (`Minimap.Colors.fill`). Tiled does not write members that keep the
class's default value into the map file, so set the value on the map (it then shows in bold), or give the class no default.

Maps must be orthogonal and finite; an isometric or hexagonal map fires **On error**. Tile layers can be CSV or base64 (uncompressed, zlib or gzip); `.tmx` and `.tmj` both work, and layers inside
groups are found. Rotated objects are collisions where Tiled shows them. If two maps in different folders have the same file
name, both are named with their folder (`caves/room1` and `castle/room1`): use those names in frames and actions. Tilesets and their images are only read for *Show Tiled layers as room background* (see below).

## Reveal and style

- Each tile is hidden, *known* (revealed by an action, drawn at the **Unexplored opacity**) or *visited* (seen by the player).
- **Reveal mode** (`"as visited"`, `"sight"` or `"by action only"` in *Set reveal mode*): *As visited* reveals everything inside the Fusion window (it works without a player object). *Sight* reveals what the player can see: a flood fill
  from the player's tile through tiles that are not collisions, inside the Fusion window; it crosses into neighbouring maps and also
  reveals the collisions it touches. *By action only* leaves it to *Reveal map / section / whole world*, which work in every mode.
- **Minimap detail**: *Tiles with collisions* draws every tile and leaves collisions out (outlined), so rooms show their shape;
  *Tiles without collisions* draws the discovered area as plain shapes; *Screens* draws one block per Fusion-window-sized part of
  a map, the classic room grid (no collisions). *Set minimap detail* changes it while the game runs (`"tiles with collisions"`, `"tiles without collisions"` or `"screens"`).
- **Properties panel**: *General* holds the world file, reveal mode, unexplored opacity and minimap detail. *Style* has three folders:
  *Room background* (Tiled layers, fill colour and opacity), *Outline* (width, colour, opacity) and *Minimap background* (the
  colour and opacity of the whole minimap rectangle, behind the maps; *Set minimap background* changes it while the game runs).
  *View* holds the zoom limits and **Keep view inside** (see View below).
- **Unexplored opacity** fades discovered places that the player hasn't explored yet (revealed by an action): their fill, tiles and outline.
- **Room background**: discovered places are filled with the **Fill colour** at the **Fill opacity**. With **Show Tiled layers
  as room background** checked, the map's own tile and image layers are drawn over the fill, one dot per tile position in the
  average colour of what Tiled draws there (see-through pixels count less, so a tile that is half empty is half see-through,
  and shows the fill), collisions included. The fill itself stays inside the collisions. Fill opacity 0 shows the tiles only. **Room background layers** names the layers to use
  (comma-separated, drawn in the map's order); blank uses every visible tile and image layer. *Show Tiled layers as room background* and
  *Show fill colour only as room background* change it while the game runs, *Set opacity* the fill and outline opacity.
  **Compress Tiled background (Use 256 colours)** (checked by default) keeps these colours in a quarter of the memory, 1 byte
  a tile instead of 4. A map with up to 256 colours looks exactly the same; a map with more gets the 256 closest ones.
  - Tiles from a tileset image or a collection of images (including a part of an image) work. A tile bigger than the map's
    tiles covers every position it reaches, from the bottom-left corner of its place and moved by the tileset's offset, as in
    Tiled; with the tileset's render size set to *Map grid size* it fills one position. Bigger tiles that are flipped are
    mirrored.
  - Animated tiles show their first frame; the minimap does not animate.
  - Image layers are placed at their offset and repeated if *Repeat X / Y* is on; parallax is ignored.
  - Layer and group opacity are applied; tints are ignored. Tiles drawn on object layers (tile objects) are not drawn.
  - Tilesets inside the map, `.tsx` and `.tsj` tileset files, and PNG, JPEG, BMP, GIF or TGA images all work.
    Paths are relative to the file that names them, as in Tiled, so ship the tilesets and their images with the game in the same
    places. Only tilesets that the chosen layers use are read.
  - Each map's colours are worked out the first time the map is drawn: a tileset is read once (its image is decoded, reduced to
    one colour per tile and dropped), then each map costs one pixel per tile. A 1024 x 1024 tileset image takes about 15 to 30 ms
    to decode; drawing costs about the same as the fill colour.
  - A map whose tileset or image cannot be read fires **On error** once (`LastError$(` names the file) and is drawn with the fill
    colour.
- **Colours**: each part (fill, outline) comes from, in order of precedence, *Set map colours*, the map's Tiled colour
  properties, *Set section colours*, then everywhere (the Fill and Outline colour properties, or *Set colours everywhere*). -1 = none.
- **Marker visibility**: Always, When its map is discovered, When its position is discovered (the default), Always, kept at the
  edge (of the minimap), or Hidden.
- **Minimap positions** (`MinimapXPosFromMapXPos(`, `MapXPosFromMinimapXPos(`, `MapNameAtMinimapPos$(`, `SectionNameAtMinimapPos$(`) are Fusion frame coordinates on the layer of the
  minimap object. Put your own Fusion object on the same layer at `MinimapXPosFromMapXPos(x)`, `MinimapYPosFromMapYPos(y)` to show it on the minimap;
  use `MapXPosFromMinimapXPos(XMouse)` to find the map position that was clicked.

## View

*Set zoom*, *Zoom by*, *Pan by*, *Centre view on*, *Keep view centred on the player* (until *Stop centring view on player*) and
*Fit whole world in view* move the view. `CurrentZoom(` gives the zoom, and `CurrentViewCentreXPos(`,
`CurrentViewCentreYPos(` the position at the middle of the minimap, in the current map's pixels (as *Centre view on* takes it).
The **View** group of the Properties panel limits it, and *Set view limits* changes the limits while the game runs:

- **Minimum zoom** and **Maximum zoom**: 1 = full size, 0.1 = a tenth. 0 = no limit.
- **Keep view inside** (`"nothing"`, `"world"` or `"discovered area"` in the action): *World* (the default) stops panning, zooming, following and centring at the edge of the world; *Discovered
  area* at the edge of the box around the discovered places (no limit until something is discovered); *Nothing* lets the view go
  anywhere. An area smaller than the minimap is centred in it.

Until a world is loaded, only the minimap background is drawn.

## Clicking the minimap and fast travel

Only what is drawn counts: hidden markers, markers outside the minimap, and markers of a minimap object that was not drawn in the
last frame do not. Where markers overlap, the top one counts (the player's marker is drawn last, on top).

- **Object overlaps marker on minimap** (condition): the instances of an object (a cursor, a mouse pointer object, or any object
  on the minimap's layer) whose box overlaps a marker stay selected. Give a marker name, or leave it blank for any marker. Use it
  with any input: a mouse click, a key, a gamepad button.
- When it is true, the **overlapped marker** expressions (*Markers* menu) tell you about the marker it found (the top marker under
  the first instance found). Read them in the same event, or in later events of the same frame; on the next frame they are blank
  again, until the condition is true again.

| Expression | Gives |
| --- | --- |
| `OverlappedMarkerName$(` | the marker's name |
| `OverlappedMarkerTiledObjectID(` | the Tiled object it shows; -1 for the player's and Fusion objects' markers |
| `OverlappedMarkerMapName$(`, `OverlappedMarkerSectionName$(` | the map it is in, and that map's section |
| `OverlappedMarkerXPosInItsMap(`, `OverlappedMarkerYPosInItsMap(` | its position in that map (map pixels) |

A Tiled object's marker is in the object's own map, even where its picture is drawn over a neighbouring map. The player's and
Fusion objects' markers are in the map under their position (blank and 0 outside every map). With no marker found this frame the
expressions give blank, -1 and 0.

**Fast travel** to a save point (a *Pointer* object follows the mouse on the minimap's layer):

| Conditions | Actions |
| --- | --- |
| User clicks with left button; *Pointer*: Object overlaps marker on minimap `"save"` | Global string A = `OverlappedMarkerMapName$( "Minimap" )`; Global value A = `OverlappedMarkerXPosInItsMap( "Minimap" )`; Global value B = `OverlappedMarkerYPosInItsMap( "Minimap" )`; jump to the frame of that map |
| Start of frame | Set the player's position to (Global value A, Global value B) |

The other ways to look at the minimap:

- `MarkerNameAtMinimapPos$(x, y)` gives the marker drawn at a point of the minimap (frame coordinates), blank if none.
- `TiledObjectIDAtMinimapPos(x, y)` gives the Tiled object whose marker is drawn there, -1 if none.
- `TiledObjectXPosInItsMap(id, map)`, `TiledObjectYPosInItsMap(id, map)` give a Tiled object's position in its map, and
  `MarkerNameOfTiledObject$(id, map)` the marker it shows.
- `TiledObjectIDAtMapPos(x, y)` gives the Tiled object at a map position (not a minimap one), -1 if none.
- `MapNameAtMinimapPos$(x, y)` and `SectionNameAtMinimapPos$(x, y)` give the discovered map at a point of the minimap, and its
  section (blank if none). This is the map under the point, which is not always the map of a marker drawn there.

## Events for maps

- **On map entered** fires each time the player comes into a map: from another map, or from outside every map (and when a frame
  starts, for the map the player is in; without a player object, for the current map).
- **On section entered** fires the same way, each time the player comes into a section from outside it. Going to another map of
  the same section does not fire it, also when that map is another frame.
- **On map discovered** and **On section discovered** (with its first discovered map) fire once, when the player or a reveal
  action discovers it, until *Reset exploration*. Loading an exploration does not fire them.
- Maps without a section fire no section events.
- Checks: **Map has been discovered**, **Section has been discovered** (some map of it), **All maps in section have been
  discovered**, **All maps in world have been discovered** and **Position has been discovered**. A map counts as discovered once
  some of it was seen or revealed by an action. A blank map or section name means the current map, or its section.
- `LastDiscoveredMapName$(` and `LastDiscoveredSectionName$(` give the map discovered last and its section; read them in *On map
  discovered* or at any time later (they are cleared when the exploration is reset). In *On map entered* and *On section
  entered*, `CurrentMap$(` and `CurrentSection$(` give where the player is (with one map per frame).
- `MapExploredPercent(map)` and `SectionExploredPercent(section)` give how much of a
  map or section was visited (blank = the current map, or its section); `TotalExploredPercent(` gives it for the whole world, and
  `CurrentWorld$(` the world file that is loaded.

## Saving

*Save exploration* writes a file (folders are created); *Load exploration* reads it. `ExplorationAsText$(` gives the same
contents as one line of text, for games with their own save system; *Load exploration from text* puts it back. It holds the
discovered tiles, which maps were entered or revealed, the Tiled object collisions turned on or off, the markers given to Tiled objects,
the markers that actions put on Tiled objects by class or name, and the markers made invisible. What the Markers window sets is
not saved, so a new version of your game can change it. Maps are stored by name and objects by Tiled object ID, so a save
still loads after you add maps. Markers of Fusion objects and the player are not saved: the frame's events set them.

The discovered tiles are packed (2 bits a tile) and compressed, so saves stay small: a whole 1000 x 1000 tile map takes about
1 KB. Loading a save reads no map files; each map gets its tiles when it is first needed. *Save exploration* writes the file
next to the old one first and then replaces it, so a game that stops while saving keeps its last save. Without a loaded world
there is nothing to save or load: both actions fire **On error** and leave the file as it is.

The extension writes nothing else while the game runs, no logs or settings. Files embedded in the built game are extracted by
Fusion into the Windows temporary folder; the extension has each one deleted as soon as it has read it.

## Memory

Each map is read from disk the first time it is needed (the others one a frame after the world is loaded, so there is no long
wait), and then kept in memory until the game closes, shared by every minimap object and frame. A map takes about half a byte a tile (collisions and what was discovered, 2 bits each), plus 1 byte a
tile for the Tiled background when it is shown (4 bytes with *Compress Tiled background* unchecked). Tiled objects keep their
shape, not a list of tiles. A world of 64 maps of 400 x 400 tiles (10 million tiles) uses about 7 MB, or 18 MB with the
Tiled background. Everything is freed when the application ends or restarts. While a map file is read, its tile layers briefly take 4 bytes a tile each. A map too big for the memory
left fires **On error** instead of stopping the game.

## Drawing

The minimap keeps its picture from frame to frame, the way a 2D game scrolls. When the view moves, the picture is shifted and
only the strips that came into view are painted. When something changes (a place is discovered, a door opens, a map is read),
only that part is painted again. Markers are drawn on top: when one moves, the minimap under where it was and where it is now
is painted again. Zooming, resizing and changing colours or style paint everything again. A frame where nothing changed
paints nothing and puts the same picture on the frame.

Zoomed far out, tiles smaller than a minimap pixel are joined into blocks of 2, 4, 8... tiles a side, so a large world is not
drawn as millions of rectangles nobody can see. Shapes are worked out in squares of 32 x 32 blocks, only for the part of a map
in view, and only again where something changed, so walking costs the same on a small map and a huge one. Each map keeps the
shapes for the last 8 block sizes it was drawn at, so zooming back and forth does not work them out again.

The picture takes 4 bytes a minimap pixel (3.5 MB at 1280 x 720); on Windows its copy for Fusion takes as much again.

Time to draw one frame on a world of 64 maps of 400 x 400 tiles (10 million tiles) with the Tiled background, every map
read and revealed (`tools/bench/run.sh`; markers and the copy into Fusion's frame left out):

| | Earlier versions | Now |
| --- | --- | --- |
| Pause map 1280 x 720, whole world, nothing moves | 55 ms | 0 ms |
| Pause map 1280 x 720, panning | 28 ms | 0.7 ms (worst 2 ms) |
| Pause map 1280 x 720, zooming in | 41 ms (worst 98 ms) | 22 ms (worst 92 ms, the first time a block size is used) |
| HUD minimap 800 x 600 following the player | 0.2 to 0.7 ms | 0.06 to 0.09 ms |
| First picture of the whole world | 659 ms | 45 ms |
| Memory for the picture, pause map | 11 to 32 MB | 3.5 to 7.1 MB |

## Errors

Actions with a bad argument, and maps that cannot be read, fire **On error**; `LastError$(` (*Get last error*) gives the message.
Both are in the *Debug minimap* submenus. Choices in action parameters are words (`"sight"`, `"class"`), matched ignoring letter case.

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

`run.sh` tests the core against a generated world (`tests/gen_data.py`). One test moves, zooms and resizes the view, walks the
player, opens doors and changes the style at random for 60000 frames, and checks after each that the minimap painted only
where something changed is exactly the one painted from scratch; `MINIMAP_LONG_TESTS=1 tests/run.sh` runs it 20 times longer.
`run_ext.sh` compiles the real `extension/*.cpp` against a
small DarkEdif mock (`tests/mock/`), checks every C++ signature against `DarkExt.json`, and draws into a mock frame. One test
plays random games: every action, also from inside events, frames that end and restarts (`MINIMAP_LONG_TESTS=1`: 100 games).
`extension/DarkExt.json`, `extension/LinkIds.hpp` and the `Link...` lines in `extension/Extension.cpp` are generated: edit the tables in
`extension/gen_ext_json.py` and run it. Ids follow the menu order. When a version is released, `python3 extension/gen_ext_json.py --freeze`
writes `extension/released_ids.json`; from then on released ids never change (the generator stops if one is removed or renamed),
and new entries get the next numbers. Don't add editor properties after a release.

CI runs both test suites a second time built with GCC's address, undefined-behaviour and leak checkers. To do the same locally:

```bash
CXX="g++ -fsanitize=address,undefined -Wno-changes-meaning" CC="gcc -fsanitize=address,undefined" tests/run_ext.sh
```

The drawing benchmark generates a large world (64 maps of 400 x 400 tiles by default; give other sizes as arguments) and times
the drawing of earlier versions against the drawing now:

```bash
tools/bench/run.sh
```

## Layout

| Folder | What |
| --- | --- |
| `core/tiled_map` | Reads the parts of a `.tmx` / `.tmj` map the minimap needs |
| `core/world` | Maps from the `.world` file (static data) and their runtime state |
| `core/reveal` | Reveal modes, sight flood fill, reveal actions |
| `core/save_state` | Save / load as one line of text |
| `core/render` | Map shapes cached as merged rectangles; colours; view (pan, zoom); which part of the minimap a change alters |
| `core/scroll_canvas` | The minimap's picture kept between frames: scrolled, and painted only where something changed |
| `core/tile_colors` | One colour per tile for *Show Tiled layers as room background* (images decoded with `third_party/stb`) |
| `core/tile_grid` | Compact per-tile storage: 2 bits a tile (collisions, exploration), 256-colour pictures |
| `core/markers` | Markers of Tiled objects, Fusion objects and the player: what is visible, and where |
| `extension/` | DarkEdif glue: actions, conditions, expressions, drawing. `Windows.cpp` holds what only works in Fusion's Windows runtime and editor, `MarkersDialog.cpp` is the Markers window, `MarkerSlots.hpp` its list, `Picture.hpp` the marker pictures |
| `tools/bench/` | Drawing benchmark on a generated large world |

## Menu editor

`tools/menu_editor/Menu_editor.html` shows the extension's action, condition and expression menus and its properties as Fusion
draws them. Move and rename entries, write notes, then copy the list of changes. It is built from the extension's own tables in
`extension/gen_ext_json.py`: `python3 tools/menu_editor/build.py` rebuilds it. Greyed headings appear in Fusion's menus as greyed
entries that cannot be chosen.

## Licence

The extension's own code is in the public domain (`LICENSE`): use it for anything, without credit. The libraries it contains
have their own licences, in `THIRD_PARTY_NOTICES.txt`; include that file when you distribute the extension. A built game
contains them too.

Tiled Minimap is not made by or connected with the makers of Tiled or Clickteam.
