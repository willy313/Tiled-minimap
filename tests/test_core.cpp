// Tests of the portable core against the generated world in tests/data (see gen_data.py). Run with tests/run.sh.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "../core/markers.h"
#include "../core/render.h"
#include "../core/reveal.h"
#include "../core/save_state.h"
#include "../core/scroll_canvas.h"
#include "../core/world.h"

using namespace minimap;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// What the test maps (gen_data.py) call the things the minimap reads
static const PropertyNames kNames = { "Collision", "Collision", "section", "fill_color", "outline_color", "" };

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
	w.names = kNames;
	std::string err;
	if (!w.load("data/test.world", readFile, err)) { std::printf("cannot load test world: %s\n", err.c_str()); }
	return w;
}

static int solidCount(const Map& r) { int n = 0; for (size_t t = 0; t < r.solid.size(); ++t) { n += r.solid.get(t) != 0; } return n; }

// The rectangle that ends up on top at a minimap pixel (null = nothing drawn)
static const DrawRect* top(const std::vector<DrawRect>& rects, int x, int y) {
	const DrawRect* found = nullptr;
	for (const DrawRect& r : rects) { if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h) { found = &r; } }
	return found;
}
static bool colorAt(const std::vector<DrawRect>& rects, int x, int y, int32_t color, int opacity = 100) {
	const DrawRect* r = top(rects, x, y);
	return r && (int32_t)r->color == color && r->opacity == opacity;
}

static void testLoading() {
	World w = loadTestWorld();
	CHECK(w.maps.size() == 5);
	const int a = w.findMap("a"), b = w.findMap("B.TMX"), c = w.findMap("c"), d = w.findMap("d"), e = w.findMap("e");
	CHECK(a == 0 && b == 1 && c == 2 && d == 3 && e == 4);
	CHECK(w.findMap("nope") == -1);
	CHECK(w.maps[d].x == -80);
	// e has no size in the world file, so its map was read straight away
	CHECK(w.maps[e].loaded && w.maps[e].width == 80 && w.maps[e].height == 40);
	CHECK(!w.maps[a].loaded);   // the others are read lazily
	CHECK(w.mapAt(-1, 5) == d && w.mapAt(0, 0) == a && w.mapAt(239, 79) == b && w.mapAt(240, 0) == -1);

	for (int i = 0; i < 5; ++i) { CHECK(w.ensureLoaded(i)); CHECK(w.maps[i].loadError.empty()); }
	const Map& ra = w.maps[a];
	CHECK(ra.cols == 20 && ra.rows == 10 && ra.tileW == 8);
	CHECK(ra.section == "castle");
	CHECK(ra.isSolid(0, 0) && ra.isSolid(10, 1) && !ra.isSolid(19, 4));
	CHECK(ra.isSolid(10, 5));                                          // the door: a solid object (property "collision", any case)
	CHECK(ra.isSolid(2, 2) && ra.isSolid(3, 3) && !ra.isSolid(4, 4));   // object 6, also solid by property
	CHECK(!ra.isSolid(18, 2));   // an object of class "Collision" without the property is not solid
	CHECK(solidCount(ra) == 66);

	// Objects: name, class (or the older "type"), centre in world pixels
	CHECK(ra.objects.size() == 5);
	const TiledObject* door = ra.findObject(5);
	CHECK(door && door->name == "door" && door->className == "Door" && door->solidAtStart && door->x == 84 && door->y == 44 && coveredTiles(ra, *door).size() == 1);
	const TiledObject* save = ra.findObject(7);
	CHECK(save && save->className == "save" && save->x == 40 && save->y == 40 && coveredTiles(ra, *save).empty() && !save->solidAtStart);
	CHECK(ra.findObject(9) && ra.findObject(9)->className == "chest" && ra.findObject(9)->x == 68 && !ra.findObject(42));

	CHECK(w.maps[b].hasFillColor && w.maps[b].fillColor == 0x112233 && !w.maps[b].hasOutlineColor);   // zlib
	CHECK(solidCount(w.maps[d]) == 36);                                                                    // gzip
	CHECK(w.maps[c].section == "caves");                                                                   // tmj, group layer
	CHECK(solidCount(w.maps[c]) == 46 + 6);   // border + polygon (offset by its layer) with property Collision=true
	CHECK(w.maps[c].isSolid(5, 1) && w.maps[c].isSolid(7, 2) && !w.maps[c].isSolid(4, 1) && !w.maps[c].isSolid(8, 1));
	CHECK(solidCount(w.maps[e]) == 0);        // its layer is called "Walls"

	// Custom names: several collision layers, and no solid objects
	w.names.collisionLayers = "Collision, walls";
	w.names.solidObject = "";
	w.forgetMaps();
	CHECK(w.ensureLoaded(e) && solidCount(w.maps[e]) == 26);
	CHECK(w.ensureLoaded(a) && !w.maps[a].isSolid(2, 2) && !w.maps[a].isSolid(10, 5));

	std::string err;
	World empty;
	empty.names = kNames;
	CHECK(!empty.load("data/empty.world", readFile, err) && err.find("lists no maps") != std::string::npos);
	// Broken files: numbers far out of reach are kept within it, and the map's own size counts once it is read
	World far;
	far.names = kNames;
	const std::string farWorld = R"({"maps": [{"fileName": "a.tmx", "x": 1e300, "y": -99999999999, "width": 2147483647, "height": 5}]})";
	CHECK(far.loadFromText(farWorld, "data/far.world", readFile, err) && far.maps[0].x == kMaxWorldPosition && far.maps[0].y == -kMaxWorldPosition);
	CHECK(far.ensureLoaded(0) && far.maps[0].width == 160 && far.maps[0].height == 80);
	MapFile bigTiles;
	CHECK(!parseMap(R"(<map width="2" height="2" tilewidth="5000" tileheight="8"></map>)", "big.tmx", bigTiles, err) && err.find("5000 x 8 pixels") != std::string::npos);
	CHECK(parseMap(R"(<map width="2" height="2" tilewidth="8" tileheight="8"><imagelayer offsetx="1e300"/></map>)", "far.tmx", bigTiles, err));
	CHECK(bigTiles.imageLayers.empty() || bigTiles.imageLayers[0].x == kMaxWorldPosition);
	// A single map without a .world file: a world of that one map, at 0,0, read straight away
	World single;
	single.names = kNames;
	CHECK(single.load("data/a.tmx", readFile, err) && single.maps.size() == 1 && single.states.size() == 1);
	CHECK(single.maps[0].name == "a" && single.maps[0].loaded && single.maps[0].x == 0 && single.maps[0].width == 160 && single.maps[0].height == 80);
	CHECK(single.maps[0].section == "castle" && single.mapAt(159, 79) == 0 && single.mapAt(160, 0) == -1);
	CHECK(!single.load("data/X.TMJ", readFile, err) && err == "Could not read the map file: data/X.TMJ");   // the extension in any letter case
	CHECK(single.load("data/c.tmj", readFile, err) && single.maps[0].name == "c" && single.maps[0].height == 40);
	CHECK(!single.load("data/nope.tmx", readFile, err) && single.maps.empty() && !err.empty());
	CHECK(!single.load("data/dir.tmx/test.world", readFile, err));   // a folder with a dot is not a map file
	CHECK(!empty.load("data/missing.world", readFile, err));
	MapFile m;
	std::string text;
	readFile("data/zstd.tmx", text);
	CHECK(!parseMap(text, "data/zstd.tmx", m, err) && err.find("zstd") != std::string::npos);
	CHECK(!parseMap("<map", "x.tmx", m, err));
	// Class properties: members are named "class property.member" (letter case ignored when looked up), in TMX and TMJ
	const std::string tmx = R"(<map version="1.10" orientation="orthogonal" width="2" height="2" tilewidth="8" tileheight="8" infinite="0">
 <properties>
  <property name="fill_color" type="color" value="#ff27c14b"/>
  <property name="Minimap" type="class" propertytype="Minimap">
   <properties>
    <property name="fill_color" type="color" value="#ffbe1963"/>
    <property name="Deep" type="class" propertytype="Inner"><properties><property name="x" type="int" value="3"/></properties></property>
   </properties>
  </property>
 </properties>
 <objectgroup name="o"><object id="1" x="0" y="0" width="8" height="8"><properties>
  <property name="Minimap" type="class" propertytype="Minimap"><properties><property name="solid" type="bool" value="true"/></properties></property>
 </properties></object></objectgroup>
</map>)";
	CHECK(parseMap(tmx, "class.tmx", m, err));
	CHECK(findProperty(m.properties, "fill_color") && *findProperty(m.properties, "fill_color") == "#ff27c14b");
	CHECK(findProperty(m.properties, "minimap.FILL_COLOR") && *findProperty(m.properties, "minimap.FILL_COLOR") == "#ffbe1963");
	CHECK(findProperty(m.properties, "Minimap.Deep.x") && *findProperty(m.properties, "Minimap.Deep.x") == "3" && !findProperty(m.properties, "Minimap"));
	CHECK(m.objects.size() == 1 && findProperty(m.objects[0].properties, "Minimap.solid") && isTrue(*findProperty(m.objects[0].properties, "Minimap.solid")));
	const std::string tmj = R"({"width":2,"height":2,"tilewidth":8,"tileheight":8,"orientation":"orthogonal","infinite":false,"layers":[],
 "properties":[{"name":"Minimap","type":"class","propertytype":"Minimap","value":{"fill_color":"#ffbe1963","Deep":{"x":3}}},
  {"name":"outline_color","type":"color","value":"#ff125622"}]})";
	MapFile mj;
	CHECK(parseMap(tmj, "class.tmj", mj, err));
	CHECK(findProperty(mj.properties, "Minimap.fill_color") && *findProperty(mj.properties, "Minimap.fill_color") == "#ffbe1963");
	CHECK(findProperty(mj.properties, "minimap.deep.x") && *findProperty(mj.properties, "minimap.deep.x") == "3");
	CHECK(findProperty(mj.properties, "outline_color") && *findProperty(mj.properties, "outline_color") == "#ff125622");

	uint32_t rgb = 0;
	CHECK(parseColor("#80ff0000", rgb) && rgb == 0xFF0000);
	CHECK(parseColor("00ff00", rgb) && rgb == 0x00FF00);
	CHECK(!parseColor("#12345", rgb));
}

