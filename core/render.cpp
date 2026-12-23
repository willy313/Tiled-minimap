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
// The shape of a map: its blocks, then the pieces of each chunk
// ------------------------------------------------------------------------------------------------
uint8_t Renderer::readBlock(const Map& r, const MapState& st, const RoomShape& shape, int bx, int by) {
	const int px1 = std::min((bx + 1) * shape.blockW, r.width), py1 = std::min((by + 1) * shape.blockH, r.height);
	const int tx0 = bx * shape.blockW / r.tileW, ty0 = by * shape.blockH / r.tileH;
	const int tx1 = std::min(r.cols, (px1 + r.tileW - 1) / r.tileW), ty1 = std::min(r.rows, (py1 + r.tileH - 1) / r.tileH);
	const bool hasTiles = st.tiles.size() == r.solid.size();   // what was discovered (empty until the map is read)
	uint8_t state = Hidden;
	int open = 0;
	const int total = std::max(0, tx1 - tx0) * std::max(0, ty1 - ty0);
	for (int ty = ty0; ty < ty1; ++ty) {
		const size_t row = (size_t)ty * r.cols;
		for (int tx = tx0; tx < tx1; ++tx) {
			if (hasTiles) { state = std::max(state, st.tiles.get(row + tx)); }
			open += r.solid.get(row + tx) == 0;
		}
	}
	return (uint8_t)(state | (shape.walls && open * 2 < total ? Wall : 0));
}

uint8_t Renderer::blockAt(const Map& r, const MapState& st, RoomShape& shape, int bx, int by) {
	std::vector<uint8_t>& blocks = shape.chunks[(size_t)(by / kChunk) * shape.chunkCols + bx / kChunk].blocks;
	if (blocks.empty()) { blocks.assign((size_t)kChunk * kChunk, NotKnownYet); }
	uint8_t& block = blocks[(size_t)(by % kChunk) * kChunk + bx % kChunk];
	if (block == NotKnownYet) { block = readBlock(r, st, shape, bx, by); }
	return block;
}

namespace {

// The blocks of one chunk and a ring of one block around it, to see which blocks border what
template <int Size>
struct BlockWindow {
	uint8_t state[Size + 2][Size + 2];   // Reveal value; Hidden outside the map
	bool wall[Size + 2][Size + 2];
	uint8_t stateAt(int x, int y) const { return state[y + 1][x + 1]; }
	bool wallAt(int x, int y) const { return wall[y + 1][x + 1]; }
};

// Greedy merge: covers the blocks of a w x h grid with rectangles of equal blocks. valueAt(x, y): 0 = nothing there.
template <int Size, class ValueAt, class Add>
void mergeBlocks(int w, int h, ValueAt valueAt, Add add) {
	bool used[Size][Size] = {};
	const auto fits = [&](int x, int y, uint8_t v) { return !used[y][x] && valueAt(x, y) == v; };
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const uint8_t v = valueAt(x, y);
			if (!v || used[y][x]) { continue; }
			int x1 = x + 1, y1 = y + 1;
			while (x1 < w && fits(x1, y, v)) { ++x1; }
			const auto rowFits = [&](int row) {
				for (int i = x; i < x1; ++i) { if (!fits(i, row, v)) { return false; } }
				return true;
			};
			while (y1 < h && rowFits(y1)) { ++y1; }
			for (int j = y; j < y1; ++j) { std::fill(used[j] + x, used[j] + x1, true); }
			add(x, y, x1, y1, v);
		}
	}
}

// Runs of equal values that are not 0 in valueAt(0 .. count - 1)
template <class ValueAt, class Add>
void mergeRun(int count, ValueAt valueAt, Add add) {
	for (int i = 0; i < count; ) {
		const uint8_t v = valueAt(i);
		int end = i + 1;
		while (end < count && valueAt(end) == v) { ++end; }
		if (v) { add(i, end, v); }
		i = end;
	}
}

}  // namespace

