#include "render.h"

#include <algorithm>
#include <cmath>

namespace minimap {

static uint32_t dim(uint32_t rgb) { return (rgb >> 1) & 0x7F7F7F; }   // half brightness

Colors Style::colorsFor(const Room& room, uint8_t state) const {
	const int i = state == Visited ? 1 : 0;
	Colors c = (shape == Shape::Cells ? cellColors : shapeColors)[i];
	const auto sec = sections.find(lowerCase(room.section));
	if (!room.section.empty() && sec != sections.end()) { c = sec->second[i]; }
	// Map properties give the visited colour; a known room is drawn at half brightness
	if (room.hasFillColor) { c.fill = i ? room.fillColor : dim(room.fillColor); }
	if (room.hasOutlineColor) { c.outline = i ? room.outlineColor : dim(room.outlineColor); }
	return c;
}

void View::fit(double x, double y, double w, double h) {
	centerX = x + w / 2;
	centerY = y + h / 2;
	if (w > 0 && h > 0 && width > 0 && height > 0) { zoom = std::min(width / w, height / h); }
}

// ------------------------------------------------------------------------------------------------
// Room shape on the dot grid
// ------------------------------------------------------------------------------------------------
void Renderer::buildShape(World& world, int room, const Style& style, RoomShape& shape) {
	const Room& r = world.rooms[room];
	const RoomState& st = world.states[room];
	shape.pieces.clear();
	const bool cells = style.shape == Style::Shape::Cells;
	const int n = std::max(1, style.tilesPerDot);
	if (cells) {
		shape.dotW = std::max(1, style.cellW);
		shape.dotH = std::max(1, style.cellH);
		shape.cols = (r.width + shape.dotW - 1) / shape.dotW;
		shape.rows = (r.height + shape.dotH - 1) / shape.dotH;
	} else {
		shape.dotW = n * r.tileW;
		shape.dotH = n * r.tileH;
		shape.cols = (r.cols + n - 1) / n;
		shape.rows = (r.rows + n - 1) / n;
	}
	const int cols = shape.cols, rows = shape.rows;

	// What each dot shows: 0 = nothing, else its state (Known / Visited). In the collision shape, "wall" dots are mostly solid.
	std::vector<uint8_t> code((size_t)cols * rows, 0), wall((size_t)cols * rows, 0);
	for (int dy = 0; dy < rows; ++dy) {
		for (int dx = 0; dx < cols; ++dx) {
			int tx0, ty0, tx1, ty1;
			if (cells) {
				const int px1 = std::min((dx + 1) * shape.dotW, r.width), py1 = std::min((dy + 1) * shape.dotH, r.height);
				tx0 = dx * shape.dotW / r.tileW; ty0 = dy * shape.dotH / r.tileH;
				tx1 = std::min(r.cols, (px1 + r.tileW - 1) / r.tileW); ty1 = std::min(r.rows, (py1 + r.tileH - 1) / r.tileH);
			} else {
				tx0 = dx * n; ty0 = dy * n;
				tx1 = std::min(r.cols, tx0 + n); ty1 = std::min(r.rows, ty0 + n);
			}
			uint8_t best = Hidden;
			int open = 0, total = 0;
			for (int ty = ty0; ty < ty1; ++ty) {
				for (int tx = tx0; tx < tx1; ++tx) {
					best = std::max(best, st.at(r, tx, ty));
					open += r.isSolid(tx, ty) ? 0 : 1;
					++total;
				}
			}
			const size_t i = (size_t)dy * cols + dx;
			const bool isOpen = cells || open * 2 >= total;
			code[i] = isOpen ? best : (uint8_t)Hidden;
			wall[i] = isOpen ? 0 : 1;
		}
	}
	const auto codeAt = [&](int x, int y) { return code[(size_t)y * cols + x]; };

	// Fills: greedy merge of equal dots into rectangles
	if (style.filled) {
		std::vector<uint8_t> used(code.size(), 0);
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < cols; ++x) {
				const uint8_t c = codeAt(x, y);
				if (!c || used[(size_t)y * cols + x]) { continue; }
				int w = 1;
				while (x + w < cols && codeAt(x + w, y) == c && !used[(size_t)y * cols + x + w]) { ++w; }
				int h = 1;
				for (bool grow = true; grow && y + h < rows; ) {
					for (int i = 0; i < w && grow; ++i) { grow = codeAt(x + i, y + h) == c && !used[(size_t)(y + h) * cols + x + i]; }
					if (grow) { ++h; }
				}
				for (int j = 0; j < h; ++j) { std::fill_n(used.begin() + (size_t)(y + j) * cols + x, w, (uint8_t)1); }
				shape.pieces.push_back({ x, y, x + w, y + h, Fill, c });
			}
		}
	}

	// Outlines. Cells: around what was discovered, room border included. Collision: where open space meets a wall.
	const auto edgeTo = [&](int x, int y) {
		const bool inside = x >= 0 && y >= 0 && x < cols && y < rows;
		if (cells) { return !inside || codeAt(x, y) == Hidden; }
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
// Placing the cached shapes in the map area
// ------------------------------------------------------------------------------------------------
void Renderer::build(World& world, const Style& style, const View& view, std::vector<DrawRect>& out) {
	out.clear();
	if (view.width <= 0 || view.height <= 0 || view.zoom <= 0) { return; }
	cache_.resize(world.rooms.size());
	std::vector<DrawRect> edges;
	const int t = std::max(1, style.outlineWidth);

	const auto add = [&](std::vector<DrawRect>& list, int x0, int y0, int x1, int y1, uint32_t color) {
		x0 = std::max(x0, 0); y0 = std::max(y0, 0);
		x1 = std::min(x1, view.width); y1 = std::min(y1, view.height);
		if (x1 > x0 && y1 > y0) { list.push_back({ x0, y0, x1 - x0, y1 - y0, color }); }
	};

	for (size_t i = 0; i < world.rooms.size(); ++i) {
		const Room& r = world.rooms[i];
		// Skip rooms outside the map area before reading their map
		if (view.toScreenX(r.x + r.width) < 0 || view.toScreenY(r.y + r.height) < 0 || view.toScreenX(r.x) >= view.width || view.toScreenY(r.y) >= view.height) { continue; }
		if (!world.ensureLoaded((int)i) || world.isHidden((int)i)) { continue; }

		RoomShape& shape = cache_[i];
		if (shape.roomVersion != world.states[i].version || shape.styleVersion != style.version) {
			buildShape(world, (int)i, style, shape);
			shape.roomVersion = world.states[i].version;
			shape.styleVersion = style.version;
		}
		const Colors colors[3] = { {}, style.colorsFor(r, Known), style.colorsFor(r, Visited) };
		const auto X = [&](int dot) { return (int)std::floor(view.toScreenX(r.x + std::min(dot * shape.dotW, r.width))); };
		const auto Y = [&](int dot) { return (int)std::floor(view.toScreenY(r.y + std::min(dot * shape.dotH, r.height))); };

		for (const Piece& p : shape.pieces) {
			const Colors& c = colors[p.state];
			switch (p.side) {
			case Fill:   add(out, X(p.x0), Y(p.y0), X(p.x1), Y(p.y1), c.fill); break;
			case Top:    add(edges, X(p.x0), Y(p.y0), X(p.x1), Y(p.y0) + t, c.outline); break;
			case Bottom: add(edges, X(p.x0), Y(p.y0) - t, X(p.x1), Y(p.y0), c.outline); break;
			case Left:   add(edges, X(p.x0), Y(p.y0), X(p.x0) + t, Y(p.y1), c.outline); break;
			case Right:  add(edges, X(p.x0) - t, Y(p.y0), X(p.x0), Y(p.y1), c.outline); break;
			}
		}
	}
	out.insert(out.end(), edges.begin(), edges.end());
}

}  // namespace minimap