static void testSolidObjects() {
	World w = loadTestWorld();
	const int a = 0;
	// Switched before the map is read: applied when it is read
	w.setObjectSolid(a, 5, false);
	CHECK(w.ensureLoaded(a) && !w.maps[a].isSolid(10, 5));
	w.setObjectSolid(a, 5, true);
	CHECK(w.maps[a].isSolid(10, 5));
	w.setObjectSolid(a, 8, true);   // any object with an area can be switched on
	CHECK(w.maps[a].isSolid(18, 2) && w.maps[a].isSolid(18, 3));
	w.setObjectSolid(a, 6, false);
	CHECK(!w.maps[a].isSolid(2, 2));
	// A collision layer tile stays solid
	w.names.collisionLayers = "Collision";
	w.setObjectSolid(a, 8, false);
	CHECK(w.maps[a].isSolid(19, 2) && !w.maps[a].isSolid(18, 2));
	// Kept when the maps are read again
	w.forgetMaps();
	CHECK(w.ensureLoaded(a) && !w.maps[a].isSolid(2, 2) && w.maps[a].isSolid(10, 5));

	w.setObjectMarker(a, 9, "Chest open");
	CHECK(w.states[a].objectMarker(9) && *w.states[a].objectMarker(9) == "Chest open" && !w.states[a].objectMarker(5));
	w.setObjectMarker(a, 9, "");   // kept: blank means "no marker", not "back to the rule's"
	CHECK(w.states[a].objectMarker(9) && w.states[a].objectMarker(9)->empty());
}

static void testSight() {
	World w = loadTestWorld();
	const int a = 0, b = 1;
	const WorldRect wholeWorld{ -100, -100, 500, 300 };
	CHECK(revealBySight(w, 44, 44, wholeWorld) > 0);
	const Map& ra = w.maps[a];
	const MapState& sa = w.states[a];
	CHECK(sa.at(ra, 5, 5) == Visited && sa.at(ra, 1, 1) == Visited);
	CHECK(sa.at(ra, 10, 3) == Visited && sa.at(ra, 10, 5) == Visited);   // the wall and the closed door, seen from the left
	CHECK(sa.at(ra, 0, 0) == Visited);                                     // corner, reached diagonally
	CHECK(sa.at(ra, 2, 2) == Visited && sa.at(ra, 3, 3) == Visited);     // solid object, seen from all round
	CHECK(sa.at(ra, 15, 5) == Hidden && sa.at(ra, 11, 5) == Hidden);     // behind the door
	CHECK(w.states[b].at(w.maps[b], 5, 5) == Hidden && sa.discovered && !w.states[b].discovered);

	// Opening the door lets sight through, out of the map and into b
	w.setObjectSolid(a, 5, false);
	CHECK(!w.blocksSight(a, 10, 5));
	revealBySight(w, 44, 44, wholeWorld);
	CHECK(sa.at(ra, 15, 5) == Visited);
	CHECK(w.states[b].at(w.maps[b], 5, 5) == Visited && w.states[b].discovered);
	CHECK(w.states[w.findMap("c")].at(w.maps[2], 5, 0) == Hidden);    // a's bottom wall hides c

	// Only the visible area is revealed
	World w2 = loadTestWorld();
	revealBySight(w2, 44, 44, WorldRect{ 24, 24, 40, 40 });   // tiles 3..7
	CHECK(w2.states[a].at(w2.maps[a], 5, 5) == Visited && w2.states[a].at(w2.maps[a], 3, 7) == Visited);
	CHECK(w2.states[a].at(w2.maps[a], 8, 5) == Hidden && w2.states[a].at(w2.maps[a], 1, 1) == Hidden);
	CHECK(revealBySight(w2, 500, 500, wholeWorld) == 0);   // outside the world

	// Explorer only works when something changed, and sight follows a door opening after invalidate()
	World w3 = loadTestWorld();
	Explorer ex;
	ex.mode = RevealMode::Sight;
	ex.update(w3, 44, 44, wholeWorld);
	CHECK(w3.states[a].entered && !w3.states[b].entered);
	const unsigned long long v = w3.changes;
	ex.update(w3, 45, 45, wholeWorld);   // same tile
	CHECK(w3.changes == v);
	w3.setObjectSolid(a, 5, false);
	ex.invalidate();
	ex.update(w3, 45, 45, wholeWorld);
	CHECK(w3.states[a].at(w3.maps[a], 15, 5) == Visited);
}