void Renderer::buildChunk(const Map& r, const MapState& st, RoomShape& shape, int cx, int cy) {
	const int left = cx * kChunk, top = cy * kChunk;   // the chunk's first block
	const int w = std::min(kChunk, shape.cols - left), h = std::min(kChunk, shape.rows - top);
	BlockWindow<kChunk> window;
	for (int y = -1; y <= h; ++y) {
		for (int x = -1; x <= w; ++x) {
			const int bx = left + x, by = top + y;
			const bool inside = bx >= 0 && by >= 0 && bx < shape.cols && by < shape.rows;
			const uint8_t block = inside ? blockAt(r, st, shape, bx, by) : (uint8_t)Hidden;
			window.state[y + 1][x + 1] = block & StateBits;
			window.wall[y + 1][x + 1] = (block & Wall) != 0;
		}
	}
	Chunk& chunk = shape.chunks[(size_t)cy * shape.chunkCols + cx];
	chunk.pieces.clear();
	const auto add = [&](int x0, int y0, int x1, int y1, Side side, uint8_t state) {
		chunk.pieces.push_back({ left + x0, top + y0, left + x1, top + y1, side, state });
	};

	// Fills: the fill colour covers the open blocks; the tiles' colours (drawn over it) also cover the walls
	const auto openAt = [&](int x, int y) { return window.wallAt(x, y) ? (uint8_t)Hidden : window.stateAt(x, y); };
	const auto anyAt = [&](int x, int y) { return window.stateAt(x, y); };
	mergeBlocks<kChunk>(w, h, openAt, [&](int x0, int y0, int x1, int y1, uint8_t v) { add(x0, y0, x1, y1, Fill, v); });
	if (shape.tiles) { mergeBlocks<kChunk>(w, h, anyAt, [&](int x0, int y0, int x1, int y1, uint8_t v) { add(x0, y0, x1, y1, Tiles, v); }); }

	// Outlines. Walls shown: where open space meets a wall. Else around what was discovered, map border included.
	const auto outlined = [&](int x, int y, int nextX, int nextY) {
		const bool edge = shape.walls ? window.wallAt(nextX, nextY) : window.stateAt(nextX, nextY) == Hidden;
		return edge ? openAt(x, y) : (uint8_t)Hidden;
	};
	for (int y = 0; y < h; ++y) {
		mergeRun(w, [&](int x) { return outlined(x, y, x, y - 1); }, [&](int x0, int x1, uint8_t v) { add(x0, y, x1, y, Top, v); });
		mergeRun(w, [&](int x) { return outlined(x, y, x, y + 1); }, [&](int x0, int x1, uint8_t v) { add(x0, y + 1, x1, y + 1, Bottom, v); });
	}
	for (int x = 0; x < w; ++x) {
		mergeRun(h, [&](int y) { return outlined(x, y, x - 1, y); }, [&](int y0, int y1, uint8_t v) { add(x, y0, x, y1, Left, v); });
		mergeRun(h, [&](int y) { return outlined(x, y, x + 1, y); }, [&](int y0, int y1, uint8_t v) { add(x + 1, y0, x + 1, y1, Right, v); });
	}
	chunk.upToDate = true;
}

// ------------------------------------------------------------------------------------------------
// Keeping the shapes up to date
// ------------------------------------------------------------------------------------------------
// The blocks holding the changed tiles are read again when next needed. Their chunks are worked out again, and those of the
// blocks next to them, whose outlines depend on them.
void Renderer::forgetTiles(const Map& r, RoomShape& shape, const MapChange& change) {
	if (change.wholeMap || !r.loaded) {
		for (Chunk& c : shape.chunks) { c = Chunk(); }
		return;
	}
	const int tx0 = std::clamp(change.tx0, 0, r.cols), ty0 = std::clamp(change.ty0, 0, r.rows);
	const int tx1 = std::clamp(change.tx1, 0, r.cols), ty1 = std::clamp(change.ty1, 0, r.rows);
	if (tx1 <= tx0 || ty1 <= ty0) { return; }
	const int bx0 = tx0 * r.tileW / shape.blockW, by0 = ty0 * r.tileH / shape.blockH;
	const int bx1 = std::min(shape.cols, (tx1 * r.tileW + shape.blockW - 1) / shape.blockW);
	const int by1 = std::min(shape.rows, (ty1 * r.tileH + shape.blockH - 1) / shape.blockH);
	for (int cy = std::max(by0 - 1, 0) / kChunk; cy < shape.chunkRows && cy * kChunk <= by1; ++cy) {
		for (int cx = std::max(bx0 - 1, 0) / kChunk; cx < shape.chunkCols && cx * kChunk <= bx1; ++cx) {
			Chunk& chunk = shape.chunks[(size_t)cy * shape.chunkCols + cx];
			chunk.upToDate = false;
			if (chunk.blocks.empty()) { continue; }
			const int x0 = std::max(bx0 - cx * kChunk, 0), x1 = std::min(bx1 - cx * kChunk, kChunk);
			for (int y = std::max(by0 - cy * kChunk, 0); y < std::min(by1 - cy * kChunk, kChunk) && x0 < x1; ++y) {
				std::fill_n(chunk.blocks.begin() + (size_t)y * kChunk + x0, x1 - x0, (uint8_t)NotKnownYet);
			}
		}
	}
}

