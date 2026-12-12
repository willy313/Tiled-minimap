// Tests of the portable core against the generated world in tests/data (see gen_data.py). Run with tests/run.sh.
#include <cstdio>
#include <fstream>
#include <sstream>

#include "../core/overlay.h"
#include "../core/render.h"
#include "../core/reveal.h"
#include "../core/save_state.h"
#include "../core/world.h"

using namespace minimap;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static bool readFile(const std::string& path, std::string& out) {
	std::ifstream f(path, std::ios::binary);
	if (!f) { return false; }
	std::stringstream ss;
	ss << f.rdbuf();
	out = ss.str();
	return true;
}

static World loadTestWorld() {
	World w;
	std::string err;
	if (!w.load("data/test.world", readFile, err)) { std::printf("cannot load test world: %s\n", err.c_str()); }
	return w;
}

static int solidCount(const Room& r) { int n = 0; for (uint8_t s : r.solid) { n += s; } return n; }

// Colour of the map-area pixel after drawing the rectangles in order (0 = nothing drawn)
static uint32_t pixel(const std::vector<DrawRect>& rects, int x, int y) {
	uint32_t c = 0;
	for (const DrawRect& r : rects) { if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h) { c = r.color | 0x1000000; } }
	return c;
}

static void testLoading() {
	World w = loadTestWorld();
	CHECK(w.rooms.size() == 5);
	const int a = w.findRoom("a"), b = w.findRoom("B.TMX"), c = w.findRoom("c"), d = w.findRoom("d"), e = w.findRoom("e");
	CHECK(a == 0 && b == 1 && c == 2 && d == 3 && e == 4);
	CHECK(w.findRoom("nope") == -1);
	CHECK(w.rooms[d].x == -80);
	// e has no size in the world file, so its map was read straight away
	CHECK(w.rooms[e].loaded && w.rooms[e].width == 80 && w.rooms[e].height == 40);
	CHECK(!w.rooms[a].loaded);   // the others are read lazily
	CHECK(w.roomAt(-1, 5) == d && w.roomAt(0, 0) == a && w.roomAt(239, 79) == b && w.roomAt(240, 0) == -1);

	for (int i = 0; i < 5; ++i) { CHECK(w.ensureLoaded(i)); CHECK(w.rooms[i].loadError.empty()); }
	const Room& ra = w.rooms[a];
	CHECK(ra.cols == 20 && ra.rows == 10 && ra.tileW == 8);
	CHECK(ra.section == "castle");
	CHECK(ra.isSolid(0, 0) && ra.isSolid(10, 1) && !ra.isSolid(10, 5) && !ra.isSolid(19, 4));
	CHECK(ra.isSolid(2, 2) && ra.isSolid(3, 3) && !ra.isSolid(4, 4));   // object with the bool property "Collision"
	CHECK(!ra.isSolid(9, 1));   // an object of class "Collision" without the property is not solid
	CHECK(ra.blockers.size() == 1 && ra.blockers[0].objectId == 5 && ra.blockers[0].x0 == 10 && ra.blockers[0].y0 == 5 && ra.blockers[0].x1 == 11);
	CHECK(ra.icons.size() == 2);
	CHECK(ra.icons[0].type == "door" && ra.icons[0].x == 84 && ra.icons[0].y == 44 && !ra.icons[0].always);
	CHECK(ra.icons[1].type == "save" && ra.icons[1].always);   // property name matched ignoring case

	CHECK(w.rooms[b].hasFillColor && w.rooms[b].fillColor == 0x112233 && !w.rooms[b].hasOutlineColor);   // zlib
	CHECK(w.rooms[d].secret && solidCount(w.rooms[d]) == 36);                                             // gzip
	CHECK(w.rooms[c].section == "caves");                                                                   // tmj, group layer
	CHECK(solidCount(w.rooms[c]) == 46 + 6);   // border + polygon (offset by its layer) with property Collision=true
	CHECK(w.rooms[c].isSolid(5, 1) && w.rooms[c].isSolid(7, 2) && !w.rooms[c].isSolid(4, 1) && !w.rooms[c].isSolid(8, 1));
	CHECK(solidCount(w.rooms[e]) == 0);        // its layer is called "Walls"

	// Custom names: several collision layers, and no solid objects
	w.names.collisionLayers = "Collision, walls";
	w.names.solidObject = "";
	w.forgetMaps();
	CHECK(w.ensureLoaded(e) && solidCount(w.rooms[e]) == 26);
	CHECK(w.ensureLoaded(a) && !w.rooms[a].isSolid(2, 2));

	std::string err;
	World empty;
	CHECK(!empty.load("data/empty.world", readFile, err) && err.find("lists no maps") != std::string::npos);
	CHECK(!empty.load("data/missing.world", readFile, err));
	MapFile m;
	std::string text;
	readFile("data/zstd.tmx", text);
	CHECK(!parseMap(text, "data/zstd.tmx", m, err) && err.find("zstd") != std::string::npos);
	CHECK(!parseMap("<map", "x.tmx", m, err));
	uint32_t rgb = 0;
	CHECK(parseColor("#80ff0000", rgb) && rgb == 0xFF0000);
	CHECK(parseColor("00ff00", rgb) && rgb == 0x00FF00);
	CHECK(!parseColor("#12345", rgb));
}

