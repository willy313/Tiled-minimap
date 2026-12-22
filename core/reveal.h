// Discovering the map: the reveal modes (as visited, sight-based, by action) acting on a World's MapState.
#pragma once
#include "world.h"

namespace minimap {

enum class RevealMode {
	AsVisited = 0,   // everything inside the visible area (the Fusion window) is revealed, walls or not
	Sight = 1,       // what the player can see is revealed, tile by tile (flood fill inside the visible area)
	ActionOnly = 2,  // only the reveal actions reveal anything
};

struct WorldRect {
	double x = 0, y = 0, w = 0, h = 0;
};

// Reveals maps as the player moves. Cheap to call every frame: it only works when the player's tile, the visible area or
// a solid object changed.
class Explorer {
public:
	RevealMode mode = RevealMode::AsVisited;

	// The player is at (wx, wy); `view` is the visible area in world pixels. Nothing is revealed while the player is outside
	// every map.
	void update(World& world, double wx, double wy, const WorldRect& view);
	// No player: "as visited" still reveals the visible area, and `map` (or, if it is -1, the map at the area's centre) counts
	// as entered. Other modes do nothing.
	void updateWithoutPlayer(World& world, const WorldRect& view, int map = -1);
	// Something changed that the last result depends on (door opened, mode changed, world reloaded): redo it next update.
	void invalidate() { dirty_ = true; }

private:
	static constexpr int kNoPlayer = -2;
	bool dirty_ = true;
	int lastRoom_ = -1, lastTx_ = 0, lastTy_ = 0;
	WorldRect lastView_;
};

// Sight-based reveal: flood fills from the player's tile through tiles that do not block sight, staying inside `view`, across
// map borders. Reached tiles and the blocking tiles bordering them become Visited. Returns the number of tiles changed.
int revealBySight(World& world, double wx, double wy, const WorldRect& view);

// "As visited" reveal: every tile whose centre is inside `view` becomes Visited, in every map. Returns the number changed.
int revealArea(World& world, const WorldRect& view);

// Reveal actions: tiles that are hidden become Known (drawn at the known opacity).
void revealMap(World& world, int map);
void revealSection(World& world, const std::string& section);
void revealAll(World& world);
// Forgets everything that was discovered, the solid objects switched on or off and the markers the game gave Tiled objects.
void resetReveal(World& world);

// True if every map of the section has been discovered (some of it seen, or revealed by an action). False if no map has
// that section.
bool areAllMapsInSectionDiscovered(World& world, const std::string& section);
// True if some map of the section has been discovered.
bool isSectionDiscovered(World& world, const std::string& section);
// True if every map of the world that could be read has been discovered.
bool areAllMapsDiscovered(World& world);
// True if the tile at the world position is Known or Visited.
bool isRevealedAt(World& world, double wx, double wy);

// Walkable tiles (not solid) of all maps, and how many of those were visited.
void countExplored(World& world, long long& visited, long long& total);
// The same for one map (reads it if needed), and for the maps of a section (any letter case).
void countExplored(World& world, int map, long long& visited, long long& total);
void countSectionExplored(World& world, const std::string& section, long long& visited, long long& total);

// The world rectangle around every discovered tile (Known or Visited). Cached per map by its state version, so cheap to call
// every frame. False if nothing is discovered.
class ExploredBounds {
public:
	bool get(const World& world, double& x, double& y, double& w, double& h);
	void clear() { cache_.clear(); }

private:
	struct Box { unsigned version = ~0u; bool any = false; int tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0; };
	std::vector<Box> cache_;
};

}  // namespace minimap
