#include "tiled_map.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

#include "base64.h"
#include "../third_party/json/json.hpp"
#include "../third_party/miniz/miniz.h"
#include "../third_party/pugixml/pugixml.hpp"

namespace minimap {

using json = nlohmann::json;

// ------------------------------------------------------------------------------------------------
// Small helpers
// ------------------------------------------------------------------------------------------------
// A number read from a file, kept within reach (±kMaxWorldPosition), so a broken file cannot make sums that overflow.
// Not a number: the fallback.
static double withinReach(double v, double fallback) {
	return std::isfinite(v) ? std::clamp(v, (double)-kMaxWorldPosition, (double)kMaxWorldPosition) : fallback;
}
static int whole(const pugi::xml_attribute& a, int fallback = 0) { return a ? (int)withinReach(a.as_double(fallback), fallback) : fallback; }
static double real(const pugi::xml_attribute& a, double fallback = 0) { return a ? withinReach(a.as_double(fallback), fallback) : fallback; }

std::string lowerCase(std::string s) {
	for (char& c : s) { c = (char)std::tolower((unsigned char)c); }
	return s;
}

std::vector<std::string> splitNames(const std::string& list) {
	std::vector<std::string> out;
	std::stringstream ss(list);
	std::string item;
	while (std::getline(ss, item, ',')) {
		const size_t a = item.find_first_not_of(" \t"), b = item.find_last_not_of(" \t");
		if (a != std::string::npos) { out.push_back(lowerCase(item.substr(a, b - a + 1))); }
	}
	return out;
}

const std::string* findProperty(const PropertyMap& props, const std::string& name) {
	if (name.empty()) { return nullptr; }
	const auto exact = props.find(name);
	if (exact != props.end()) { return &exact->second; }
	const std::string wanted = lowerCase(name);
	for (const auto& p : props) {
		if (lowerCase(p.first) == wanted) { return &p.second; }
	}
	return nullptr;
}

bool isTrue(const std::string& value) {
	const std::string v = lowerCase(value);
	return v == "true" || v == "1" || v == "yes";
}

bool parseColor(const std::string& text, uint32_t& rgb) {
	std::string s = text;
	if (!s.empty() && s[0] == '#') { s.erase(0, 1); }
	if ((s.size() != 6 && s.size() != 8) || s.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) { return false; }
	rgb = (uint32_t)std::strtoul(s.c_str(), nullptr, 16) & 0xFFFFFFu;   // #AARRGGBB: dropping the top byte leaves RRGGBB
	return true;
}

std::string folderOf(const std::string& path) {
	const size_t slash = path.find_last_of("/\\");
	return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

std::string joinPath(const std::string& folder, const std::string& relative) {
	const bool absolute = !relative.empty() && (relative[0] == '/' || relative[0] == '\\' || relative.find(':') != std::string::npos);
	return absolute ? relative : folder + relative;
}

// ------------------------------------------------------------------------------------------------
// Tile layer data: CSV, or base64 with no / zlib / gzip compression
// ------------------------------------------------------------------------------------------------
// Inflates zlib or gzip data whose decompressed size we know (width * height * 4 bytes).
static bool inflate(const std::string& compression, const std::vector<uint8_t>& in, size_t expected, std::vector<uint8_t>& out) {
	size_t start = 0;
	int flags = TINFL_FLAG_PARSE_ZLIB_HEADER;
	if (compression == "gzip") {
		// gzip header: 10 bytes, then optional extra field, file name, comment and header CRC (RFC 1952)
		if (in.size() < 18 || in[0] != 0x1F || in[1] != 0x8B) { return false; }
		const uint8_t f = in[3];
		start = 10;
		if (f & 4) { start += 2 + (in[start] | (in[start + 1] << 8)); }
		if (f & 8) { while (start < in.size() && in[start] != 0) { ++start; } ++start; }
		if (f & 16) { while (start < in.size() && in[start] != 0) { ++start; } ++start; }
		if (f & 2) { start += 2; }
		if (start >= in.size()) { return false; }
		flags = 0;   // raw deflate
	}
	out.assign(expected, 0);
	const size_t n = tinfl_decompress_mem_to_mem(out.data(), expected, in.data() + start, in.size() - start, flags);
	return n == expected;
}

// Tile layers are allocated as width * height: sizes Tiled cannot make (negative, or billions of tiles) are refused before that
static bool checkLayerSize(const TileLayer& layer, std::string& error) {
	if (layer.width > 0 && layer.height > 0 && (long long)layer.width * layer.height <= kMaxMapTiles) { return true; }
	error = "Layer '" + layer.name + "' has a size the minimap cannot use (" + std::to_string(layer.width) + " x " + std::to_string(layer.height) + " tiles).";
	return false;
}

static bool decodeLayerData(const std::string& text, const std::string& encoding, const std::string& compression,
                            TileLayer& layer, std::string& error) {
	if (!checkLayerSize(layer, error)) { return false; }
	const size_t count = (size_t)layer.width * layer.height;
	layer.gids.assign(count, 0);
	if (encoding == "csv") {
		size_t i = 0;
		const char* p = text.c_str();
		while (*p && i < count) {
			while (*p && !std::isdigit((unsigned char)*p)) { ++p; }
			if (!*p) { break; }
			char* end = nullptr;
			layer.gids[i++] = (uint32_t)std::strtoul(p, &end, 10);
			p = end;
		}
		if (i != count) { error = "Layer '" + layer.name + "' has " + std::to_string(i) + " tiles, expected " + std::to_string(count) + "."; return false; }
		return true;
	}
	if (encoding != "base64") { error = "Layer '" + layer.name + "' uses encoding '" + encoding + "', which is not supported."; return false; }
	std::vector<uint8_t> bytes;
	if (!fromBase64(text, bytes)) { error = "Layer '" + layer.name + "' has invalid base64 data."; return false; }
	if (compression == "zlib" || compression == "gzip") {
		std::vector<uint8_t> raw;
		if (!inflate(compression, bytes, count * 4, raw)) { error = "Layer '" + layer.name + "': could not decompress its " + compression + " data."; return false; }
		bytes.swap(raw);
	} else if (!compression.empty()) {
		error = "Layer '" + layer.name + "' uses compression '" + compression + "', which is not supported. Use CSV, uncompressed, zlib or gzip in Tiled's map properties.";
		return false;
	}
	if (bytes.size() < count * 4) { error = "Layer '" + layer.name + "' has too little data."; return false; }
	for (size_t i = 0; i < count; ++i) {
		const uint8_t* b = bytes.data() + i * 4;
		layer.gids[i] = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
	}
	return true;
}

// ------------------------------------------------------------------------------------------------
// TMX (XML)
// ------------------------------------------------------------------------------------------------
// Layer groups and class properties can hold each other: a broken file must not nest them until the stack is used up
static constexpr int kMaxGroupDepth = 200, kMaxClassDepth = 16;
static const char kGroupsTooDeep[] = "Its group layers are nested too deeply.";

// Members of class properties (Tiled 1.8+) are kept under "class property.member", e.g. "Minimap.fill_color", at any depth.
// Tiled leaves out members that keep the default value of the project's class, so those cannot be read from the map.
static void readXmlProperties(const pugi::xml_node& owner, PropertyMap& out, const std::string& prefix = std::string(), int depth = 0) {
	if (depth > kMaxClassDepth) { return; }
	for (const auto& p : owner.child("properties").children("property")) {
		const std::string name = prefix + p.attribute("name").as_string();
		if (std::string(p.attribute("type").as_string()) == "class") { readXmlProperties(p, out, name + ".", depth + 1); continue; }
		// Multi-line strings keep their value as the element's text instead of a "value" attribute
		out[name] = p.attribute("value") ? p.attribute("value").as_string() : p.text().as_string();
	}
}

static std::vector<std::pair<double, double>> parsePoints(const std::string& text, double ox, double oy) {
	std::vector<std::pair<double, double>> pts;
	std::istringstream ss(text);
	std::string pair;
	while (ss >> pair) {
		const size_t comma = pair.find(',');
		if (comma == std::string::npos) { continue; }
		pts.emplace_back(ox + withinReach(std::atof(pair.substr(0, comma).c_str()), 0), oy + withinReach(std::atof(pair.substr(comma + 1).c_str()), 0));
	}
	return pts;
}

// Tiled turns an object clockwise around its x, y (the bottom-left corner of a tile object). A turned rectangle or ellipse
// becomes a polygon, so the rest of the code need not know about rotation.
static void rotate(MapObject& o, double degrees, double pivotX, double pivotY) {
	const bool box = o.shape == MapObject::Shape::Rectangle || o.shape == MapObject::Shape::Ellipse;
	if (degrees == 0 || o.shape == MapObject::Shape::Point || (box && (o.width <= 0 || o.height <= 0))) { return; }
	constexpr double kPi = 3.14159265358979323846;
	if (o.shape == MapObject::Shape::Rectangle) {
		o.points = { { o.x, o.y }, { o.x + o.width, o.y }, { o.x + o.width, o.y + o.height }, { o.x, o.y + o.height } };
	} else if (o.shape == MapObject::Shape::Ellipse) {
		constexpr int kSides = 32;
		for (int i = 0; i < kSides; ++i) {
			const double a = 2 * kPi * i / kSides;
			o.points.emplace_back(o.x + o.width / 2 * (1 + std::cos(a)), o.y + o.height / 2 * (1 + std::sin(a)));
		}
	}
	if (box) { o.shape = MapObject::Shape::Polygon; }
	const double angle = std::fmod(degrees, 360) * kPi / 180, c = std::cos(angle), s = std::sin(angle);
	for (auto& p : o.points) {
		const double dx = p.first - pivotX, dy = p.second - pivotY;
		p = { pivotX + dx * c - dy * s, pivotY + dx * s + dy * c };
	}
}

static void readXmlObject(const pugi::xml_node& o, double offX, double offY, MapFile& map) {
	MapObject obj;
	obj.id = whole(o.attribute("id"));
	obj.name = o.attribute("name").as_string();
	obj.className = o.attribute("class") ? o.attribute("class").as_string() : o.attribute("type").as_string();
	obj.x = real(o.attribute("x")) + offX;
	obj.y = real(o.attribute("y")) + offY;
	obj.width = real(o.attribute("width"));
	obj.height = real(o.attribute("height"));
	if (o.attribute("gid")) { obj.y -= obj.height; }   // tile objects are anchored at their bottom-left corner
	if (o.child("ellipse")) { obj.shape = MapObject::Shape::Ellipse; }
	else if (o.child("point")) { obj.shape = MapObject::Shape::Point; }
	else if (o.child("polygon")) { obj.shape = MapObject::Shape::Polygon; obj.points = parsePoints(o.child("polygon").attribute("points").as_string(), obj.x, obj.y); }
	else if (o.child("polyline")) { obj.shape = MapObject::Shape::Polyline; obj.points = parsePoints(o.child("polyline").attribute("points").as_string(), obj.x, obj.y); }
	rotate(obj, real(o.attribute("rotation")), obj.x, o.attribute("gid") ? obj.y + obj.height : obj.y);
	readXmlProperties(o, obj.properties);
	map.objects.push_back(std::move(obj));
}

// Isometric, staggered, hexagonal...: their tiles are not a grid of rectangles, so nothing would be in the right place
static bool checkOrientation(const std::string& orientation, std::string& error) {
	if (orientation.empty() || orientation == "orthogonal") { return true; }
	error = "Its orientation is '" + orientation + "', which is not supported. Only orthogonal maps are.";
	return false;
}

static int nextLayerOrder(const MapFile& map) { return (int)(map.tileLayers.size() + map.imageLayers.size()); }

static bool readXmlLayers(const pugi::xml_node& parent, const std::string& folder, double offX, double offY, bool shown, double opacity, int depth, MapFile& map, std::string& error) {
	if (depth > kMaxGroupDepth) { error = kGroupsTooDeep; return false; }
	for (const auto& node : parent.children()) {
		const std::string kind = node.name();
		const double x = offX + real(node.attribute("offsetx")), y = offY + real(node.attribute("offsety"));
		const bool visible = shown && whole(node.attribute("visible"), 1) != 0;
		const double alpha = opacity * real(node.attribute("opacity"), 1);
		if (kind == "layer") {
			TileLayer layer;
			layer.name = node.attribute("name").as_string();
			layer.visible = visible;
			layer.opacity = alpha;
			layer.order = nextLayerOrder(map);
			layer.width = whole(node.attribute("width"), map.width);
			layer.height = whole(node.attribute("height"), map.height);
			const auto data = node.child("data");
			if (data.child("chunk")) { error = "Layer '" + layer.name + "' is from an infinite map, which is not supported."; return false; }
			if (data.attribute("encoding")) {
				if (!decodeLayerData(data.text().as_string(), data.attribute("encoding").as_string(), data.attribute("compression").as_string(), layer, error)) { return false; }
			} else {   // oldest format: one <tile gid="..."/> element per tile
				if (!checkLayerSize(layer, error)) { return false; }
				layer.gids.assign((size_t)layer.width * layer.height, 0);
				size_t i = 0;
				for (const auto& t : data.children("tile")) { if (i < layer.gids.size()) { layer.gids[i++] = t.attribute("gid").as_uint(); } }
			}
			map.tileLayers.push_back(std::move(layer));
		} else if (kind == "imagelayer") {
			ImageLayer layer;
			layer.name = node.attribute("name").as_string();
			layer.visible = visible;
			layer.opacity = alpha;
			layer.order = nextLayerOrder(map);
			const std::string source = node.child("image").attribute("source").as_string();
			if (!source.empty()) { layer.image = joinPath(folder, source); }
			layer.x = x;
			layer.y = y;
			layer.repeatX = whole(node.attribute("repeatx")) != 0;
			layer.repeatY = whole(node.attribute("repeaty")) != 0;
			map.imageLayers.push_back(std::move(layer));
		} else if (kind == "objectgroup") {
			for (const auto& o : node.children("object")) { readXmlObject(o, x, y, map); }
		} else if (kind == "group") {
			if (!readXmlLayers(node, folder, x, y, visible, alpha, depth + 1, map, error)) { return false; }
		}
	}
	return true;
}

// The parts of a <tileset> element (in a map, or the root of a .tsx file) that give its tiles' pictures
static void readXmlTileset(const pugi::xml_node& node, const std::string& folder, Tileset& ts) {
	ts.name = node.attribute("name").as_string();
	ts.tileWidth = whole(node.attribute("tilewidth"));
	ts.tileHeight = whole(node.attribute("tileheight"));
	ts.spacing = std::max(0, whole(node.attribute("spacing")));
	ts.margin = std::max(0, whole(node.attribute("margin")));
	ts.tileCount = whole(node.attribute("tilecount"));
	ts.offsetX = whole(node.child("tileoffset").attribute("x"));
	ts.offsetY = whole(node.child("tileoffset").attribute("y"));
	ts.gridSize = std::string(node.attribute("tilerendersize").as_string()) == "grid";
	const auto image = node.child("image");
	if (image) { ts.image = joinPath(folder, image.attribute("source").as_string()); }
	for (const auto& tile : node.children("tile")) {
		const auto own = tile.child("image");
		const auto frame = tile.child("animation").child("frame");
		if (!own && !frame) { continue; }
		Tileset::TileImage t;
		t.id = whole(tile.attribute("id"));
		if (own) { t.image = joinPath(folder, own.attribute("source").as_string()); }
		if (frame) { t.firstFrame = whole(frame.attribute("tileid")); }
		t.x = whole(tile.attribute("x"));   // Tiled 1.9+: the part of the image this tile uses
		t.y = whole(tile.attribute("y"));
		t.width = whole(tile.attribute("width"));
		t.height = whole(tile.attribute("height"));
		ts.tileImages.push_back(std::move(t));
	}
}

static bool parseTmx(const std::string& text, const std::string& path, MapFile& map, std::string& error) {
	pugi::xml_document doc;
	const auto result = doc.load_buffer(text.data(), text.size());
	if (!result) { error = std::string("Not valid XML: ") + result.description(); return false; }
	const auto root = doc.child("map");
	if (!root) { error = "No <map> element."; return false; }
	if (whole(root.attribute("infinite")) != 0) { error = "Infinite maps are not supported. Turn off 'Infinite' in Tiled's map properties."; return false; }
	if (!checkOrientation(root.attribute("orientation").as_string(), error)) { return false; }
	map.width = whole(root.attribute("width"));
	map.height = whole(root.attribute("height"));
	map.tileWidth = whole(root.attribute("tilewidth"));
	map.tileHeight = whole(root.attribute("tileheight"));
	readXmlProperties(root, map.properties);
	const std::string folder = folderOf(path);
	for (const auto& node : root.children("tileset")) {
		Tileset ts;
		ts.firstGid = node.attribute("firstgid").as_uint();
		if (node.attribute("source")) { ts.source = joinPath(folder, node.attribute("source").as_string()); }
		else { readXmlTileset(node, folder, ts); }
		map.tilesets.push_back(std::move(ts));
	}
	return readXmlLayers(root, folder, 0, 0, true, 1, 0, map, error);
}

// ------------------------------------------------------------------------------------------------
// TMJ (JSON)
// ------------------------------------------------------------------------------------------------
static std::string jsonValueText(const json& v) {
	if (v.is_string()) { return v.get<std::string>(); }
	if (v.is_boolean()) { return v.get<bool>() ? "true" : "false"; }
	if (v.is_number_integer()) { return std::to_string(v.get<long long>()); }
	if (v.is_number()) { std::ostringstream ss; ss << v.get<double>(); return ss.str(); }
	return std::string();   // class members and other structured values are not used by the minimap
}

// A class property's value is an object of its members (only those that differ from the class default), nested for members
// that are classes themselves: kept as "class property.member" (see readXmlProperties)
static void readJsonClassMembers(const json& value, PropertyMap& out, const std::string& prefix, int depth = 0) {
	if (depth > kMaxClassDepth) { return; }
	for (auto it = value.begin(); it != value.end(); ++it) {
		if (it.value().is_object()) { readJsonClassMembers(it.value(), out, prefix + it.key() + ".", depth + 1); }
		else { out[prefix + it.key()] = jsonValueText(it.value()); }
	}
}

static void readJsonProperties(const json& owner, PropertyMap& out) {
	if (!owner.contains("properties") || !owner["properties"].is_array()) { return; }
	for (const auto& p : owner["properties"]) {
		if (!p.is_object() || !p.contains("name") || !p.contains("value") || !p["name"].is_string()) { continue; }
		const std::string name = p["name"].get<std::string>();
		if (p["value"].is_object()) { readJsonClassMembers(p["value"], out, name + "."); }
		else { out[name] = jsonValueText(p["value"]); }
	}
}

static double num(const json& o, const char* key, double fallback = 0) { return o.contains(key) && o[key].is_number() ? withinReach(o[key].get<double>(), fallback) : fallback; }
static std::string str(const json& o, const char* key) { return o.contains(key) && o[key].is_string() ? o[key].get<std::string>() : std::string(); }

static void readJsonObject(const json& o, double offX, double offY, MapFile& map) {
	MapObject obj;
	obj.id = (int)num(o, "id");
	obj.name = str(o, "name");
	obj.className = o.contains("class") ? str(o, "class") : str(o, "type");
	obj.x = num(o, "x") + offX;
	obj.y = num(o, "y") + offY;
	obj.width = num(o, "width");
	obj.height = num(o, "height");
	if (o.contains("gid")) { obj.y -= obj.height; }
	const auto points = [&](const char* key) {
		std::vector<std::pair<double, double>> pts;
		for (const auto& p : o[key]) { pts.emplace_back(obj.x + num(p, "x"), obj.y + num(p, "y")); }
		return pts;
	};
	if (o.value("ellipse", false)) { obj.shape = MapObject::Shape::Ellipse; }
	else if (o.value("point", false)) { obj.shape = MapObject::Shape::Point; }
	else if (o.contains("polygon") && o["polygon"].is_array()) { obj.shape = MapObject::Shape::Polygon; obj.points = points("polygon"); }
	else if (o.contains("polyline") && o["polyline"].is_array()) { obj.shape = MapObject::Shape::Polyline; obj.points = points("polyline"); }
	rotate(obj, num(o, "rotation"), obj.x, o.contains("gid") ? obj.y + obj.height : obj.y);
	readJsonProperties(o, obj.properties);
	map.objects.push_back(std::move(obj));
}

static bool readJsonLayers(const json& parent, const std::string& folder, double offX, double offY, bool shown, double opacity, int depth, MapFile& map, std::string& error) {
	if (depth > kMaxGroupDepth) { error = kGroupsTooDeep; return false; }
	if (!parent.contains("layers") || !parent["layers"].is_array()) { return true; }
	for (const auto& node : parent["layers"]) {
		const std::string kind = str(node, "type");
		const double x = offX + num(node, "offsetx"), y = offY + num(node, "offsety");
		const bool visible = shown && node.value("visible", true);
		const double alpha = opacity * num(node, "opacity", 1);
		if (kind == "tilelayer") {
			TileLayer layer;
			layer.name = str(node, "name");
			layer.visible = visible;
			layer.opacity = alpha;
			layer.order = nextLayerOrder(map);
			layer.width = (int)num(node, "width", map.width);
			layer.height = (int)num(node, "height", map.height);
			if (node.contains("chunks")) { error = "Layer '" + layer.name + "' is from an infinite map, which is not supported."; return false; }
			if (!node.contains("data")) { continue; }
			const json& data = node["data"];
			if (data.is_array()) {
				if (!checkLayerSize(layer, error)) { return false; }
				layer.gids.assign((size_t)layer.width * layer.height, 0);
				for (size_t i = 0; i < data.size() && i < layer.gids.size(); ++i) { layer.gids[i] = data[i].is_number() ? data[i].get<uint32_t>() : 0; }
			} else if (data.is_string()) {
				if (!decodeLayerData(data.get<std::string>(), str(node, "encoding"), str(node, "compression"), layer, error)) { return false; }
			}
			map.tileLayers.push_back(std::move(layer));
		} else if (kind == "imagelayer") {
			ImageLayer layer;
			layer.name = str(node, "name");
			layer.visible = visible;
			layer.opacity = alpha;
			layer.order = nextLayerOrder(map);
			if (!str(node, "image").empty()) { layer.image = joinPath(folder, str(node, "image")); }
			layer.x = x;
			layer.y = y;
			layer.repeatX = node.value("repeatx", false);
			layer.repeatY = node.value("repeaty", false);
			map.imageLayers.push_back(std::move(layer));
		} else if (kind == "objectgroup") {
			if (node.contains("objects") && node["objects"].is_array()) {
				for (const auto& o : node["objects"]) { readJsonObject(o, x, y, map); }
			}
		} else if (kind == "group") {
			if (!readJsonLayers(node, folder, x, y, visible, alpha, depth + 1, map, error)) { return false; }
		}
	}
	return true;
}

static void readJsonTileset(const json& node, const std::string& folder, Tileset& ts) {
	ts.name = str(node, "name");
	ts.tileWidth = (int)num(node, "tilewidth");
	ts.tileHeight = (int)num(node, "tileheight");
	ts.spacing = std::max(0, (int)num(node, "spacing"));
	ts.margin = std::max(0, (int)num(node, "margin"));
	ts.tileCount = (int)num(node, "tilecount");
	if (node.contains("tileoffset") && node["tileoffset"].is_object()) {
		ts.offsetX = (int)num(node["tileoffset"], "x");
		ts.offsetY = (int)num(node["tileoffset"], "y");
	}
	ts.gridSize = str(node, "tilerendersize") == "grid";
	if (!str(node, "image").empty()) { ts.image = joinPath(folder, str(node, "image")); }
	if (!node.contains("tiles") || !node["tiles"].is_array()) { return; }
	for (const auto& tile : node["tiles"]) {
		if (!tile.is_object()) { continue; }
		const bool animated = tile.contains("animation") && tile["animation"].is_array() && !tile["animation"].empty() && tile["animation"][0].is_object();
		if (str(tile, "image").empty() && !animated) { continue; }
		Tileset::TileImage t;
		t.id = (int)num(tile, "id");
		if (!str(tile, "image").empty()) { t.image = joinPath(folder, str(tile, "image")); }
		if (animated) { t.firstFrame = (int)num(tile["animation"][0], "tileid"); }
		t.x = (int)num(tile, "x");
		t.y = (int)num(tile, "y");
		t.width = (int)num(tile, "width");
		t.height = (int)num(tile, "height");
		ts.tileImages.push_back(std::move(t));
	}
}

static bool parseTmj(const std::string& text, const std::string& path, MapFile& map, std::string& error) {
	const json root = json::parse(text, nullptr, false);
	if (root.is_discarded() || !root.is_object()) { error = "Not valid JSON."; return false; }
	if (root.value("infinite", false)) { error = "Infinite maps are not supported. Turn off 'Infinite' in Tiled's map properties."; return false; }
	if (!checkOrientation(str(root, "orientation"), error)) { return false; }
	map.width = (int)num(root, "width");
	map.height = (int)num(root, "height");
	map.tileWidth = (int)num(root, "tilewidth");
	map.tileHeight = (int)num(root, "tileheight");
	readJsonProperties(root, map.properties);
	const std::string folder = folderOf(path);
	if (root.contains("tilesets") && root["tilesets"].is_array()) {
		for (const auto& node : root["tilesets"]) {
			if (!node.is_object()) { continue; }
			Tileset ts;
			ts.firstGid = (uint32_t)num(node, "firstgid");
			if (!str(node, "source").empty()) { ts.source = joinPath(folder, str(node, "source")); }
			else { readJsonTileset(node, folder, ts); }
			map.tilesets.push_back(std::move(ts));
		}
	}
	return readJsonLayers(root, folder, 0, 0, true, 1, 0, map, error);
}

static bool endsWith(const std::string& lowerPath, const char* ext) {
	const size_t n = std::char_traits<char>::length(ext);
	return lowerPath.size() >= n && lowerPath.compare(lowerPath.size() - n, n, ext) == 0;
}

bool parseMap(const std::string& text, const std::string& path, MapFile& out, std::string& error) {
	out = MapFile();
	const std::string lower = lowerCase(path);
	bool ok = false;
	try {   // a value of an unexpected type in a JSON map, or a map too big for memory, must not crash the game
		ok = (endsWith(lower, ".tmj") || endsWith(lower, ".json")) ? parseTmj(text, path, out, error) : parseTmx(text, path, out, error);
	} catch (const std::exception& e) {
		error = std::string("Could not read it: ") + e.what();
		ok = false;
	}
	if (ok && (out.width <= 0 || out.height <= 0 || out.tileWidth <= 0 || out.tileHeight <= 0 || (long long)out.width * out.height > kMaxMapTiles
	           || out.tileWidth > kMaxTileSize || out.tileHeight > kMaxTileSize
	           || (long long)out.width * out.tileWidth > kMaxWorldPosition || (long long)out.height * out.tileHeight > kMaxWorldPosition)) {
		error = "The map has no size or tile size, or is too big (" + std::to_string(out.width) + " x " + std::to_string(out.height) + " tiles of "
		        + std::to_string(out.tileWidth) + " x " + std::to_string(out.tileHeight) + " pixels).";
		ok = false;
	}
	if (!ok) { error = path + ": " + error; }
	std::sort(out.tilesets.begin(), out.tilesets.end(), [](const Tileset& a, const Tileset& b) { return a.firstGid < b.firstGid; });
	return ok;
}

bool parseTileset(const std::string& text, const std::string& path, Tileset& out, std::string& error) {
	const uint32_t firstGid = out.firstGid;
	const std::string source = out.source;
	out = Tileset();
	out.firstGid = firstGid;
	out.source = source;
	const std::string lower = lowerCase(path);
	if (endsWith(lower, ".tsj") || endsWith(lower, ".json")) {
		const json root = json::parse(text, nullptr, false);
		if (root.is_discarded() || !root.is_object()) { error = path + ": not valid JSON."; return false; }
		try { readJsonTileset(root, folderOf(path), out); }
		catch (const std::exception& e) { error = path + ": could not read it: " + e.what(); return false; }
	} else {
		pugi::xml_document doc;
		const auto result = doc.load_buffer(text.data(), text.size());
		if (!result) { error = path + ": not valid XML: " + result.description(); return false; }
		const auto root = doc.child("tileset");
		if (!root) { error = path + ": no <tileset> element."; return false; }
		readXmlTileset(root, folderOf(path), out);
	}
	return true;
}

}  // namespace minimap
