// The world: maps placed by a Tiled .world file, what each map says (static data), and the game's runtime state of each map
// (what was discovered, solid objects switched on or off, markers of Tiled objects changed by the game; saved with save_state.h).
// Plain C++17, no Fusion dependencies. The words follow the README: a map is one Tiled map, the world all of them.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "tile_colors.h"
#include "tile_grid.h"
#include "tiled_map.h"

namespace minimap {

// What the player knows about a tile.
enum Reveal : uint8_t { Hidden = 0, Known = 1, Visited = 2 };

// Names of the Tiled properties and layers the minimap reads, so it fits an existing Tiled project.
// An empty name switches that feature off. Names are matched ignoring letter case.
struct PropertyNames {
	std::string collisionLayers = "Collision";  // tile layers whose non-empty tiles are solid (comma-separated names)
	std::string solidObject = "Collision";      // object property (bool): objects where it is true are solid
	std::string section = "section";            // map property (string): groups maps into a section
	std::string fillColor = "fill_color";       // map property (color): fill colour of this map
	std::string outlineColor = "outline_color"; // map property (color): outline colour of this map
	std::string backgroundLayers;               // tile layers of the room background (Tiled layers) (comma-separated); blank = every visible one
};

// A Tiled object of a map, as far as the minimap needs it.
struct TiledObject {
	int id = 0;
	std::string name, className;
	double x = 0, y = 0;                  // centre, world pixels
	double left = 0, top = 0, right = 0, bottom = 0;   // bounding box, world pixels
	bool solidAtStart = false;            // has the solid object property
	// Its area, for the tiles it makes solid (see coveredTiles): worked out when needed, so objects cost little memory
	enum class Area : uint8_t { None, Rectangle, Ellipse, Polygon };   // None: a point or polyline, it covers no tile
	Area area = Area::None;
	std::vector<std::pair<float, float>> polygon;   // map pixels
};

// Static data of one map. The parts below "read from the map" are only valid once `loaded` is true (see World::ensureLoaded).
struct Map {
	// File name without folder and extension ("map1" for "maps/map1.tmx"). Maps with the same file name in different folders
	// keep the folder ("caves/map1"), so every name stands for one map (see World::nameMaps).
	std::string name;
	std::string fileName, path;           // as written in the .world file, and resolved next to it
	int x = 0, y = 0, width = 0, height = 0;   // world pixels

	// Read from the map
	bool loaded = false;
	std::string loadError;
	int tileW = 0, tileH = 0, cols = 0, rows = 0;
	// cols * rows; not 0 = solid. Bits: in a collision layer, under a solid object (see World::updateSolid)
	enum : uint8_t { InCollisionLayer = 1, UnderSolidObject = 2 };
	TileGrid solid;
	std::string section;
	bool hasFillColor = false, hasOutlineColor = false;
	uint32_t fillColor = 0, outlineColor = 0;   // 0xRRGGBB
	std::vector<TiledObject> objects;
	std::vector<uint32_t> objectsById;     // indices into `objects`, by Tiled object ID (see findObject)

	// The room background (Tiled layers): one colour per tile, 0xAARRGGBB (see World::ensurePicture)
	bool pictureRead = false;
	std::string pictureError;
	TilePicture picture;                  // cols * rows, empty if it could not be made

	bool contains(double wx, double wy) const { return wx >= x && wy >= y && wx < x + width && wy < y + height; }
	bool isSolid(int tx, int ty) const { return tx >= 0 && ty >= 0 && tx < cols && ty < rows && solid.get((size_t)ty * cols + tx) != 0; }
	const TiledObject* findObject(int id) const;
};

// Totals of a map's tiles, kept up to date while tiles are discovered so that they can be asked for every frame
struct MapTotals {
	bool valid = false;                   // false: something else changed, count again (World::totals)
	long long walkable = 0, visited = 0;  // tiles that are not solid, and how many of those were visited
	bool anyDiscovered = false;           // some tile is Known or Visited: they lie in these tiles (the ends excluded)
	int tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0;

	void addDiscovered(int tx, int ty);
};

// Runtime state of one map.
struct MapState {
	TileGrid tiles;                       // cols * rows Reveal values (empty until the map is loaded)
	// Tiles from a loaded save, kept until the map is read (then moved to `tiles`), so loading a save reads no map files
	TileGrid savedTiles;
	int savedCols = 0, savedRows = 0;
	bool entered = false;                 // the player has been in the map
	bool revealed = false;                // revealed by an action (reveal map / section / all)
	bool discovered = false;              // some tile is Known or Visited
	std::map<int, bool> solidOverrides;   // Tiled object ID -> solid, set by the game (doors)
	std::map<int, std::string> objectMarkers;  // Tiled object ID -> marker set by the game (blank = none); replaces its rule's marker
	MapTotals totals;                     // read them with World::totals