static void testSight() {
	World w = loadTestWorld();
	const int a = 0, b = 1;
	const WorldRect wholeWorld{ -100, -100, 500, 300 };
	CHECK(revealBySight(w, 44, 44, wholeWorld) > 0);
	const Room& ra = w.rooms[a];
	const RoomState& sa = w.states[a];
	CHECK(sa.at(ra, 5, 5) == Visited && sa.at(ra, 1, 1) == Visited);
	CHECK(sa.at(ra, 10, 3) == Visited && sa.at(ra, 10, 5) == Visited);   // the wall and the closed door, seen from the left
	CHECK(sa.at(ra, 0, 0) == Visited);                                     // corner, reached diagonally
	CHECK(sa.at(ra, 2, 2) == Visited && sa.at(ra, 3, 3) == Visited);     // solid object, seen from all round
	CHECK(sa.at(ra, 15, 5) == Hidden && sa.at(ra, 11, 5) == Hidden);     // behind the door
	CHECK(w.states[b].at(w.rooms[b], 5, 5) == Hidden);

	// Opening the door lets sight through, out of the room and into b
	w.states[a].openBlockers[5] = true;
	CHECK(!w.blocksSight(a, 10, 5));
	revealBySight(w, 44, 44, wholeWorld);
	CHECK(sa.at(ra, 15, 5) == Visited);
	CHECK(w.states[b].at(w.rooms[b], 5, 5) == Visited);
	CHECK(w.states[w.findRoom("c")].at(w.rooms[2], 5, 0) == Hidden);    // a's bottom wall hides c

	// Only the visible area is revealed
	World w2 = loadTestWorld();
	revealBySight(w2, 44, 44, WorldRect{ 24, 24, 40, 40 });   // tiles 3..7
	CHECK(w2.states[a].at(w2.rooms[a], 5, 5) == Visited && w2.states[a].at(w2.rooms[a], 3, 7) == Visited);
	CHECK(w2.states[a].at(w2.rooms[a], 8, 5) == Hidden && w2.states[a].at(w2.rooms[a], 1, 1) == Hidden);
	CHECK(revealBySight(w2, 500, 500, wholeWorld) == 0);   // outside the world

	// Explorer only works when something changed, and sight follows blocker changes after invalidate()
	World w3 = loadTestWorld();
	Explorer ex;
	ex.mode = RevealMode::Sight;
	ex.update(w3, 44, 44, wholeWorld);
	CHECK(w3.states[a].entered && !w3.states[b].entered);
	const unsigned v = w3.states[a].version;
	ex.update(w3, 45, 45, wholeWorld);   // same tile
	CHECK(w3.states[a].version == v);
	w3.states[a].openBlockers[5] = true;
	ex.invalidate();
	ex.update(w3, 45, 45, wholeWorld);
	CHECK(w3.states[a].at(w3.rooms[a], 15, 5) == Visited);
}

