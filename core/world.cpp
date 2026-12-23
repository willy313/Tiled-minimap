#include "world.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <new>

#include "../third_party/json/json.hpp"

namespace minimap {

bool MapState::raise(const Map& r, int tx, int ty, uint8_t level) {
	if (tx < 0 || ty < 0 || tx >= r.cols || ty >= r.rows || tiles.empty()) { return false; }
	const size_t i = (size_t)ty * r.cols + tx;
	if (tiles.get(i) >= level) { return false; }
	if (totals.valid && level == Visited && r.solid.get(i) == 0) { ++totals.visited; }
	if (totals.valid && level != Hidden) { totals.addDiscovered(tx, ty); }
	tiles.set(i, level);
	if (level != Hidden) { discovered = true; }
	return true;
}

void MapTotals::addDiscovered(int tx, int ty) {
	if (!anyDiscovered) { anyDiscovered = true; tx0 = tx; ty0 = ty; tx1 = tx + 1; ty1 = ty + 1; return; }
	tx0 = std::min(tx0, tx); ty0 = std::min(ty0, ty); tx1 = std::max(tx1, tx + 1); ty1 = std::max(ty1, ty + 1);
}

const std::string* MapState::objectMarker(int id) const {
	const auto it = objectMarkers.find(id);
	return it == objectMarkers.end() ? nullptr : &it->second;
}

const TiledObject* Map::findObject(int id) const {
	const auto it = std::lower_bound(objectsById.begin(), objectsById.end(), id, [&](uint32_t i, int wanted) { return objects[i].id < wanted; });
	return it != objectsById.end() && objects[*it].id == id ? &objects[*it] : nullptr;
}

// "maps/map1.tmx" -> "maps/map1"
static std::string withoutExtension(std::string path) {
	const size_t slash = path.find_last_of("/\\"), dot = path.find_last_of('.');
	if (dot != std::string::npos && dot > (slash == std::string::npos ? 0 : slash + 1)) { path.erase(dot); }
	return path;
}

// "maps/map1.tmx" -> "map1"
static std::string nameFromFile(const std::string& fileName) {
	const size_t slash = fileName.find_last_of("/\\");
	return withoutExtension(slash == std::string::npos ? fileName : fileName.substr(slash + 1));
}

// A path as it is compared: lower case, '/' between folders
static std::string comparable(const std::string& path) {
	std::string p = lowerCase(path);
	std::replace(p.begin(), p.end(), '\\', '/');
	return p;
}

// ------------------------------------------------------------------------------------------------
// World file
// ------------------------------------------------------------------------------------------------
void World::clear() {
	maps.clear();
	states.clear();
	warnings.clear();
	recentChanges_.clear();
	nextToRead_ = 0;
	++changes;    // what was drawn of the old world is out of date
	++mapsRead;   // and so is what was found in its maps
	tileColors_.clear();
}

// A single Tiled map loaded without a .world file: a world of that one map, at 0,0
static bool isMapFile(const std::string& path) {
	const size_t dot = path.find_last_of('.'), slash = path.find_last_of("/\\");
	if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) { return false; }
	const std::string ext = lowerCase(path.substr(dot));
	return ext == ".tmx" || ext == ".tmj";
}