void Renderer::applyChanges(const World& world) {
	if (!world.changesSince(seen_, changes_)) {
		cache_.clear();   // another world, or too many changes to know them all
	} else {
		for (const MapChange& c : changes_) {
			if (c.map < 0 || c.map >= (int)cache_.size()) { continue; }
			for (RoomShape& shape : cache_[c.map]) { forgetTiles(world.maps[c.map], shape, c); }
		}
	}
	cache_.resize(world.maps.size());
	seen_ = world.changes;
}

Renderer::RoomShape& Renderer::shapeOf(const Map& r, int index, int blockW, int blockH, bool walls, bool tiles) {
	std::vector<RoomShape>& shapes = cache_[index];
	auto found = std::find_if(shapes.begin(), shapes.end(), [&](const RoomShape& s) { return s.blockW == blockW && s.blockH == blockH; });
	if (found == shapes.end()) {
		if (shapes.size() >= 8) { shapes.erase(shapes.begin()); }   // at most 8 block sizes a map (the window size can change)
		shapes.emplace_back();
		found = shapes.end() - 1;
	}
	RoomShape& shape = *found;
	if (shape.blockW != blockW || shape.walls != walls || shape.tiles != tiles || shape.mapCols != r.cols || shape.mapRows != r.rows) {
		shape = RoomShape();
		shape.blockW = blockW;
		shape.blockH = blockH;
		shape.walls = walls;
		shape.tiles = tiles;
		shape.mapCols = r.cols;
		shape.mapRows = r.rows;
		shape.cols = (r.width + blockW - 1) / blockW;
		shape.rows = (r.height + blockH - 1) / blockH;
		shape.chunkCols = (shape.cols + kChunk - 1) / kChunk;
		shape.chunkRows = (shape.rows + kChunk - 1) / kChunk;
		shape.chunks.resize((size_t)shape.chunkCols * shape.chunkRows);
	}
	return shape;
}

void Renderer::blockSize(const Map& r, const Style& style, const View& view, int& blockW, int& blockH) const {
	blockW = style.blockTiles > 0 ? style.blockTiles * r.tileW : std::max(1, style.blockW);
	blockH = style.blockTiles > 0 ? style.blockTiles * r.tileH : std::max(1, style.blockH);
	if (coarserWhenZoomedOut) {
		while (std::min(blockW, blockH) * view.zoom < 1 && blockW < r.width && blockH < r.height) { blockW *= 2; blockH *= 2; }
	}
}

PixelBox Renderer::changedArea(const World& world, const Style& style, const View& view, const MapChange& change) const {
	const Map& r = world.maps[change.map];
	double x0 = r.x, y0 = r.y, x1 = (double)r.x + r.width, y1 = (double)r.y + r.height;   // world pixels
	if (!change.wholeMap && r.loaded && r.tileW > 0 && r.tileH > 0) {
		int bw, bh;
		blockSize(r, style, view, bw, bh);
		const auto floorDiv = [](long long a, long long b) { return a >= 0 ? a / b : -((-a + b - 1) / b); };
		// The blocks holding the tiles
		const long long bx0 = floorDiv((long long)change.tx0 * r.tileW, bw), by0 = floorDiv((long long)change.ty0 * r.tileH, bh);
		const long long bx1 = floorDiv((long long)change.tx1 * r.tileW + bw - 1, bw), by1 = floorDiv((long long)change.ty1 * r.tileH + bh - 1, bh);
		x0 = r.x + std::clamp<double>((double)bx0 * bw, 0, r.width); y0 = r.y + std::clamp<double>((double)by0 * bh, 0, r.height);
		x1 = r.x + std::clamp<double>((double)bx1 * bw, 0, r.width); y1 = r.y + std::clamp<double>((double)by1 * bh, 0, r.height);
	}
	// A block's outline is drawn inside the block, along the side facing a wall or the void. A change can add or remove one
	// in the blocks next to it, along the side they share: up to the outline width from the changed blocks.
	const int margin = std::max(style.outlineWidth, 0);
	const PixelBox box{ view.pixelX(x0) - margin, view.pixelY(y0) - margin, view.pixelX(x1) + margin, view.pixelY(y1) + margin };
	return box.clippedTo(view.width, view.height);
}

