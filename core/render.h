// Turns the world and what was discovered into coloured rectangles in minimap pixels. The extension only has to fill them,
// which it does by stretching a 1x1 surface (DarkEdif's Draw* functions are not implemented).
//
// Each map's shape is worked out once on a grid of blocks (groups of tiles) and cached as merged rectangles. It is rebuilt
// only when the map's state or the style changes; panning and zooming just transform the cached rectangles.
#pragma once
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "world.h"

namespace minimap {

// Colours are 0xRRGGBB; -1 = none (not drawn).
struct Colors {
	int32_t fill = -1, outline = -1;
};

struct Style {
	bool showWalls = true;            // walls (solid tiles) are left out and outlined; false = plain blocks
	bool tileBackground = false;      // their tiles' colours (World::ensurePicture) are drawn over the fill, walls included
	int blockTiles = 1;               // block size in tiles each way; 0 = blockW x blockH pixels (the Fusion window size)
	int blockW = 640, blockH = 480;   // used when blockTiles is 0
	Colors everywhere{ 0x4070B0, 0xE0E8FF };
	int outlineWidth = 1;             // screen pixels, 0 = no outline
	int fillOpacity = 100, outlineOpacity = 100;   // 0..100
	int knownOpacity = 50;            // places revealed by an action but not seen yet: same colours at this opacity (0..100)
	std::map<std::string, Colors> sections, maps;   // set by the game, by lower-case name

	// A map's colours. Each part, in order of precedence: the map's colours set by the game, the map's Tiled colour
	// properties, its section's colours, everywhere.
	Colors colorsFor(const Map& map) const;
};

struct View {
	double centerX = 0, centerY = 0;  // world position at the middle of the minimap
	double zoom = 0.1;                // screen pixels per world pixel
	int width = 0, height = 0;        // minimap size in screen pixels

	double toScreenX(double wx) const { return (wx - centerX) * zoom + width / 2.0; }
	double toScreenY(double wy) const { return (wy - centerY) * zoom + height / 2.0; }
	double toWorldX(double sx) const { return (sx - width / 2.0) / zoom + centerX; }
	double toWorldY(double sy) const { return (sy - height / 2.0) / zoom + centerY; }
	// Zoom and centre so the rectangle fits in the minimap.
	void fit(double x, double y, double w, double h);
};

struct DrawRect {
	int x = 0, y = 0, w = 0, h = 0;   // minimap pixels
	uint32_t color = 0;               // 0xRRGGBB
	int opacity = 100;                // 0..100
	// >= 0: filled with that map's tile colours (Map::picture) instead of `color`. The map's top-left corner is at
	// (mapX, mapY) in minimap pixels; see tileColorAt.
	int map = -1;
	double mapX = 0, mapY = 0;

	bool operator==(const DrawRect& o) const {
		return x == o.x && y == o.y && w == o.w && h == o.h && color == o.color && opacity == o.opacity && map == o.map && mapX == o.mapX && mapY == o.mapY;
	}
};

// The colour (0xAARRGGBB) of a minimap pixel inside a DrawRect filled with a map's tile colours
inline uint32_t tileColorAt(const Map& r, const DrawRect& d, double zoom, int px, int py) {
	const int tx = (int)std::floor((px + 0.5 - d.mapX) / zoom / r.tileW), ty = (int)std::floor((py + 0.5 - d.mapY) / zoom / r.tileH);
	if (tx < 0 || ty < 0 || tx >= r.cols || ty >= r.rows || r.picture.empty()) { return 0; }
	return r.picture.at((size_t)ty * r.cols + tx);
}

class Renderer {
public:
	// Fills `out` with the rectangles for the minimap: all fills first, then all outlines.
	void build(World& world, const Style& style, const View& view, std::vector<DrawRect>& out);
	void clear() { cache_.clear(); }
	// Zoomed out, blocks of tiles smaller than a minimap pixel are joined (2, 4, 8... tiles a side), so a large world is not
	// drawn as thousands of rectangles nobody can see
	bool coarserWhenZoomedOut = true;

private:
	enum Side : uint8_t { Fill, Tiles, Top, Bottom, Left, Right };   // Fill: the fill colour; Tiles: the tiles' colours
	struct Piece {
		int x0, y0, x1, y1;           // block units; edges are lines (x0 == x1 or y0 == y1)
		Side side;
		uint8_t state;                // Known / Visited
	};
	struct RoomShape {
		unsigned mapVersion = ~0u;
		bool showWalls = false, tileBackground = false;
		int blockW = 0, blockH = 0, cols = 0, rows = 0;
		std::vector<Piece> pieces;
	};
	std::vector<std::vector<RoomShape>> cache_;   // per map: one shape per block size used (zooming back needs no rebuild)

	static void buildShape(World& world, int map, const Style& style, bool tiles, RoomShape& shape);
};

}  // namespace minimap
