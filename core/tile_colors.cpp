#include "tile_colors.h"

#include <algorithm>
#include <cmath>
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

// Sums of the pixels that fall in each map cell, turned into one colour per cell
namespace {
struct CellSums {
	int w = 0, h = 0;
	std::vector<uint64_t> r, g, b, a;
	CellSums(int w_, int h_) : w(w_), h(h_), r((size_t)w_ * h_), g(r.size()), b(r.size()), a(r.size()) {}
	void add(size_t cell, uint32_t c) {
		const uint32_t ca = c >> 24;
		r[cell] += ((c >> 16) & 255) * ca;
		g[cell] += ((c >> 8) & 255) * ca;
		b[cell] += (c & 255) * ca;
		a[cell] += ca;
	}
	// `area`: pixels in a cell; a cell covered in part is that much see-through
	uint32_t color(size_t cell, uint64_t area) const {
		const uint64_t sa = a[cell];
		if (sa == 0 || area == 0) { return 0; }
		const uint32_t alpha = (uint32_t)std::min<uint64_t>(255, (sa + area / 2) / area);
		if (alpha == 0) { return 0; }
		return (alpha << 24) | (uint32_t)((r[cell] + sa / 2) / sa) << 16 | (uint32_t)((g[cell] + sa / 2) / sa) << 8 | (uint32_t)((b[cell] + sa / 2) / sa);
	}
};

struct Image {
	int w = 0, h = 0;
	std::vector<uint32_t> px;
};

int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// A part of an image (rx, ry, rw, rh) drawn as a tile: on the cell grid of the map (cellW x cellH), its bottom-left corner on
// its cell's bottom-left corner, moved by (offX, offY). With `toGrid` it is scaled to exactly one cell.
TileColors::TileCells tileCells(const Image& img, int rx, int ry, int rw, int rh, int offX, int offY, int cellW, int cellH, bool toGrid) {
	TileColors::TileCells out;
	rx = std::max(rx, 0); ry = std::max(ry, 0);
	rw = std::min(rw, img.w - rx); rh = std::min(rh, img.h - ry);
	if (rw <= 0 || rh <= 0) { return out; }
	if (toGrid) {
		const uint32_t c = averageColor(img.px, img.w, img.h, rx, ry, rw, rh);
		if (c) { out.w = out.h = 1; out.px.assign(1, c); }
		return out;
	}
	const int left = offX, top = cellH - rh + offY;   // the tile's top-left corner, from its cell's top-left corner
	out.x = floorDiv(left, cellW);
	out.y = floorDiv(top, cellH);
	out.w = floorDiv(left + rw - 1, cellW) - out.x + 1;
	out.h = floorDiv(top + rh - 1, cellH) - out.y + 1;
	CellSums sums(out.w, out.h);
	for (int py = 0; py < rh; ++py) {
		const int cy = floorDiv(top + py, cellH) - out.y;
		const uint32_t* row = &img.px[(size_t)(ry + py) * img.w + rx];
		for (int px = 0; px < rw; ++px) {
			if (row[px] >> 24) { sums.add((size_t)cy * out.w + (size_t)(floorDiv(left + px, cellW) - out.x), row[px]); }
		}
	}
	out.px.resize((size_t)out.w * out.h);
	bool any = false;
	for (size_t i = 0; i < out.px.size(); ++i) { any |= (out.px[i] = sums.color(i, (uint64_t)cellW * cellH)) != 0; }
	if (!any) { out = TileColors::TileCells(); }
	return out;
}
}  // namespace

