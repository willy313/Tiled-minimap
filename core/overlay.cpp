#include "overlay.h"

#include "reveal.h"

namespace minimap {

std::string Overlay::tiledKey(const std::string& roomName, int objectId) {
	return lowerCase(roomName) + "#" + std::to_string(objectId);
}

Marker* Overlay::findMarker(const std::string& name) {
	const auto it = markers.find(lowerCase(name));
	return it == markers.end() ? nullptr : &it->second;
}

void Overlay::collect(World& world, const View& view, double margin, std::vector<IconToDraw>& out) const {
	out.clear();
	const auto onScreen = [&](double sx, double sy) { return sx >= -margin && sy >= -margin && sx < view.width + margin && sy < view.height + margin; };
	const auto add = [&](const std::string& type, double wx, double wy, bool keepInView) {
		const double sx = view.toScreenX(wx), sy = view.toScreenY(wy);
		if (keepInView || onScreen(sx, sy)) { out.push_back({ type, sx, sy, keepInView }); }
	};

	// Icons of Tiled objects. Only rooms whose map has been read (the renderer reads the rooms in view).
	for (size_t i = 0; i < world.rooms.size(); ++i) {
		const Room& r = world.rooms[i];
		if (!r.loaded || world.isHidden((int)i)) { continue; }
		for (const TiledIcon& icon : r.icons) {
			const auto over = tiledTypes.find(tiledKey(r.name, icon.objectId));
			const std::string& type = over != tiledTypes.end() ? over->second : icon.type;
			if (type.empty()) { continue; }
			if (icon.always || isRevealedAt(world, icon.x, icon.y)) { add(type, icon.x, icon.y, false); }
		}
	}
	for (const auto& it : icons) {
		const AddedIcon& icon = it.second;
		if (icon.always || isRevealedAt(world, icon.x, icon.y)) { add(icon.type, icon.x, icon.y, false); }
	}
	for (const auto& it : markers) {
		const Marker& m = it.second;
		if (!m.placed || !m.shown || m.type.empty()) { continue; }
		if (m.visibility == MarkerVisibility::WhenRevealed && !isRevealedAt(world, m.x, m.y)) { continue; }
		add(m.type, m.x, m.y, m.visibility == MarkerVisibility::KeepInView);
	}
}

}  // namespace minimap