static void testCellsAndActions() {
	World w = loadTestWorld();
	const int a = 0, b = 1, c = 2, d = 3;
	Explorer ex;
	ex.mode = RevealMode::AsVisited;
	ex.cellW = 80; ex.cellH = 40;
	ex.update(w, 44, 44, WorldRect{ 0, 40, 80, 40 });   // tiles whose centre is inside: x 0..9, y 5..9 (one cell)
	CHECK(isCellVisited(w, a, 0, 1, 80, 40) && !isCellVisited(w, a, 0, 0, 80, 40) && !isCellVisited(w, a, 1, 1, 80, 40));
	CHECK(w.states[a].at(w.rooms[a], 0, 5) == Visited && w.states[a].at(w.rooms[a], 9, 9) == Visited && w.states[a].at(w.rooms[a], 10, 9) == Hidden);
	{
		World w2 = loadTestWorld();   // the area crosses from room a into room b
		CHECK(revealArea(w2, WorldRect{ 150, 0, 20, 8 }) == 1 + 1 && w2.states[b].at(w2.rooms[b], 0, 0) == Visited && !w2.states[b].entered);
	}
	CHECK(cellColumns(w.rooms[a], 80) == 2 && cellRows(w.rooms[a], 40) == 2 && cellColumns(w.rooms[a], 70) == 3);

	ex.mode = RevealMode::ActionOnly;
	ex.update(w, 100, 10, WorldRect{});
	CHECK(!isCellVisited(w, a, 1, 0, 80, 40));

	CHECK(!isSectionRevealed(w, "castle"));   // a was entered, b was not
	revealSection(w, "Castle");
	CHECK(isSectionRevealed(w, "castle") && !isSectionRevealed(w, "caves") && !isSectionRevealed(w, "nothing"));
	CHECK(w.states[b].at(w.rooms[b], 3, 3) == Known && w.states[a].at(w.rooms[a], 0, 5) == Visited);
	CHECK(w.states[c].at(w.rooms[c], 3, 3) == Hidden);

	// Secret room: hidden even when its tiles are known, until revealed by an action
	w.ensureLoaded(d);
	revealCell(w, d, 0, 0, 80, 80, Visited);
	CHECK(w.isHidden(d) && !isRevealedAt(w, -40, 40));
	revealRoom(w, d);
	CHECK(!w.isHidden(d) && isRevealedAt(w, -40, 40));

	long long visited = 0, total = 0;
	countExplored(w, visited, total);
	CHECK(total == (200 - 65) + (100 - 34) + (100 - 52) + (100 - 36) + 50);   // walkable tiles of a, b, c, d, e
	CHECK(visited == 64 + (50 - 14));   // d, plus a's cell (0,1) minus its solid tiles

	resetReveal(w);
	CHECK(!isRevealedAt(w, 44, 44) && !w.states[a].entered && w.isHidden(d));
}

static void testSaveLoad() {
	World w = loadTestWorld();
	revealBySight(w, 44, 44, WorldRect{ -100, -100, 500, 300 });
	w.states[0].entered = true;
	w.states[0].openBlockers[5] = true;
	revealRoom(w, 3);
	const std::string saved = saveState(w);
	CHECK(saved.rfind("TMM1;R,a,20x10,1,", 0) == 0);
	CHECK(saved.find(";B,a,5,1") != std::string::npos);
	CHECK(saved.find(";R,d,10x10,2,") != std::string::npos);
	CHECK(saved.find(",b,") == std::string::npos);   // nothing discovered in b

	World w2 = loadTestWorld();
	std::string warning;
	CHECK(loadState(w2, saved, warning) && warning.empty());
	for (int i = 0; i < 5; ++i) { w.ensureLoaded(i); w2.ensureLoaded(i); CHECK(w.states[i].tiles == w2.states[i].tiles); }
	CHECK(w2.states[0].entered && w2.states[0].isBlockerOpen(5) && w2.states[3].revealed && !w2.isHidden(3));
	CHECK(saveState(w2) == saved);

	CHECK(!loadState(w2, "garbage", warning));
	CHECK(w2.states[0].entered);   // unchanged by the bad string
	CHECK(loadState(w2, "TMM1;R,gone,1x1,1,AA;R,a,5x5,1,AA", warning));
	CHECK(warning.find("'gone'") != std::string::npos && warning.find("changed size") != std::string::npos);
	CHECK(w2.states[0].entered && w2.states[0].at(w2.rooms[0], 5, 5) == Hidden);
}

