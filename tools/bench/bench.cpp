// Drawing benchmark: the time the minimap takes to draw a frame, and the memory its picture uses, on a large world.
// "before": the drawing of earlier versions. The rectangles were placed every frame, at full detail however far zoomed out,
//           and the whole picture was painted again whenever they changed.
// "now":    coarser detail when zoomed out; the picture is kept, scrolled, and painted only where something changed
//           (as Extension::Display does it).
// Markers and the copy into Fusion's frame are left out: they cost the same either way.
// Build and run: tools/bench/run.sh
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>

#include "core/render.h"
#include "core/reveal.h"
#include "core/scroll_canvas.h"
#include "core/world.h"

using namespace minimap;

static const uint32_t kBackground = 0x101010;

struct Drawer {
	virtual ~Drawer() = default;
	virtual void frame(World& world, const Style& style, const View& view) = 0;
	virtual size_t memory() const = 0;   // the picture and the rectangles, bytes
};

struct Before : Drawer {
	Renderer renderer;
	ScrollCanvas canvas;
	std::vector<DrawRect> rects, drawn;
	Before() { renderer.coarserWhenZoomedOut = false; }
	void frame(World& world, const Style& style, const View& view) override {
		renderer.build(world, style, view, rects);
		if (rects == drawn && canvas.width == view.width && canvas.height == view.height) { return; }
		drawn = rects;
		canvas.repaintAll();
		canvas.update(view, world, renderer, style);
		canvas.paint(world, view, rects, kBackground, 100);
	}
	size_t memory() const override { return canvas.pixels.capacity() * 4 + (rects.capacity() + drawn.capacity()) * sizeof(DrawRect); }
};

struct Now : Drawer {
	Renderer renderer;
	ScrollCanvas canvas;
	std::vector<DrawRect> rects;
	void frame(World& world, const Style& style, const View& view) override {
		canvas.update(view, world, renderer, style);
		if (!canvas.painting()) { return; }
		renderer.build(world, style, view, rects);
		canvas.addChanges(view, world, renderer, style);
		canvas.paint(world, view, rects, kBackground, 100);
	}
	size_t memory() const override { return canvas.pixels.capacity() * 4 + rects.capacity() * sizeof(DrawRect); }
};

static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static bool readFile(const std::string& path, std::string& out) {
	std::ifstream f(path, std::ios::binary);
	if (!f) { return false; }
	std::ostringstream s;
	s << f.rdbuf();
	out = s.str();
	return true;
}

static std::string gPath;

// Every map read, with its Tiled background, and everything revealed
static World loadWorld() {
	World world;
	world.names.collisionLayers = "Collision";
	std::string error;
	if (!world.load(gPath, readFile, error)) { std::printf("cannot read %s: %s\n", gPath.c_str(), error.c_str()); std::exit(1); }
	world.wantPictures = true;
	world.ensureAllLoaded();
	revealAll(world);
	return world;
}

using Step = std::function<void(World& world, int frame, View& view)>;

// Runs `frames` frames with each drawer; frame 0 (the first picture) is timed apart
static void scenario(const char* title, int frames, const std::function<void(World&)>& setup, const Step& step) {
	std::printf("%s\n", title);
	Style style;
	style.tileBackground = true;
	for (int d = 0; d < 2; ++d) {
		std::unique_ptr<Drawer> drawer = d == 0 ? std::unique_ptr<Drawer>(new Before()) : std::unique_ptr<Drawer>(new Now());
		World world = loadWorld();
		setup(world);
		View view;
		double first = 0, total = 0, worst = 0;
		size_t memory = 0;
		for (int f = 0; f < frames; ++f) {
			step(world, f, view);
			const double start = seconds();
			drawer->frame(world, style, view);
			const double ms = (seconds() - start) * 1000;
			if (f == 0) { first = ms; } else { total += ms; worst = std::max(worst, ms); }
			memory = std::max(memory, drawer->memory());
		}
		std::printf("  %-7s first frame %6.1f ms | then %7.3f ms a frame, worst %6.2f ms | picture memory %5.1f MB\n",
			d == 0 ? "before" : "now", first, total / (frames - 1), worst, memory / 1048576.0);
	}
}

int main(int argc, char** argv) {
	if (argc < 2) { std::printf("usage: bench WORLD_FILE\n"); return 1; }
	gPath = argv[1];
	const double start = seconds();
	World probe = loadWorld();
	double bx, by, bw, bh;
	probe.bounds(bx, by, bw, bh);
	size_t tiles = 0;
	for (const Map& m : probe.maps) { tiles += (size_t)m.cols * m.rows; }
	std::printf("%zu maps, %.1f million tiles, read in %.1f s\n\n", probe.maps.size(), tiles / 1e6, seconds() - start);

	const auto fit = [&](View& v, int w, int h) { v.width = w; v.height = h; v.fit(bx, by, bw, bh); };
	const auto nothing = [](World&) {};
	scenario("A. Pause map 1280x720, the whole world, nothing moves (300 frames)", 300, nothing,
		[&](World&, int, View& v) { fit(v, 1280, 720); });
	scenario("B. Pause map 1280x720, 4x closer, panning 3 px a frame (300 frames)", 300, nothing,
		[&](World&, int f, View& v) { fit(v, 1280, 720); v.zoom *= 4; v.centerX = bx + bw * 0.3 + f * 3 / v.zoom; });
	scenario("C. Pause map 1280x720, zooming from the whole world to 8x closer (120 frames)", 120, nothing,
		[&](World&, int f, View& v) { fit(v, 1280, 720); v.zoom *= std::pow(8.0, f / 119.0); });
	// HUD minimaps following a player who walks across the first maps, sight reveal on, nothing discovered at the start
	const auto hidden = [](World& w) { resetReveal(w); };
	const auto walk = [](int w, int h, double zoom) {
		return [=](World& world, int f, View& v) {
			const double px = 40 + f * 2.0, py = 56 + (f / 300) * 32.0;
			revealBySight(world, px, py, WorldRect{ px - 960, py - 540, 1920, 1080 });
			v.width = w; v.height = h; v.zoom = zoom; v.centerX = px; v.centerY = py;
		};
	};
	scenario("D. HUD minimap 300x200, 1 px = 8 world px, following the player, sight reveal (1200 frames)", 1200, hidden, walk(300, 200, 0.125));
	scenario("E. HUD minimap 800x600, 1 px = 4 world px, following the player, sight reveal (1200 frames)", 1200, hidden, walk(800, 600, 0.25));
	scenario("F. HUD minimap 800x600, 1 px = 1 world px, following the player, sight reveal (1200 frames)", 1200, hidden, walk(800, 600, 1.0));
	return 0;
}
