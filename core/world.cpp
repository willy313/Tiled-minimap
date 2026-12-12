#include "world.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "../third_party/json/json.hpp"

namespace minimap {

bool RoomState::raise(const Room& r, int tx, int ty, uint8_t level) {
	if (tx < 0 || ty < 0 || tx >= r.cols || ty >= r.rows || tiles.empty()) { return false; }
	uint8_t& t = tiles[(size_t)ty * r.cols + tx];
	if (t >= level) { return false; }
	t = level;
	return true;
}

static std::string nameFromFile(const std::string& fileName) {
	const size_t slash = fileName.find_last_of("/\\");
	std::string n = slash == std::string::npos ? fileName : fileName.substr(slash + 1);
	const size_t dot = n.find_last_of('.');
	if (dot != std::string::npos && dot > 0) { n.erase(dot); }
	return n;
}

static std::vector<std::string> splitNames(const std::string& list) {
	std::vector<std::string> out;
	std::stringstream ss(list);
	std::string item;
	while (std::getline(ss, item, ',')) {
		const size_t a = item.find_first_not_of(" \t"), b = item.find_last_not_of(" \t");
		if (a != std::string::npos) { out.push_back(lowerCase(item.substr(a, b - a + 1))); }
	}
	return out;
}

// ------------------------------------------------------------------------------------------------
// World file
// ------------------------------------------------------------------------------------------------
void World::clear() {
	rooms.clear();
	states.clear();
}

bool World::load(const std::string& worldPath, const FileReader& reader, std::string& error) {
	std::string text;
	clear();
	if (!reader(worldPath, text)) { error = "Could not read the world file: " + worldPath; return false; }
	return loadFromText(text, worldPath, reader, error);
}

bool World::loadFromText(const std::string& text, const std::string& worldPath, const FileReader& reader, std::string& error) {
	clear();
	reader_ = reader;
	const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
	if (j.is_discarded() || !j.is_object()) { error = "The world file is not valid JSON: " + worldPath; return false; }
	const auto num = [](const nlohmann::json& o, const char* k) { return o.contains(k) && o[k].is_number() ? (int)std::lround(o[k].get<double>()) : 0; };
	if (j.contains("maps") && j["maps"].is_array()) {
		for (const auto& m : j["maps"]) {
			if (!m.is_object() || !m.contains("fileName") || !m["fileName"].is_string()) { continue; }
			Room r;
			r.fileName = m["fileName"].get<std::string>();
			r.name = nameFromFile(r.fileName);
			r.path = joinPath(folderOf(worldPath), r.fileName);
			r.x = num(m, "x"); r.y = num(m, "y");
			r.width = num(m, "width"); r.height = num(m, "height");
			rooms.push_back(std::move(r));
		}
	}
	if (rooms.empty()) {
		const bool patterns = j.contains("patterns") && j["patterns"].is_array() && !j["patterns"].empty();
		error = patterns ? "The world file only places maps by pattern, which is not supported. Place the maps one by one in Tiled's world view: " + worldPath
		                 : "The world file lists no maps. Add maps to the world in Tiled first: " + worldPath;
		return false;
	}
	states.assign(rooms.size(), RoomState());
	// Rooms with no size in the world file need their map now, or they could never be found by position.
	for (size_t i = 0; i < rooms.size(); ++i) {
		if (rooms[i].width <= 0 || rooms[i].height <= 0) { ensureLoaded((int)i); }
	}
	return true;
}

// ------------------------------------------------------------------------------------------------
// Reading a room's map
// ------------------------------------------------------------------------------------------------
static bool insidePolygon(const std::vector<std::pair<double, double>>& pts, double px, double py) {
	bool inside = false;
	for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
		const double xi = pts[i].first, yi = pts[i].second, xj = pts[j].first, yj = pts[j].second;
		if ((yi > py) != (yj > py) && px < (xj - xi) * (py - yi) / (yj - yi) + xi) { inside = !inside; }
	}
	return inside;
}

