#include "tile_colors.h"

#include <algorithm>
#include <sstream>

// stb_image (public domain / MIT), only its decoders for the formats Tiled tilesets use
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "../third_party/stb/stb_image.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace minimap {

bool decodeImage(const std::string& bytes, int& width, int& height, std::vector<uint32_t>& pixels, std::string& error) {
	int channels = 0;
	stbi_uc* data = stbi_load_from_memory((const stbi_uc*)bytes.data(), (int)bytes.size(), &width, &height, &channels, 4);
	if (!data) { error = stbi_failure_reason() ? stbi_failure_reason() : "unknown format"; return false; }
	pixels.resize((size_t)width * height);
	for (size_t i = 0; i < pixels.size(); ++i) {
		const stbi_uc* p = data + i * 4;   // R, G, B, A
		pixels[i] = ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
	}
	stbi_image_free(data);
	return true;
}

uint32_t averageColor(const std::vector<uint32_t>& pixels, int imageWidth, int imageHeight, int x, int y, int w, int h) {
	const int x0 = std::max(x, 0), y0 = std::max(y, 0), x1 = std::min(x + w, imageWidth), y1 = std::min(y + h, imageHeight);
	if (x1 <= x0 || y1 <= y0) { return 0; }
	uint64_t r = 0, g = 0, b = 0, a = 0;
	for (int py = y0; py < y1; ++py) {
		for (int px = x0; px < x1; ++px) {
			const uint32_t c = pixels[(size_t)py * imageWidth + px], ca = c >> 24;
			r += ((c >> 16) & 255) * ca;
			g += ((c >> 8) & 255) * ca;
			b += (c & 255) * ca;
			a += ca;
		}
	}
	if (a == 0) { return 0; }
	const uint64_t count = (uint64_t)(x1 - x0) * (y1 - y0);
	const uint32_t alpha = (uint32_t)((a + count / 2) / count);
	return (alpha << 24) | (uint32_t)((r + a / 2) / a) << 16 | (uint32_t)((g + a / 2) / a) << 8 | (uint32_t)((b + a / 2) / a);
}

void TileColors::readColors(const Tileset& ts, const FileReader& reader, Colors& out) {
	const std::string what = "Tileset '" + (ts.name.empty() ? ts.source : ts.name) + "'";
	std::string bytes, why;
	std::vector<uint32_t> px;
	int w = 0, h = 0;
	const auto load = [&](const std::string& path) {
		if (!reader(path, bytes)) { out.error = what + ": could not read its image " + path; return false; }
		if (!decodeImage(bytes, w, h, px, why)) { out.error = what + ": could not read its image " + path + " (" + why + ")"; return false; }
		return true;
	};

	if (!ts.image.empty()) {
		// One image cut into tiles, left to right, top to bottom
		if (ts.tileWidth <= 0 || ts.tileHeight <= 0) { out.error = what + " has no tile size."; return; }
		if (!load(ts.image)) { return; }
		const int columns = std::max(0, (w - 2 * ts.margin + ts.spacing) / (ts.tileWidth + ts.spacing));
		const int rows = std::max(0, (h - 2 * ts.margin + ts.spacing) / (ts.tileHeight + ts.spacing));
		const int count = ts.tileCount > 0 ? std::min(ts.tileCount, columns * rows) : columns * rows;
		out.tiles.resize((size_t)count);
		for (int i = 0; i < count; ++i) {
			const int x = ts.margin + (i % columns) * (ts.tileWidth + ts.spacing), y = ts.margin + (i / columns) * (ts.tileHeight + ts.spacing);
			out.tiles[(size_t)i] = averageColor(px, w, h, x, y, ts.tileWidth, ts.tileHeight);
		}
		return;
	}
	// Image collection: each tile has an image of its own
	for (const Tileset::TileImage& t : ts.tileImages) {
		if (t.id < 0) { continue; }
		if (!load(t.image)) { return; }
		if ((size_t)t.id >= out.tiles.size()) { out.tiles.resize((size_t)t.id + 1, 0); }
		out.tiles[(size_t)t.id] = t.width > 0 && t.height > 0 ? averageColor(px, w, h, t.x, t.y, t.width, t.height) : averageColor(px, w, h, 0, 0, w, h);
	}
}