	uint8_t at(const Map& r, int tx, int ty) const { return (tx < 0 || ty < 0 || tx >= r.cols || ty >= r.rows || tiles.empty()) ? (uint8_t)Hidden : tiles.get((size_t)ty * r.cols + tx); }
	bool raise(const Map& r, int tx, int ty, uint8_t level);   // sets the tile to `level` if it is lower; true if it changed
	const std::string* objectMarker(int id) const;   // null if the game did not set one
};

// A change to what a map shows: some of its tiles (tx0..tx1, ty0..ty1, the ends excluded), or all of it. Used to draw again
// only what changed (see World::changesSince).
struct MapChange {
	int map = 0;
	int tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0;
	bool wholeMap = true;
};

// The tiles (index ty * cols + tx) whose centre is inside the object's area
std::vector<int> coveredTiles(const Map& map, const TiledObject& object);

class World {
public:
	using FileReader = std::function<bool(const std::string& path, std::string& text)>;

	PropertyNames names;
	std::vector<Map> maps;
	std::vector<MapState> states;        // one per map, same order
	unsigned mapsRead = 0;                // changes whenever Map::objects of a map does, so caches of them know when to rebuild
	bool wantPictures = false;            // the pictures will be drawn: make each with the map's first read (a hint only)
	bool compressPictures = true;         // pictures use 256 colours at most, 1 byte a tile (see TilePicture); forgetPictures() after a change
	std::vector<std::string> warnings;    // problems found while reading maps that did not stop them (the extension reports them)

	// Reads a .world file (only the map list; maps are read later, when needed), or a single .tmx/.tmj map, which makes a
	// world of that one map at 0,0. Replaces the current world and its state.
	bool load(const std::string& worldPath, const FileReader& reader, std::string& error);
	// Same, from text already read. The path is only used to find the map files.
	bool loadFromText(const std::string& text, const std::string& worldPath, const FileReader& reader, std::string& error);
	void clear();
	bool isLoaded() const { return !maps.empty(); }

	// Reads the map if that has not happened yet. False if the map could not be read (see Map::loadError).
	bool ensureLoaded(int map);
	void ensureAllLoaded();
	// Reads the next map that was not read yet. Called once a frame, it spreads the reading of a large world over the first
	// seconds of the game, before something (a marker rule, the explored percentage) needs every map at once.
	void readNextMap();
	// Makes the map's tile colour picture (Map::picture) from the layers in names.backgroundLayers, if that has not happened
	// yet. Reads the map file and its tilesets again. False if it could not be made (see Map::pictureError).
	bool ensurePicture(int map);
	// After names.backgroundLayers changed: pictures are made again when next needed
	void forgetPictures();
	// After the property names changed: maps are read again when next needed. The runtime state is kept.
	void forgetMaps();

	// By path, file name as in the .world file, or name; any letter case. -1 if none
	int findMap(const std::string& name) const;
	int mapAt(double wx, double wy) const;                 // map containing the world position, -1 if none
	// Tile of a world position: map index (-1 if none) and its tile; reads the map if needed.
	int tileAt(double wx, double wy, int& tx, int& ty);
	// True if the tile stops sight (it is solid).
	bool blocksSight(int map, int tx, int ty) const { return maps[map].isSolid(tx, ty); }
	// The world rectangle covering every map.
	bool bounds(double& x, double& y, double& w, double& h) const;

	// Switches a Tiled object solid or open (any object with an area). Kept in the state, also for maps not read yet.
	void setObjectSolid(int map, int objectId, bool solid);
	void setObjectMarker(int map, int objectId, const std::string& marker);
	// Works out Map::solid from the collision layers, the solid objects and the overrides.
	void updateSolid(int map);

	// The map's totals, counted again if needed
	const MapTotals& totals(int map);

	// Something the minimap shows changed: the whole map, or only these tiles (the ends excluded)
	void touch(int map);
	void touch(int map, int tx0, int ty0, int tx1, int ty1);
	// The changes made since `seen` (an earlier value of `changes`). False if they are not all kept any more (too many, or
	// another world was loaded): then count everything as changed.
	bool changesSince(unsigned long long seen, std::vector<MapChange>& out) const;
	unsigned long long changes = 0;       // counts every change since this World was made

private:
	void nameMaps();                      // gives every map its Map::name
	bool readWorld(const std::string& text, const std::string& worldPath, std::string& error);
	bool loadMap(const std::string& mapPath, const FileReader& reader, std::string& error);
	bool readMap(int map);                // ensureLoaded without the out-of-memory guard
	bool makePicture(int map, const MapFile& file);
	void remember(const MapChange& change);
	static constexpr size_t kChangesKept = 256;
	std::vector<MapChange> recentChanges_;   // the last kChangesKept changes, oldest first
	size_t nextToRead_ = 0;               // readNextMap: every map before this one was read
	FileReader reader_;
	TileColors tileColors_;
};

}  // namespace minimap
