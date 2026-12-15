#include "scroll_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace minimap {

void ScrollCanvas::update(const View& view, const World& world, const Renderer& renderer, const Style& style) {
	areas_.clear();
	dx_ = dy_ = 0;
	if (view.width != width || view.height != height) {
		width = std::max(view.width, 0);
		height = std::max(view.height, 0);
		pixels.assign((size_t)width * height, 0);
		valid_ = false;
	}
	const double left = view.left(), top = view.top();
	const bool farMove = std::fabs(left - left_) >= width || std::fabs(top - top_) >= height;
	if (!valid_ || view.zoom != zoom_ || farMove) {
		valid_ = true;
		zoom_ = view.zoom;
		left_ = left;
		top_ = top;
		seen_ = world.changes;
		add({ 0, 0, width, height });
		return;
	}
	// The view moved: keep what is still visible, paint the strips that came into view
	dx_ = (int)(left - left_);
	dy_ = (int)(top - top_);
	left_ = left;
	top_ = top;
	if (dx_ || dy_) {
		shift(dx_, dy_);
		if (dx_ > 0) { add({ width - dx_, 0, width, height }); }
		if (dx_ < 0) { add({ 0, 0, -dx_, height }); }
		if (dy_ > 0) { add({ 0, height - dy_, width, height }); }
		if (dy_ < 0) { add({ 0, 0, width, -dy_ }); }
	}
	addChanges(view, world, renderer, style);
}

void ScrollCanvas::addChanges(const View& view, const World& world, const Renderer& renderer, const Style& style) {
	if (!world.changesSince(seen_, changes_)) {
		add({ 0, 0, width, height });
	} else {
		for (const MapChange& c : changes_) {
			if (c.map >= 0 && c.map < (int)world.maps.size()) { add(renderer.changedArea(world, style, view, c)); }
		}
	}
	seen_ = world.changes;
}

void ScrollCanvas::add(const PixelBox& area) {
	const PixelBox a = area.clippedTo(width, height);
	const PixelBox all{ 0, 0, width, height };
	if (a.empty() || (areas_.size() == 1 && areas_[0] == all)) { return; }
	// Each area is painted with every rectangle that crosses it, so many small areas (markers) are joined into a few
	if (areas_.size() >= kMaxAreas) {
		size_t best = 0;
		long long bestGrowth = -1;
		for (size_t i = 0; i < areas_.size(); ++i) {
			const long long growth = joined(areas_[i], a).size() - areas_[i].size();
			if (bestGrowth < 0 || growth < bestGrowth) { best = i, bestGrowth = growth; }
		}
		areas_[best] = joined(areas_[best], a);
	} else {
		areas_.push_back(a);
	}
	// Painting everything once is cheaper than areas that add up to as much
	long long total = 0;
	for (const PixelBox& b : areas_) { total += b.size(); }
	if (total >= all.size()) { areas_.assign(1, all); }
}

void ScrollCanvas::shift(int dx, int dy) {
	const int w = width - std::abs(dx), from = std::max(dx, 0), to = std::max(-dx, 0);
	const auto moveRow = [&](int y) {
		std::memmove(&pixels[(size_t)y * width + to], &pixels[(size_t)(y + dy) * width + from], (size_t)w * 4);
	};
	if (dy >= 0) {
		for (int y = 0; y < height - dy; ++y) { moveRow(y); }
	} else {
		for (int y = height - 1; y >= -dy; --y) { moveRow(y); }
	}
}

// ------------------------------------------------------------------------------------------------
// Painting
// ------------------------------------------------------------------------------------------------
void ScrollCanvas::paint(const World& world, const View& view, const std::vector<DrawRect>& rects, uint32_t background, int backgroundOpacity) {
	for (const PixelBox& area : areas_) { paintArea(area, world, view, rects, background, backgroundOpacity); }
}

void ScrollCanvas::paintArea(const PixelBox& area, const World& world, const View& view, const std::vector<DrawRect>& rects,
                             uint32_t background, int backgroundOpacity) {
	for (int y = area.y0; y < area.y1; ++y) {
		std::fill_n(&pixels[(size_t)y * width + area.x0], area.x1 - area.x0, 0u);
	}
	fillRect(area, 0, 0, width, height, background, backgroundOpacity);
	for (const DrawRect& r : rects) {
		r.map >= 0 ? fillTiles(area, world, view, r) : fillRect(area, r.x, r.y, r.w, r.h, r.color, r.opacity);
	}
}

void ScrollCanvas::fillRect(const PixelBox& area, int x, int y, int w, int h, uint32_t rgb, int opacity) {
	const int x0 = std::max(x, area.x0), y0 = std::max(y, area.y0), x1 = std::min(x + w, area.x1), y1 = std::min(y + h, area.y1);
	if (x1 <= x0 || y1 <= y0 || opacity <= 0) { return; }
	const uint32_t src = ((uint32_t)(std::min(opacity, 100) * 255 + 50) / 100 << 24) | (rgb & 0xFFFFFF);
	for (int py = y0; py < y1; ++py) {
		uint32_t* row = &pixels[(size_t)py * width];
		if (src >> 24 == 255) {
			std::fill(row + x0, row + x1, src);
		} else {
			for (int px = x0; px < x1; ++px) { row[px] = over(row[px], src); }
		}
	}
}

// A rectangle filled with a map's tile colours ("Show Tiled layers as room background")
void ScrollCanvas::fillTiles(const PixelBox& area, const World& world, const View& view, const DrawRect& r) {
	const int x0 = std::max(r.x, area.x0), y0 = std::max(r.y, area.y0), x1 = std::min(r.x + r.w, area.x1), y1 = std::min(r.y + r.h, area.y1);
	if (x1 <= x0 || y1 <= y0 || r.opacity <= 0 || r.map < 0 || r.map >= (int)world.maps.size()) { return; }
	const Map& map = world.maps[r.map];
	if (map.picture.empty() || map.tileW <= 0 || map.tileH <= 0) { return; }
	const uint32_t scale = (uint32_t)(std::min(r.opacity, 100) * 255 + 50) / 100;
	// The tile of each pixel column and row (see tileColorAt), -1 outside the map
	tileCols_.resize((size_t)(x1 - x0));
	for (int px = x0; px < x1; ++px) {
		const int tx = tileColumnAt(map, view, px);
		tileCols_[px - x0] = tx >= 0 && tx < map.cols ? tx : -1;
	}
	tileRows_.resize((size_t)(y1 - y0));
	for (int py = y0; py < y1; ++py) {
		const int ty = tileRowAt(map, view, py);
		tileRows_[py - y0] = ty >= 0 && ty < map.rows ? ty : -1;
	}
	for (int py = y0; py < y1; ++py) {
		if (tileRows_[py - y0] < 0) { continue; }
		const size_t rowStart = (size_t)tileRows_[py - y0] * map.cols;
		uint32_t* row = &pixels[(size_t)py * width];
		for (int px = x0; px < x1; ++px) {
			const int tx = tileCols_[px - x0];
			if (tx < 0) { continue; }
			uint32_t c = map.picture.at(rowStart + tx);
			if (scale < 255) { c = (c & 0xFFFFFF) | ((((c >> 24) * scale + 127) / 255) << 24); }
			row[px] = over(row[px], c);
		}
	}
}

}  // namespace minimap