// Marks the tiles whose centre lies inside the object's shape as solid.
static void addSolidObject(const MapObject& o, Room& room) {
	if (o.shape == MapObject::Shape::Point || o.shape == MapObject::Shape::Polyline) { return; }   // no area
	double minX = o.x, minY = o.y, maxX = o.x + o.width, maxY = o.y + o.height;
	if (o.shape == MapObject::Shape::Polygon) {
		if (o.points.size() < 3) { return; }
		minX = maxX = o.points[0].first; minY = maxY = o.points[0].second;
		for (const auto& p : o.points) { minX = std::min(minX, p.first); maxX = std::max(maxX, p.first); minY = std::min(minY, p.second); maxY = std::max(maxY, p.second); }
	}
	const int tx0 = std::max(0, (int)std::floor(minX / room.tileW)), tx1 = std::min(room.cols - 1, (int)std::floor(maxX / room.tileW));
	const int ty0 = std::max(0, (int)std::floor(minY / room.tileH)), ty1 = std::min(room.rows - 1, (int)std::floor(maxY / room.tileH));
	for (int ty = ty0; ty <= ty1; ++ty) {
		for (int tx = tx0; tx <= tx1; ++tx) {
			const double cx = (tx + 0.5) * room.tileW, cy = (ty + 0.5) * room.tileH;
			bool inside = false;
			if (o.shape == MapObject::Shape::Rectangle) { inside = cx >= minX && cx < maxX && cy >= minY && cy < maxY; }
			else if (o.shape == MapObject::Shape::Ellipse) {
				const double rx = o.width / 2, ry = o.height / 2;
				if (rx > 0 && ry > 0) { const double dx = (cx - o.x - rx) / rx, dy = (cy - o.y - ry) / ry; inside = dx * dx + dy * dy <= 1.0; }
			} else { inside = insidePolygon(o.points, cx, cy); }
			if (inside) { room.solid[(size_t)ty * room.cols + tx] = 1; }
		}
	}
}

bool World::ensureLoaded(int index) {
	if (index < 0 || index >= (int)rooms.size()) { return false; }
	Room& room = rooms[index];
	if (room.loaded) { return true; }
	if (!room.loadError.empty()) { return false; }   // failed before: don't retry every frame

	std::string text, error;
	MapFile map;
	if (!reader_ || !reader_(room.path, text)) { room.loadError = "Could not read the map file: " + room.path; return false; }
	if (!parseMap(text, room.path, map, error)) { room.loadError = error; return false; }

	room.tileW = map.tileWidth; room.tileH = map.tileHeight;
	room.cols = map.width; room.rows = map.height;
	if (room.width <= 0 || room.height <= 0) { room.width = map.width * map.tileWidth; room.height = map.height * map.tileHeight; }

	// Map properties
	const auto prop = [&](const std::string& name) { return findProperty(map.properties, name); };
	const std::string* p = prop(names.section);
	room.section = p ? *p : std::string();
	room.hasFillColor = (p = prop(names.mapColor)) && parseColor(*p, room.fillColor);
	room.hasOutlineColor = (p = prop(names.outlineColor)) && parseColor(*p, room.outlineColor);
	room.secret = (p = prop(names.secret)) && isTrue(*p);

	// Solid tiles from the collision layers
	room.solid.assign((size_t)room.cols * room.rows, 0);
	const std::vector<std::string> layerNames = splitNames(names.collisionLayers);
	for (const TileLayer& layer : map.tileLayers) {
		if (std::find(layerNames.begin(), layerNames.end(), lowerCase(layer.name)) == layerNames.end()) { continue; }
		for (int ty = 0; ty < room.rows; ++ty) {
			for (int tx = 0; tx < room.cols; ++tx) {
				if (layer.at(tx, ty) != 0) { room.solid[(size_t)ty * room.cols + tx] = 1; }
			}
		}
	}

	// Objects: solid areas, blockers and icons
	room.blockers.clear();
	room.icons.clear();
	for (const MapObject& o : map.objects) {
		if (!names.solidObject.empty()) {
			const std::string* s = findProperty(o.properties, names.solidObject);
			if ((s && isTrue(*s)) || lowerCase(o.className) == lowerCase(names.solidObject)) { addSolidObject(o, room); }
		}
		if ((p = findProperty(o.properties, names.blocker)) && isTrue(*p)) {
			Blocker b;
			b.objectId = o.id;
			b.x0 = std::max(0, (int)std::floor(o.x / room.tileW));
			b.y0 = std::max(0, (int)std::floor(o.y / room.tileH));
			b.x1 = std::min(room.cols, std::max(b.x0 + 1, (int)std::ceil((o.x + o.width) / room.tileW)));
			b.y1 = std::min(room.rows, std::max(b.y0 + 1, (int)std::ceil((o.y + o.height) / room.tileH)));
			room.blockers.push_back(b);
		}
		if ((p = findProperty(o.properties, names.icon)) && !p->empty()) {
			TiledIcon icon;
			icon.objectId = o.id;
			icon.type = *p;
			icon.x = room.x + o.x + o.width / 2;
			icon.y = room.y + o.y + o.height / 2;
			const std::string* always = findProperty(o.properties, names.iconAlways);
			icon.always = always && isTrue(*always);
			room.icons.push_back(icon);
		}
	}

	// Discovered tiles survive a re-read if the map still has the same size
	RoomState& st = states[index];
	if (st.tiles.size() != room.solid.size()) { st.tiles.assign(room.solid.size(), Hidden); }
	if (st.revealed) { for (uint8_t& t : st.tiles) { t = std::max<uint8_t>(t, Known); } }
	room.loaded = true;
	touch(index);
	return true;
}