static void testAsVisitedAndActions() {
	World w = loadTestWorld();
	const int a = 0, b = 1, c = 2;
	Explorer ex;
	ex.mode = RevealMode::AsVisited;
	ex.update(w, 44, 44, WorldRect{ 0, 40, 80, 40 });   // tiles whose centre is inside: x 0..9, y 5..9
	CHECK(w.states[a].at(w.maps[a], 0, 5) == Visited && w.states[a].at(w.maps[a], 9, 9) == Visited);
	CHECK(w.states[a].at(w.maps[a], 10, 9) == Hidden && w.states[a].at(w.maps[a], 0, 4) == Hidden);
	CHECK(w.states[a].entered && w.states[a].discovered);
	{
		World w2 = loadTestWorld();   // the area crosses from map a into map b
		CHECK(revealArea(w2, WorldRect{ 150, 0, 20, 8 }) == 1 + 1 && w2.states[b].at(w2.maps[b], 0, 0) == Visited && !w2.states[b].entered);
	}

	{
		World w2 = loadTestWorld();   // no player: the visible area, and the map at its centre is entered
		Explorer ex2;
		ex2.updateWithoutPlayer(w2, WorldRect{ 0, 0, 40, 40 });
		CHECK(w2.states[a].at(w2.maps[a], 4, 4) == Visited && w2.states[a].entered && !w2.states[b].entered);
		ex2.mode = RevealMode::Sight;
		ex2.updateWithoutPlayer(w2, WorldRect{ 0, 40, 40, 40 });
		CHECK(w2.states[a].at(w2.maps[a], 4, 6) == Hidden);
	}

	ex.mode = RevealMode::ActionOnly;
	ex.update(w, 100, 10, WorldRect{ 0, 0, 640, 480 });
	CHECK(w.states[a].at(w.maps[a], 12, 1) == Hidden);

	CHECK(!areAllMapsInSectionDiscovered(w, "castle"));   // a was entered, b was not
	revealSection(w, "Castle");
	CHECK(areAllMapsInSectionDiscovered(w, "castle") && !areAllMapsInSectionDiscovered(w, "caves") && !areAllMapsInSectionDiscovered(w, "nothing"));
	CHECK(isSectionDiscovered(w, "Castle") && !isSectionDiscovered(w, "caves") && !isSectionDiscovered(w, "nothing") && !areAllMapsDiscovered(w));
	CHECK(w.states[b].at(w.maps[b], 3, 3) == Known && w.states[a].at(w.maps[a], 0, 5) == Visited && w.states[b].discovered);
	CHECK(w.states[c].at(w.maps[c], 3, 3) == Hidden && !w.states[c].discovered);
	CHECK(isRevealedAt(w, 200, 40) && !isRevealedAt(w, 20, 90));

	long long visited = 0, total = 0;
	countExplored(w, visited, total);
	CHECK(total == (200 - 66) + (100 - 34) + (100 - 52) + (100 - 36) + 50);   // walkable tiles of a, b, c, d, e
	CHECK(visited == 50 - 14);   // a's tiles x 0..9, y 5..9 minus its solid ones
	countExplored(w, a, visited, total);
	CHECK(visited == 50 - 14 && total == 200 - 66);
	countExplored(w, b, visited, total);
	CHECK(visited == 0 && total == 100 - 34);
	countExplored(w, -1, visited, total);
	CHECK(visited == 0 && total == 0);
	countSectionExplored(w, "CASTLE", visited, total);
	CHECK(visited == 50 - 14 && total == (200 - 66) + (100 - 34));
	countSectionExplored(w, "nothing", visited, total);
	CHECK(total == 0);

	// The box around the discovered tiles: a's x 0..9, y 5..9 and all of b (revealed by the section)
	double bx, by, bw, bh;
	CHECK(discoveredBounds(w, bx, by, bw, bh) && bx == 0 && by == 0 && bw == 240 && bh == 80);
	{
		World w2 = loadTestWorld();
		CHECK(!discoveredBounds(w2, bx, by, bw, bh));
		revealArea(w2, WorldRect{ 0, 40, 80, 40 });
		CHECK(discoveredBounds(w2, bx, by, bw, bh) && bx == 0 && by == 40 && bw == 80 && bh == 40);
		revealArea(w2, WorldRect{ 16, 80, 8, 8 });   // one tile of c
		CHECK(discoveredBounds(w2, bx, by, bw, bh) && bx == 0 && by == 40 && bw == 80 && bh == 48);
	}

	// Reset forgets doors and object markers too
	w.setObjectSolid(a, 5, false);
	w.setObjectMarker(a, 9, "open");
	resetReveal(w);
	{
		World w2 = loadTestWorld();
		CHECK(!areAllMapsDiscovered(w2));
		revealAll(w2);
		CHECK(areAllMapsDiscovered(w2));
	}
	CHECK(!isRevealedAt(w, 44, 44) && !w.states[a].entered && !w.states[a].discovered && !w.states[b].revealed);
	CHECK(w.maps[a].isSolid(10, 5) && !w.states[a].objectMarker(9));
}

static void testMarkers() {
	World w = loadTestWorld();
	Markers m;
	View view;
	view.width = 400; view.height = 200; view.zoom = 1; view.centerX = 200; view.centerY = 100;   // screen = world
	std::vector<MarkerToDraw> out;
	m.collect(w, view, 16, {}, out);
	CHECK(out.empty() && !w.maps[0].loaded);   // no rules: maps are not read for markers

	m.setRule(MarkerRule::Class, "CHEST", "Chest");
	CHECK(m.rules.size() == 1 && m.rules[0].marker == "Chest");
	m.collect(w, view, 16, {}, out);
	CHECK(out.empty() && !w.maps[0].loaded);   // markers do not read maps either: World::readNextMap does, one a frame
	for (int i = 0; i < 5; ++i) { CHECK(w.maps[0].loaded == (i > 0)); w.readNextMap(); }
	CHECK(w.maps[0].loaded && w.maps[2].loaded && w.maps[3].loaded);
	m.collect(w, view, 16, {}, out);
	CHECK(out.empty());   // not discovered yet (default visibility)
	m.visibility["chest"] = MarkerVisibility::Always;
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 1 && out[0].marker == "chest" && out[0].x == 68 && out[0].y == 20 && !out[0].keepAtEdge);
	CHECK(out[0].name == "Chest" && out[0].map == 0 && out[0].objectId == 9);   // the name as the rule gives it; the Tiled object
	CHECK(m.shownMarker(w, 0, *w.maps[0].findObject(9)) == "Chest");
	// The game gives the chest another marker; blank hides it
	w.setObjectMarker(0, 9, "Chest OPEN");
	m.collect(w, view, 16, {}, out);
	CHECK(out.empty());   // "chest open" is not discovered (default visibility)
	m.visibility["chest open"] = MarkerVisibility::Always;
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 1 && out[0].marker == "chest open" && m.shownMarker(w, 0, *w.maps[0].findObject(9)) == "Chest OPEN");
	w.setObjectMarker(0, 9, "");
	m.collect(w, view, 16, {}, out);
	CHECK(out.empty() && m.shownMarker(w, 0, *w.maps[0].findObject(9)).empty());
	// An object no rule matches can be given a marker too
	w.setObjectMarker(0, 9, "chest");
	w.setObjectMarker(0, 7, "chest");
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 2 && out[0].marker == "chest" && out[1].marker == "chest" && out[1].x == 40);
	w.states[0].objectMarkers.erase(7);
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 1);

	// By name; the first rule that matches wins
	m.setRule(MarkerRule::Name, "Door", "door");
	m.setRule(MarkerRule::Class, "door", "other");
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 1);   // the door's spot is not discovered
	revealArea(w, WorldRect{ 80, 40, 8, 8 });
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 2 && out[0].marker == "door" && out[0].x == 84 && out[1].marker == "chest");   // in the map's object order

	// When its map is discovered: any part of it
	resetReveal(w);
	m.visibility["door"] = MarkerVisibility::MapDiscovered;
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 1);
	revealArea(w, WorldRect{ 0, 0, 8, 8 });
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 2);
	m.visibility["door"] = MarkerVisibility::Hidden;
	m.collect(w, view, 16, {}, out);
	CHECK(out.size() == 1);

	// Removing a rule
	m.setRule(MarkerRule::Class, "chest", "");
	m.collect(w, view, 16, {}, out);
	CHECK(out.empty() && m.rules.size() == 2);

	// Placed markers (Fusion objects, the player), after the Tiled ones
	std::vector<PlacedMarker> placed{ { "enemy", 4, 4 }, { "player", 1000, 1000 } };
	m.collect(w, view, 16, placed, out);
	CHECK(out.size() == 1 && out[0].marker == "enemy");   // the player is far outside the minimap (and not discovered)
	m.visibility["player"] = MarkerVisibility::AlwaysAtEdge;
	m.collect(w, view, 16, placed, out);
	CHECK(out.size() == 2 && out[1].marker == "player" && out[1].keepAtEdge && out[1].map == -1);
	CHECK(m.visibilityOf("enemy") == MarkerVisibility::SpotDiscovered);
}

