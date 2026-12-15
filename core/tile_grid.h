// Compact per-tile storage for big maps: TileGrid (a value 0..3 a tile, 4 tiles a byte) and TilePicture (a colour a tile,
// 1 byte a tile with a palette of up to 256 colours when compressed). Plain C++17, no Fusion dependencies.
#pragma once
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace minimap {

// cols * rows values of 0..3, packed 4 a byte with the first tile in the lowest bits (the save format uses the same bytes).
// Bits past the last tile are always 0.
class TileGrid {
public:
	size_t size() const { return count_; }
	bool empty() const { return count_ == 0; }
	uint8_t get(size_t i) const { return (uint8_t)((bytes_[i >> 2] >> ((i & 3) * 2)) & 3); }
	void set(size_t i, uint8_t v) {
		const int shift = (int)(i & 3) * 2;
		uint8_t& b = bytes_[i >> 2];
		b = (uint8_t)((b & ~(3 << shift)) | ((v & 3) << shift));
	}
	void assign(size_t count, uint8_t value);
	void clear() { std::vector<uint8_t>().swap(bytes_); count_ = 0; }   // also gives the memory back
	bool any() const;                     // some tile is not 0
	void raiseAll(uint8_t value);         // every tile below `value` becomes `value`
	void keepBits(uint8_t mask);          // every tile becomes tile & mask
	// The packed bytes, (count + 3) / 4 of them
	const std::vector<uint8_t>& bytes() const { return bytes_; }
	bool setBytes(std::vector<uint8_t> bytes, size_t count);   // false if the size does not fit `count`
	void swap(TileGrid& o) { bytes_.swap(o.bytes_); std::swap(count_, o.count_); }
	bool operator==(const TileGrid& o) const { return count_ == o.count_ && bytes_ == o.bytes_; }
	bool operator!=(const TileGrid& o) const { return !(*this == o); }

private:
	std::vector<uint8_t> bytes_;
	size_t count_ = 0;
};

// One colour a tile (0xAARRGGBB). Compressed: 1 byte a tile and a palette; a map with more than 256 colours keeps fewer
// shades per channel until 256 are left (each palette colour is the average of the colours it stands for).
// Not compressed: 4 bytes a tile, exact.
class TilePicture {
public:
	bool empty() const { return count_ == 0; }
	size_t size() const { return count_; }
	uint32_t at(size_t i) const { return palette_.empty() ? colors_[i] : palette_[indices_[i]]; }
	void set(std::vector<uint32_t> colors, bool compress);
	void clear();
	size_t memory() const { return colors_.capacity() * 4 + indices_.capacity() + palette_.capacity() * 4; }
	size_t paletteSize() const { return palette_.size(); }   // 0 when not compressed

private:
	std::vector<uint32_t> colors_;        // not compressed
	std::vector<uint8_t> indices_;        // compressed: an index into palette_ a tile
	std::vector<uint32_t> palette_;
	size_t count_ = 0;
};

}  // namespace minimap