bool World::load(const std::string& worldPath, const FileReader& reader, std::string& error) {
	std::string text;
	clear();
	if (isMapFile(worldPath)) { return loadMap(worldPath, reader, error); }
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

void World::nameMaps() {
	std::map<std::string, int> uses;
	for (Map& m : maps) { m.name = nameFromFile(m.fileName); ++uses[lowerCase(m.name)]; }
	for (Map& m : maps) {
		if (uses[lowerCase(m.name)] < 2) { continue; }
		m.name = withoutExtension(m.fileName);
		std::replace(m.name.begin(), m.name.end(), '\\', '/');
	}
}

bool World::loadMap(const std::string& mapPath, const FileReader& reader, std::string& error) {
	clear();
	reader_ = reader;
	Map r;
	r.fileName = r.path = mapPath;
	maps.push_back(std::move(r));
	nameMaps();
	states.assign(1, MapState());
	if (!ensureLoaded(0)) {   // its size is only known once it is read
		error = maps[0].loadError.empty() ? "Could not read the map file: " + mapPath : maps[0].loadError;
		clear();
		return false;
	}
	return true;
}

bool World::readWorld(const std::string& text, const std::string& worldPath, std::string& error) {
	const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
	if (j.is_discarded() || !j.is_object()) { error = "The world file is not valid JSON: " + worldPath; return false; }
	// A number of the world file, kept within reach (a broken file must not make positions that overflow)
	const auto num = [](const nlohmann::json& o, const char* k) {
		const double v = o.contains(k) && o[k].is_number() ? o[k].get<double>() : 0;
		return std::isfinite(v) ? (int)std::lround(std::clamp(v, (double)-kMaxWorldPosition, (double)kMaxWorldPosition)) : 0;
	};
	if (j.contains("maps") && j["maps"].is_array()) {
		for (const auto& m : j["maps"]) {
			if (!m.is_object() || !m.contains("fileName") || !m["fileName"].is_string()) { continue; }
			Map r;
			r.fileName = m["fileName"].get<std::string>();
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
	nameMaps();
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
static bool insidePolygon(const std::vector<std::pair<float, float>>& pts, double px, double py) {
	bool inside = false;
	for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
		const double xi = pts[i].first, yi = pts[i].second, xj = pts[j].first, yj = pts[j].second;
		if ((yi > py) != (yj > py) && px < (xj - xi) * (py - yi) / (yj - yi) + xi) { inside = !inside; }
	}
	return inside;
}

std::vector<int> coveredTiles(const Map& map, const TiledObject& o) {
	std::vector<int> tiles;
	if (o.area == TiledObject::Area::None || map.tileW <= 0 || map.tileH <= 0) { return tiles; }
	// The box in map pixels
	const double minX = o.left - map.x, minY = o.top - map.y, maxX = o.right - map.x, maxY = o.bottom - map.y;
	const int tx0 = std::max(0, (int)std::floor(minX / map.tileW)), tx1 = std::min(map.cols - 1, (int)std::floor(maxX / map.tileW));
	const int ty0 = std::max(0, (int)std::floor(minY / map.tileH)), ty1 = std::min(map.rows - 1, (int)std::floor(maxY / map.tileH));
	const double rx = (maxX - minX) / 2, ry = (maxY - minY) / 2;
	for (int ty = ty0; ty <= ty1; ++ty) {
		for (int tx = tx0; tx <= tx1; ++tx) {
			const double cx = (tx + 0.5) * map.tileW, cy = (ty + 0.5) * map.tileH;
			bool inside = false;
			switch (o.area) {
			case TiledObject::Area::Rectangle: inside = cx >= minX && cx < maxX && cy >= minY && cy < maxY; break;
			case TiledObject::Area::Ellipse:
				if (rx > 0 && ry > 0) { const double dx = (cx - minX - rx) / rx, dy = (cy - minY - ry) / ry; inside = dx * dx + dy * dy <= 1.0; }
				break;
			case TiledObject::Area::Polygon: inside = insidePolygon(o.polygon, cx, cy); break;
			case TiledObject::Area::None: break;
			}
			if (inside) { tiles.push_back(ty * map.cols + tx); }
		}
	}
	return tiles;
}

// The object's box in map pixels, and its area
static void readArea(const MapObject& o, TiledObject& t, double& minX, double& minY, double& maxX, double& maxY) {
	minX = o.x; minY = o.y; maxX = o.x + o.width; maxY = o.y + o.height;
	if (o.shape == MapObject::Shape::Polygon || o.shape == MapObject::Shape::Polyline) {
		if (!o.points.empty()) {
			minX = maxX = o.points[0].first; minY = maxY = o.points[0].second;
			for (const auto& p : o.points) { minX = std::min(minX, p.first); maxX = std::max(maxX, p.first); minY = std::min(minY, p.second); maxY = std::max(maxY, p.second); }
		}
	}
	switch (o.shape) {
	case MapObject::Shape::Rectangle: t.area = TiledObject::Area::Rectangle; break;
	case MapObject::Shape::Ellipse: t.area = TiledObject::Area::Ellipse; break;
	case MapObject::Shape::Polygon:
		if (o.points.size() >= 3) {
			t.area = TiledObject::Area::Polygon;
			for (const auto& p : o.points) { t.polygon.emplace_back((float)p.first, (float)p.second); }
		}
		break;
	default: t.area = TiledObject::Area::None; break;   // points and polylines have no area
	}
}

bool World::ensureLoaded(int index) {
	if (index < 0 || index >= (int)maps.size()) { return false; }
	if (maps[index].loaded) { return true; }
	try {   // a map too big for the memory left is reported (On error), not a crash
		return readMap(index);
	} catch (const std::bad_alloc&) {
		Map& map = maps[index];
		map.loaded = false;
		map.solid.clear();
		map.objects.clear();
		map.objectsById.clear();
		++mapsRead;
		map.loadError = "Not enough memory to read the map " + map.path + ".";
		return false;
	}
}

bool World::readMap(int index) {
	Map& map = maps[index];
	if (!map.loadError.empty()) { return false; }   // failed before: don't retry every frame

	std::string text, error;
	MapFile file;
	if (!reader_ || !reader_(map.path, text)) { map.loadError = "Could not read the map file: " + map.path; return false; }
	if (!parseMap(text, map.path, file, error)) { map.loadError = error; return false; }

	map.tileW = file.tileWidth; map.tileH = file.tileHeight;
	map.cols = file.width; map.rows = file.height;
	map.width = file.width * file.tileWidth;   // the map's own size (the .world file's is only used until the map is read)
	map.height = file.height * file.tileHeight;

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
				if (layer.at(tx, ty) != 0) { map.solid.set((size_t)ty * map.cols + tx, Map::InCollisionLayer); }
			}
		}
	}

	// Objects
	map.objects.clear();
	map.objectsById.clear();
	++mapsRead;
	for (const MapObject& o : file.objects) {
		TiledObject t;
		t.id = o.id;
		t.name = o.name;
		t.className = o.className;
		double minX, minY, maxX, maxY;
		readArea(o, t, minX, minY, maxX, maxY);
		t.left = map.x + minX; t.top = map.y + minY;
		t.right = map.x + maxX; t.bottom = map.y + maxY;
		t.x = (t.left + t.right) / 2;
		t.y = (t.top + t.bottom) / 2;
		const std::string* s = names.solidObject.empty() ? nullptr : findProperty(o.properties, names.solidObject);
		t.solidAtStart = s && isTrue(*s);
		map.objects.push_back(std::move(t));
	}
	map.objectsById.resize(map.objects.size());
	for (size_t i = 0; i < map.objects.size(); ++i) { map.objectsById[i] = (uint32_t)i; }
	std::stable_sort(map.objectsById.begin(), map.objectsById.end(), [&](uint32_t a, uint32_t b) { return map.objects[a].id < map.objects[b].id; });
	map.loaded = true;
	updateSolid(index);

	// Tiles from a loaded save; discovered tiles survive a re-read if the map still has the same size
	MapState& st = states[index];
	if (!st.savedTiles.empty()) {
		if (st.savedCols == map.cols && st.savedRows == map.rows) { st.tiles.swap(st.savedTiles); }
		else { warnings.push_back("Map '" + map.name + "' changed size since the exploration was saved; its discovered tiles were dropped."); }
		st.savedTiles.clear();
	}
	if (st.tiles.size() != map.solid.size()) { st.tiles.assign(map.solid.size(), Hidden); }
	st.discovered = st.revealed || st.tiles.any();
	if (st.revealed) { st.tiles.raiseAll(Known); }
	touch(index);
	if (wantPictures && !map.pictureRead) { makePicture(index, file); }   // from this read, so the file is not read twice
	return true;
}

