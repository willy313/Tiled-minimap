#include "world.h"

#include <algorithm>
#include <cmath>

#include "../third_party/json/json.hpp"

namespace minimap {

bool MapState::raise(const Map& r, int tx, int ty, uint8_t level) {
	if (tx < 0 || ty < 0 || tx >= r.cols || ty >= r.rows || tiles.empty()) { return false; }
	uint8_t& t = tiles[(size_t)ty * r.cols + tx];
	if (t >= level) { return false; }
	t = level;
	if (level != Hidden) { discovered = true; }
	return true;
}

const std::string* MapState::objectMarker(int id) const {
	const auto it = objectMarkers.find(id);
	return it == objectMarkers.end() ? nullptr : &it->second;
}

const TiledObject* Map::findObject(int id) const {
	for (const TiledObject& o : objects) { if (o.id == id) { return &o; } }
	return nullptr;
}

static std::string nameFromFile(const std::string& fileName) {
	const size_t slash = fileName.find_last_of("/\\");
	std::string n = slash == std::string::npos ? fileName : fileName.substr(slash + 1);
	const size_t dot = n.find_last_of('.');
	if (dot != std::string::npos && dot > 0) { n.erase(dot); }
	return n;
}

// ------------------------------------------------------------------------------------------------
// World file
// ------------------------------------------------------------------------------------------------
void World::clear() {
	maps.clear();
	states.clear();
	warnings.clear();
	tileColors_.clear();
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
	try {   // a value of an unexpected type must not crash the game
		return readWorld(text, worldPath, error);
	} catch (const std::exception& e) {
		clear();
		error = "Could not read the world file " + worldPath + ": " + e.what();
		return false;
	}
}

bool World::readWorld(const std::string& text, const std::string& worldPath, std::string& error) {
	const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
	if (j.is_discarded() || !j.is_object()) { error = "The world file is not valid JSON: " + worldPath; return false; }
	const auto num = [](const nlohmann::json& o, const char* k) { return o.contains(k) && o[k].is_number() ? (int)std::lround(o[k].get<double>()) : 0; };
	if (j.contains("maps") && j["maps"].is_array()) {
		for (const auto& m : j["maps"]) {
			if (!m.is_object() || !m.contains("fileName") || !m["fileName"].is_string()) { continue; }
			Map r;
			r.fileName = m["fileName"].get<std::string>();
			r.name = nameFromFile(r.fileName);
			r.path = joinPath(folderOf(worldPath), r.fileName);
			r.x = num(m, "x"); r.y = num(m, "y");
			r.width = num(m, "width"); r.height = num(m, "height");
			maps.push_back(std::move(r));
		}
	}
	if (maps.empty()) {
		const bool patterns = j.contains("patterns") && j["patterns"].is_array() && !j["patterns"].empty();
		error = patterns ? "The world file only places maps by pattern, which is not supported. Place the maps one by one in Tiled's world view: " + worldPath
		                 : "The world file lists no maps. Add maps to the world in Tiled first: " + worldPath;
		return false;
	}
	states.assign(maps.size(), MapState());
	// Maps with no size in the world file are read now, or they could never be found by position.
	for (size_t i = 0; i < maps.size(); ++i) {
		if (maps[i].width <= 0 || maps[i].height <= 0) { ensureLoaded((int)i); }
	}
	return true;
}

// ------------------------------------------------------------------------------------------------
// Reading a map file
// ------------------------------------------------------------------------------------------------
static bool insidePolygon(const std::vector<std::pair<double, double>>& pts, double px, double py) {
	bool inside = false;
	for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
		const double xi = pts[i].first, yi = pts[i].second, xj = pts[j].first, yj = pts[j].second;
		if ((yi > py) != (yj > py) && px < (xj - xi) * (py - yi) / (yj - yi) + xi) { inside = !inside; }
	}
	return inside;
}