void World::ensureAllLoaded() {
	for (size_t i = 0; i < rooms.size(); ++i) { ensureLoaded((int)i); }
}

void World::forgetMaps() {
	for (size_t i = 0; i < rooms.size(); ++i) {
		rooms[i].loaded = false;
		rooms[i].loadError.clear();
		touch((int)i);
	}
}

// ------------------------------------------------------------------------------------------------
// Lookups
// ------------------------------------------------------------------------------------------------
int World::findRoom(const std::string& name) const {
	const std::string wanted = lowerCase(name), bare = lowerCase(nameFromFile(name));
	for (size_t i = 0; i < rooms.size(); ++i) {
		if (lowerCase(rooms[i].name) == bare || lowerCase(rooms[i].fileName) == wanted || lowerCase(rooms[i].path) == wanted) { return (int)i; }
	}
	return -1;
}

int World::roomAt(double wx, double wy) const {
	for (size_t i = 0; i < rooms.size(); ++i) {
		if (rooms[i].contains(wx, wy)) { return (int)i; }
	}
	return -1;
}

int World::tileAt(double wx, double wy, int& tx, int& ty) {
	const int r = roomAt(wx, wy);
	if (r < 0 || !ensureLoaded(r)) { return -1; }
	tx = (int)std::floor((wx - rooms[r].x) / rooms[r].tileW);
	ty = (int)std::floor((wy - rooms[r].y) / rooms[r].tileH);
	if (tx < 0 || ty < 0 || tx >= rooms[r].cols || ty >= rooms[r].rows) { return -1; }   // world size bigger than the map
	return r;
}

bool World::blocksSight(int room, int tx, int ty) const {
	const Room& r = rooms[room];
	if (r.isSolid(tx, ty)) { return true; }
	for (const Blocker& b : r.blockers) {
		if (tx >= b.x0 && tx < b.x1 && ty >= b.y0 && ty < b.y1 && !states[room].isBlockerOpen(b.objectId)) { return true; }
	}
	return false;
}

bool World::bounds(double& x, double& y, double& w, double& h, bool visibleOnly) const {
	bool any = false;
	double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	for (size_t i = 0; i < rooms.size(); ++i) {
		const Room& r = rooms[i];
		if (visibleOnly && isHidden((int)i)) { continue; }
		if (!any) { x0 = r.x; y0 = r.y; x1 = r.x + r.width; y1 = r.y + r.height; any = true; continue; }
		x0 = std::min(x0, (double)r.x); y0 = std::min(y0, (double)r.y);
		x1 = std::max(x1, (double)r.x + r.width); y1 = std::max(y1, (double)r.y + r.height);
	}
	x = x0; y = y0; w = x1 - x0; h = y1 - y0;
	return any;
}

}  // namespace minimap
