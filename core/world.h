// The world: rooms placed by a Tiled .world file, what each room's map says (static data), and what the player has
// discovered (runtime state, saved with save_state.h). Plain C++17, no Fusion dependencies.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "tiled_map.h"

namespace minimap {

// What the player knows about a tile.
enum Reveal : uint8_t { Hidden = 0, Known = 1, Visited = 2 };

// Names of the Tiled properties and layers the minimap reads, so it fits an existing Tiled project.
// An empty name switches that feature off. Property names are matched ignoring letter case.
struct PropertyNames {
	std::string section = "section";            // map property (string): groups rooms into a section
	std::string mapColor = "map_color";         // map property (color): fill colour of this room
	std::string outlineColor = "outline_color"; // map property (color): outline colour of this room
	std::string secret = "secret";              // map property (bool): hidden until revealed by an action
	std::string blocker = "blocks_vision";      // object property (bool): blocks sight while closed (doors)
	std::string icon = "map_icon";              // object property (string): icon type drawn at the object
	std::string iconAlways = "map_icon_always"; // object property (bool): draw the icon even where nothing is revealed
	std::string solidObject = "Collision";      // object property (bool) or object class: the object's area is solid
	std::string collisionLayers = "Collision";  // tile layers whose non-empty tiles are solid (comma-separated names)
};

struct Blocker {
	int objectId = 0;
	int x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // tiles it covers, end exclusive
};

struct TiledIcon {
	int objectId = 0;
	std::string type;
	double x = 0, y = 0;                  // centre, world pixels
	bool always = false;
};

// Static data of one room. The parts below "read from the map" are only valid once `loaded` is true (see World::ensureLoaded).
struct Room {
	std::string name;                     // file name without folder and extension ("map1" for "maps/map1.tmx")
	std::string fileName, path;           // as written in the .world file, and resolved next to it
	int x = 0, y = 0, width = 0, height = 0;   // world pixels

	// Read from the map
	bool loaded = false;
	std::string loadError;
	int tileW = 0, tileH = 0, cols = 0, rows = 0;
	std::vector<uint8_t> solid;           // cols * rows, 1 = solid
	std::string section;
	bool hasFillColor = false, hasOutlineColor = false;
	uint32_t fillColor = 0, outlineColor = 0;   // 0xRRGGBB
	bool secret = false;
	std::vector<Blocker> blockers;
	std::vector<TiledIcon> icons;

	bool contains(double wx, double wy) const { return wx >= x && wy >= y && wx < x + width && wy < y + height; }
	bool isSolid(int tx, int ty) const { return tx >= 0 && ty >= 0 && tx < cols && ty < rows && solid[(size_t)ty * cols + tx] != 0; }
};

// Runtime state of one room: what has been discovered, which blockers are open.
struct RoomState {
	std::vector<uint8_t> tiles;           // cols * rows Reveal values (empty until the room is loaded)
	bool entered = false;                 // the player has been in the room
	bool revealed = false;                // revealed by an action (reveal room / section / all)
	std::map<int, bool> openBlockers;     // Tiled object ID -> open
	unsigned version = 0;                 // changes whenever something the renderer draws changes

	uint8_t at(const Room& r, int tx, int ty) const { return (tx < 0 || ty < 0 || tx >= r.cols || ty >= r.rows || tiles.empty()) ? Hidden : tiles[(size_t)ty * r.cols + tx]; }
	bool raise(const Room& r, int tx, int ty, uint8_t level);   // sets the tile to `level` if it is lower; true if it changed
	bool isBlockerOpen(int objectId) const { const auto it = openBlockers.find(objectId); return it != openBlockers.end() && it->second; }
};

class World {
public:
	using FileReader = std::function<bool(const std::string& path, std::string& text)>;

	PropertyNames names;
	std::vector<Room> rooms;
	std::vector<RoomState> states;        // one per room, same order

	// Reads a .world file (only the room list; maps are read later, when needed). Replaces the current world and its state.
	bool load(const std::string& worldPath, const FileReader& reader, std::string& error);
	// Same, from text already read. The path is only used to find the map files.
	bool loadFromText(const std::string& text, const std::string& worldPath, const FileReader& reader, std::string& error);
	void clear();
	bool isLoaded() const { return !rooms.empty(); }

	// Reads the room's map if that has not happened yet. False if the map could not be read (see Room::loadError).
	bool ensureLoaded(int room);
	void ensureAllLoaded();
	// After the property names changed: maps are read again when next needed. Discovered tiles and open blockers are kept.
	void forgetMaps();

	int findRoom(const std::string& name) const;           // by name, file name or path; any letter case. -1 if none
	int roomAt(double wx, double wy) const;                 // room containing the world position, -1 if none
	// Tile of a world position: room index (-1 if none) and its tile; reads the map if needed.
	int tileAt(double wx, double wy, int& tx, int& ty);
	// True if the tile stops sight: solid, or covered by a closed blocker.
	bool blocksSight(int room, int tx, int ty) const;
	// The world rectangle covering every room, or with visibleOnly, every room except secret ones not found yet. (A room whose
	// map was not read yet is not known to be secret, so it counts as visible.)
	bool bounds(double& x, double& y, double& w, double& h, bool visibleOnly) const;

	bool isHidden(int room) const { return rooms[room].secret && !states[room].revealed; }   // secret and not found yet
	void touch(int room) { ++states[room].version; }

private:
	FileReader reader_;
};

}  // namespace minimap
