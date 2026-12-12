// Discovering the map: the reveal modes (as visited, sight-based, by action) acting on a World's RoomState.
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

// Reveals rooms as the player moves. Cheap to call every frame: it only works when the player's tile, the visible area or
// a blocker changed.
class Explorer {
public:
	RevealMode mode = RevealMode::AsVisited;
	int cellW = 640, cellH = 480;   // cell size (world pixels) for IsCellVisited and the simple cells shape; usually the window size

	// The player is at (wx, wy); `view` is the visible area in world pixels. Nothing is revealed while the player is outside
	// every room.
	void update(World& world, double wx, double wy, const WorldRect& view);
	// Something changed that the last result depends on (blocker opened, mode changed, world reloaded): redo it next update.
	void invalidate() { dirty_ = true; }

private:
	bool dirty_ = true;
	int lastRoom_ = -1, lastTx_ = 0, lastTy_ = 0;
	WorldRect lastView_;
};

// Sight-based reveal: flood fills from the player's tile through tiles that do not block sight, staying inside `view`, across
// room borders. Reached tiles and the blocking tiles bordering them become Visited. Returns the number of tiles changed.
int revealBySight(World& world, double wx, double wy, const WorldRect& view);

// "As visited" reveal: every tile whose centre is inside `view` becomes Visited, in every room. Returns the number changed.
int revealArea(World& world, const WorldRect& view);

// Number of cells of a room for the given cell size (ceil(room size / cell size)).
int cellColumns(const Room& room, int cellW);
int cellRows(const Room& room, int cellH);
// Raises every tile of a cell to `level`. Returns true if anything changed.
bool revealCell(World& world, int room, int cx, int cy, int cellW, int cellH, uint8_t level);
// True if any tile of the cell is Visited.
bool isCellVisited(World& world, int room, int cx, int cy, int cellW, int cellH);

// Reveal actions: tiles that are hidden become Known (layout shown, dimmed), and secret rooms become visible.
void revealRoom(World& world, int room);
void revealSection(World& world, const std::string& section);
void revealAll(World& world);
// Forgets everything that was discovered (and closes every blocker).
void resetReveal(World& world);

// True if every room of the section has been entered or revealed by an action. False if no room has that section.
bool isSectionRevealed(World& world, const std::string& section);
// True if the tile at the world position is Known or Visited, in a room that is not a hidden secret.
bool isRevealedAt(World& world, double wx, double wy);

// Walkable tiles (not solid) of all rooms, and how many of those were visited.
void countExplored(World& world, long long& visited, long long& total);

}  // namespace minimap
