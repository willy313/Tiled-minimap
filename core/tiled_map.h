// Reads the parts of a Tiled map that the minimap needs: map size, custom properties, tile layers and objects.
// Tilesets, images and animations are ignored. Plain C++17, no Fusion dependencies.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace minimap {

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
	std::vector<std::pair<double, double>> points; // polygon / polyline points in map pixels
	PropertyMap properties;
};

struct TileLayer {
	std::string name;
	int width = 0, height = 0;
	std::vector<uint32_t> gids;      // width * height; 0 = empty
	uint32_t at(int x, int y) const { return (x < 0 || y < 0 || x >= width || y >= height) ? 0 : gids[(size_t)y * width + x]; }
};

struct MapFile {
	int width = 0, height = 0;       // in tiles
	int tileWidth = 0, tileHeight = 0;
	PropertyMap properties;
	std::vector<TileLayer> tileLayers;   // every tile layer, also those inside group layers
	std::vector<MapObject> objects;      // every object of every object layer
};

// Parses map text. The format is picked from the path's extension: .tmj / .json = JSON, anything else = TMX (XML).
// Returns false and sets `error` when the text cannot be read.
bool parseMap(const std::string& text, const std::string& path, MapFile& out, std::string& error);

// Path helpers ('/' and '\' both accepted)
std::string folderOf(const std::string& path);                          // "a/b/c.tmx" -> "a/b/"
std::string joinPath(const std::string& folder, const std::string& relative);
std::string lowerCase(std::string s);

}  // namespace minimap
