// The minimap picture, kept from frame to frame so that only what changed is painted again: the way 2D games scroll.
// Each frame, update() works out the areas to paint:
//   - the view moved: the picture is shifted, and the strips that came into view are painted;
//   - a map changed (World::changesSince): the part of the minimap the change can alter (Renderer::changedArea);
//   - the zoom or size changed, or repaintAll() was called (a style change, another world...): all of it.
// paint() then paints each of those areas from scratch: the background, then the rectangles (Renderer::build) that cross
// it. The caller draws what moves (markers) on top.
// Plain C++17, no Fusion dependencies.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

#include "render.h"
#include "world.h"

namespace minimap {

class ScrollCanvas {
public:
	std::vector<uint32_t> pixels;     // width * height, 0xAARRGGBB with straight alpha
	int width = 0, height = 0;

	// Starts a frame for `view`: shifts the picture if the view moved, and lists the areas to paint (areas()).
	void update(const View& view, const World& world, const Renderer& renderer, const Style& style);
	// Adds the world's changes made since the last update() or addChanges(), such as maps read while placing the rectangles.
	void addChanges(const View& view, const World& world, const Renderer& renderer, const Style& style);
	// Also paints this area this frame (for example under a marker). Cut to the picture.
	void add(const PixelBox& area);
	// Everything is painted at the next update(): for changes of the whole picture that update() cannot see.
	void repaintAll() { valid_ = false; }

	// Paints the areas listed by update() from scratch. `background` 0xRRGGBB at `backgroundOpacity` (0..100).
	void paint(const World& world, const View& view, const std::vector<DrawRect>& rects, uint32_t background, int backgroundOpacity);

	const std::vector<PixelBox>& areas() const { return areas_; }
	bool painting() const { return !areas_.empty(); }
	bool scrolled() const { return dx_ != 0 || dy_ != 0; }   // this frame's update() shifted the picture
	// Where an area of the last frame's picture is now (the picture was shifted by the view's move)
	PixelBox shifted(const PixelBox& area) const { return { area.x0 - dx_, area.y0 - dy_, area.x1 - dx_, area.y1 - dy_ }; }

private:
	static constexpr size_t kMaxAreas = 16;
	static PixelBox joined(const PixelBox& a, const PixelBox& b) {
		return { std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1) };
	}
	void shift(int dx, int dy);       // moves the pixels by (-dx, -dy): the view moved by (dx, dy)
	void paintArea(const PixelBox& area, const World& world, const View& view, const std::vector<DrawRect>& rects,
	               uint32_t background, int backgroundOpacity);
	void fillRect(const PixelBox& area, int x, int y, int w, int h, uint32_t rgb, int opacity);
	void fillTiles(const PixelBox& area, const World& world, const View& view, const DrawRect& r);
	bool valid_ = false;              // the picture shows the view at zoom_, left_, top_
	double zoom_ = 0;
	double left_ = 0, top_ = 0;       // View::left() and top() of the picture
	int dx_ = 0, dy_ = 0;             // how far the view moved this frame
	unsigned long long seen_ = 0;     // World::changes already painted
	std::vector<PixelBox> areas_;
	std::vector<MapChange> changes_;
	std::vector<int> tileCols_, tileRows_;   // fillTiles: the tile of each pixel column and row
};

}  // namespace minimap
