#include "reveal.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>

namespace minimap {

// The box around the tiles of a map that changed, so only that part of the minimap is drawn again (World::touch)
struct ChangedTiles {
	int tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0;   // the ends excluded
	bool any = false;
	void add(int tx, int ty) {
		if (!any) { tx0 = tx; ty0 = ty; tx1 = tx + 1; ty1 = ty + 1; any = true; return; }
		tx0 = std::min(tx0, tx); ty0 = std::min(ty0, ty); tx1 = std::max(tx1, tx + 1); ty1 = std::max(ty1, ty + 1);
	}
	void touch(World& world, int map) const { if (any) { world.touch(map, tx0, ty0, tx1, ty1); } }
};

// ------------------------------------------------------------------------------------------------
// Sight-based reveal
// ------------------------------------------------------------------------------------------------
int revealBySight(World& world, double wx, double wy, const WorldRect& view) {
	int startTx, startTy;
	const int start = world.tileAt(wx, wy, startTx, startTy);
	if (start < 0 || view.w <= 0 || view.h <= 0) { return 0; }

	// Work on a tile grid lined up with the player's map. Each grid tile is looked up in whichever map contains its centre,
	// so the fill crosses into neighbouring maps.
	const Map& home = world.maps[start];
	const double tw = home.tileW, th = home.tileH, ox = home.x, oy = home.y;
	const int gx0 = (int)std::floor((view.x - ox) / tw), gy0 = (int)std::floor((view.y - oy) / th);
	const int gx1 = (int)std::ceil((view.x + view.w - ox) / tw), gy1 = (int)std::ceil((view.y + view.h - oy) / th);   // exclusive
	const int gw = gx1 - gx0, gh = gy1 - gy0;
	const int sx = (int)std::floor((wx - ox) / tw), sy = (int)std::floor((wy - oy) / th);
	if (gw <= 0 || gh <= 0 || sx < gx0 || sy < gy0 || sx >= gx1 || sy >= gy1) { return 0; }   // player outside the visible area

	// Each grid tile is looked up once (a fill visits it up to 9 times). The player's map is tried first: most tiles are in it.
	struct Tile { int map = -2, tx = 0, ty = 0; };   // -2: not looked up yet, -1: in no map
	std::vector<Tile> tiles((size_t)gw * gh);
	const auto lookup = [&](int gx, int gy) -> const Tile& {
		Tile& t = tiles[(size_t)(gy - gy0) * gw + (gx - gx0)];
		if (t.map != -2) { return t; }
		const double cx = ox + (gx + 0.5) * tw, cy = oy + (gy + 0.5) * th;
		if (home.contains(cx, cy) && gx >= 0 && gy >= 0 && gx < home.cols && gy < home.rows) { t.map = start; t.tx = gx; t.ty = gy; }
		else { t.map = world.tileAt(cx, cy, t.tx, t.ty); }
		return t;
	};

	int changed = 0;
	std::map<int, ChangedTiles> touched;
	const auto mark = [&](const Tile& t) {
		if (world.states[t.map].raise(world.maps[t.map], t.tx, t.ty, Visited)) { ++changed; touched[t.map].add(t.tx, t.ty); }
	};

	std::vector<uint8_t> queued((size_t)gw * gh, 0);
	std::deque<std::pair<int, int>> queue;
	queue.emplace_back(sx, sy);
	queued[(size_t)(sy - gy0) * gw + (sx - gx0)] = 1;
	while (!queue.empty()) {
		const auto [gx, gy] = queue.front();
		queue.pop_front();
		const Tile& here = lookup(gx, gy);
		if (here.map < 0) { continue; }
		mark(here);
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				const int nx = gx + dx, ny = gy + dy;
				if ((dx == 0 && dy == 0) || nx < gx0 || ny < gy0 || nx >= gx1 || ny >= gy1) { continue; }
				const Tile& n = lookup(nx, ny);
				if (n.map < 0) { continue; }
				if (world.blocksSight(n.map, n.tx, n.ty)) { mark(n); continue; }   // walls bordering what we see are seen too
				if (dx != 0 && dy != 0) { continue; }   // only spread straight, so sight cannot slip between two diagonal walls
				uint8_t& q = queued[(size_t)(ny - gy0) * gw + (nx - gx0)];
				if (!q) { q = 1; queue.emplace_back(nx, ny); }
			}
		}
	}
	for (const auto& [map, tiles] : touched) { tiles.touch(world, map); }
	return changed;
}

