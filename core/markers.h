// Markers: named pictures drawn on top of the map. They show Tiled objects (picked by class or name with
// 'Add marker on Tiled objects by class or name', or given one by the game with 'Change marker on one Tiled object'), Fusion objects and the player.
// This decides what is visible and where; the extension draws the marker's picture. Marker names are matched ignoring
// letter case.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "render.h"
#include "world.h"

namespace minimap {

enum class MarkerVisibility {
	Always = 0,          // drawn wherever it is
	MapDiscovered = 1,   // when its map has been discovered (any part of it)
	SpotDiscovered = 2,  // when the tile it is on has been discovered (the default)
	AlwaysAtEdge = 3,    // always, and kept at the edge of the minimap when it is outside
	Hidden = 4,          // never
};

// 'Add marker on Tiled objects by class or name': Tiled objects whose class (or name) is `value` show `marker`. A rule for the
// object's name counts before one for its class.
struct MarkerRule {
	enum MatchBy { Class = 0, Name = 1 };
	int matchBy = Class;
	std::string value;                 // matched ignoring letter case
	std::string marker;                // as given
};

// A marker at a position that is not a Tiled object (Fusion objects, the player).
struct PlacedMarker {
	std::string marker;                // as given
	double x = 0, y = 0;               // world pixels
};

struct MarkerToDraw {
	std::string marker;                // lower case
	std::string name;                  // as given (by the rule, the game or the Markers window)
	double x = 0, y = 0;               // minimap pixels
	bool keepAtEdge = false;           // the extension moves it inside the minimap
	int map = -1, objectId = 0;       // the Tiled object it shows; map -1 = not a Tiled object (player, Fusion object)
	double worldX = 0, worldY = 0;     // where it is in the world (world pixels; for a Tiled object, its centre)

	bool operator==(const MarkerToDraw& o) const {
		return marker == o.marker && x == o.x && y == o.y && keepAtEdge == o.keepAtEdge && map == o.map && objectId == o.objectId && name == o.name
			&& worldX == o.worldX && worldY == o.worldY;
	}
};

class Markers {
public:
	std::vector<MarkerRule> rules;                         // one for each class and name
	std::map<std::string, MarkerVisibility> visibility;   // by lower-case marker name; SpotDiscovered when not set
	std::set<std::string> invisible;                       // lower-case names made invisible by 'Make marker invisible'
	// What the game changed in `rules` (changeRule), one for each class and name; a blank marker: it removed the rule. Saves store only these, so
	// rules changed in the Markers window later also count for older saves.
	std::vector<MarkerRule> changedRules;

	// Adds a rule, or replaces the one with the same match. A blank marker removes it. setRule: from the Markers window;
	// changeRule: by the game.
	void setRule(int matchBy, const std::string& value, const std::string& marker);
	void changeRule(int matchBy, const std::string& value, const std::string& marker);
	MarkerVisibility visibilityOf(const std::string& marker) const;
	// The marker a rule gives a Tiled object, or null.
	const std::string* markerOf(const TiledObject& o) const;
	// The marker a Tiled object shows: the one the game set for it, else its rule's. Blank if none.
	std::string shownMarker(const World& world, int map, const TiledObject& o) const;

	// Markers to draw in the minimap, bottom first: Tiled objects, then `placed` in their order (the player last, on top).
	// Only maps read so far count (World::readNextMap reads the others soon). `margin`: how far outside the minimap (in pixels) a picture can still be partly visible.
	void collect(World& world, const View& view, double margin, const std::vector<PlacedMarker>& placed, std::vector<MarkerToDraw>& out);

private:
	struct Matched {
		int map; size_t object; std::string marker;
		bool operator<(const Matched& o) const { return map != o.map ? map < o.map : object < o.object; }
	};
	void matchRules(const World& world);
	std::vector<Matched> matched_;                         // Tiled objects that a rule gives a marker, sorted
	bool rulesChanged_ = false;                            // since matched_ was made
	unsigned matchedMaps_ = ~0u;                           // World::mapsRead when it was made
};

}  // namespace minimap