void World::ensureAllLoaded() {
	for (size_t i = 0; i < maps.size(); ++i) { ensureLoaded((int)i); }
}

void World::readNextMap() {
	while (nextToRead_ < maps.size() && (maps[nextToRead_].loaded || !maps[nextToRead_].loadError.empty())) { ++nextToRead_; }
	if (nextToRead_ < maps.size()) { ensureLoaded((int)nextToRead_); }
}

void World::forgetMaps() {
	nextToRead_ = 0;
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
	try {
		std::vector<uint32_t> picture;
		if (!tileColors_.mapPicture(file, map.path, names.backgroundLayers, reader_, picture, map.pictureError)) { return false; }
		map.picture.set(std::move(picture), compressPictures);
		touch(index);
	} catch (const std::bad_alloc&) {
		map.picture.clear();
		map.pictureError = "Not enough memory for the Tiled background of " + map.path + ".";
		return false;
	}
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
	const std::string wanted = comparable(name), bare = comparable(nameFromFile(name));
	int found = -1;   // by its file name alone, unless a map fits better
	for (size_t i = 0; i < maps.size(); ++i) {
		if (comparable(maps[i].name) == wanted || comparable(maps[i].fileName) == wanted || comparable(maps[i].path) == wanted) { return (int)i; }
		if (found < 0 && comparable(nameFromFile(maps[i].fileName)) == bare) { found = (int)i; }
	}
	return found;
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
	map.solid.keepBits(Map::InCollisionLayer);
	MapState& st = states[index];
	st.totals.valid = false;
	for (const TiledObject& o : map.objects) {
		const auto over = st.solidOverrides.find(o.id);
		if (over != st.solidOverrides.end() ? over->second : o.solidAtStart) {
			for (int t : coveredTiles(map, o)) { map.solid.set((size_t)t, map.solid.get((size_t)t) | Map::UnderSolidObject); }
		}
	}
}