// ------------------------------------------------------------------------------------------------
// Explorer
// ------------------------------------------------------------------------------------------------
static bool sameRect(const WorldRect& a, const WorldRect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

int revealArea(World& world, const WorldRect& view) {
	if (view.w <= 0 || view.h <= 0) { return 0; }
	int changed = 0;
	for (size_t i = 0; i < world.maps.size(); ++i) {
		const Map& r = world.maps[i];
		if (r.x >= view.x + view.w || r.y >= view.y + view.h || r.x + r.width <= view.x || r.y + r.height <= view.y) { continue; }
		if (!world.ensureLoaded((int)i)) { continue; }
		// Tiles whose centre is inside the area
		const int tx0 = std::max(0, (int)std::ceil((view.x - r.x) / r.tileW - 0.5));
		const int ty0 = std::max(0, (int)std::ceil((view.y - r.y) / r.tileH - 0.5));
		const int tx1 = std::min(r.cols, (int)std::ceil((view.x + view.w - r.x) / r.tileW - 0.5));   // exclusive
		const int ty1 = std::min(r.rows, (int)std::ceil((view.y + view.h - r.y) / r.tileH - 0.5));
		ChangedTiles tiles;
		for (int ty = ty0; ty < ty1; ++ty) {
			for (int tx = tx0; tx < tx1; ++tx) {
				if (world.states[i].raise(r, tx, ty, Visited)) { tiles.add(tx, ty); ++changed; }
			}
		}
		tiles.touch(world, (int)i);
	}
	return changed;
}

void Explorer::update(World& world, double wx, double wy, const WorldRect& view) {
	int tx = 0, ty = 0;
	const int map = world.tileAt(wx, wy, tx, ty);
	if (map < 0) { return; }   // the player is outside every map
	const bool moved = map != lastRoom_ || tx != lastTx_ || ty != lastTy_;
	const bool viewChanged = !sameRect(view, lastView_);
	if (!moved && !viewChanged && !dirty_) { return; }

	MapState& st = world.states[map];
	if (!st.entered) { st.entered = true; world.touch(map); }
	if (mode == RevealMode::AsVisited) {
		revealArea(world, view);
	} else if (mode == RevealMode::Sight) {
		revealBySight(world, wx, wy, view);
	}
	lastRoom_ = map; lastTx_ = tx; lastTy_ = ty;
	lastView_ = view;
	dirty_ = false;
}

void Explorer::updateWithoutPlayer(World& world, const WorldRect& view, int map) {
	if (mode != RevealMode::AsVisited) { return; }
	if (lastRoom_ == kNoPlayer && sameRect(view, lastView_) && !dirty_) { return; }
	revealArea(world, view);
	int tx = 0, ty = 0;
	if (map < 0) { map = world.tileAt(view.x + view.w / 2, view.y + view.h / 2, tx, ty); }
	if (map >= 0 && map < (int)world.maps.size() && !world.states[map].entered) { world.states[map].entered = true; world.touch(map); }
	lastRoom_ = kNoPlayer;   // a player set later counts as moved
	lastView_ = view;
	dirty_ = false;
}

// ------------------------------------------------------------------------------------------------
// Reveal actions and queries
// ------------------------------------------------------------------------------------------------
void revealMap(World& world, int map) {
	if (!world.ensureLoaded(map)) { return; }
	MapState& st = world.states[map];
	st.revealed = true;
	st.tiles.raiseAll(Known);
	st.discovered = true;
	world.touch(map);
}

void revealSection(World& world, const std::string& section) {
	world.ensureAllLoaded();
	for (size_t i = 0; i < world.maps.size(); ++i) {
		if (world.maps[i].loaded && lowerCase(world.maps[i].section) == lowerCase(section)) { revealMap(world, (int)i); }
	}
}

void revealAll(World& world) {
	for (size_t i = 0; i < world.maps.size(); ++i) { revealMap(world, (int)i); }
}

void resetReveal(World& world) {
	for (size_t i = 0; i < world.maps.size(); ++i) {
		MapState& st = world.states[i];
		st.tiles.assign(st.tiles.size(), Hidden);
		st.savedTiles.clear();
		st.entered = st.revealed = st.discovered = false;
		st.solidOverrides.clear();
		st.objectMarkers.clear();
		world.updateSolid((int)i);
		world.touch((int)i);
	}
}

bool areAllMapsInSectionDiscovered(World& world, const std::string& section) {
	world.ensureAllLoaded();
	bool any = false;
	for (size_t i = 0; i < world.maps.size(); ++i) {
		if (!world.maps[i].loaded || lowerCase(world.maps[i].section) != lowerCase(section)) { continue; }
		any = true;
		if (!world.states[i].discovered) { return false; }
	}
	return any;
}

bool isSectionDiscovered(World& world, const std::string& section) {
	world.ensureAllLoaded();
	for (size_t i = 0; i < world.maps.size(); ++i) {
		if (world.maps[i].loaded && world.states[i].discovered && lowerCase(world.maps[i].section) == lowerCase(section)) { return true; }
	}
	return false;
}

bool areAllMapsDiscovered(World& world) {
	world.ensureAllLoaded();
	bool any = false;
	for (size_t i = 0; i < world.maps.size(); ++i) {
		if (!world.maps[i].loaded) { continue; }
		any = true;
		if (!world.states[i].discovered) { return false; }
	}
	return any;
}

bool isRevealedAt(World& world, double wx, double wy) {
	int tx, ty;
	const int r = world.tileAt(wx, wy, tx, ty);
	return r >= 0 && world.states[r].at(world.maps[r], tx, ty) >= Known;
}

// Counted again only when the map's state version changed (tiles discovered, objects switched solid or open, map read again)
static void addExplored(const World& world, size_t i, long long& visited, long long& total) {
	const Map& r = world.maps[i];
	const MapState& st = world.states[i];
	if (!r.loaded) { return; }
	if (st.countedVersion != st.version) {
		st.walkable = st.visited = 0;
		for (size_t t = 0; t < r.solid.size(); ++t) {
			if (r.solid.get(t)) { continue; }
			++st.walkable;
			if (st.tiles.get(t) == Visited) { ++st.visited; }
		}
		st.countedVersion = st.version;
	}
	total += st.walkable;
	visited += st.visited;
}

void countExplored(World& world, long long& visited, long long& total) {
	world.ensureAllLoaded();
	visited = total = 0;
	for (size_t i = 0; i < world.maps.size(); ++i) { addExplored(world, i, visited, total); }
}

void countExplored(World& world, int map, long long& visited, long long& total) {
	visited = total = 0;
	if (map >= 0 && map < (int)world.maps.size() && world.ensureLoaded(map)) { addExplored(world, (size_t)map, visited, total); }
}

void countSectionExplored(World& world, const std::string& section, long long& visited, long long& total) {
	world.ensureAllLoaded();
	visited = total = 0;
	const std::string s = lowerCase(section);
	for (size_t i = 0; i < world.maps.size(); ++i) {
		if (world.maps[i].loaded && lowerCase(world.maps[i].section) == s) { addExplored(world, i, visited, total); }
	}
}

bool ExploredBounds::get(const World& world, double& x, double& y, double& w, double& h) {
	cache_.resize(world.maps.size());
	bool any = false;
	double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	for (size_t i = 0; i < world.maps.size(); ++i) {
		const Map& r = world.maps[i];
		const MapState& st = world.states[i];
		Box& b = cache_[i];
		if (b.version != st.version) {
			b.version = st.version;
			b.any = false;
			if (st.discovered && r.loaded && !st.tiles.empty()) {
				for (int ty = 0; ty < r.rows; ++ty) {
					for (int tx = 0; tx < r.cols; ++tx) {
						if (st.tiles.get((size_t)ty * r.cols + tx) == Hidden) { continue; }
						if (!b.any) { b.any = true; b.tx0 = b.tx1 = tx; b.ty0 = b.ty1 = ty; }
						b.tx0 = std::min(b.tx0, tx); b.tx1 = std::max(b.tx1, tx);
						b.ty0 = std::min(b.ty0, ty); b.ty1 = std::max(b.ty1, ty);
					}
				}
			}
		}
		if (!b.any) { continue; }
		const double bx0 = r.x + (double)b.tx0 * r.tileW, by0 = r.y + (double)b.ty0 * r.tileH;
		const double bx1 = std::min<double>(r.x + (double)(b.tx1 + 1) * r.tileW, r.x + r.width), by1 = std::min<double>(r.y + (double)(b.ty1 + 1) * r.tileH, r.y + r.height);
		if (!any) { x0 = bx0; y0 = by0; x1 = bx1; y1 = by1; any = true; }
		x0 = std::min(x0, bx0); y0 = std::min(y0, by0); x1 = std::max(x1, bx1); y1 = std::max(y1, by1);
	}
	if (any) { x = x0; y = y0; w = x1 - x0; h = y1 - y0; }
	return any;
}

}  // namespace minimap