static void testSaveLoad() {
	World w = loadTestWorld();
	Markers m;
	revealBySight(w, 44, 44, WorldRect{ -100, -100, 500, 300 });
	w.states[0].entered = true;
	w.setObjectSolid(0, 5, false);
	w.setObjectMarker(0, 9, "open, really;");
	w.setObjectMarker(0, 6, "");
	revealMap(w, 3);
	m.setRule(MarkerRule::Class, "sign", "sign");   // from the Markers window: not in the save
	m.changeRule(MarkerRule::Name, "door", "door");
	m.visibility["player"] = MarkerVisibility::AlwaysAtEdge;   // not in the save either
	m.invisible.insert("enemy, big");
	const std::string saved = saveState(w, m);
	CHECK(saved.rfind("TMM3;R,a,20x10,1,", 0) == 0);
	CHECK(saved.find(";S,a,5,0") != std::string::npos);
	CHECK(saved.find(";O,a,9,open%2C really%3B") != std::string::npos);
	CHECK(saved.find(";O,a,6,;") != std::string::npos);
	CHECK(saved.find(";R,d,10x10,2,") != std::string::npos);
	CHECK(saved.find(";R,b,") == std::string::npos);   // nothing discovered in b
	CHECK(saved.find(";T,1,door,door;H,enemy%2C big,1") != std::string::npos);
	CHECK(saved.find("sign") == std::string::npos && saved.find("player") == std::string::npos);

	World w2 = loadTestWorld();
	Markers m2;
	m2.setRule(MarkerRule::Class, "chest", "chest");   // kept: rules in the text are added
	std::string warning;
	CHECK(loadState(w2, m2, saved, warning) && warning.empty());
	CHECK(!w2.maps[0].loaded && w2.states[0].discovered && w2.states[0].savedTiles.size() == 200);   // no map read to load
	CHECK(saveState(w2, m2).find(saved.substr(0, saved.find(";S,"))) == 0);   // tiles of maps not read yet are saved again as they are
	for (int i = 0; i < 5; ++i) { w.ensureLoaded(i); w2.ensureLoaded(i); CHECK(w.states[i].tiles == w2.states[i].tiles && w2.states[i].savedTiles.empty()); }
	CHECK(w2.states[0].entered && !w2.maps[0].isSolid(10, 5) && *w2.states[0].objectMarker(9) == "open, really;");
	CHECK(w2.states[0].objectMarker(6) && w2.states[0].objectMarker(6)->empty() && !w2.states[0].objectMarker(5));
	CHECK(w2.states[3].revealed && w2.states[3].discovered && !w2.states[1].discovered);
	CHECK(m2.rules.size() == 2 && m2.visibilityOf("player") == MarkerVisibility::SpotDiscovered && m2.invisible.count("enemy, big"));
	m2.setRule(MarkerRule::Class, "chest", "");
	CHECK(saveState(w2, m2) == saved);

	CHECK(!loadState(w2, m2, "garbage", warning));
	CHECK(!loadState(w2, m2, "TMM1;R,a,20x10,1,", warning));
	CHECK(w2.states[0].entered);   // unchanged by the bad text
	CHECK(loadState(w2, m2, "TMM3;R,gone,1x1,1,AA;R,a,5x5,1,AA", warning));
	CHECK(warning.find("'gone'") != std::string::npos && warning.find("changed size") != std::string::npos);
	CHECK(w2.states[0].entered && w2.states[0].at(w2.maps[0], 5, 5) == Hidden && w2.maps[0].isSolid(10, 5));
	// A save replaces the markers made invisible: one hidden after it was made is drawn again
	m2.invisible.insert("boss");
	CHECK(loadState(w2, m2, saved, warning) && !m2.invisible.count("boss") && m2.invisible.count("enemy, big"));

	// Broken tiles, sizes no map can have
	World w3 = loadTestWorld();
	CHECK(loadState(w3, m2, "TMM3;R,a,20x10,1,eJxbtYpUAABPDSE1", warning) && warning.empty() && w3.states[0].discovered);
	w3.ensureLoaded(0);
	CHECK(w3.states[0].at(w3.maps[0], 19, 9) == Visited && w3.warnings.empty());
	CHECK(loadState(w3, m2, "TMM3;R,a,20x10,1,!!", warning) && warning.find("could not be read") != std::string::npos);
	CHECK(loadState(w3, m2, "TMM3;R,a,100000x100000,1,AA", warning) && warning.find("changed size") != std::string::npos);
	{
		World fresh = loadTestWorld();   // map not read yet: the size is checked before anything is made that big
		CHECK(loadState(fresh, m2, "TMM3;R,a,100000x100000,1,AA", warning) && warning.find("could not be read") != std::string::npos);
	}
	CHECK(loadState(w3, m2, "TMM3;R,a,20x10,1,eJxbtQoEmAAR9wP/", warning) && warning.find("could not be read") != std::string::npos);   // not as many tiles as the map has
	CHECK(!w3.states[0].discovered && w3.states[0].entered);
	// A map that changed size, found out when it is read
	World w4 = loadTestWorld();
	CHECK(loadState(w4, m2, "TMM3;R,a,5x5,1,eJxbtQoEmAAR9wP/", warning) && warning.empty() && w4.states[0].discovered);
	w4.ensureLoaded(0);
	CHECK(w4.warnings.size() == 1 && w4.warnings[0].find("changed size") != std::string::npos && !w4.states[0].discovered);
	// Big map: a fully discovered 1000 x 1000 tile map saves small
	{
		TileGrid big;
		big.assign(1000 * 1000, Visited);
		w4.states[0].tiles.clear();
		w4.states[0].savedTiles = big;
		w4.states[0].savedCols = w4.states[0].savedRows = 1000;
		const std::string text = saveState(w4, m2);
		CHECK(text.size() < 2000);
		World w5 = loadTestWorld();
		CHECK(loadState(w5, m2, text, warning) && warning.empty() && w5.states[0].savedTiles == big);
	}
}

// A world of maps given as text: file name -> contents. The first one is the .world file, if its name says so.
static World worldOf(const std::map<std::string, std::string>& files, const std::string& path) {
	World w;
	w.names = kNames;
	std::string err;
	w.load(path, [files](const std::string& p, std::string& out) {
		const auto it = files.find(p);
		if (it != files.end()) { out = it->second; }
		return it != files.end();
	}, err);
	return w;
}

static std::string smallMap(const std::string& inside, const std::string& attributes = "") {
	return "<map width=\"4\" height=\"4\" tilewidth=\"8\" tileheight=\"8\" " + attributes + ">" + inside + "</map>";
}

// Which tiles of a 4 x 4 map are solid, row by row
static std::string solidTiles(World& w) {
	if (!w.ensureLoaded(0)) { return "not loaded"; }
	std::string out;
	for (int i = 0; i < 16; ++i) { out += w.maps[0].isSolid(i % 4, i / 4) ? '#' : '.'; if (i % 4 == 3 && i < 15) { out += ' '; } }
	return out;
}

