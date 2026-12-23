// Base64, as Tiled writes tile layers and as saves store discovered tiles. Plain C++17, no Fusion dependencies.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace minimap {

inline constexpr char kBase64Digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// Without the '=' padding at the end
inline std::string toBase64(const std::vector<uint8_t>& bytes) {
	std::string out;
	out.reserve((bytes.size() + 2) / 3 * 4);
	for (size_t i = 0; i < bytes.size(); i += 3) {
		const uint32_t n = (bytes[i] << 16) | ((i + 1 < bytes.size() ? bytes[i + 1] : 0) << 8) | (i + 2 < bytes.size() ? bytes[i + 2] : 0);
		const size_t chars = bytes.size() - i >= 3 ? 4 : bytes.size() - i + 1;
		for (size_t c = 0; c < chars; ++c) { out += kBase64Digits[(n >> (18 - 6 * c)) & 63]; }
	}
	return out;
}

// Padding and white space (Tiled indents the data) are skipped. False if there is any other character.
inline bool fromBase64(const std::string& text, std::vector<uint8_t>& bytes) {
	enum : int8_t { Skip = -1, Invalid = -2 };
	static const struct Table {
		int8_t value[256];
		Table() {
			std::fill(value, value + 256, (int8_t)Invalid);
			for (const char c : { ' ', '\t', '\r', '\n', '=' }) { value[(uint8_t)c] = Skip; }
			for (int i = 0; i < 64; ++i) { value[(uint8_t)kBase64Digits[i]] = (int8_t)i; }
		}
	} table;
	bytes.resize(text.size() / 4 * 3 + 3);
	size_t count = 0;
	uint32_t buffer = 0;
	int bits = 0;
	for (const char c : text) {
		const int v = table.value[(uint8_t)c];
		if (v == Skip) { continue; }
		if (v == Invalid) { return false; }
		buffer = (buffer << 6) | (uint32_t)v;
		bits += 6;
		if (bits >= 8) { bits -= 8; bytes[count++] = (uint8_t)(buffer >> bits); }
	}
	bytes.resize(count);
	return true;
}

}  // namespace minimap
