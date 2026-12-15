#include "save_state.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

#include "reveal.h"

namespace minimap {

static const char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static std::string toBase64(const std::vector<uint8_t>& bytes) {
	std::string out;
	for (size_t i = 0; i < bytes.size(); i += 3) {
		const uint32_t n = (bytes[i] << 16) | ((i + 1 < bytes.size() ? bytes[i + 1] : 0) << 8) | (i + 2 < bytes.size() ? bytes[i + 2] : 0);
		const size_t chars = bytes.size() - i >= 3 ? 4 : bytes.size() - i + 1;   // no padding
		for (size_t c = 0; c < chars; ++c) { out += kBase64[(n >> (18 - 6 * c)) & 63]; }
	}
	return out;
}

static bool fromBase64(const std::string& text, std::vector<uint8_t>& bytes) {
	bytes.clear();
	uint32_t buffer = 0;
	int bits = 0;
	for (char c : text) {
		const char* p = std::strchr(kBase64, c);
		if (!p || !c) { return false; }
		buffer = (buffer << 6) | (uint32_t)(p - kBase64);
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
	std::vector<std::string> parts(1);
	for (char c : s) { if (c == sep) { parts.emplace_back(); } else { parts.back() += c; } }
	return parts;
}

std::string saveState(World& world, const Markers& markers) {
	std::string out = "TMM2";
	for (size_t i = 0; i < world.rooms.size(); ++i) {
		const Room& r = world.rooms[i];
		const RoomState& st = world.states[i];
		std::vector<uint8_t> runs;
		bool anyTile = false;
		for (size_t t = 0; t < st.tiles.size();) {
			const uint8_t v = st.tiles[t];
			size_t n = 1;
			while (t + n < st.tiles.size() && st.tiles[t + n] == v && n < 64) { ++n; }
			runs.push_back((uint8_t)(v | ((n - 1) << 2)));
			anyTile |= v != Hidden;
			t += n;
		}
		const int flags = (st.entered ? 1 : 0) | (st.revealed ? 2 : 0);
		const std::string name = escape(r.name);
		if (anyTile || flags) {
			out += ";R," + name + "," + std::to_string(r.loaded ? r.cols : 0) + "x" + std::to_string(r.loaded ? r.rows : 0) + ","
			     + std::to_string(flags) + "," + (anyTile ? toBase64(runs) : std::string());
		}
		for (const auto& s : st.solidOverrides) { out += ";S," + name + "," + std::to_string(s.first) + "," + (s.second ? "1" : "0"); }
		for (const auto& o : st.objectMarkers) { out += ";O," + name + "," + std::to_string(o.first) + "," + escape(o.second); }
	}
	for (const MarkerRule& r : markers.rules) { out += ";T," + std::to_string(r.matchBy) + "," + escape(r.value) + "," + escape(r.marker); }
	for (const auto& v : markers.visibility) { out += ";V," + escape(v.first) + "," + std::to_string((int)v.second); }
	for (const std::string& m : markers.invisible) { out += ";H," + escape(m) + ",1"; }
	return out;
}

bool loadState(World& world, Markers& markers, const std::string& text, std::string& warning) {
	warning.clear();
	const std::vector<std::string> items = split(text, ';');
	if (items.empty() || items[0] != "TMM2") { return false; }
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
		const int room = world.findRoom(unescape(f[1]));
		if (room < 0) { warning += "Map '" + unescape(f[1]) + "' is not in the world. "; continue; }
		RoomState& st = world.states[room];
		if (f[0] == "S") {
			world.setObjectSolid(room, std::atoi(f[2].c_str()), f[3] == "1");
		} else if (f[0] == "O") {
			world.setObjectMarker(room, std::atoi(f[2].c_str()), unescape(f[3]));
		} else if (f[0] == "R") {
			const int flags = std::atoi(f[3].c_str());
			st.entered = (flags & 1) != 0;
			st.revealed = (flags & 2) != 0;
			std::vector<uint8_t> runs;
			if (f.size() >= 5 && !f[4].empty() && world.ensureLoaded(room) && fromBase64(f[4], runs)) {
				const Room& r = world.rooms[room];
				std::vector<uint8_t> tiles;
				for (uint8_t b : runs) { tiles.insert(tiles.end(), (size_t)(b >> 2) + 1, (uint8_t)(b & 3)); }
				if (f[2] == std::to_string(r.cols) + "x" + std::to_string(r.rows) && tiles.size() == st.tiles.size()) { st.tiles = tiles; }
				else { warning += "Map '" + r.name + "' changed size; its discovered tiles were dropped. "; }
			}
			if (st.revealed && !st.tiles.empty()) { for (uint8_t& t : st.tiles) { t = std::max<uint8_t>(t, Known); } }
			st.discovered = st.revealed || std::any_of(st.tiles.begin(), st.tiles.end(), [](uint8_t t) { return t != Hidden; });
		}
		world.touch(room);
	}
	return true;
}

}  // namespace minimap
