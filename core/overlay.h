// Things drawn on top of the map: icons (from Tiled objects or added by actions) and tracked markers (the player, enemies...).
// This decides what is visible and where; the extension draws the images.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "render.h"
#include "world.h"

namespace minimap {

enum class MarkerVisibility {
	Always = 0,        // drawn wherever it is
	WhenRevealed = 1,  // only when its tile has been discovered
	KeepInView = 2,    // always drawn, and kept inside the map area when it is outside
};

struct Marker {
	std::string type;                  // icon type (image chosen by the extension)
	double x = 0, y = 0;               // world pixels
	bool placed = false;               // has been given a position
	bool shown = true;
	MarkerVisibility visibility = MarkerVisibility::Always;
};

struct AddedIcon {
	std::string type;
	double x = 0, y = 0;               // world pixels
	bool always = false;               // drawn even where nothing is discovered
};

struct IconToDraw {
	std::string type;
	double x = 0, y = 0;               // map-area pixels (centre of the icon)
	bool keepInView = false;           // the extension moves it inside the map area
};

class Overlay {
public:
	std::map<std::string, Marker> markers;            // by lower-case name
	std::map<std::string, AddedIcon> icons;           // by lower-case ID
	std::map<std::string, std::string> tiledTypes;    // tiledKey() -> type that replaces the Tiled one ("" hides the icon)

	static std::string tiledKey(const std::string& roomName, int objectId);
	Marker* findMarker(const std::string& name);

	// Icons and markers to draw in the map area, markers last (on top). `margin`: how far outside the area (in pixels) an icon
	// can still be partly visible.
	void collect(World& world, const View& view, double margin, std::vector<IconToDraw>& out) const;
};

}  // namespace minimap