static void testUnsupportedMaps() {
	std::string error;
	MapFile map;
	for (const char* o : { "isometric", "staggered", "hexagonal" }) {
		CHECK(!parseMap(smallMap("", "orientation=\"" + std::string(o) + "\""), "m.tmx", map, error) && error.find(o) != std::string::npos);
		CHECK(!parseMap("{\"width\":4,\"height\":4,\"tilewidth\":8,\"tileheight\":8,\"orientation\":\"" + std::string(o) + "\"}", "m.tmj", map, error)
		      && error.find("Only orthogonal") != std::string::npos);
	}
	CHECK(parseMap(smallMap("", "orientation=\"orthogonal\""), "m.tmx", map, error));
	// Too wide or high for whole world pixels, though the number of tiles is fine
	CHECK(!parseMap("<map width=\"1000000\" height=\"1\" tilewidth=\"4096\" tileheight=\"8\"/>", "m.tmx", map, error) && error.find("too big") != std::string::npos);
	CHECK(!parseMap("<map width=\"1\" height=\"1000000\" tilewidth=\"8\" tileheight=\"4096\"/>", "m.tmx", map, error) && error.find("too big") != std::string::npos);

	// Groups in groups: a hundred are read, a broken file with endless ones is refused (it used up the stack before)
	const auto nested = [](int depth, const std::string& open, const std::string& middle, const std::string& close) {
		std::string s;
		for (int i = 0; i < depth; ++i) { s += open; }
		s += middle;
		for (int i = 0; i < depth; ++i) { s += close; }
		return s;
	};
	const std::string xmlLayer = "<objectgroup><object id=\"3\"/></objectgroup>";
	CHECK(parseMap(smallMap(nested(100, "<group>", xmlLayer, "</group>")), "m.tmx", map, error) && map.objects.size() == 1);
	CHECK(!parseMap(smallMap(nested(20000, "<group>", xmlLayer, "</group>")), "m.tmx", map, error) && error.find("nested") != std::string::npos);
	const std::string jsonStart = "{\"width\":4,\"height\":4,\"tilewidth\":8,\"tileheight\":8,", jsonGroup = "{\"type\":\"group\",\"layers\":[";
	const std::string jsonLayer = "{\"type\":\"objectgroup\",\"objects\":[{\"id\":3}]}";
	CHECK(parseMap(jsonStart + "\"layers\":[" + nested(100, jsonGroup, jsonLayer, "]}") + "]}", "m.tmj", map, error) && map.objects.size() == 1);
	CHECK(!parseMap(jsonStart + "\"layers\":[" + nested(20000, jsonGroup, jsonLayer, "]}") + "]}", "m.tmj", map, error) && error.find("nested") != std::string::npos);
	const std::string deepClass = "\"properties\":[{\"name\":\"c\",\"type\":\"class\",\"value\":" + nested(20000, "{\"m\":", "1", "}") + "}]}";
	CHECK(parseMap(jsonStart + deepClass, "m.tmj", map, error));
	// Base64 data as Tiled writes it: on a line of its own, with padding
	const std::string layer = "<layer name=\"Collision\" width=\"4\" height=\"4\"><data encoding=\"base64\">\n   ";
	CHECK(parseMap(smallMap(layer + "AQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgAAAA==\n  </data></layer>"), "m.tmx", map, error)
	      && map.tileLayers[0].gids[0] == 1 && map.tileLayers[0].gids[15] == 2);
	CHECK(!parseMap(smallMap(layer + "AQ*A</data></layer>"), "m.tmx", map, error) && error.find("base64") != std::string::npos);
}

// Tiled turns objects clockwise around their x, y (tile objects: their bottom-left corner)
static void testRotatedObjects() {
	const auto solidWith = [](const std::string& object, const std::string& inside = "") {
		const std::string xml = "<objectgroup><object id=\"1\" " + object + ">" + inside + "<properties><property name=\"Collision\" type=\"bool\" value=\"true\"/></properties></object></objectgroup>";
		World w = worldOf({ { "m.tmx", smallMap(xml) } }, "m.tmx");
		return solidTiles(w);
	};
	CHECK(solidWith("x=\"16\" y=\"8\" width=\"16\" height=\"8\"") == ".... ..## .... ....");
	CHECK(solidWith("x=\"16\" y=\"8\" width=\"16\" height=\"8\" rotation=\"90\"") == ".... .#.. .#.. ....");
	CHECK(solidWith("x=\"16\" y=\"8\" width=\"16\" height=\"8\" rotation=\"-270\"") == ".... .#.. .#.. ....");
	CHECK(solidWith("x=\"16\" y=\"16\" width=\"16\" height=\"8\" rotation=\"180\"") == ".... ##.. .... ....");
	CHECK(solidWith("x=\"16\" y=\"0\" width=\"16\" height=\"16\" rotation=\"90\"", "<ellipse/>") == "##.. ##.. .... ....");
	CHECK(solidWith("x=\"16\" y=\"8\" rotation=\"90\"", "<polygon points=\"0,0 16,0 16,8 0,8\"/>") == ".... .#.. .#.. ....");
	CHECK(solidWith("gid=\"1\" x=\"8\" y=\"16\" width=\"16\" height=\"8\"") == ".... .##. .... ....");
	CHECK(solidWith("gid=\"1\" x=\"8\" y=\"16\" width=\"16\" height=\"8\" rotation=\"90\"") == ".... .... .#.. .#..");
	CHECK(solidWith("x=\"16\" y=\"8\" rotation=\"45\"", "<point/>") == ".... .... .... ....");
	// The same from a .tmj file, and the marker's position: the middle of the turned object
	World w = worldOf({ { "m.tmj", "{\"width\":4,\"height\":4,\"tilewidth\":8,\"tileheight\":8,\"layers\":[{\"type\":\"objectgroup\",\"objects\":[{\"id\":1,\"x\":16,\"y\":8,"
		"\"width\":16,\"height\":8,\"rotation\":90,\"properties\":[{\"name\":\"Collision\",\"type\":\"bool\",\"value\":true}]}]}]}" } }, "m.tmj");
	CHECK(solidTiles(w) == ".... .#.. .#.. ....");
	const TiledObject* o = w.maps[0].findObject(1);
	CHECK(o && std::abs(o->x - 12) < 1e-6 && std::abs(o->y - 16) < 1e-6);
}

// Maps with the same file name in different folders
static void testSameFileNames() {
	const std::string map = smallMap("");
	const std::map<std::string, std::string> files = {
		{ "w.world", "{\"maps\":[{\"fileName\":\"forest\\\\room1.tmx\",\"x\":0,\"y\":0},{\"fileName\":\"caves/room1.tmx\",\"x\":32,\"y\":0},"
		             "{\"fileName\":\"caves/room2.tmx\",\"x\":64,\"y\":0}]}" },
		{ "forest\\room1.tmx", map }, { "caves/room1.tmx", map }, { "caves/room2.tmx", map } };
	World w = worldOf(files, "w.world");
	CHECK(w.maps.size() == 3 && w.maps[0].name == "forest/room1" && w.maps[1].name == "caves/room1" && w.maps[2].name == "room2");
	CHECK(w.findMap("caves/room1") == 1 && w.findMap("Caves\\Room1.TMX") == 1 && w.findMap("forest/room1.tmx") == 0 && w.findMap("caves/room2") == 2);
	CHECK(w.findMap("room1") == 0 && w.findMap("room2") == 2 && w.findMap("room3") == -1);   // the bare name: the first one
	for (int i = 0; i < 3; ++i) { CHECK(w.findMap(w.maps[i].name) == i); }
	// Each keeps its own exploration in a save
	Markers m;
	revealMap(w, 1);
	std::string warning;
	World w2 = worldOf(files, "w.world");
	CHECK(loadState(w2, m, saveState(w, m), warning) && warning.empty() && !w2.states[0].discovered && w2.states[1].discovered);
}

// What a save stores of the marker rules: only the game's changes, removed rules too
static void testSavedRules() {
	World w = loadTestWorld();
	std::string warning;
	const auto window = [] {   // as the Markers window sets them up
		Markers m;
		m.setRule(MarkerRule::Class, "chest", "Chest");
		m.setRule(MarkerRule::Name, "door", "Door");
		return m;
	};
	const auto rulesOf = [](const Markers& k) {   // their order does not matter
		std::set<std::string> out;
		for (const MarkerRule& r : k.rules) { out.insert(std::to_string(r.matchBy) + " " + r.value + " " + r.marker); }
		return out;
	};
	Markers m = window();
	CHECK(saveState(w, m) == "TMM3");
	m.changeRule(MarkerRule::Class, "chest", "");
	CHECK(saveState(w, m) == "TMM3;T,0,chest,");
	m.changeRule(MarkerRule::Name, "boss", "Boss");
	m.changeRule(MarkerRule::Name, "Boss", "Boss 2");   // replaces it
	m.changeRule(MarkerRule::Name, "door", "");
	m.changeRule(MarkerRule::Name, "door", "Gate");     // removed and added again
	const std::set<std::string> wanted = { "1 boss Boss 2", "1 door Gate" };
	Markers m2 = window();
	CHECK(loadState(w, m2, saveState(w, m), warning) && rulesOf(m2) == rulesOf(m) && rulesOf(m) == wanted);
	CHECK(saveState(w, m2) == saveState(w, m));
	// An object that matches by name and by class shows the marker of its name, whichever rule came first
	TiledObject door;
	door.name = "Door"; door.className = "chest";
	m.changeRule(MarkerRule::Class, "chest", "Box");
	CHECK(*m.markerOf(door) == "Gate");
	m.changeRule(MarkerRule::Name, "door", "");
	CHECK(*m.markerOf(door) == "Box");
}

