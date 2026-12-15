#include "render.h"

#include <algorithm>
#include <cmath>

namespace minimap {

Colors Style::colorsFor(const Map& map) const {
	Colors c = everywhere;
	const auto sec = sections.find(lowerCase(map.section));
	if (!map.section.empty() && sec != sections.end()) { c = sec->second; }
	if (map.hasFillColor) { c.fill = (int32_t)map.fillColor; }
	if (map.hasOutlineColor) { c.outline = (int32_t)map.outlineColor; }
	const auto own = maps.find(lowerCase(map.name));
	if (own != maps.end()) { c = own->second; }
	return c;
}

void View::fit(double x, double y, double w, double h) {
	centerX = x + w / 2;
	centerY = y + h / 2;
	if (w > 0 && h > 0 && width > 0 && height > 0) { zoom = std::min(width / w, height / h); }
}

// ------------------------------------------------------------------------------------------------
// Map shape on the block grid
// ------------------------------------------------------------------------------------------------
void Renderer::buildShape(World& world, int map, const Style& style, bool tiles, RoomShape& shape) {
	const Map& r = world.maps[map];
	const MapState& st = world.states[map];
	shape.pieces.clear();
	// Block size in world pixels (set by the caller): a number of tiles, or a fixed pixel size (the Fusion window)
	shape.cols = (r.width + shape.blockW - 1) / shape.blockW;
	shape.rows = (r.height + shape.blockH - 1) / shape.blockH;
	const int cols = shape.cols, rows = shape.rows;

	// What each block shows: 0 = nothing, else its state (Known / Visited). With walls shown, "wall" blocks are mostly solid
	// and are left out.
	// `fill`: where the tiles' colours are drawn: the same, but walls too (with their tiles). The fill colour stays inside.
	std::vector<uint8_t> code((size_t)cols * rows, 0), wall((size_t)cols * rows, 0), fill((size_t)cols * rows, 0);
	// Walls need blocks of tiles: a screen-sized block is almost never mostly wall, so a lone block or two became a "wall"
	const bool walls = style.showWalls && style.blockTiles > 0;
	for (int by = 0; by < rows; ++by) {
		for (int bx = 0; bx < cols; ++bx) {
			const int px1 = std::min((bx + 1) * shape.blockW, r.width), py1 = std::min((by + 1) * shape.blockH, r.height);
			const int tx0 = bx * shape.blockW / r.tileW, ty0 = by * shape.blockH / r.tileH;
			const int tx1 = std::min(r.cols, (px1 + r.tileW - 1) / r.tileW), ty1 = std::min(r.rows, (py1 + r.tileH - 1) / r.tileH);
			uint8_t best = Hidden;
			int open = 0, total = 0;
			for (int ty = ty0; ty < ty1; ++ty) {
				for (int tx = tx0; tx < tx1; ++tx) {
					best = std::max(best, st.at(r, tx, ty));
					open += r.isSolid(tx, ty) ? 0 : 1;
					++total;
				}
			}
			const size_t i = (size_t)by * cols + bx;
			const bool isOpen = !walls || open * 2 >= total;
			code[i] = isOpen ? best : (uint8_t)Hidden;
			wall[i] = isOpen ? 0 : 1;
			fill[i] = isOpen || tiles ? best : (uint8_t)Hidden;
		}
	}
	const auto codeAt = [&](int x, int y) { return code[(size_t)y * cols + x]; };

	// Fills: greedy merge of equal blocks into rectangles. The fill colour covers the open blocks; the tiles' colours (drawn
	// over it) also cover the walls.
	const auto merge = [&](const std::vector<uint8_t>& grid, Side side) {
		const auto fillAt = [&](int x, int y) { return grid[(size_t)y * cols + x]; };
		std::vector<uint8_t> used(grid.size(), 0);
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < cols; ++x) {
				const uint8_t c = fillAt(x, y);
				if (!c || used[(size_t)y * cols + x]) { continue; }
				int w = 1;
				while (x + w < cols && fillAt(x + w, y) == c && !used[(size_t)y * cols + x + w]) { ++w; }
				int h = 1;
				for (bool grow = true; grow && y + h < rows; ) {
					for (int i = 0; i < w && grow; ++i) { grow = fillAt(x + i, y + h) == c && !used[(size_t)(y + h) * cols + x + i]; }
					if (grow) { ++h; }
				}
				for (int j = 0; j < h; ++j) { std::fill_n(used.begin() + (size_t)(y + j) * cols + x, w, (uint8_t)1); }
				shape.pieces.push_back({ x, y, x + w, y + h, side, c });
			}
		}
	};
	merge(code, Fill);
	if (tiles) { merge(fill, Tiles); }

	// Outlines. Plain blocks: around what was discovered, map border included. Walls shown: where open space meets a wall.
	const auto edgeTo = [&](int x, int y) {
		const bool inside = x >= 0 && y >= 0 && x < cols && y < rows;
		if (!walls) { return !inside || codeAt(x, y) == Hidden; }
		return inside && wall[(size_t)y * cols + x] != 0;
	};
	// Horizontal edges, merged along each row
	for (int y = 0; y < rows; ++y) {
		for (Side side : { Top, Bottom }) {
			const int ny = side == Top ? y - 1 : y + 1, line = side == Top ? y : y + 1;
			for (int x = 0; x < cols; ) {
				const uint8_t c = codeAt(x, y);
				if (!c || !edgeTo(x, ny)) { ++x; continue; }
				int end = x + 1;
				while (end < cols && codeAt(end, y) == c && edgeTo(end, ny)) { ++end; }
				shape.pieces.push_back({ x, line, end, line, side, c });
				x = end;
			}
		}
	}
	// Vertical edges, merged along each column
	for (int x = 0; x < cols; ++x) {
		for (Side side : { Left, Right }) {
			const int nx = side == Left ? x - 1 : x + 1, line = side == Left ? x : x + 1;
			for (int y = 0; y < rows; ) {
				const uint8_t c = codeAt(x, y);
				if (!c || !edgeTo(nx, y)) { ++y; continue; }
				int end = y + 1;
				while (end < rows && codeAt(x, end) == c && edgeTo(nx, end)) { ++end; }
				shape.pieces.push_back({ line, y, line, end, side, c });
				y = end;
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// Placing the cached shapes in the minimap
// ------------------------------------------------------------------------------------------------
void Renderer::build(World& world, const Style& style, const View& view, std::vector<DrawRect>& out) {
	out.clear();
	if (view.width <= 0 || view.height <= 0 || view.zoom <= 0) { return; }
	cache_.resize(world.maps.size());
	std::vector<DrawRect> edges;
	const int t = style.outlineWidth;

	const auto add = [&](std::vector<DrawRect>& list, int x0, int y0, int x1, int y1, int32_t color, int opacity) {
		x0 = std::max(x0, 0); y0 = std::max(y0, 0);
		x1 = std::min(x1, view.width); y1 = std::min(y1, view.height);
		if (color < 0 || opacity <= 0 || x1 <= x0 || y1 <= y0) { return false; }
		list.push_back({ x0, y0, x1 - x0, y1 - y0, (uint32_t)color, opacity });
		return true;
	};

	for (size_t i = 0; i < world.maps.size(); ++i) {
		const Map& r = world.maps[i];
		// Skip maps outside the minimap before reading them
		if (view.toScreenX(r.x + r.width) < 0 || view.toScreenY(r.y + r.height) < 0 || view.toScreenX(r.x) >= view.width || view.toScreenY(r.y) >= view.height) { continue; }
		if (!world.ensureLoaded((int)i)) { continue; }

		// Tile colours, or the fill colour if the map's picture cannot be made (its error is reported by the extension)
		const bool tiles = style.tileBackground && world.ensurePicture((int)i);
		int blockW = style.blockTiles > 0 ? style.blockTiles * r.tileW : std::max(1, style.blockW);
		int blockH = style.blockTiles > 0 ? style.blockTiles * r.tileH : std::max(1, style.blockH);
		if (coarserWhenZoomedOut) {
			while (std::min(blockW, blockH) * view.zoom < 1 && blockW < r.width && blockH < r.height) { blockW *= 2; blockH *= 2; }
		}
		std::vector<RoomShape>& shapes = cache_[i];
		auto found = std::find_if(shapes.begin(), shapes.end(), [&](const RoomShape& s) { return s.blockW == blockW && s.blockH == blockH; });
		if (found == shapes.end()) {
			if (shapes.size() >= 8) { shapes.erase(shapes.begin()); }   // at most 8 block sizes a map (the window size can change)
			shapes.emplace_back();
			found = shapes.end() - 1;
		}
		RoomShape& shape = *found;
		if (shape.mapVersion != world.states[i].version || shape.showWalls != style.showWalls || shape.tileBackground != tiles
		    || shape.blockW != blockW || shape.blockH != blockH) {
			shape.blockW = blockW;
			shape.blockH = blockH;
			shape.showWalls = style.showWalls;
			shape.tileBackground = tiles;
			buildShape(world, (int)i, style, tiles, shape);
			shape.mapVersion = world.states[i].version;
		}
		const Colors c = style.colorsFor(r);
		const int32_t outline = t > 0 ? c.outline : -1;
		const auto X = [&](int b) { return (int)std::floor(view.toScreenX(r.x + std::min(b * shape.blockW, r.width))); };
		const auto Y = [&](int b) { return (int)std::floor(view.toScreenY(r.y + std::min(b * shape.blockH, r.height))); };

		const auto scaled = [](int a, int b) { return (a * b + 50) / 100; };
		for (const Piece& p : shape.pieces) {
			const int op = p.state == Visited ? 100 : style.knownOpacity;
			const int lineOp = scaled(op, style.outlineOpacity);
			switch (p.side) {
			case Fill:
				add(out, X(p.x0), Y(p.y0), X(p.x1), Y(p.y1), c.fill, scaled(op, style.fillOpacity));
				break;
			case Tiles:   // over the fill (pieces come after the fills): see-through tiles show it
				if (add(out, X(p.x0), Y(p.y0), X(p.x1), Y(p.y1), 0, op)) {
					out.back().map = (int)i;
					out.back().mapX = view.toScreenX(r.x);
					out.back().mapY = view.toScreenY(r.y);
				}
				break;
			case Top:    add(edges, X(p.x0), Y(p.y0), X(p.x1), Y(p.y0) + t, outline, lineOp); break;
			case Bottom: add(edges, X(p.x0), Y(p.y0) - t, X(p.x1), Y(p.y0), outline, lineOp); break;
			case Left:   add(edges, X(p.x0), Y(p.y0), X(p.x0) + t, Y(p.y1), outline, lineOp); break;
			case Right:  add(edges, X(p.x0) - t, Y(p.y0), X(p.x0), Y(p.y1), outline, lineOp); break;
			}
		}
	}
	out.insert(out.end(), edges.begin(), edges.end());
}

}  // namespace minimap
