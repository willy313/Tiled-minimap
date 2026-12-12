#include "reveal.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>

namespace minimap {

// ------------------------------------------------------------------------------------------------
// Cells (as visited mode, simple cell shapes)
// ------------------------------------------------------------------------------------------------
int cellColumns(const Room& room, int cellW) { return cellW > 0 ? (room.width + cellW - 1) / cellW : 1; }
int cellRows(const Room& room, int cellH) { return cellH > 0 ? (room.height + cellH - 1) / cellH : 1; }

// Tiles covered by a cell, end exclusive.
static void cellTiles(const Room& r, int cx, int cy, int cellW, int cellH, int& tx0, int& ty0, int& tx1, int& ty1) {
	const int px0 = cx * cellW, py0 = cy * cellH;
	const int px1 = std::min(px0 + cellW, r.width), py1 = std::min(py0 + cellH, r.height);
	tx0 = std::max(0, px0 / r.tileW);
	ty0 = std::max(0, py0 / r.tileH);
	tx1 = std::min(r.cols, (px1 + r.tileW - 1) / r.tileW);
	ty1 = std::min(r.rows, (py1 + r.tileH - 1) / r.tileH);
}

bool revealCell(World& world, int room, int cx, int cy, int cellW, int cellH, uint8_t level) {
	if (!world.ensureLoaded(room) || cellW <= 0 || cellH <= 0) { return false; }
	const Room& r = world.rooms[room];
	RoomState& st = world.states[room];
	int tx0, ty0, tx1, ty1;
	cellTiles(r, cx, cy, cellW, cellH, tx0, ty0, tx1, ty1);
	bool changed = false;
	for (int ty = ty0; ty < ty1; ++ty) {
		for (int tx = tx0; tx < tx1; ++tx) { changed |= st.raise(r, tx, ty, level); }
	}
	if (changed) { world.touch(room); }
	return changed;
}

bool isCellVisited(World& world, int room, int cx, int cy, int cellW, int cellH) {
	if (!world.ensureLoaded(room) || cellW <= 0 || cellH <= 0) { return false; }
	const Room& r = world.rooms[room];
	int tx0, ty0, tx1, ty1;
	cellTiles(r, cx, cy, cellW, cellH, tx0, ty0, tx1, ty1);
	for (int ty = ty0; ty < ty1; ++ty) {
		for (int tx = tx0; tx < tx1; ++tx) { if (world.states[room].at(r, tx, ty) == Visited) { return true; } }
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// Sight-based reveal
// ------------------------------------------------------------------------------------------------
int revealBySight(World& world, double wx, double wy, const WorldRect& view) {
	int startTx, startTy;
	const int start = world.tileAt(wx, wy, startTx, startTy);
	if (start < 0 || view.w <= 0 || view.h <= 0) { return 0; }

	// Work on a tile grid lined up with the player's room. Each grid tile is looked up in whichever room contains its centre,
	// so the fill crosses into neighbouring rooms.
	const Room& home = world.rooms[start];
	const double tw = home.tileW, th = home.tileH, ox = home.x, oy = home.y;
	const int gx0 = (int)std::floor((view.x - ox) / tw), gy0 = (int)std::floor((view.y - oy) / th);
	const int gx1 = (int)std::ceil((view.x + view.w - ox) / tw), gy1 = (int)std::ceil((view.y + view.h - oy) / th);   // exclusive
	const int gw = gx1 - gx0, gh = gy1 - gy0;
	const int sx = (int)std::floor((wx - ox) / tw), sy = (int)std::floor((wy - oy) / th);
	if (gw <= 0 || gh <= 0 || sx < gx0 || sy < gy0 || sx >= gx1 || sy >= gy1) { return 0; }   // player outside the visible area

	struct Tile { int room = -1, tx = 0, ty = 0; };
	const auto lookup = [&](int gx, int gy) {
		Tile t;
		t.room = world.tileAt(ox + (gx + 0.5) * tw, oy + (gy + 0.5) * th, t.tx, t.ty);
		return t;
	};

	int changed = 0;
	std::set<int> touched;
	const auto mark = [&](const Tile& t) {
		if (world.states[t.room].raise(world.rooms[t.room], t.tx, t.ty, Visited)) { ++changed; touched.insert(t.room); }
	};

	std::vector<uint8_t> queued((size_t)gw * gh, 0);
	std::deque<std::pair<int, int>> queue;
	queue.emplace_back(sx, sy);
	queued[(size_t)(sy - gy0) * gw + (sx - gx0)] = 1;
	while (!queue.empty()) {
		const auto [gx, gy] = queue.front();
		queue.pop_front();
		const Tile here = lookup(gx, gy);
		if (here.room < 0) { continue; }
		mark(here);
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				const int nx = gx + dx, ny = gy + dy;
				if ((dx == 0 && dy == 0) || nx < gx0 || ny < gy0 || nx >= gx1 || ny >= gy1) { continue; }
				const Tile n = lookup(nx, ny);
				if (n.room < 0) { continue; }
				if (world.blocksSight(n.room, n.tx, n.ty)) { mark(n); continue; }   // walls bordering what we see are seen too
				if (dx != 0 && dy != 0) { continue; }   // only spread straight, so sight cannot slip between two diagonal walls
				uint8_t& q = queued[(size_t)(ny - gy0) * gw + (nx - gx0)];
				if (!q) { q = 1; queue.emplace_back(nx, ny); }
			}
		}
	}
	for (int r : touched) { world.touch(r); }
	return changed;
}

// ------------------------------------------------------------------------------------------------
// Explorer
// ------------------------------------------------------------------------------------------------
static bool sameRect(const WorldRect& a, const WorldRect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

int revealArea(World& world, const WorldRect& view) {
	if (view.w <= 0 || view.h <= 0) { return 0; }
	int changed = 0;
	for (size_t i = 0; i < world.rooms.size(); ++i) {
		const Room& r = world.rooms[i];
		if (r.x >= view.x + view.w || r.y >= view.y + view.h || r.x + r.width <= view.x || r.y + r.height <= view.y) { continue; }
		if (!world.ensureLoaded((int)i)) { continue; }
		// Tiles whose centre is inside the area
		const int tx0 = std::max(0, (int)std::ceil((view.x - r.x) / r.tileW - 0.5));
		const int ty0 = std::max(0, (int)std::ceil((view.y - r.y) / r.tileH - 0.5));
		const int tx1 = std::min(r.cols, (int)std::ceil((view.x + view.w - r.x) / r.tileW - 0.5));   // exclusive
		const int ty1 = std::min(r.rows, (int)std::ceil((view.y + view.h - r.y) / r.tileH - 0.5));
		int roomChanged = 0;
		for (int ty = ty0; ty < ty1; ++ty) {
			for (int tx = tx0; tx < tx1; ++tx) { roomChanged += world.states[i].raise(r, tx, ty, Visited) ? 1 : 0; }
		}
		if (roomChanged) { world.touch((int)i); changed += roomChanged; }
	}
	return changed;
}

void Explorer::update(World& world, double wx, double wy, const WorldRect& view) {
	int tx = 0, ty = 0;
	const int room = world.tileAt(wx, wy, tx, ty);
	if (room < 0) { return; }   // the player is outside every room
	const bool moved = room != lastRoom_ || tx != lastTx_ || ty != lastTy_;
	const bool viewChanged = !sameRect(view, lastView_);
	if (!moved && !viewChanged && !dirty_) { return; }

	RoomState& st = world.states[room];
	if (!st.entered) { st.entered = true; world.touch(room); }
	if (mode == RevealMode::AsVisited) {
		revealArea(world, view);
	} else if (mode == RevealMode::Sight) {
		revealBySight(world, wx, wy, view);
	}
	lastRoom_ = room; lastTx_ = tx; lastTy_ = ty;
	lastView_ = view;
	dirty_ = false;
}

// ------------------------------------------------------------------------------------------------
// Reveal actions and queries
// ------------------------------------------------------------------------------------------------
void revealRoom(World& world, int room) {
	if (!world.ensureLoaded(room)) { return; }
	RoomState& st = world.states[room];
	st.revealed = true;
	for (uint8_t& t : st.tiles) { t = std::max<uint8_t>(t, Known); }
	world.touch(room);
}

void revealSection(World& world, const std::string& section) {
	world.ensureAllLoaded();
	for (size_t i = 0; i < world.rooms.size(); ++i) {
		if (world.rooms[i].loaded && lowerCase(world.rooms[i].section) == lowerCase(section)) { revealRoom(world, (int)i); }
	}
}

void revealAll(World& world) {
	for (size_t i = 0; i < world.rooms.size(); ++i) { revealRoom(world, (int)i); }
}

void resetReveal(World& world) {
	for (size_t i = 0; i < world.rooms.size(); ++i) {
		RoomState& st = world.states[i];
		std::fill(st.tiles.begin(), st.tiles.end(), (uint8_t)Hidden);
		st.entered = st.revealed = false;
		st.openBlockers.clear();
		world.touch((int)i);
	}
}

bool isSectionRevealed(World& world, const std::string& section) {
	world.ensureAllLoaded();
	bool any = false;
	for (size_t i = 0; i < world.rooms.size(); ++i) {
		if (!world.rooms[i].loaded || lowerCase(world.rooms[i].section) != lowerCase(section)) { continue; }
		any = true;
		if (!world.states[i].entered && !world.states[i].revealed) { return false; }
	}
	return any;
}

bool isRevealedAt(World& world, double wx, double wy) {
	int tx, ty;
	const int r = world.tileAt(wx, wy, tx, ty);
	return r >= 0 && !world.isHidden(r) && world.states[r].at(world.rooms[r], tx, ty) >= Known;
}

void countExplored(World& world, long long& visited, long long& total) {
	world.ensureAllLoaded();
	visited = total = 0;
	for (size_t i = 0; i < world.rooms.size(); ++i) {
		const Room& r = world.rooms[i];
		if (!r.loaded) { continue; }
		for (size_t t = 0; t < r.solid.size(); ++t) {
			if (r.solid[t]) { continue; }
			++total;
			if (world.states[i].tiles[t] == Visited) { ++visited; }
		}
	}
}

}  // namespace minimap