// Another world with fewer objects (or none that can be read): nothing kept from the old one may be used
static void testReplacedWorld() {
	World w = loadTestWorld();
	Markers m;
	View view;
	view.width = 400; view.height = 200; view.centerX = 200; view.centerY = 100;
	Renderer renderer;
	Style style;
	std::vector<DrawRect> rects;
	std::vector<MarkerToDraw> out;
	m.setRule(MarkerRule::Class, "chest", "chest");
	m.visibility["chest"] = MarkerVisibility::Always;
	revealAll(w);
	m.collect(w, view, 16, {}, out);
	renderer.build(w, style, view, rects);
	CHECK(out.size() == 1 && !rects.empty());
	std::string error;
	const auto broken = [](const std::string& path, std::string& text) { text = "{\"maps\":[{\"fileName\":\"x.tmx\",\"width\":80,\"height\":80}]}"; return path == "x.world"; };
	CHECK(w.load("x.world", broken, error) && w.maps.size() == 1);
	m.collect(w, view, 16, {}, out);
	renderer.build(w, style, view, rects);
	CHECK(out.empty() && rects.empty() && !w.maps[0].loadError.empty());
	CHECK(!w.load("nothing.world", broken, error));
	m.collect(w, view, 16, {}, out);
	renderer.build(w, style, view, rects);
	CHECK(out.empty() && rects.empty());
	// Maps that are read again (other Tiled names) keep their markers
	World w2 = loadTestWorld();
	w2.ensureAllLoaded();
	m.collect(w2, view, 16, {}, out);
	CHECK(out.size() == 1);
	w2.forgetMaps();
	m.collect(w2, view, 16, {}, out);
	CHECK(out.size() == 1);
	for (int i = 0; i < 5; ++i) { w2.readNextMap(); m.collect(w2, view, 16, {}, out); CHECK(out.size() == 1); }
	CHECK(w2.maps[4].loaded);
}

static void testRenderer() {
	World w = loadTestWorld();
	Renderer renderer;
	Style style;
	View view;
	view.width = 200; view.height = 100;
	view.zoom = 1; view.centerX = 100; view.centerY = 50;   // world (0,0) is at minimap (0,0)
	std::vector<DrawRect> rects;
	renderer.build(w, style, view, rects);
	CHECK(rects.empty());   // nothing discovered

	// Plain blocks of 80 x 40 pixels: all of a visited -> one fill rectangle and four outlines around the map
	style.showWalls = false;
	style.blockTiles = 0;
	style.blockW = 80; style.blockH = 40;
	revealArea(w, WorldRect{ 0, 0, 160, 80 });
	renderer.build(w, style, view, rects);
	CHECK(rects.size() == 5);
	const Colors def = style.everywhere;
	CHECK(rects[0].x == 0 && rects[0].y == 0 && rects[0].w == 160 && rects[0].h == 80 && (int32_t)rects[0].color == def.fill);
	CHECK(colorAt(rects, 0, 40, def.outline) && colorAt(rects, 80, 40, def.fill) && colorAt(rects, 159, 79, def.outline));
	CHECK(!top(rects, 160, 40));
	style.fillOpacity = 40;
	style.outlineOpacity = 60;
	renderer.build(w, style, view, rects);
	CHECK(colorAt(rects, 80, 40, def.fill, 40) && colorAt(rects, 0, 40, def.outline, 60));
	style.fillOpacity = style.outlineOpacity = 100;

	// b known by action: its own fill colour (map property) at the known opacity
	revealMap(w, 1);
	renderer.build(w, style, view, rects);
	for (const DrawRect& r : rects) { CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= 200 && r.y + r.h <= 100); }   // clipped to the minimap
	CHECK(colorAt(rects, 180, 40, 0x112233, 50));
	style.sections["castle"] = { 0x000003, 0x000004 };
	renderer.build(w, style, view, rects);
	CHECK(colorAt(rects, 80, 40, 0x000003));            // section colours
	CHECK(colorAt(rects, 180, 40, 0x112233, 50));       // the map property still wins for the fill...
	CHECK(colorAt(rects, 170, 0, 0x000004, 50));   // ...the outline comes from the section
	style.maps["b"] = { 0x000005, -1 };                 // set by the game for the map: wins over everything
	renderer.build(w, style, view, rects);
	CHECK(colorAt(rects, 180, 40, 0x000005, 50) && colorAt(rects, 161, 1, 0x000005, 50));
	style.knownOpacity = 100;
	renderer.build(w, style, view, rects);
	CHECK(colorAt(rects, 180, 40, 0x000005));
	style.sections.clear(); style.maps.clear();

	// No fill: outlines only
	style.everywhere.fill = -1;
	renderer.build(w, style, view, rects);
	CHECK(!top(rects, 80, 40) && colorAt(rects, 0, 40, def.outline));
	style.outlineWidth = 0;
	renderer.build(w, style, view, rects);
	CHECK(!top(rects, 0, 40));

	// Walls shown, full detail: open tiles filled, walls not, outline where open meets wall
	style = Style();
	style.outlineWidth = 2;
	renderer.build(w, style, view, rects);
	CHECK(!top(rects, 4, 4));                                  // wall tile (0,0)
	CHECK(colorAt(rects, 9, 12, def.outline));                 // open tile (1,1): 2 px outline inside it, along the wall to its left
	CHECK(colorAt(rects, 12, 9, def.outline));                 // ...and along the wall above
	CHECK(colorAt(rects, 10, 12, def.fill));
	CHECK(colorAt(rects, 44, 44, def.fill));                   // open, away from walls
	CHECK(!top(rects, 84, 44));                                // the closed door is a wall
	w.setObjectSolid(0, 5, false);
	renderer.build(w, style, view, rects);
	CHECK(colorAt(rects, 84, 44, def.fill));                   // open door: drawn as open space

	// Coarser blocks: 2 x 2 tiles
	style.blockTiles = 2;
	renderer.build(w, style, view, rects);
	CHECK(colorAt(rects, 44, 44, def.fill));

	// Zoom and fit
	View v2;
	v2.width = 100; v2.height = 100;
	v2.fit(0, 0, 400, 200);
	CHECK(v2.zoom == 0.25 && v2.centerX == 200 && v2.centerY == 100);
	CHECK(v2.toScreenX(0) == 0 && v2.toScreenY(0) == 25 && v2.toWorldX(100) == 400);
	double x, y, bw, bh;
	CHECK(w.bounds(x, y, bw, bh) && x == -80 && bw == 320 && y == 0 && bh == 120);
}

