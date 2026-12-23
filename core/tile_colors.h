// One colour per tile, for the room background (Tiled layers): each tile of a tileset is reduced to the average colour of its
// picture, and a map becomes a small picture with one pixel per tile. Plain C++17, no Fusion dependencies.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "tiled_map.h"

namespace minimap {

using FileReader = std::function<bool(const std::string& path, std::string& bytes)>;

// `src` over `dst`, both 0xAARRGGBB with straight (not premultiplied) alpha
inline uint32_t over(uint32_t dst, uint32_t src) {
	const uint32_t sa = src >> 24;
	if (sa == 255) { return src; }
	if (sa == 0) { return dst; }
	const uint32_t da = dst >> 24;
	if (da == 0) { return src; }
	if (da == 255) {   // over an opaque pixel (the usual case): the same sums with a constant divisor, which is much faster
		uint32_t out = 0xFF000000u;
		for (int shift = 0; shift <= 16; shift += 8) {
			out |= ((((src >> shift) & 255) * sa + ((dst >> shift) & 255) * (255 - sa) + 127) / 255) << shift;
		}
		return out;
	}
	const uint32_t keep = da * (255 - sa) / 255, oa = sa + keep;
	uint32_t out = oa << 24;
	for (int shift = 0; shift <= 16; shift += 8) {
		out |= ((((src >> shift) & 255) * sa + ((dst >> shift) & 255) * keep + oa / 2) / oa) << shift;
	}
	return out;
}

// Decodes a PNG, JPEG, BMP, GIF or TGA file to 0xAARRGGBB pixels. False (and `error`) if it cannot be read.
bool decodeImage(const std::string& bytes, int& width, int& height, std::vector<uint32_t>& pixels, std::string& error);

// The average colour of a part of an image: transparent pixels count less (by their alpha), and the result's alpha is the
// part's average alpha. 0 (transparent) for an empty part.
uint32_t averageColor(const std::vector<uint32_t>& pixels, int imageWidth, int imageHeight, int x, int y, int w, int h);

// Colours of a world's tilesets and image layers on the map grid, read once each and kept (images are dropped once their
// colours are known).
//
// A map becomes one colour per cell (tile position). A tile drawn bigger than a cell (a tile from a collection of images, or
// a tileset with bigger tiles than the map's) colours every cell it covers, as Tiled draws it: from the bottom-left corner of
// its cell, moved by the tileset's offset. A cell covered only in part gets that much alpha.
class TileColors {
public:
	// Colours of the map's tile and image layers named in `layerNames` (comma-separated, any letter case; blank = every
	// visible tile and image layer), bottom layer first, into `out` (map.width * map.height). False and `error` if a tileset or
	// an image cannot be read.
	bool mapPicture(const MapFile& map, const std::string& mapPath, const std::string& layerNames, const FileReader& reader,
	                std::vector<uint32_t>& out, std::string& error);
	void clear() { tilesets_.clear(); }

	// A tile's colours on the map grid: w x h cells, the first one at (x, y) cells from the cell the tile is placed in
	struct TileCells {
		int x = 0, y = 0, w = 0, h = 0;
		std::vector<uint32_t> px;   // empty: the tile has no picture
	};

private:
	struct Colors { std::vector<TileCells> tiles; std::string error; };   // by local tile ID
	std::map<std::string, Colors> tilesets_;   // by tileset (file, or "map path#firstgid" inside a map) and map tile size

	class TileFinder;
	static void drawTileLayer(const TileLayer& layer, const MapFile& map, TileFinder& tiles, uint32_t alpha255, std::vector<uint32_t>& out);
	const Colors& tilesetColors(const Tileset& ts, const std::string& mapPath, int cellW, int cellH, const FileReader& reader);
	static void readColors(const Tileset& ts, int cellW, int cellH, const FileReader& reader, Colors& out);
};

}  // namespace minimap