const TileColors::Colors& TileColors::tilesetColors(const Tileset& inMap, const std::string& mapPath, const FileReader& reader) {
	const std::string key = inMap.source.empty() ? mapPath + "#" + std::to_string(inMap.firstGid) : lowerCase(inMap.source);
	const auto found = tilesets_.find(key);
	if (found != tilesets_.end()) { return found->second; }
	Colors& out = tilesets_[key];
	if (inMap.source.empty()) { readColors(inMap, reader, out); return out; }
	std::string text;
	Tileset ts = inMap;
	if (!reader(inMap.source, text)) { out.error = "Could not read the tileset file " + inMap.source; return out; }
	if (!parseTileset(text, inMap.source, ts, out.error)) { return out; }
	readColors(ts, reader, out);
	return out;
}

static std::vector<std::string> splitLayerNames(const std::string& list) {
	std::vector<std::string> out;
	std::stringstream ss(list);
	std::string item;
	while (std::getline(ss, item, ',')) {
		const size_t a = item.find_first_not_of(" \t"), b = item.find_last_not_of(" \t");
		if (a != std::string::npos) { out.push_back(lowerCase(item.substr(a, b - a + 1))); }
	}
	return out;
}

bool TileColors::mapPicture(const MapFile& map, const std::string& mapPath, const std::string& layerNames, const FileReader& reader,
                            std::vector<uint32_t>& out, std::string& error) {
	out.assign((size_t)map.width * map.height, 0);
	const std::vector<std::string> names = splitLayerNames(layerNames);
	std::vector<const TileLayer*> layers;
	for (const TileLayer& layer : map.tileLayers) {
		const bool wanted = names.empty() ? layer.visible : std::find(names.begin(), names.end(), lowerCase(layer.name)) != names.end();
		if (wanted && layer.opacity > 0) { layers.push_back(&layer); }
	}
	if (!names.empty() && layers.empty()) {
		error = mapPath + ": none of the map background layers (" + layerNames + ") is a tile layer of this map.";
		return false;
	}

	// Each tileset's colours, read when one of the layers first uses it (tilesets are sorted by firstGid): a tileset the
	// layers do not use is never read
	std::vector<const Colors*> colors(map.tilesets.size(), nullptr);
	std::string failed;
	const auto colorOf = [&](uint32_t gid) -> uint32_t {
		gid &= ~GidFlagBits;   // flipped and rotated tiles keep their average colour
		if (gid == 0) { return 0; }
		for (size_t i = map.tilesets.size(); i-- > 0; ) {
			if (map.tilesets[i].firstGid > gid) { continue; }
			if (!colors[i]) {
				colors[i] = &tilesetColors(map.tilesets[i], mapPath, reader);
				if (!colors[i]->error.empty() && failed.empty()) { failed = colors[i]->error; }
			}
			const size_t id = gid - map.tilesets[i].firstGid;
			return id < colors[i]->tiles.size() ? colors[i]->tiles[id] : 0;
		}
		return 0;
	};

	for (const TileLayer* layer : layers) {
		const uint32_t layerAlpha = (uint32_t)std::clamp((int)(layer->opacity * 255 + 0.5), 0, 255);
		for (int y = 0; y < map.height; ++y) {
			for (int x = 0; x < map.width; ++x) {
				uint32_t c = colorOf(layer->at(x, y));
				if (!c) { continue; }
				if (layerAlpha < 255) { c = (c & 0xFFFFFF) | ((((c >> 24) * layerAlpha + 127) / 255) << 24); }
				uint32_t& d = out[(size_t)y * map.width + x];
				d = over(d, c);
			}
		}
	}
	if (!failed.empty()) { error = mapPath + ": " + failed; return false; }
	return true;
}

}  // namespace minimap