// The "Tiled layers" map background: one colour per tile (see tiles_world in gen_data.py)
static void testTileColors() {
	World w;
	w.names = kNames;
	std::string err;
	CHECK(w.load("data/tiles/tiles.world", readFile, err));
	CHECK(w.ensurePicture(0));
	const Map& t1 = w.maps[0];
	const auto px = [](const Map& r, int x, int y) { return r.picture.at((size_t)y * r.cols + x); };
	CHECK(t1.picture.size() == 8);
	CHECK(px(t1, 0, 0) == 0xFFFF0000u);   // red
	CHECK(px(t1, 1, 0) == 0x8000FF00u);   // green on half the tile: half see-through
	CHECK(px(t1, 2, 0) == 0xFF0000FFu);   // blue (margin and spacing skipped)
	CHECK(px(t1, 3, 0) == 0);             // a transparent tile
	CHECK(px(t1, 0, 1) == 0xFF000000u);   // a collection of images: an 8 x 4 picture covers two cells, black...
	CHECK(px(t1, 1, 1) == 0xFFFFFFFFu);   // ...and white
	CHECK(px(t1, 2, 1) == 0xFFFF0000u);   // flipped red is still red
	CHECK(px(t1, 3, 1) == 0x80FF0000u);   // red in a group at opacity 0.5
	// The hidden layer is left out unless named; layer names ignore letter case
	w.names.backgroundLayers = "hidden";
	w.forgetPictures();
	CHECK(w.ensurePicture(0) && px(w.maps[0], 0, 0) == 0xFF0000FFu && px(w.maps[0], 1, 0) == 0 && px(w.maps[0], 3, 1) == 0);
	w.names.backgroundLayers = "Top, Ground";   // drawn in the map's order, not the list's
	w.forgetPictures();
	CHECK(w.ensurePicture(0) && px(w.maps[0], 3, 1) == 0x80FF0000u && px(w.maps[0], 0, 0) == 0xFFFF0000u);
	w.names.backgroundLayers = "Nope";
	w.forgetPictures();
	CHECK(!w.ensurePicture(0) && w.maps[0].pictureError.find("Nope") != std::string::npos && w.maps[0].picture.empty());
	w.names.backgroundLayers.clear();
	w.forgetPictures();
	// JSON map and tileset
	CHECK(w.ensurePicture(1));
	CHECK(px(w.maps[1], 0, 0) == 0xFF0000FFu && px(w.maps[1], 1, 0) == 0xFFFFFFFFu);   // ext.tsj tile 4: animated, first frame white
	w.names.backgroundLayers = "top";   // the hidden image layer, repeated across
	w.forgetPictures();
	CHECK(w.ensurePicture(1) && px(w.maps[1], 0, 0) == 0xFF00FF00u && px(w.maps[1], 1, 0) == 0xFF00FF00u);
	w.names.backgroundLayers.clear();
	w.forgetPictures();
	// Image layers, and tiles bigger than a cell, animated, flipped and grid-sized
	CHECK(w.ensurePicture(3));
	const Map& t4 = w.maps[3];
	const uint32_t K = 0xFF000000u, Wt = 0xFFFFFFFFu, Gr = 0xFF00FF00u, Bl = 0xFF0000FFu;
	const uint32_t want[3][6] = {
		{ 0x80FF0000u, 0, 0, 0, Wt, Bl },     // half a cell of red (Overlay); animated: first frame; grid-sized: one cell
		{ Gr, Bl, Bl, Gr, Gr, Gr },           // Sky repeated across the row, under the big blue tile
		{ Wt, Bl, Bl, 0, Wt, K },             // the big tile from its bottom-left cell; a two-cell picture flipped left-right
	};
	for (int y = 0; y < 3; ++y) {
		for (int x = 0; x < 6; ++x) {
			if (px(t4, x, y) != want[y][x]) { std::printf("  t4 (%d,%d): %08X, expected %08X\n", x, y, px(t4, x, y), want[y][x]); }
			CHECK(px(t4, x, y) == want[y][x]);
		}
	}
	w.names.backgroundLayers = "Things";   // without the image layers
	w.forgetPictures();
	CHECK(w.ensurePicture(3) && px(w.maps[3], 0, 0) == 0 && px(w.maps[3], 0, 1) == 0 && px(w.maps[3], 4, 0) == Wt);
	w.names.backgroundLayers.clear();
	w.forgetPictures();
	// A missing image: an error naming it, no picture
	CHECK(!w.ensurePicture(2) && w.maps[2].pictureError.find("missing.png") != std::string::npos);
	CHECK(w.maps[2].loaded);   // the map itself is fine

	// Renderer: fills of t1 point at its picture; t3, whose picture failed, has its fill colour
	Renderer renderer;
	Style style;
	style.tileBackground = true;
	View view;
	view.width = 40; view.height = 20;
	view.zoom = 2; view.centerX = 10; view.centerY = 5;   // world (0,0) at minimap (0,0), 8 minimap pixels per tile
	revealArea(w, WorldRect{ 0, 0, 20, 12 });
	std::vector<DrawRect> rects;
	renderer.build(w, style, view, rects);
	const DrawRect* r = top(rects, 28, 12);   // tile (3,1)
	CHECK(r && r->map == 0 && tileColorAt(w.maps[0], view, 28, 12) == 0x80FF0000u);
	r = top(rects, 34, 2);
	CHECK(r && r->map < 0 && (int32_t)r->color == style.everywhere.fill);
	// Walls are filled too, with their tiles; with the fill colour they are left out
	w.names.collisionLayers = "Ground";
	w.forgetMaps();
	renderer.build(w, style, view, rects);
	r = top(rects, 4, 4);   // tile (0,0): now a wall
	CHECK(r && r->map == 0 && tileColorAt(w.maps[0], view, 4, 4) == 0xFFFF0000u);
	// ...but the fill colour stays inside: no fill rectangle on the wall, one on the open tile (1,1)
	bool fillOnWall = false, fillOnOpen = false;
	for (const DrawRect& d : rects) {
		if (d.map >= 0 || d.color != (uint32_t)style.everywhere.fill) { continue; }
		fillOnWall |= d.x <= 4 && d.y <= 4 && d.x + d.w > 4 && d.y + d.h > 4;
		fillOnOpen |= d.x <= 12 && d.y <= 12 && d.x + d.w > 12 && d.y + d.h > 12;
	}
	CHECK(!fillOnWall && fillOnOpen);
	style.tileBackground = false;
	renderer.build(w, style, view, rects);
	r = top(rects, 4, 4);
	CHECK(!r || r->map < 0);
	CHECK(!top(rects, 4, 12) || top(rects, 4, 12)->color != (uint32_t)style.everywhere.fill);   // tile (0,1), a wall: not filled
}

// TileGrid (2 bits a tile) and TilePicture (256 colours, 1 byte a tile)
static void testCompactStorage() {
	TileGrid g;
	g.assign(7, 2);
	CHECK(g.size() == 7 && g.bytes().size() == 2 && g.bytes()[1] == 0x2A && g.any());   // the last byte's unused bits stay 0
	g.set(3, 1);
	g.set(6, 0);
	CHECK(g.get(3) == 1 && g.get(2) == 2 && g.get(4) == 2 && g.get(6) == 0);
	g.keepBits(1);
	CHECK(g.get(3) == 1 && g.get(2) == 0 && g.get(0) == 0);
	g.raiseAll(1);
	CHECK(g.get(0) == 1 && g.get(6) == 1 && g.bytes()[1] == 0x15);
	g.assign(5, 0);
	CHECK(!g.any() && !g.setBytes({ 1, 2, 3 }, 5) && g.setBytes({ 0, 0xFF }, 5) && g.get(4) == 3 && g.bytes()[1] == 3);

	// Up to 256 colours: exact
	std::vector<uint32_t> few;
	for (uint32_t i = 0; i < 1000; ++i) { few.push_back(0xFF000000u | (i % 200) * 0x010203u); }
	TilePicture p;
	p.set(few, true);
	bool same = true;
	for (size_t i = 0; i < few.size(); ++i) { same &= p.at(i) == few[i]; }
	CHECK(same && p.paletteSize() == 200 && p.memory() < 2000);
	// More colours: 256 left, each close to the colours it stands for; not compressed: exact
	std::vector<uint32_t> many;
	for (uint32_t i = 0; i < 70000; ++i) { many.push_back(0xFF000000u | (i * 2654435761u >> 8)); }
	p.set(many, true);
	int worst = 0;
	for (size_t i = 0; i < many.size(); ++i) {
		for (int ch = 0; ch < 32; ch += 8) { worst = std::max(worst, std::abs((int)((p.at(i) >> ch) & 255) - (int)((many[i] >> ch) & 255))); }
	}
	CHECK(p.paletteSize() <= 256 && p.paletteSize() > 16 && worst < 64 && p.memory() < many.size() + 2000);
	p.set(many, false);
	same = true;
	for (size_t i = 0; i < many.size(); ++i) { same &= p.at(i) == many[i]; }
	CHECK(same && p.paletteSize() == 0);
	p.clear();
	CHECK(p.empty() && p.memory() == 0);
}

