// Reads the parts of a Tiled map that the minimap needs: map size, custom properties, tile layers, objects, and where the
// tilesets' and image layers' images are (for the room background (Tiled layers)). Animations are ignored. Plain C++17, no Fusion dependencies.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace minimap {

// The most tiles a map may have (8192 x 8192). Bigger sizes are refused when reading, so a broken file cannot use up memory.
constexpr long long kMaxMapTiles = 64ll * 1024 * 1024;
// The biggest tile size, and the farthest a map may be placed from 0,0 in a .world file, also the biggest width and height of
// a map (world pixels). With these, every world position and size fits easily in an int.
constexpr int kMaxTileSize = 4096;
constexpr int kMaxWorldPosition = 1 << 28;
// The most tiles a tileset may have; tiles with higher IDs are drawn as empty
constexpr int kMaxTilesetTiles = 1 << 20;

// Custom properties, kept as text: bools are "true"/"false", colours "#AARRGGBB" (or "#RRGGBB").
using PropertyMap = std::map<std::string, std::string>;

// Looks a property up by name, ignoring letter case. Null if the map has no such property.
const std::string* findProperty(const PropertyMap& props, const std::string& name);
// "true", "1" or "yes" (any letter case).
bool isTrue(const std::string& value);
// "#AARRGGBB", "#RRGGBB" (with or without '#') to 0xRRGGBB (alpha is dropped). False if it is not a colour.
bool parseColor(const std::string& text, uint32_t& rgb);

struct MapObject {
	enum class Shape { Rectangle, Ellipse, Point, Polygon, Polyline };
	int id = 0;
	std::string name, className;     // className: Tiled's "class" (1.9+) or "type" (older)
	double x = 0, y = 0, width = 0, height = 0;   // map pixels, layer offsets included; top-left corner
	Shape shape = Shape::Rectangle;
	std::vector<std::pair<double, double>> points; // polygon / polyline points in map pixels, turned as in Tiled
	PropertyMap properties;
};

// A tile ID in a layer: the high bits flip or rotate the tile
constexpr uint32_t GidFlagBits = 0xF0000000u;

struct TileLayer {
	std::string name;
	int width = 0, height = 0;
	bool visible = true;             // false if the layer or a group it is in is hidden in Tiled
	double opacity = 1;              // the layer's opacity times that of the groups it is in
	int order = 0;                   // position among all tile and image layers, bottom first
	std::vector<uint32_t> gids;      // width * height; 0 = empty
	uint32_t at(int x, int y) const { return (x < 0 || y < 0 || x >= width || y >= height) ? 0 : gids[(size_t)y * width + x]; }
};

// An image layer: one picture placed on the map (Tiled's parallax factors are ignored)
struct ImageLayer {
	std::string name;
	bool visible = true;
	double opacity = 1;
	int order = 0;                   // see TileLayer::order
	std::string image;               // resolved path; empty = no image
	double x = 0, y = 0;             // map pixels: the layer's offset plus its groups'
	bool repeatX = false, repeatY = false;
};

// A tileset as far as its tiles' colours need it. Paths are resolved (joined to the folder of the file that names them).
struct Tileset {
	uint32_t firstGid = 0;
	std::string source;              // the external tileset file (.tsx / .tsj); empty when the tileset is inside the map
	std::string name;
	int tileWidth = 0, tileHeight = 0, spacing = 0, margin = 0, tileCount = 0;
	int offsetX = 0, offsetY = 0;    // the tileset's drawing offset (<tileoffset>)
	bool gridSize = false;           // tile render size "grid": tiles are scaled to the map's tile size (else drawn at their own size)
	std::string image;               // the image all tiles are cut from; empty for a collection of images
	struct TileImage {
		int id = 0;
		std::string image;           // the tile's own image (collection of images); empty = cut from the tileset image
		int x = 0, y = 0, width = 0, height = 0;   // the part of its image used (width 0 = all of it)
		int firstFrame = -1;         // animated: the tile ID of its first frame (the minimap does not animate)
	};
	std::vector<TileImage> tileImages;   // tiles with their own image or an animation
};

struct MapFile {
	int width = 0, height = 0;       // in tiles
	int tileWidth = 0, tileHeight = 0;
	PropertyMap properties;
	std::vector<TileLayer> tileLayers;   // every tile layer, also those inside group layers
	std::vector<ImageLayer> imageLayers; // every image layer, also those inside group layers
	std::vector<MapObject> objects;      // every object of every object layer
	std::vector<Tileset> tilesets;       // by firstGid; external ones only have firstGid and source (see parseTileset)
};

// Parses map text. The format is picked from the path's extension: .tmj / .json = JSON, anything else = TMX (XML).
// Returns false and sets `error` when the text cannot be read.
bool parseMap(const std::string& text, const std::string& path, MapFile& out, std::string& error);
// Parses an external tileset file into `out`, keeping its firstGid and source. .tsj / .json = JSON, anything else = TSX.
bool parseTileset(const std::string& text, const std::string& path, Tileset& out, std::string& error);

// Path helpers ('/' and '\' both accepted)
std::string folderOf(const std::string& path);                          // "a/b/c.tmx" -> "a/b/"
std::string joinPath(const std::string& folder, const std::string& relative);
std::string lowerCase(std::string s);
// "Walls, Doors" -> {"walls", "doors"}: a comma-separated list of names, trimmed and in lower case, blanks left out
std::vector<std::string> splitNames(const std::string& list);

}  // namespace minimap