void TileColors::readColors(const Tileset& ts, int cellW, int cellH, const FileReader& reader, Colors& out) {
	const std::string what = "Tileset '" + (ts.name.empty() ? ts.source : ts.name) + "'";
	std::map<std::string, Image> images;   // decoded once, while this tileset is read
	const auto load = [&](const std::string& path) -> const Image* {
		const auto found = images.find(path);
		if (found != images.end()) { return &found->second; }
		std::string bytes, why;
		Image img;
		if (!reader(path, bytes)) { out.error = what + ": could not read its image " + path; return nullptr; }
		if (!decodeImage(bytes, img.w, img.h, img.px, why)) { out.error = what + ": could not read its image " + path + " (" + why + ")"; return nullptr; }
		return &(images[path] = std::move(img));
	};

	if (!ts.image.empty()) {
		// Tileset image: cut into tiles, left to right, top to bottom
		if (ts.tileWidth <= 0 || ts.tileHeight <= 0) { out.error = what + " has no tile size."; return; }
		const Image* img = load(ts.image);
		if (!img) { return; }
		const int columns = std::max(0, (img->w - 2 * ts.margin + ts.spacing) / (ts.tileWidth + ts.spacing));
		const int rows = std::max(0, (img->h - 2 * ts.margin + ts.spacing) / (ts.tileHeight + ts.spacing));
		const int count = ts.tileCount > 0 ? std::min(ts.tileCount, columns * rows) : columns * rows;
		out.tiles.resize((size_t)count);
		for (int i = 0; i < count; ++i) {
			const int x = ts.margin + (i % columns) * (ts.tileWidth + ts.spacing), y = ts.margin + (i / columns) * (ts.tileHeight + ts.spacing);
			out.tiles[(size_t)i] = tileCells(*img, x, y, ts.tileWidth, ts.tileHeight, ts.offsetX, ts.offsetY, cellW, cellH, ts.gridSize);
		}
	}
	// Collection of images: each tile has an image of its own (or a part of it, Tiled 1.9+)
	for (const Tileset::TileImage& t : ts.tileImages) {
		if (t.id < 0 || t.image.empty()) { continue; }
		const Image* img = load(t.image);
		if (!img) { return; }
		if ((size_t)t.id >= out.tiles.size()) { out.tiles.resize((size_t)t.id + 1); }
		const bool part = t.width > 0 && t.height > 0;
		out.tiles[(size_t)t.id] = tileCells(*img, part ? t.x : 0, part ? t.y : 0, part ? t.width : img->w, part ? t.height : img->h,
		                                    ts.offsetX, ts.offsetY, cellW, cellH, ts.gridSize);
	}
	// Animated tiles show their first frame
	for (const Tileset::TileImage& t : ts.tileImages) {
		if (t.id < 0 || t.firstFrame < 0 || (size_t)t.firstFrame >= out.tiles.size() || t.firstFrame == t.id) { continue; }
		if ((size_t)t.id >= out.tiles.size()) { out.tiles.resize((size_t)t.id + 1); }
		out.tiles[(size_t)t.id] = out.tiles[(size_t)t.firstFrame];
	}
}