static void testRenderer() {
	World w = loadTestWorld();
	Renderer renderer;
	Style style;
	style.cellW = 80; style.cellH = 40;
	View view;
	view.width = 200; view.height = 100;
	view.zoom = 1; view.centerX = 100; view.centerY = 50;   // world (0,0) is at map-area (0,0)
	std::vector<DrawRect> rects;
	renderer.build(w, style, view, rects);
	CHECK(rects.empty());   // nothing discovered

	// Cells: all of a visited -> one fill rectangle and four outlines around the room (not around each cell)
	for (int cy = 0; cy < 2; ++cy) { for (int cx = 0; cx < 2; ++cx) { revealCell(w, 0, cx, cy, 80, 40, Visited); } }
	renderer.build(w, style, view, rects);
	CHECK(rects.size() == 5);
	const Colors visited = style.colorsFor(w.rooms[0], Visited);
	CHECK(rects[0].x == 0 && rects[0].y == 0 && rects[0].w == 160 && rects[0].h == 80 && rects[0].color == visited.fill);
	CHECK(pixel(rects, 0, 40) == (visited.outline | 0x1000000) && pixel(rects, 80, 40) == (visited.fill | 0x1000000) && pixel(rects, 159, 79) == (visited.outline | 0x1000000));
	CHECK(pixel(rects, 160, 40) == 0);

	// b known by action: drawn with b's own colour (map property), at half brightness
	revealRoom(w, 1);
	renderer.build(w, style, view, rects);
	for (const DrawRect& r : rects) { CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= 200 && r.y + r.h <= 100); }   // clipped to the map area
	CHECK(pixel(rects, 180, 40) == ((0x112233 >> 1 & 0x7F7F7F) | 0x1000000));
	style.sections["castle"] = { { { 0x000001, 0x000002 }, { 0x000003, 0x000004 } } };
	style.version++;
	renderer.build(w, style, view, rects);
	CHECK(pixel(rects, 80, 40) == (0x000003 | 0x1000000));             // section colours
	CHECK(pixel(rects, 180, 40) == ((0x112233 >> 1 & 0x7F7F7F) | 0x1000000));   // the map property still wins

	// Outline only
	style.filled = false;
	style.version++;
	renderer.build(w, style, view, rects);
	CHECK(pixel(rects, 80, 40) == 0 && pixel(rects, 0, 40) != 0);

	// Collision shape: open tiles filled, walls not, outline where open meets wall
	style = Style();
	style.shape = Style::Shape::Collision;
	style.outlineWidth = 2;
	const Colors shape = style.colorsFor(w.rooms[0], Visited);
	renderer.build(w, style, view, rects);
	CHECK(pixel(rects, 4, 4) == 0);                                    // wall tile (0,0)
	CHECK(pixel(rects, 9, 12) == (shape.outline | 0x1000000));        // open tile (1,1): 2 px outline inside it, along the wall to its left
	CHECK(pixel(rects, 12, 9) == (shape.outline | 0x1000000));        // ...and along the wall above
	CHECK(pixel(rects, 10, 12) == (shape.fill | 0x1000000));
	CHECK(pixel(rects, 44, 44) == (shape.fill | 0x1000000));           // open, away from walls
	CHECK(pixel(rects, 160 + 4, 44) == (shape.outline | 0x1000000) || pixel(rects, 160 + 4, 44) == (style.colorsFor(w.rooms[1], Known).fill | 0x1000000));

	// Coarser resolution: 2x2 tiles per dot
	style.tilesPerDot = 2;
	style.version++;
	renderer.build(w, style, view, rects);
	CHECK(pixel(rects, 44, 44) == (shape.fill | 0x1000000));

	// Zoom and fit
	View v2;
	v2.width = 100; v2.height = 100;
	v2.fit(0, 0, 400, 200);
	CHECK(v2.zoom == 0.25 && v2.centerX == 200 && v2.centerY == 100);
	CHECK(v2.toScreenX(0) == 0 && v2.toScreenY(0) == 25 && v2.toWorldX(100) == 400);
	double x, y, bw, bh;
	CHECK(w.bounds(x, y, bw, bh, true) && x == 0 && bw == 240);   // d (secret, not found) left out
	CHECK(w.bounds(x, y, bw, bh, false) && x == -80 && bw == 320);
}

static void testOverlay() {
	World w = loadTestWorld();
	Overlay overlay;
	View view;
	view.width = 400; view.height = 200; view.zoom = 1; view.centerX = 200; view.centerY = 100;
	std::vector<IconToDraw> icons;
	w.ensureLoaded(0);
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 1 && icons[0].type == "save" && icons[0].x == 40);   // the door icon waits until its tile is seen

	revealRoom(w, 0);
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 2);
	overlay.tiledTypes[Overlay::tiledKey("A", 5)] = "door_open";
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 2 && (icons[0].type == "door_open" || icons[1].type == "door_open"));
	overlay.tiledTypes[Overlay::tiledKey("a", 5)] = "";
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 1);

	Marker& p = overlay.markers["player"];
	p.type = "player"; p.x = 1000; p.y = 1000; p.placed = true;
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 1);                                           // far outside the map area
	p.visibility = MarkerVisibility::KeepInView;
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 2 && icons.back().keepInView && icons.back().type == "player");
	p.visibility = MarkerVisibility::WhenRevealed;
	p.x = 200; p.y = 40;                                                // inside b, not discovered
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 1);
	p.x = 40;                                                           // inside a (revealed)
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 2);
	CHECK(overlay.findMarker("PLAYER") == &p && !overlay.findMarker("enemy"));

	overlay.icons["chest"] = { "chest", 44, 44, false };
	overlay.collect(w, view, 16, icons);
	CHECK(icons.size() == 3);
}

int main() {
	testLoading();
	testSight();
	testCellsAndActions();
	testSaveLoad();
	testRenderer();
	testOverlay();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
