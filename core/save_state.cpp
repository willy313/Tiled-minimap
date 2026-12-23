#include "save_state.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "../third_party/miniz/miniz.h"
#include "base64.h"
#include "reveal.h"

namespace minimap {

// ------------------------------------------------------------------------------------------------
// Text helpers
// ------------------------------------------------------------------------------------------------
static std::string escape(const std::string& s) {
	std::string out;
	for (char c : s) {
		if (c == '%') { out += "%25"; } else if (c == ',') { out += "%2C"; } else if (c == ';') { out += "%3B"; } else { out += c; }
	}
	return out;
}

static std::string unescape(const std::string& s) {
	std::string out;
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] == '%' && i + 2 < s.size()) { out += (char)std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
		else { out += s[i]; }
	}
	return out;
}

static std::vector<std::string> split(const std::string& s, char sep) {   // keeps empty fields, also a last one
	std::vector<std::string> parts;
	size_t start = 0;
	for (size_t at; (at = s.find(sep, start)) != std::string::npos; start = at + 1) { parts.push_back(s.substr(start, at - start)); }
	parts.push_back(s.substr(start));
	return parts;
}

// ------------------------------------------------------------------------------------------------
// Tiles
// ------------------------------------------------------------------------------------------------
// The TileGrid bytes (four tiles a byte, 2 bits each, the first tile in the lowest bits), compressed with zlib, then base64
static std::string encodeTiles(const TileGrid& tiles) {
	const std::vector<uint8_t>& packed = tiles.bytes();
	mz_ulong size = mz_compressBound((mz_ulong)packed.size());
	std::vector<uint8_t> zipped(size);
	if (mz_compress2(zipped.data(), &size, packed.data(), (mz_ulong)packed.size(), MZ_DEFAULT_LEVEL) != MZ_OK) { return std::string(); }
	zipped.resize(size);
	return toBase64(zipped);
}

static bool decodeTiles(const std::string& text, size_t count, TileGrid& tiles) {
	std::vector<uint8_t> zipped;
	if (!fromBase64(text, zipped)) { return false; }
	std::vector<uint8_t> packed((count + 3) / 4);
	mz_ulong size = (mz_ulong)packed.size();
	if (mz_uncompress(packed.data(), &size, zipped.data(), (mz_ulong)zipped.size()) != MZ_OK || size != packed.size()) { return false; }
	if (!tiles.setBytes(std::move(packed), count)) { return false; }
	for (size_t t = 0; t < count; ++t) { if (tiles.get(t) > Visited) { tiles.set(t, Visited); } }   // 3 is no Reveal value
	return true;
}

// ------------------------------------------------------------------------------------------------
// Save and load
// ------------------------------------------------------------------------------------------------
std::string saveState(World& world, const Markers& markers) {
	std::string out = "TMM3";
	for (size_t i = 0; i < world.maps.size(); ++i) {
		const Map& r = world.maps[i];
		const MapState& st = world.states[i];
		// A map not read since a save was loaded still has that save's tiles
		const bool read = !st.tiles.empty();
		const TileGrid& tiles = read ? st.tiles : st.savedTiles;
		const bool anyTile = tiles.any();
		const int flags = (st.entered ? 1 : 0) | (st.revealed ? 2 : 0);
		const std::string name = escape(r.name);
		if (anyTile || flags) {
			const int cols = !anyTile ? 0 : read ? r.cols : st.savedCols, rows = !anyTile ? 0 : read ? r.rows : st.savedRows;
			out += ";R," + name + "," + std::to_string(cols) + "x" + std::to_string(rows) + "," + std::to_string(flags) + ","
			     + (anyTile ? encodeTiles(tiles) : std::string());
		}
		for (const auto& s : st.solidOverrides) { out += ";S," + name + "," + std::to_string(s.first) + "," + (s.second ? "1" : "0"); }
		for (const auto& o : st.objectMarkers) { out += ";O," + name + "," + std::to_string(o.first) + "," + escape(o.second); }
	}
	for (const MarkerRule& r : markers.changedRules) { out += ";T," + std::to_string(r.matchBy) + "," + escape(r.value) + "," + escape(r.marker); }
	for (const std::string& m : markers.invisible) { out += ";H," + escape(m) + ",1"; }
	return out;
}

// R,<map name>,<cols>x<rows>,<flags>,<tiles>
static void loadMapItem(World& world, int map, const std::vector<std::string>& f, std::string& warning) {
	MapState& st = world.states[map];
	const Map& r = world.maps[map];
	const int flags = std::atoi(f[3].c_str());
	st.entered = (flags & 1) != 0;
	st.revealed = (flags & 2) != 0;
	int cols = 0, rows = 0;
	if (f.size() >= 5 && !f[4].empty() && std::sscanf(f[2].c_str(), "%dx%d", &cols, &rows) == 2) {
		TileGrid tiles;
		const bool sizeOk = cols > 0 && rows > 0 && (long long)cols * rows <= kMaxMapTiles;
		const size_t count = sizeOk ? (size_t)cols * rows : 0;
		if (!st.tiles.empty() && (cols != r.cols || rows != r.rows)) {   // the map was read, and is not the size it had
			warning += "Map '" + r.name + "' changed size; its discovered tiles were dropped. ";
		} else if (!sizeOk || !decodeTiles(f[4], count, tiles)) {
			warning += "Map '" + r.name + "': its discovered tiles could not be read. ";
		} else if (!st.tiles.empty()) {   // the map was read: apply now
			st.tiles.swap(tiles);
		} else {                          // kept until the map is read (World::ensureLoaded)
			st.savedTiles.swap(tiles);
			st.savedCols = cols;
			st.savedRows = rows;
		}
	}
	if (st.revealed) { st.tiles.raiseAll(Known); }
	st.discovered = st.revealed || st.tiles.any() || st.savedTiles.any();
}

bool loadState(World& world, Markers& markers, const std::string& text, std::string& warning) {
	warning.clear();
	const std::vector<std::string> items = split(text, ';');
	if (items[0] != "TMM3") { return false; }
	resetReveal(world);
	markers.invisible.clear();   // markers made invisible are part of the game's state, like the rest
	for (size_t i = 1; i < items.size(); ++i) {
		const std::vector<std::string> f = split(items[i], ',');
		if (f.size() < 3) { continue; }
		if (f[0] == "T" && f.size() >= 4) { markers.changeRule(std::atoi(f[1].c_str()) == 1 ? 1 : 0, unescape(f[2]), unescape(f[3])); continue; }
		if (f[0] == "H") { markers.invisible.insert(lowerCase(unescape(f[1]))); continue; }
		if (f.size() < 4) { continue; }
		const int map = world.findMap(unescape(f[1]));
		if (map < 0) { warning += "Map '" + unescape(f[1]) + "' is not in the world. "; continue; }
		if (f[0] == "S") { world.setObjectSolid(map, std::atoi(f[2].c_str()), f[3] == "1"); }
		else if (f[0] == "O") { world.setObjectMarker(map, std::atoi(f[2].c_str()), unescape(f[3])); }
		else if (f[0] == "R") { loadMapItem(world, map, f, warning); }
		world.touch(map);
	}
	return true;
}

}  // namespace minimap
