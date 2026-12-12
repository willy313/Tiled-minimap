// Turns the world and what was discovered into coloured rectangles in map-area pixels. The extension only has to fill them,
// which it does by stretching a 1x1 surface (DarkEdif's Draw* functions are not implemented).
//
// Each room's shape is worked out once on a grid of "dots" (cells, or groups of tiles) and cached as merged rectangles. It is
// rebuilt only when the room's state or the style changes; panning and zooming just transform the cached rectangles.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "world.h"

namespace minimap {

struct Colors {
	uint32_t fill = 0, outline = 0;   // 0xRRGGBB
};

struct Style {
	enum class Shape { Cells = 0, Collision = 1 };
	Shape shape = Shape::Cells;
	int cellW = 640, cellH = 480;     // cell size in world pixels (cells shape and "as visited" reveal)
	int tilesPerDot = 1;              // collision shape resolution: one map dot covers this many tiles each way
	bool filled = true;               // false = outlines only
	int outlineWidth = 1;             // screen pixels
	// Default colours, [0] = known (revealed by an action), [1] = visited
	using StateColors = std::array<Colors, 2>;
	StateColors cellColors = { { { 0x283850, 0x506080 }, { 0x3060A0, 0xD0E0FF } } };
	StateColors shapeColors = { { { 0x404858, 0x707888 }, { 0x4070B0, 0xE0E8FF } } };
	std::map<std::string, StateColors> sections;   // per section (lower case name); overrides the defaults
	unsigned version = 0;             // bump after changing anything above

	// Colours for a room and state (Known / Visited): map properties, then section, then defaults.
	Colors colorsFor(const Room& room, uint8_t state) const;
};

struct View {
	double centerX = 0, centerY = 0;  // world position at the middle of the map area
	double zoom = 0.1;                // screen pixels per world pixel
	int width = 0, height = 0;        // map area size in screen pixels

	double toScreenX(double wx) const { return (wx - centerX) * zoom + width / 2.0; }
	double toScreenY(double wy) const { return (wy - centerY) * zoom + height / 2.0; }
	double toWorldX(double sx) const { return (sx - width / 2.0) / zoom + centerX; }
	double toWorldY(double sy) const { return (sy - height / 2.0) / zoom + centerY; }
	// Zoom and centre so the rectangle fits in the map area.
	void fit(double x, double y, double w, double h);
};

struct DrawRect {
	int x = 0, y = 0, w = 0, h = 0;   // map-area pixels
	uint32_t color = 0;               // 0xRRGGBB
};

class Renderer {
public:
	// Fills `out` with the rectangles for the map area: all fills first, then all outlines.
	void build(World& world, const Style& style, const View& view, std::vector<DrawRect>& out);
	void clear() { cache_.clear(); }

private:
	enum Side : uint8_t { Fill, Top, Bottom, Left, Right };
	struct Piece {
		int x0, y0, x1, y1;           // dot units; edges are lines (x0 == x1 or y0 == y1)
		Side side;
		uint8_t state;                // Known / Visited
	};
	struct RoomShape {
		unsigned roomVersion = ~0u, styleVersion = ~0u;
		int dotW = 1, dotH = 1, cols = 0, rows = 0;
		std::vector<Piece> pieces;
	};
	std::vector<RoomShape> cache_;

	static void buildShape(World& world, int room, const Style& style, RoomShape& shape);
};

}  // namespace minimap