const TileColors::Colors& TileColors::tilesetColors(const Tileset& inMap, const std::string& mapPath, int cellW, int cellH, const FileReader& reader) {
	const std::string key = (inMap.source.empty() ? mapPath + "#" + std::to_string(inMap.firstGid) : lowerCase(inMap.source))
	                        + "@" + std::to_string(cellW) + "x" + std::to_string(cellH);
	const auto found = tilesets_.find(key);
	if (found != tilesets_.end()) { return found->second; }
	Colors& out = tilesets_[key];
	if (inMap.source.empty()) { readColors(inMap, cellW, cellH, reader, out); return out; }
	std::string text;
	Tileset ts = inMap;
	if (!reader(inMap.source, text)) { out.error = "Could not read the tileset file " + inMap.source; return out; }
	if (!parseTileset(text, inMap.source, ts, out.error)) { return out; }
	readColors(ts, cellW, cellH, reader, out);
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

static uint32_t withOpacity(uint32_t c, uint32_t alpha255) {
	return alpha255 >= 255 ? c : (c & 0xFFFFFF) | ((((c >> 24) * alpha255 + 127) / 255) << 24);
}

// An image layer's colours on the map grid, over `out`
static void drawImageLayer(const ImageLayer& layer, const Image& img, const MapFile& map, uint32_t alpha255, std::vector<uint32_t>& out) {
	const int cw = map.tileWidth, ch = map.tileHeight, mapW = map.width * cw, mapH = map.height * ch;
	const int lx = (int)std::floor(layer.x), ly = (int)std::floor(layer.y);
	// Map pixels the image covers (all of them along a repeated direction)
	const int x0 = layer.repeatX ? 0 : std::max(0, lx), x1 = layer.repeatX ? mapW : std::min(mapW, lx + img.w);
	const int y0 = layer.repeatY ? 0 : std::max(0, ly), y1 = layer.repeatY ? mapH : std::min(mapH, ly + img.h);
	if (x1 <= x0 || y1 <= y0 || img.w <= 0 || img.h <= 0) { return; }
	const auto wrap = [](int v, int n) { v %= n; return v < 0 ? v + n : v; };
	CellSums sums(map.width, map.height);
	for (int my = y0; my < y1; ++my) {
		const uint32_t* row = &img.px[(size_t)wrap(my - ly, img.h) * img.w];
		const size_t cellRow = (size_t)(my / ch) * map.width;
		for (int mx = x0; mx < x1; ++mx) {
			const uint32_t c = row[wrap(mx - lx, img.w)];
			if (c >> 24) { sums.add(cellRow + (size_t)(mx / cw), c); }
		}
	}
	for (size_t i = 0; i < out.size(); ++i) {
		const uint32_t c = sums.color(i, (uint64_t)cw * ch);
		if (c) { out[i] = over(out[i], withOpacity(c, alpha255)); }
	}
}

bool TileColors::mapPicture(const MapFile& map, const std::string& mapPath, const std::string& layerNames, const FileReader& reader,
                            std::vector<uint32_t>& out, std::string& error) {
	out.assign((size_t)map.width * map.height, 0);
	const std::vector<std::string> names = splitLayerNames(layerNames);
	const auto wanted = [&](const std::string& name, bool visible, double opacity) {
		return opacity > 0 && (names.empty() ? visible : std::find(names.begin(), names.end(), lowerCase(name)) != names.end());
	};
	// The layers to draw, tile and image layers together, bottom first
	struct Layer { int order; const TileLayer* tiles; const ImageLayer* image; };
	std::vector<Layer> layers;
	for (const TileLayer& l : map.tileLayers) { if (wanted(l.name, l.visible, l.opacity)) { layers.push_back({ l.order, &l, nullptr }); } }
	for (const ImageLayer& l : map.imageLayers) { if (wanted(l.name, l.visible, l.opacity) && !l.image.empty()) { layers.push_back({ l.order, nullptr, &l }); } }
	std::sort(layers.begin(), layers.end(), [](const Layer& a, const Layer& b) { return a.order < b.order; });
	if (!names.empty() && layers.empty()) {
		error = mapPath + ": none of the room background layers (" + layerNames + ") is a tile or image layer of this map.";
		return false;
	}

	// Each tileset's colours, read when one of the layers first uses it (tilesets are sorted by firstGid): a tileset the
	// layers do not use is never read
	std::vector<const Colors*> colors(map.tilesets.size(), nullptr);
	std::string failed;
	const auto tileOf = [&](uint32_t gid) -> const TileCells* {
		gid &= ~GidFlagBits;
		if (gid == 0) { return nullptr; }
		for (size_t i = map.tilesets.size(); i-- > 0; ) {
			if (map.tilesets[i].firstGid > gid) { continue; }
			if (!colors[i]) {
				colors[i] = &tilesetColors(map.tilesets[i], mapPath, map.tileWidth, map.tileHeight, reader);
				if (!colors[i]->error.empty() && failed.empty()) { failed = colors[i]->error; }
			}
			const size_t id = gid - map.tilesets[i].firstGid;
			return id < colors[i]->tiles.size() && !colors[i]->tiles[id].px.empty() ? &colors[i]->tiles[id] : nullptr;
		}
		return nullptr;
	};

	for (const Layer& layer : layers) {
		if (layer.image) {
			const ImageLayer& l = *layer.image;
			std::string bytes, why;
			Image img;
			if (!reader(l.image, bytes)) { error = mapPath + ": image layer '" + l.name + "': could not read its image " + l.image; return false; }
			if (!decodeImage(bytes, img.w, img.h, img.px, why)) { error = mapPath + ": image layer '" + l.name + "': could not read its image " + l.image + " (" + why + ")"; return false; }
			drawImageLayer(l, img, map, (uint32_t)std::clamp((int)(l.opacity * 255 + 0.5), 0, 255), out);
			continue;
		}
		const TileLayer& l = *layer.tiles;
		const uint32_t alpha = (uint32_t)std::clamp((int)(l.opacity * 255 + 0.5), 0, 255);
		for (int y = 0; y < map.height; ++y) {   // Tiled's default order: row by row, left to right
			for (int x = 0; x < map.width; ++x) {
				const uint32_t gid = l.at(x, y);
				const TileCells* t = tileOf(gid);
				if (!t) { continue; }
				// A tile over several cells is mirrored when flipped (a tile in one cell keeps its colour)
				const bool flipX = (gid & 0x80000000u) != 0, flipY = (gid & 0x40000000u) != 0;
				for (int j = 0; j < t->h; ++j) {
					const int my = y + t->y + j;
					if (my < 0 || my >= map.height) { continue; }
					for (int i = 0; i < t->w; ++i) {
						const int mx = x + t->x + i;
						if (mx < 0 || mx >= map.width) { continue; }
						const uint32_t c = t->px[(size_t)(flipY ? t->h - 1 - j : j) * t->w + (flipX ? t->w - 1 - i : i)];
						if (!c) { continue; }
						uint32_t& d = out[(size_t)my * map.width + mx];
						d = over(d, withOpacity(c, alpha));
					}
				}
			}
		}
	}
	if (!failed.empty()) { error = mapPath + ": " + failed; return false; }
	return true;
}

}  // namespace minimap
