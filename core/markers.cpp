#include "markers.h"

#include "reveal.h"

namespace minimap {

void Markers::setRule(int matchBy, const std::string& value, const std::string& marker) {
	const std::string v = lowerCase(value), m = lowerCase(marker);
	++version;
	for (size_t i = 0; i < rules.size(); ++i) {
		if (rules[i].matchBy != matchBy || lowerCase(rules[i].value) != v) { continue; }
		if (m.empty()) { rules.erase(rules.begin() + (long)i); } else { rules[i].marker = m; }
		return;
	}
	if (!m.empty()) { rules.push_back({ matchBy, value, m }); }
}

MarkerVisibility Markers::visibilityOf(const std::string& marker) const {
	const auto it = visibility.find(marker);
	return it == visibility.end() ? MarkerVisibility::SpotDiscovered : it->second;
}

const std::string* Markers::markerOf(const TiledObject& o) const {
	for (const MarkerRule& r : rules) {
		const std::string& field = r.matchBy == MarkerRule::Name ? o.name : o.className;
		if (!field.empty() && lowerCase(field) == lowerCase(r.value)) { return &r.marker; }
	}
	return nullptr;
}

void Markers::collect(World& world, const View& view, double margin, const std::vector<PlacedMarker>& placed, std::vector<MarkerToDraw>& out) {
	out.clear();
	// Tiled objects with a marker. Every map is read once there are rules (objects can be anywhere in the world).
	if (!rules.empty()) {
		world.ensureAllLoaded();
		if (matchedVersion_ != version || matchedMaps_ != world.mapsRead) {
			matched_.clear();
			for (size_t i = 0; i < world.rooms.size(); ++i) {
				const Room& r = world.rooms[i];
				for (size_t o = 0; o < r.objects.size(); ++o) {
					if (const std::string* m = markerOf(r.objects[o])) { matched_.push_back({ (int)i, o, *m }); }
				}
			}
			matchedVersion_ = version;
			matchedMaps_ = world.mapsRead;
		}
	} else {
		matched_.clear();
	}

	const auto add = [&](const std::string& marker, const std::string& state, double wx, double wy, int room) {
		const MarkerVisibility v = visibilityOf(marker);
		switch (v) {
		case MarkerVisibility::Hidden: return;
		case MarkerVisibility::MapDiscovered:
			if (room < 0) { room = world.roomAt(wx, wy); }
			if (room < 0 || !world.states[room].discovered) { return; }
			break;
		case MarkerVisibility::SpotDiscovered:
			if (!isRevealedAt(world, wx, wy)) { return; }
			break;
		default: break;
		}
		const double sx = view.toScreenX(wx), sy = view.toScreenY(wy);
		const bool keep = v == MarkerVisibility::AlwaysAtEdge;
		if (keep || (sx >= -margin && sy >= -margin && sx < view.width + margin && sy < view.height + margin)) { out.push_back({ marker, state, sx, sy, keep }); }
	};
	for (const Matched& m : matched_) {
		const TiledObject& o = world.rooms[m.room].objects[m.object];
		add(m.marker, world.states[m.room].objectState(o.id), o.x, o.y, m.room);
	}
	for (const PlacedMarker& p : placed) {
		if (!p.marker.empty()) { add(p.marker, std::string(), p.x, p.y, -1); }
	}
}

}  // namespace minimap