// ------------------------------------------------------------------------------------------------
// Placing the cached shapes in the minimap
// ------------------------------------------------------------------------------------------------
void Renderer::build(World& world, const Style& style, const View& view, std::vector<DrawRect>& out) {
	out.clear();
	if (view.width <= 0 || view.height <= 0 || view.zoom <= 0) { return; }
	const int t = style.outlineWidth;
	// Walls need blocks of tiles: a screen-sized block is almost never mostly wall, so a lone block or two became a "wall"
	const bool walls = style.showWalls && style.blockTiles > 0;

	// The maps in view, read now if needed (which counts as a change of the world). `tiles`: with the tiles' colours, or the
	// fill colour if the map's picture cannot be made (its error is reported by the extension).
	struct Visible { int map; PixelBox inside; bool tiles; };
	std::vector<Visible> visible;
	for (size_t i = 0; i < world.maps.size(); ++i) {
		// Each map is drawn inside its own rectangle only (an outline wider than a tiny map stays in it), cut to the minimap
		const auto box = [&] {
			const Map& r = world.maps[i];
			return PixelBox{ view.pixelX(r.x), view.pixelY(r.y), view.pixelX(r.x + r.width), view.pixelY(r.y + r.height) }.clippedTo(view.width, view.height);
		};
		if (box().empty() || !world.ensureLoaded((int)i)) { continue; }
		visible.push_back({ (int)i, box(), style.tileBackground && world.ensurePicture((int)i) });
	}
	applyChanges(world);

	std::vector<DrawRect> edges;   // drawn after every map's fills
	for (const Visible& v : visible) {
		const Map& r = world.maps[v.map];
		int blockW, blockH;
		blockSize(r, style, view, blockW, blockH);
		RoomShape& shape = shapeOf(r, v.map, blockW, blockH, walls, v.tiles);
		const Colors c = style.colorsFor(r);
		const int32_t outline = t > 0 ? c.outline : -1;
		const auto add = [&](std::vector<DrawRect>& list, int x0, int y0, int x1, int y1, int32_t color, int opacity) {
			x0 = std::max(x0, v.inside.x0); y0 = std::max(y0, v.inside.y0);
			x1 = std::min(x1, v.inside.x1); y1 = std::min(y1, v.inside.y1);
			if (color < 0 || opacity <= 0 || x1 <= x0 || y1 <= y0) { return false; }
			list.push_back({ x0, y0, x1 - x0, y1 - y0, (uint32_t)color, opacity });
			return true;
		};
		const auto X = [&](int b) { return view.pixelX(r.x + (double)std::min((long long)b * shape.blockW, (long long)r.width)); };
		const auto Y = [&](int b) { return view.pixelY(r.y + (double)std::min((long long)b * shape.blockH, (long long)r.height)); };
		const auto scaled = [](int a, int b) { return (a * b + 50) / 100; };
		const auto place = [&](const Piece& p) {
			const int op = p.state == Visited ? 100 : style.knownOpacity;
			const int lineOp = scaled(op, style.outlineOpacity);
			switch (p.side) {
			case Fill:
				add(out, X(p.x0), Y(p.y0), X(p.x1), Y(p.y1), c.fill, scaled(op, style.fillOpacity));
				break;
			case Tiles:   // over the fill (pieces come after the fills): see-through tiles show it
				if (add(out, X(p.x0), Y(p.y0), X(p.x1), Y(p.y1), 0, op)) { out.back().map = v.map; }
				break;
			case Top:    add(edges, X(p.x0), Y(p.y0), X(p.x1), Y(p.y0) + t, outline, lineOp); break;
			case Bottom: add(edges, X(p.x0), Y(p.y0) - t, X(p.x1), Y(p.y0), outline, lineOp); break;
			case Left:   add(edges, X(p.x0), Y(p.y0), X(p.x0) + t, Y(p.y1), outline, lineOp); break;
			case Right:  add(edges, X(p.x0) - t, Y(p.y0), X(p.x0), Y(p.y1), outline, lineOp); break;
			}
		};
		// Only the chunks in view. An outline wider than its block reaches into the chunks next to it.
		const int reach = std::max(t, 0);
		for (int cy = 0; cy < shape.chunkRows; ++cy) {
			if (Y(cy * kChunk) - reach >= v.inside.y1 || Y((cy + 1) * kChunk) + reach <= v.inside.y0) { continue; }
			for (int cx = 0; cx < shape.chunkCols; ++cx) {
				if (X(cx * kChunk) - reach >= v.inside.x1 || X((cx + 1) * kChunk) + reach <= v.inside.x0) { continue; }
				Chunk& chunk = shape.chunks[(size_t)cy * shape.chunkCols + cx];
				if (!chunk.upToDate) { buildChunk(r, world.states[v.map], shape, cx, cy); }
				for (const Piece& p : chunk.pieces) { place(p); }
			}
		}
	}
	out.insert(out.end(), edges.begin(), edges.end());
}

}  // namespace minimap
