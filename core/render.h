// Turns the world and what was discovered into coloured rectangles in minimap pixels. The extension only has to fill them,
// which it does by stretching a 1x1 surface (DarkEdif's Draw* functions are not implemented).
//
// Each map's shape is worked out once on a grid of blocks (groups of tiles) and cached as merged rectangles. It is rebuilt
// only when the map's state or the style changes; panning and zooming just transform the cached rectangles.
#pragma once
#include <algorithm>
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
	bool operator==(const Colors& o) const { return fill == o.fill && outline == o.outline; }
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

	bool operator==(const Style& o) const {
		return showWalls == o.showWalls && tileBackground == o.tileBackground && blockTiles == o.blockTiles && blockW == o.blockW
			&& blockH == o.blockH && everywhere == o.everywhere && outlineWidth == o.outlineWidth && fillOpacity == o.fillOpacity
			&& outlineOpacity == o.outlineOpacity && knownOpacity == o.knownOpacity && sections == o.sections && maps == o.maps;
	}
	bool operator!=(const Style& o) const { return !(*this == o); }
};

struct View {
	double centerX = 0, centerY = 0;  // world position at the middle of the minimap
	double zoom = 0.1;                // screen pixels per world pixel
	int width = 0, height = 0;        // minimap size in screen pixels

	// The minimap's top-left corner, in pixels of the zoomed world (world position x zoom). It is snapped to a whole pixel, so
	// a world position stays at the same minimap pixel while the view moves, and the picture can be scrolled (ScrollCanvas).
	double left() const { return std::round(centerX * zoom - width / 2.0); }
	double top() const { return std::round(centerY * zoom - height / 2.0); }

	double toScreenX(double wx) const { return wx * zoom - left(); }
	double toScreenY(double wy) const { return wy * zoom - top(); }
	double toWorldX(double sx) const { return (sx + left()) / zoom; }
	double toWorldY(double sy) const { return (sy + top()) / zoom; }
	// The minimap pixel holding a world position. Rounded down to a whole pixel of the zoomed world before the corner is
	// taken away, so a position lands on the same pixel of the picture whatever the view's corner (no rounding difference).
	int pixelX(double wx) const { return toPixel(std::floor(wx * zoom) - left()); }
	int pixelY(double wy) const { return toPixel(std::floor(wy * zoom) - top()); }
	// The world position at the middle of a minimap pixel, worked out the same way
	double pixelCentreX(int px) const { return (px + left() + 0.5) / zoom; }
	double pixelCentreY(int py) const { return (py + top() + 0.5) / zoom; }
	// Zoom and centre so the rectangle fits in the minimap.
	void fit(double x, double y, double w, double h);

private:
	static int toPixel(double v) { return (int)std::max(-1e9, std::min(v, 1e9)); }   // far outside the minimap stays outside
};

struct DrawRect {
	int x = 0, y = 0, w = 0, h = 0;   // minimap pixels
	uint32_t color = 0;               // 0xRRGGBB
	int opacity = 100;                // 0..100
	int map = -1;                     // >= 0: filled with that map's tile colours (Map::picture) instead of `color`

	bool operator==(const DrawRect& o) const {
		return x == o.x && y == o.y && w == o.w && h == o.h && color == o.color && opacity == o.opacity && map == o.map;
	}
};

// The tile of a map under the middle of a minimap pixel column / row; may be outside the map
inline int tileColumnAt(const Map& r, const View& view, int px) { return (int)std::floor((view.pixelCentreX(px) - r.x) / r.tileW); }
inline int tileRowAt(const Map& r, const View& view, int py) { return (int)std::floor((view.pixelCentreY(py) - r.y) / r.tileH); }
// The colour (0xAARRGGBB) of a minimap pixel filled with a map's tile colours; 0 outside the map
inline uint32_t tileColorAt(const Map& r, const View& view, int px, int py) {
	const int tx = tileColumnAt(r, view, px), ty = tileRowAt(r, view, py);
	if (tx < 0 || ty < 0 || tx >= r.cols || ty >= r.rows || r.picture.empty()) { return 0; }
	return r.picture.at((size_t)ty * r.cols + tx);
}

// An area of the minimap, in minimap pixels (x1 and y1 excluded)
struct PixelBox {
	int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	bool empty() const { return x1 <= x0 || y1 <= y0; }
	long long size() const { return empty() ? 0 : (long long)(x1 - x0) * (y1 - y0); }
	PixelBox clippedTo(int width, int height) const { return { std::max(x0, 0), std::max(y0, 0), std::min(x1, width), std::min(y1, height) }; }
	bool operator==(const PixelBox& o) const { return x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1; }
};

class Renderer {
public:
	// Fills `out` with the rectangles for the minimap: all fills first, then all outlines.
	void build(World& world, const Style& style, const View& view, std::vector<DrawRect>& out);
	// The part of the minimap whose rectangles a change can alter: the blocks holding the changed tiles, and the outline
	// width around them (the outlines of the blocks next to them). Empty if it is outside the minimap.
	PixelBox changedArea(const World& world, const Style& style, const View& view, const MapChange& change) const;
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
	// A map's shape at one block size: the pieces to draw, worked out in chunks of kChunk x kChunk blocks. A chunk is worked
	// out when it is first drawn, and again only after one of its tiles changed, so discovering a few tiles of a huge map costs
	// as little as on a small one.
	static constexpr int kChunk = 32;
	struct Chunk {
		bool upToDate = false;        // `pieces`
		std::vector<Piece> pieces;
		std::vector<uint8_t> blocks;  // kChunk * kChunk bytes of what each block shows (see Block), empty until needed
	};
	struct RoomShape {
		int blockW = 0, blockH = 0;   // block size in world pixels
		bool walls = false;           // blocks that are mostly solid are walls
		bool tiles = false;           // with the tiles' colours
		int mapCols = 0, mapRows = 0; // the map's size in tiles when the chunks were made
		int cols = 0, rows = 0;       // blocks
		int chunkCols = 0, chunkRows = 0;
		std::vector<Chunk> chunks;
	};
	// A byte a block: the highest Reveal value of its tiles, and whether it is a wall
	enum Block : uint8_t { StateBits = 3, Wall = 4, NotKnownYet = 0xFF };

	std::vector<std::vector<RoomShape>> cache_;   // per map: one shape per block size used (zooming back needs no rebuild)
	unsigned long long seen_ = 0;                 // World::changes taken over in cache_ (applyChanges)
	std::vector<MapChange> changes_;

	void applyChanges(const World& world);
	RoomShape& shapeOf(const Map& map, int index, int blockW, int blockH, bool walls, bool tiles);
	static void forgetTiles(const Map& map, RoomShape& shape, const MapChange& change);
	static uint8_t readBlock(const Map& map, const MapState& state, const RoomShape& shape, int bx, int by);
	static uint8_t blockAt(const Map& map, const MapState& state, RoomShape& shape, int bx, int by);
	static void buildChunk(const Map& map, const MapState& state, RoomShape& shape, int cx, int cy);
	// The block size of a map (world pixels) at this zoom
	void blockSize(const Map& map, const Style& style, const View& view, int& blockW, int& blockH) const;
};

}  // namespace minimap