// The tiles whose centre lies inside the object's shape. Bounding box in map pixels in minX..maxY.
static std::vector<int> objectTiles(const MapObject& o, const Map& map, double& minX, double& minY, double& maxX, double& maxY) {
	std::vector<int> tiles;
	minX = o.x; minY = o.y; maxX = o.x + o.width; maxY = o.y + o.height;
	if (o.shape == MapObject::Shape::Polygon || o.shape == MapObject::Shape::Polyline) {
		if (o.points.empty()) { return tiles; }
		minX = maxX = o.points[0].first; minY = maxY = o.points[0].second;
		for (const auto& p : o.points) { minX = std::min(minX, p.first); maxX = std::max(maxX, p.first); minY = std::min(minY, p.second); maxY = std::max(maxY, p.second); }
	}
	if (o.shape == MapObject::Shape::Point || o.shape == MapObject::Shape::Polyline) { return tiles; }   // no area
	if (o.shape == MapObject::Shape::Polygon && o.points.size() < 3) { return tiles; }
	const int tx0 = std::max(0, (int)std::floor(minX / map.tileW)), tx1 = std::min(map.cols - 1, (int)std::floor(maxX / map.tileW));
	const int ty0 = std::max(0, (int)std::floor(minY / map.tileH)), ty1 = std::min(map.rows - 1, (int)std::floor(maxY / map.tileH));
	for (int ty = ty0; ty <= ty1; ++ty) {
		for (int tx = tx0; tx <= tx1; ++tx) {
			const double cx = (tx + 0.5) * map.tileW, cy = (ty + 0.5) * map.tileH;
			bool inside = false;
			if (o.shape == MapObject::Shape::Rectangle) { inside = cx >= minX && cx < maxX && cy >= minY && cy < maxY; }
			else if (o.shape == MapObject::Shape::Ellipse) {
				const double rx = o.width / 2, ry = o.height / 2;
				if (rx > 0 && ry > 0) { const double dx = (cx - o.x - rx) / rx, dy = (cy - o.y - ry) / ry; inside = dx * dx + dy * dy <= 1.0; }
			} else { inside = insidePolygon(o.points, cx, cy); }
			if (inside) { tiles.push_back(ty * map.cols + tx); }
		}
	}
	return tiles;
}

bool World::ensureLoaded(int index) {
	if (index < 0 || index >= (int)maps.size()) { return false; }
	Map& map = maps[index];
	if (map.loaded) { return true; }
	if (!map.loadError.empty()) { return false; }   // failed before: don't retry every frame

	std::string text, error;
	MapFile file;
	if (!reader_ || !reader_(map.path, text)) { map.loadError = "Could not read the map file: " + map.path; return false; }
	if (!parseMap(text, map.path, file, error)) { map.loadError = error; return false; }

	map.tileW = file.tileWidth; map.tileH = file.tileHeight;
	map.cols = file.width; map.rows = file.height;
	if (map.width <= 0 || map.height <= 0) { map.width = file.width * file.tileWidth; map.height = file.height * file.tileHeight; }

	// Map properties
	const auto prop = [&](const std::string& name) { return name.empty() ? nullptr : findProperty(file.properties, name); };
	const std::string* p = prop(names.section);
	map.section = p ? *p : std::string();
	map.hasFillColor = (p = prop(names.fillColor)) && parseColor(*p, map.fillColor);
	map.hasOutlineColor = (p = prop(names.outlineColor)) && parseColor(*p, map.outlineColor);

	// Solid tiles from the collision layers
	map.solid.assign((size_t)map.cols * map.rows, 0);
	const std::vector<std::string> layerNames = splitNames(names.collisionLayers);
	for (const TileLayer& layer : file.tileLayers) {
		if (std::find(layerNames.begin(), layerNames.end(), lowerCase(layer.name)) == layerNames.end()) { continue; }
		for (int ty = 0; ty < map.rows; ++ty) {
			for (int tx = 0; tx < map.cols; ++tx) {
				if (layer.at(tx, ty) != 0) { map.solid[(size_t)ty * map.cols + tx] = Map::InCollisionLayer; }
			}
		}
	}

	// Objects
	map.objects.clear();
	for (const MapObject& o : file.objects) {
		TiledObject t;
		t.id = o.id;
		t.name = o.name;
		t.className = o.className;
		double minX, minY, maxX, maxY;
		t.tiles = objectTiles(o, map, minX, minY, maxX, maxY);
		t.left = map.x + minX; t.top = map.y + minY;
		t.right = map.x + maxX; t.bottom = map.y + maxY;
		t.x = (t.left + t.right) / 2;
		t.y = (t.top + t.bottom) / 2;
		const std::string* s = names.solidObject.empty() ? nullptr : findProperty(o.properties, names.solidObject);
		t.solidAtStart = s && isTrue(*s);
		map.objects.push_back(std::move(t));
	}
	map.loaded = true;
	updateSolid(index);
	++mapsRead;

	// Tiles from a loaded save; discovered tiles survive a re-read if the map still has the same size
	MapState& st = states[index];
	if (!st.savedTiles.empty()) {
		if (st.savedCols == map.cols && st.savedRows == map.rows) { st.tiles.swap(st.savedTiles); }
		else { warnings.push_back("Map '" + map.name + "' changed size since the exploration was saved; its discovered tiles were dropped."); }
		std::vector<uint8_t>().swap(st.savedTiles);
	}
	if (st.tiles.size() != map.solid.size()) { st.tiles.assign(map.solid.size(), Hidden); }
	st.discovered = st.revealed || std::any_of(st.tiles.begin(), st.tiles.end(), [](uint8_t t) { return t != Hidden; });
	if (st.revealed) { for (uint8_t& t : st.tiles) { t = std::max<uint8_t>(t, Known); } }
	touch(index);
	if (wantPictures && !map.pictureRead) { makePicture(index, file); }   // from this read, so the file is not read twice
	return true;
}