// The minimap picture kept between frames, scrolled and painted only where something changed (ScrollCanvas), must be exactly
// the picture painted from scratch, after every frame: random moves by whole and part pixels, zooms (coarser detail when
// zoomed out), sizes, sight and "as visited" reveals, doors, reveal actions, maps read again, and look changes.
// (data/maze: see gen_data.py)
static void testScrollCanvas(unsigned firstSeed, int frames) {
	World world;
	world.names = kNames;
	std::string err;
	CHECK(world.load("data/maze/maze.world", readFile, err));
	Renderer renderer;
	Style style;
	style.showWalls = firstSeed % 3 != 2;        // each seed starts with another look: walls, plain blocks, screen-sized blocks
	style.blockTiles = firstSeed % 3 == 0 ? 0 : 1;
	style.blockW = 100; style.blockH = 70;
	style.outlineWidth = 1 + (int)firstSeed % 3;
	View view;
	view.width = 160; view.height = 100; view.zoom = 0.5; view.centerX = 120; view.centerY = 80;
	uint32_t background = 0x101010;
	int backgroundOpacity = 60;
	ScrollCanvas canvas;
	std::vector<DrawRect> rects, freshRects;
	unsigned seed = firstSeed;
	const auto random = [&](int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (unsigned)n); };
	// Some zooms make positions that land a hair below a whole pixel (0.1 x 8 x 7 = 5.6000000000000005, 1/3 x 9...)
	const double zooms[] = { 0.013, 0.04, 0.09, 0.1, 0.2, 1 / 3.0, 0.37, 0.5, 0.7, 1, 1.6, 3 };
	double px = 40, py = 80;   // the player, world pixels
	int painted = 0, partly = 0, mismatches = 0;
	for (int frame = 0; frame < frames && mismatches == 0; ++frame) {
		const int what = random(24);
		const Style before = style;
		const char* did = "";
		if (what < 9) {
			view.centerX += (random(61) - 30) / 4.0 / view.zoom;
			view.centerY += (random(61) - 30) / 4.0 / view.zoom;
			did = "pan";
		} else if (what == 9) {
			view.zoom = zooms[random(12)] * (random(2) ? 1 : 1 + random(3) / 7.0);
			did = "zoom";
		} else if (what == 10) {
			view.centerX = random(900) - 100; view.centerY = random(500) - 100;
			did = "jump";
		} else if (what == 11) {
			view.width = 1 + random(250); view.height = 1 + random(150);
			did = "size";
		} else if (what < 16) {
			px = std::clamp(px + random(41) - 20, -20.0, 780.0);
			py = std::clamp(py + random(41) - 20, -20.0, 340.0);
			const WorldRect seen{ px - 60, py - 40, 120, 80 };
			random(3) ? revealBySight(world, px, py, seen) : revealArea(world, seen);
			did = "walk";
		} else if (what == 16) {
			world.setObjectSolid(random(6), random(2) ? 4 : 1 + random(4), random(2) == 0);   // door 4 is off the tile grid
			did = "door";
		} else if (what == 17) {
			const int r = random(10);
			r < 6 ? revealMap(world, r) : r < 9 ? revealSection(world, "") : resetReveal(world);
			did = "reveal";
		} else if (what == 18) {
			const int r = random(4);
			if (r == 0) { world.names.backgroundLayers = random(2) ? "Ground" : ""; world.forgetPictures(); }
			if (r == 1) { world.forgetMaps(); }
			if (r == 2) { world.compressPictures = random(2) == 0; world.forgetPictures(); }
			if (r == 3) { world.names.collisionLayers = random(2) ? "Collision" : "Ground"; world.forgetMaps(); }
			did = "maps";
		} else if (what == 19) {
			const int r = random(7);
			if (r == 0) { style.tileBackground = !style.tileBackground; }
			if (r == 1) { style.showWalls = !style.showWalls; }
			if (r == 2) { style.outlineWidth = random(5); }
			if (r == 3) { style.fillOpacity = random(101); style.outlineOpacity = random(101); }
			if (r == 4) { style.knownOpacity = random(101); }
			if (r == 5) { style.blockTiles = random(3) ? 1 : 0; style.blockW = 40 + random(200); style.blockH = 30 + random(150); }
			if (r == 6) { style.maps["m" + std::to_string(random(6))] = Colors{ (int32_t)(random(0x1000000)), -1 }; }
			did = "style";
		} else if (what == 20 && random(4) == 0) {   // more changes than the world keeps between two frames
			const unsigned long long start = world.changes;
			resetReveal(world);
			while (world.changes - start < 300) { revealArea(world, WorldRect{ (double)random(780), (double)random(340), 12, 12 }); }
			did = "many changes";
		} else if (what == 20) {
			background = (uint32_t)random(0x1000000); backgroundOpacity = random(101);
			canvas.repaintAll();   // the extension's "look" holds the background
			did = "background";
		} else {
			did = "still";
		}
		world.wantPictures = style.tileBackground;
		if (!(style == before)) { canvas.repaintAll(); }

		canvas.update(view, world, renderer, style);
		if (canvas.painting()) {
			renderer.build(world, style, view, rects);
			canvas.addChanges(view, world, renderer, style);
			const bool all = canvas.areas().size() == 1 && canvas.areas()[0].size() == (long long)view.width * view.height;
			++painted;
			partly += !all;
		}
		canvas.paint(world, view, rects, background, backgroundOpacity);

		Renderer freshRenderer;
		ScrollCanvas fresh;
		fresh.update(view, world, freshRenderer, style);
		freshRenderer.build(world, style, view, freshRects);
		fresh.paint(world, view, freshRects, background, backgroundOpacity);
		// The running totals against a new count
		for (int i = 0; i < (int)world.maps.size(); ++i) {
			const MapTotals kept = world.totals(i);
			world.states[i].totals.valid = false;
			const MapTotals& counted = world.totals(i);
			if (kept.walkable != counted.walkable || kept.visited != counted.visited || kept.anyDiscovered != counted.anyDiscovered || kept.tx0 != counted.tx0
			    || kept.ty0 != counted.ty0 || kept.tx1 != counted.tx1 || kept.ty1 != counted.ty1) {
				++mismatches;
				std::printf("  seed %u, frame %d (%s): the totals of map %d are wrong\n", firstSeed, frame, did, i);
			}
		}
		if (canvas.pixels != fresh.pixels) {
			++mismatches;
			size_t i = 0;
			while (canvas.pixels[i] == fresh.pixels[i]) { ++i; }
			std::printf("  seed %u, frame %d (%s, zoom %g, %dx%d): pixel (%d,%d) is %08X, painted from scratch %08X\n", firstSeed, frame, did, view.zoom,
				view.width, view.height, (int)(i % view.width), (int)(i / view.width), canvas.pixels[i], fresh.pixels[i]);
		}
	}
	CHECK(mismatches == 0);
	CHECK(painted < frames * 19 / 20 && partly > frames / 4);   // still frames paint nothing; most frames paint only a part
}

int main() {
	testCompactStorage();
	testLoading();
	testSolidObjects();
	testSight();
	testAsVisitedAndActions();
	testMarkers();
	testSaveLoad();
	testUnsupportedMaps();
	testRotatedObjects();
	testSameFileNames();
	testSavedRules();
	testReplacedWorld();
	testRenderer();
	testTileColors();
	// MINIMAP_LONG_TESTS=1 tests/run.sh: 30 runs of 40000 frames instead of 6 of 10000
	const bool longTests = std::getenv("MINIMAP_LONG_TESTS") != nullptr;
	for (unsigned seed = 1; seed <= (longTests ? 30u : 6u); ++seed) { testScrollCanvas(seed, longTests ? 40000 : 10000); }
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