void World::setObjectSolid(int map, int objectId, bool solid) {
	states[map].solidOverrides[objectId] = solid;
	updateSolid(map);
	// Only the object's tiles changed (all of the map if it was not read yet)
	const Map& m = maps[map];
	const TiledObject* o = m.loaded ? m.findObject(objectId) : nullptr;
	if (!o || m.tileW <= 0 || m.tileH <= 0) { touch(map); return; }
	const auto tile = [](double px, int size) { return (int)std::floor(px / size); };
	touch(map, tile(o->left - m.x, m.tileW), tile(o->top - m.y, m.tileH), tile(o->right - m.x, m.tileW) + 1, tile(o->bottom - m.y, m.tileH) + 1);
}

const MapTotals& World::totals(int index) {
	const Map& map = maps[index];
	const MapState& st = states[index];
	MapTotals& t = states[index].totals;
	if (t.valid) { return t; }
	t = MapTotals();
	if (!map.loaded || st.tiles.size() != map.solid.size()) { return t; }
	for (int ty = 0; ty < map.rows; ++ty) {
		for (int tx = 0; tx < map.cols; ++tx) {
			const size_t i = (size_t)ty * map.cols + tx;
			const uint8_t seen = st.tiles.get(i);
			if (seen != Hidden) { t.addDiscovered(tx, ty); }
			if (map.solid.get(i) == 0) { ++t.walkable; t.visited += seen == Visited; }
		}
	}
	t.valid = true;
	return t;
}

void World::touch(int map) {
	states[map].totals.valid = false;
	remember(MapChange{ map });
}

void World::touch(int map, int tx0, int ty0, int tx1, int ty1) {
	remember(MapChange{ map, tx0, ty0, tx1, ty1, false });
}

void World::remember(const MapChange& change) {
	++changes;
	if (recentChanges_.size() == kChangesKept) { recentChanges_.erase(recentChanges_.begin()); }
	recentChanges_.push_back(change);
}

bool World::changesSince(unsigned long long seen, std::vector<MapChange>& out) const {
	out.clear();
	if (seen > changes || changes - seen > recentChanges_.size()) { return false; }
	out.assign(recentChanges_.end() - (long)(changes - seen), recentChanges_.end());
	return true;
}

void World::setObjectMarker(int map, int objectId, const std::string& marker) {
	states[map].objectMarkers[objectId] = marker;
}

}  // namespace minimap