void World::ensureAllLoaded() {
	for (size_t i = 0; i < maps.size(); ++i) { ensureLoaded((int)i); }
}

void World::forgetMaps() {
	for (size_t i = 0; i < maps.size(); ++i) {
		maps[i].loaded = false;
		maps[i].loadError.clear();
		touch((int)i);
	}
}

bool World::ensurePicture(int index) {
	if (!ensureLoaded(index)) { return false; }
	Map& map = maps[index];
	if (map.pictureRead) { return !map.picture.empty(); }
	std::string text, error;
	MapFile file;
	if (!reader_ || !reader_(map.path, text)) { map.pictureRead = true; map.pictureError = "Could not read the map file: " + map.path; return false; }
	if (!parseMap(text, map.path, file, error)) { map.pictureRead = true; map.pictureError = error; return false; }
	if (file.width != map.cols || file.height != map.rows) { map.pictureRead = true; map.pictureError = map.path + ": the map changed size while the game ran."; return false; }
	return makePicture(index, file);
}

bool World::makePicture(int index, const MapFile& file) {
	Map& map = maps[index];
	map.pictureRead = true;
	map.pictureError.clear();
	map.picture.clear();
	std::vector<uint32_t> picture;
	if (!tileColors_.mapPicture(file, map.path, names.backgroundLayers, reader_, picture, map.pictureError)) { return false; }
	map.picture.swap(picture);
	++picturesMade;
	return true;
}

void World::forgetPictures() {   // the tilesets' colours are kept: they do not depend on the layers
	for (size_t i = 0; i < maps.size(); ++i) {
		maps[i].pictureRead = false;
		maps[i].pictureError.clear();
		maps[i].picture.clear();
		touch((int)i);
	}
}

// ------------------------------------------------------------------------------------------------
// Lookups
// ------------------------------------------------------------------------------------------------
int World::findMap(const std::string& name) const {
	const std::string wanted = lowerCase(name), bare = lowerCase(nameFromFile(name));
	for (size_t i = 0; i < maps.size(); ++i) {
		if (lowerCase(maps[i].name) == bare || lowerCase(maps[i].fileName) == wanted || lowerCase(maps[i].path) == wanted) { return (int)i; }
	}
	return -1;
}

int World::mapAt(double wx, double wy) const {
	for (size_t i = 0; i < maps.size(); ++i) {
		if (maps[i].contains(wx, wy)) { return (int)i; }
	}
	return -1;
}

int World::tileAt(double wx, double wy, int& tx, int& ty) {
	const int r = mapAt(wx, wy);
	if (r < 0 || !ensureLoaded(r)) { return -1; }
	tx = (int)std::floor((wx - maps[r].x) / maps[r].tileW);
	ty = (int)std::floor((wy - maps[r].y) / maps[r].tileH);
	if (tx < 0 || ty < 0 || tx >= maps[r].cols || ty >= maps[r].rows) { return -1; }   // world size bigger than the map
	return r;
}

bool World::bounds(double& x, double& y, double& w, double& h) const {
	bool any = false;
	double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	for (size_t i = 0; i < maps.size(); ++i) {
		const Map& r = maps[i];
		if (!any) { x0 = r.x; y0 = r.y; x1 = r.x + r.width; y1 = r.y + r.height; any = true; continue; }
		x0 = std::min(x0, (double)r.x); y0 = std::min(y0, (double)r.y);
		x1 = std::max(x1, (double)r.x + r.width); y1 = std::max(y1, (double)r.y + r.height);
	}
	x = x0; y = y0; w = x1 - x0; h = y1 - y0;
	return any;
}

// ------------------------------------------------------------------------------------------------
// Solid objects and object markers
// ------------------------------------------------------------------------------------------------
void World::updateSolid(int index) {
	Map& map = maps[index];
	if (!map.loaded) { return; }
	for (uint8_t& s : map.solid) { s &= Map::InCollisionLayer; }
	const MapState& st = states[index];
	for (const TiledObject& o : map.objects) {
		const auto over = st.solidOverrides.find(o.id);
		if (over != st.solidOverrides.end() ? over->second : o.solidAtStart) {
			for (int t : o.tiles) { map.solid[(size_t)t] |= Map::UnderSolidObject; }
		}
	}
}

void World::setObjectSolid(int map, int objectId, bool solid) {
	states[map].solidOverrides[objectId] = solid;
	updateSolid(map);
	touch(map);
}

void World::setObjectMarker(int map, int objectId, const std::string& marker) {
	states[map].objectMarkers[objectId] = marker;
}

}  // namespace minimap
