#include "tile_grid.h"

#include <algorithm>
#include <unordered_map>

namespace minimap {

// ------------------------------------------------------------------------------------------------
// TileGrid
// ------------------------------------------------------------------------------------------------
static void clearPadding(std::vector<uint8_t>& bytes, size_t count) {
	if (count % 4 != 0 && !bytes.empty()) { bytes.back() &= (uint8_t)((1u << (count % 4 * 2)) - 1); }
}

void TileGrid::assign(size_t count, uint8_t value) {
	count_ = count;
	bytes_.assign((count + 3) / 4, (uint8_t)((value & 3) * 0x55));
	clearPadding(bytes_, count_);
}

bool TileGrid::any() const {
	return std::any_of(bytes_.begin(), bytes_.end(), [](uint8_t b) { return b != 0; });
}

void TileGrid::raiseAll(uint8_t value) {
	for (size_t i = 0; i < count_; ++i) { if (get(i) < value) { set(i, value); } }
}

void TileGrid::keepBits(uint8_t mask) {
	const uint8_t m = (uint8_t)((mask & 3) * 0x55);
	for (uint8_t& b : bytes_) { b &= m; }
}

bool TileGrid::setBytes(std::vector<uint8_t> bytes, size_t count) {
	if (bytes.size() != (count + 3) / 4) { return false; }
	bytes_.swap(bytes);
	count_ = count;
	clearPadding(bytes_, count_);
	return true;
}

// ------------------------------------------------------------------------------------------------
// TilePicture
// ------------------------------------------------------------------------------------------------
void TilePicture::clear() {
	std::vector<uint32_t>().swap(colors_);
	std::vector<uint8_t>().swap(indices_);
	std::vector<uint32_t>().swap(palette_);
	count_ = 0;
}

void TilePicture::set(std::vector<uint32_t> colors, bool compress) {
	clear();
	count_ = colors.size();
	if (!compress || colors.empty()) { colors_.swap(colors); return; }
	// Keep 8, 7, ... 2 bits of each channel until at most 256 colours are left (2 bits: 4 x 4 x 4 x 4 = 256, always fits)
	for (int drop = 0; drop <= 6; ++drop) {
		const uint32_t keep = ((0xFFu << drop) & 0xFFu) * 0x01010101u;
		std::unordered_map<uint32_t, uint8_t> slots;
		slots.reserve(512);
		bool fits = true;
		for (uint32_t c : colors) {
			const auto it = slots.find(c & keep);
			if (it != slots.end()) { continue; }
			if (slots.size() == 256) { fits = false; break; }
			slots.emplace(c & keep, (uint8_t)slots.size());
		}
		if (!fits) { continue; }
		// Each palette colour is the average of the tile colours it stands for (exact when nothing was dropped)
		std::vector<uint64_t> sums(slots.size() * 4, 0), counts(slots.size(), 0);
		indices_.resize(count_);
		for (size_t i = 0; i < count_; ++i) {
			const uint8_t s = slots.find(colors[i] & keep)->second;
			indices_[i] = s;
			++counts[s];
			for (int ch = 0; ch < 4; ++ch) { sums[s * 4 + ch] += (colors[i] >> (ch * 8)) & 0xFF; }
		}
		palette_.resize(slots.size());
		for (size_t s = 0; s < slots.size(); ++s) {
			uint32_t c = 0;
			for (int ch = 0; ch < 4; ++ch) { c |= (uint32_t)((sums[s * 4 + ch] + counts[s] / 2) / counts[s]) << (ch * 8); }
			palette_[s] = c;
		}
		return;
	}
}

}  // namespace minimap
