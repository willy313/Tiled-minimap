#include "save_state.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "../third_party/miniz/miniz.h"
#include "reveal.h"

namespace minimap {

// ------------------------------------------------------------------------------------------------
// Text helpers
// ------------------------------------------------------------------------------------------------
static const char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static std::string toBase64(const std::vector<uint8_t>& bytes) {
	std::string out;
	out.reserve((bytes.size() + 2) / 3 * 4);
	for (size_t i = 0; i < bytes.size(); i += 3) {
		const uint32_t n = (bytes[i] << 16) | ((i + 1 < bytes.size() ? bytes[i + 1] : 0) << 8) | (i + 2 < bytes.size() ? bytes[i + 2] : 0);
		const size_t chars = bytes.size() - i >= 3 ? 4 : bytes.size() - i + 1;   // no padding
		for (size_t c = 0; c < chars; ++c) { out += kBase64[(n >> (18 - 6 * c)) & 63]; }
	}
	return out;
}

static bool fromBase64(const std::string& text, std::vector<uint8_t>& bytes) {
	static const struct Table {
		int8_t value[256];
		Table() {
			std::fill(value, value + 256, (int8_t)-1);
			for (int i = 0; i < 64; ++i) { value[(uint8_t)kBase64[i]] = (int8_t)i; }
		}
	} table;
	bytes.clear();
	bytes.reserve(text.size() * 3 / 4);
	uint32_t buffer = 0;
	int bits = 0;
	for (char c : text) {
		const int v = table.value[(uint8_t)c];
		if (v < 0) { return false; }
		buffer = (buffer << 6) | (uint32_t)v;
		bits += 6;
		if (bits >= 8) { bits -= 8; bytes.push_back((uint8_t)(buffer >> bits)); }
	}
	return true;
}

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

static bool anyDiscovered(const std::vector<uint8_t>& tiles) {
	return std::any_of(tiles.begin(), tiles.end(), [](uint8_t t) { return t != Hidden; });
}

// ------------------------------------------------------------------------------------------------
// Tiles
// ------------------------------------------------------------------------------------------------
// TMM3: four tiles a byte (2 bits each, the first tile in the lowest bits), compressed with zlib, then base64
static std::string encodeTiles(const std::vector<uint8_t>& tiles) {
	std::vector<uint8_t> packed((tiles.size() + 3) / 4, 0);
	for (size_t t = 0; t < tiles.size(); ++t) { packed[t / 4] |= (uint8_t)((tiles[t] & 3) << (t % 4 * 2)); }
	mz_ulong size = mz_compressBound((mz_ulong)packed.size());
	std::vector<uint8_t> zipped(size);
	if (mz_compress2(zipped.data(), &size, packed.data(), (mz_ulong)packed.size(), MZ_DEFAULT_LEVEL) != MZ_OK) { return std::string(); }
	zipped.resize(size);
	return toBase64(zipped);
}

static bool decodeTiles(const std::string& text, size_t count, std::vector<uint8_t>& tiles) {
	std::vector<uint8_t> zipped;
	if (!fromBase64(text, zipped)) { return false; }
	std::vector<uint8_t> packed((count + 3) / 4);
	mz_ulong size = (mz_ulong)packed.size();
	if (mz_uncompress(packed.data(), &size, zipped.data(), (mz_ulong)zipped.size()) != MZ_OK || size != packed.size()) { return false; }
	tiles.resize(count);
	for (size_t t = 0; t < count; ++t) { tiles[t] = (uint8_t)std::min((packed[t / 4] >> (t % 4 * 2)) & 3, (int)Visited); }
	return true;
}

// TMM2 (older saves): run-length bytes (state | (run length - 1) << 2), then base64
static bool decodeRuns(const std::string& text, size_t count, std::vector<uint8_t>& tiles) {
	std::vector<uint8_t> runs;
	if (!fromBase64(text, runs)) { return false; }
	tiles.clear();
	tiles.reserve(count);
	for (uint8_t b : runs) {
		const size_t n = (size_t)(b >> 2) + 1;
		if (tiles.size() + n > count) { return false; }
		tiles.insert(tiles.end(), n, (uint8_t)std::min(b & 3, (int)Visited));
	}
	return tiles.size() == count;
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
		const std::vector<uint8_t>& tiles = read ? st.tiles : st.savedTiles;
		const bool anyTile = anyDiscovered(tiles);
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
	for (const MarkerRule& r : markers.rules) { out += ";T," + std::to_string(r.matchBy) + "," + escape(r.value) + "," + escape(r.marker); }
	for (const auto& v : markers.visibility) { out += ";V," + escape(v.first) + "," + std::to_string((int)v.second); }
	for (const std::string& m : markers.invisible) { out += ";H," + escape(m) + ",1"; }
	return out;
}

// R,<map name>,<cols>x<rows>,<flags>,<tiles>
static void loadMapItem(World& world, int map, const std::vector<std::string>& f, bool runs, std::string& warning) {
	MapState& st = world.states[map];
	const Map& r = world.maps[map];
	const int flags = std::atoi(f[3].c_str());
	st.entered = (flags & 1) != 0;
	st.revealed = (flags & 2) != 0;
	int cols = 0, rows = 0;
	if (f.size() >= 5 && !f[4].empty() && std::sscanf(f[2].c_str(), "%dx%d", &cols, &rows) == 2) {
		std::vector<uint8_t> tiles;
		const bool sizeOk = cols > 0 && rows > 0 && (long long)cols * rows <= kMaxMapTiles;
		const size_t count = sizeOk ? (size_t)cols * rows : 0;
		if (!st.tiles.empty() && (cols != r.cols || rows != r.rows)) {   // the map was read, and is not the size it had
			warning += "Map '" + r.name + "' changed size; its discovered tiles were dropped. ";
		} else if (!sizeOk || !(runs ? decodeRuns(f[4], count, tiles) : decodeTiles(f[4], count, tiles))) {
			warning += "Map '" + r.name + "': its discovered tiles could not be read. ";
		} else if (!st.tiles.empty()) {   // the map was read: apply now
			st.tiles.swap(tiles);
		} else {                          // kept until the map is read (World::ensureLoaded)
			st.savedTiles.swap(tiles);
			st.savedCols = cols;
			st.savedRows = rows;
		}
	}
	if (st.revealed) { for (uint8_t& t : st.tiles) { t = std::max<uint8_t>(t, Known); } }
	st.discovered = st.revealed || anyDiscovered(st.tiles) || anyDiscovered(st.savedTiles);
}

bool loadState(World& world, Markers& markers, const std::string& text, std::string& warning) {
	warning.clear();
	const std::vector<std::string> items = split(text, ';');
	const bool runs = items[0] == "TMM2";
	if (!runs && items[0] != "TMM3") { return false; }
	resetReveal(world);
	for (size_t i = 1; i < items.size(); ++i) {
		const std::vector<std::string> f = split(items[i], ',');
		if (f.size() < 3) { continue; }
		if (f[0] == "T" && f.size() >= 4) { markers.setRule(std::atoi(f[1].c_str()) == 1 ? 1 : 0, unescape(f[2]), unescape(f[3])); continue; }
		if (f[0] == "H") { markers.invisible.insert(lowerCase(unescape(f[1]))); continue; }
		if (f[0] == "V") {
			const int v = std::atoi(f[2].c_str());
			if (v >= 0 && v <= 4) { markers.visibility[unescape(f[1])] = (MarkerVisibility)v; }
			continue;
		}
		if (f.size() < 4) { continue; }
		const int map = world.findMap(unescape(f[1]));
		if (map < 0) { warning += "Map '" + unescape(f[1]) + "' is not in the world. "; continue; }
		if (f[0] == "S") { world.setObjectSolid(map, std::atoi(f[2].c_str()), f[3] == "1"); }
		else if (f[0] == "O") { world.setObjectMarker(map, std::atoi(f[2].c_str()), unescape(f[3])); }
		else if (f[0] == "R") { loadMapItem(world, map, f, runs, warning); }
		world.touch(map);
	}
	return true;
}

}  // namespace minimap
