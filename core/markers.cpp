#include "markers.h"

#include <algorithm>
#include <cmath>

#include "reveal.h"

namespace minimap {

void Markers::setRule(int matchBy, const std::string& value, const std::string& marker) {
	const std::string v = lowerCase(value);
	rulesChanged_ = true;
	for (size_t i = 0; i < rules.size(); ++i) {
		if (rules[i].matchBy != matchBy || lowerCase(rules[i].value) != v) { continue; }
		if (marker.empty()) { rules.erase(rules.begin() + (long)i); } else { rules[i].marker = marker; }
		return;
	}
	if (!marker.empty()) { rules.push_back({ matchBy, value, marker }); }
}

void Markers::changeRule(int matchBy, const std::string& value, const std::string& marker) {
	setRule(matchBy, value, marker);
	// Removing a rule makes its earlier changes pointless. One removed and added again keeps both steps: it comes last.
	const std::string v = lowerCase(value);
	const auto same = [&](const MarkerRule& r) { return r.matchBy == matchBy && lowerCase(r.value) == v; };
	if (marker.empty()) {
		changedRules.erase(std::remove_if(changedRules.begin(), changedRules.end(), same), changedRules.end());
	} else {
		const auto last = std::find_if(changedRules.rbegin(), changedRules.rend(), same);
		if (last != changedRules.rend() && !last->marker.empty()) { last->marker = marker; return; }
	}
	changedRules.push_back({ matchBy, value, marker });
}

MarkerVisibility Markers::visibilityOf(const std::string& marker) const {
	const auto it = visibility.find(lowerCase(marker));
	return it == visibility.end() ? MarkerVisibility::SpotDiscovered : it->second;
}

const std::string* Markers::markerOf(const TiledObject& o) const {
	for (const MarkerRule& r : rules) {
		const std::string& field = r.matchBy == MarkerRule::Name ? o.name : o.className;
		if (!field.empty() && lowerCase(field) == lowerCase(r.value)) { return &r.marker; }
	}
	return nullptr;
}

std::string Markers::shownMarker(const World& world, int map, const TiledObject& o) const {
	if (const std::string* set = world.states[map].objectMarker(o.id)) { return *set; }
	const std::string* rule = markerOf(o);
	return rule ? *rule : std::string();
}

void Markers::matchRules(const World& world) {
	if (!rulesChanged_ && matchedMaps_ == world.mapsRead) { return; }
	rulesChanged_ = false;
	matchedMaps_ = world.mapsRead;
	matched_.clear();
	if (rules.empty()) { return; }
	for (size_t i = 0; i < world.maps.size(); ++i) {
		const Map& r = world.maps[i];
		for (size_t o = 0; o < r.objects.size(); ++o) {
			if (const std::string* m = markerOf(r.objects[o])) { matched_.push_back({ (int)i, o, *m }); }
		}
	}
}

void Markers::collect(World& world, const View& view, double margin, const std::vector<PlacedMarker>& placed, std::vector<MarkerToDraw>& out) {
	out.clear();
	matchRules(world);

	const auto add = [&](const std::string& name, double wx, double wy, int map, int objectId) {
		const int objectMap = map;
		if (name.empty()) { return; }
		const std::string marker = lowerCase(name);
		if (invisible.count(marker)) { return; }
		const MarkerVisibility v = visibilityOf(marker);
		switch (v) {
		case MarkerVisibility::Hidden: return;
		case MarkerVisibility::MapDiscovered:
			if (map < 0) { map = world.mapAt(wx, wy); }
			if (map < 0 || !world.states[map].discovered) { return; }
			break;
		case MarkerVisibility::SpotDiscovered:
			if (map >= 0 && world.maps[map].loaded && world.maps[map].contains(wx, wy)) {   // a Tiled object: its map is known
				const Map& r = world.maps[map];
				if (world.states[map].at(r, (int)std::floor((wx - r.x) / r.tileW), (int)std::floor((wy - r.y) / r.tileH)) < Known) { return; }
			} else if (!isRevealedAt(world, wx, wy)) { return; }
			break;
		default: break;
		}
		const double sx = view.toScreenX(wx), sy = view.toScreenY(wy);
		const bool keep = v == MarkerVisibility::AlwaysAtEdge;
		if (keep || (sx >= -margin && sy >= -margin && sx < view.width + margin && sy < view.height + margin)) { out.push_back({ marker, name, sx, sy, keep, objectMap, objectId, wx, wy }); }
	};
	// Objects a rule gives a marker, unless the game changed it
	for (const Matched& m : matched_) {
		const TiledObject& o = world.maps[m.map].objects[m.object];
		const std::string* set = world.states[m.map].objectMarker(o.id);
		add(set ? *set : m.marker, o.x, o.y, m.map, o.id);
	}
	// Objects that only the game gave a marker
	for (size_t i = 0; i < world.maps.size(); ++i) {
		const Map& map = world.maps[i];
		if (!map.loaded) { continue; }
		for (const auto& set : world.states[i].objectMarkers) {
			const TiledObject* o = map.findObject(set.first);
			if (o && !std::binary_search(matched_.begin(), matched_.end(), Matched{ (int)i, (size_t)(o - map.objects.data()), {} })) { add(set.second, o->x, o->y, (int)i, o->id); }
		}
	}
	for (const PlacedMarker& p : placed) { add(p.marker, p.x, p.y, -1, 0); }
}

}  // namespace minimap
