// Runs the real extension code (extension/*.cpp) against the DarkEdif mock. Run with tests/run_ext.sh.
#include "Common.hpp"

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include "../third_party/json/json.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

using json = nlohmann::json;

static json loadJson() {
	std::ifstream f("../extension/DarkExt.json");
	std::stringstream ss;
	ss << f.rdbuf();
	return json::parse(ss.str());
}

static char typeChar(const std::string& t) { return t == "Integer" ? 'i' : t == "Float" ? 'f' : t == "Text" ? 's' : t == "Object" ? 'o' : '?'; }

// Every linked C++ function must match its JSON entry, every JSON entry must be linked, and every ID must be in a menu once.
static void testJsonMatchesCpp() {
	EDITDATA ed{ { 100, 50 }, {} };
	RunObject obj;
	{ Extension ext(&obj, &ed, nullptr); }
	const json doc = loadJson();
	CHECK(doc["Identifier"].get<std::string>().size() == 4);
	const json& u = doc["UK English"];
	const struct { char kind; const char* list; const char* menu; } kinds[] = { { 'A', "Actions", "ActionMenu" }, { 'C', "Conditions", "ConditionMenu" }, { 'E', "Expressions", "ExpressionMenu" } };
	for (const auto& k : kinds) {
		const json& list = u[k.list];
		std::set<int> linked;
		for (const Linked& l : linkedList()) {
			if (l.kind != k.kind) { continue; }
			linked.insert(l.id);
			if (l.id < 0 || l.id >= (int)list.size()) { CHECK(!"linked id not in the JSON"); continue; }
			const json& e = list[l.id];
			std::string want = k.kind == 'A' ? "v:" : k.kind == 'C' ? "b:" : std::string(1, typeChar(e["Returns"].get<std::string>())) + ":";
			if (e.contains("Parameters")) { for (const auto& p : e["Parameters"]) { want += typeChar(p[0].get<std::string>()); } }
			if (l.sig != want) { std::printf("  %c%d %s: C++ %s, JSON %s\n", k.kind, l.id, e["Title"].get<std::string>().c_str(), l.sig.c_str(), want.c_str()); }
			CHECK(l.sig == want);
			// Action titles may only use parameters that exist
			const std::string title = e["Title"].get<std::string>();
			const size_t count = e.contains("Parameters") ? e["Parameters"].size() : 0;
			for (size_t i = 0; i < 10; ++i) { if (title.find("%" + std::to_string(i)) != std::string::npos) { CHECK(i < count); } }
		}
		CHECK(linked.size() == list.size());
		std::map<int, int> inMenu;
		std::function<void(const json&)> walk = [&](const json& m) {
			for (const auto& item : m) {
				if (item.is_array() && !item.empty() && item[0].is_number()) { ++inMenu[item[0].get<int>()]; }
				else if (item.is_array() && !item.empty() && item[0].is_string()) { walk(item); }
			}
		};
		walk(u[k.menu]);
		for (size_t i = 0; i < list.size(); ++i) { CHECK(inMenu[(int)i] == 1); }
	}
}

static DarkEdif::Surface& clearFrame() {
	DarkEdif::Surface& f = DarkEdif::Surface::CreateFromMainWindow(nullptr);
	std::fill(f.px.begin(), f.px.end(), 0u);
	return f;
}
static std::uint32_t at(int x, int y) { return DarkEdif::Surface::CreateFromMainWindow(nullptr).px[(size_t)y * 320 + x]; }
static std::uint32_t fusion(std::uint32_t rgb) { return DarkEdif::ColorRGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }

static void testRunning() {
	EDITDATA ed{ { 200, 100 }, {} };
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Reveal mode"] = "Sight";
	ed.Props.values["Map shape"] = "Collision shape";
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	CHECK(obj.ho.width == 200 && obj.ho.height == 100);   // manual display objects need a size
	CHECK(ext.explorer.mode == minimap::RevealMode::Sight && ext.style.shape == minimap::Style::Shape::Collision && ext.coordMode == 0);

	// Before the first Handle(): no world, red status square at the object's corner
	clearFrame();
	ext.Display();
	CHECK(at(10, 20) == fusion(0xFF0000) && at(25, 35) == fusion(0xFF0000) && at(26, 20) == 0);
	// Scrolled window: Fusion moves the object along with it (also on a HUD layer), so it stays at the same place on screen
	mockRunHeader().winX = 100; mockRunHeader().winY = 50;
	obj.ho.x = 110; obj.ho.y = 70;
	clearFrame();
	ext.Display();
	CHECK(at(10, 20) == fusion(0xFF0000) && at(9, 20) == 0);
	mockRunHeader().winX = 0; mockRunHeader().winY = 0;
	obj.ho.x = 10; obj.ho.y = 20;

	ext.Handle();
	CHECK(ext.IsWorldLoaded() && ext.RoomCount() == 5);
	CHECK(std::string(ext.RoomName(1)) == "b" && std::string(ext.RoomName(9)).empty());
	// Fit: the world is 320 x 120 from (-80,0) (secret room d is not known to be secret yet: its map was not read); the map
	// area is 200 x 100, so the zoom is 200/320 and the world is centred vertically
	CHECK(std::abs(ext.Zoom() - 0.625f) < 1e-4f);
	CHECK(ext.MapXFromWorld(-80) == 10 && ext.MapXFromWorld(240) == 210 && ext.MapYFromWorld(0) == 20 + 12);
	CHECK(std::abs(ext.WorldXFromMap(ext.MapXFromWorld(120)) - 120) <= 2);
	CHECK(ext.MapXFromRoom(_T("b"), 0) == ext.MapXFromWorld(160));
	CHECK(std::string(ext.RoomAtMap(ext.MapXFromWorld(170), ext.MapYFromWorld(10))) == "b");
	CHECK(std::string(ext.RoomAtWorld(-10, 10)) == "d" && std::string(ext.RoomAtMap(0, 0)).empty());

	// Nothing discovered yet: nothing drawn
	clearFrame();
	ext.Display();
	CHECK(at(60, 50) == 0);

	// The player in room a, Fusion coordinates local to the room: the Fusion window (mock: 640 x 480 at 0,0) is the visible area
	ext.SetMarkerRoomPosition(_T("player"), _T("a"), 44, 44);
	ext.Handle();
	CHECK(std::string(ext.CurrentRoom()) == "a" && ext.IsRoomVisited(_T("A")) && !ext.IsRoomVisited(_T("b")) && !ext.IsRoomVisited(_T("zz")));
	CHECK(ext.VisitedTiles() > 50 && ext.ExploredPercent() > 5 && ext.ExploredPercent() < 50);
	CHECK(ext.MarkerX(_T("Player")) == 44 && ext.MarkerY(_T("player")) == 44);

	clearFrame();
	ext.Display();
	const minimap::Colors visited = ext.style.colorsFor(ext.world.rooms[0], minimap::Visited);
	CHECK(at(ext.MapXFromWorld(44), ext.MapYFromWorld(44)) == fusion(visited.fill));
	CHECK(at(ext.MapXFromWorld(124), ext.MapYFromWorld(44)) == 0);   // behind the closed door
	int outside = 0;
	for (int y = 0; y < 240; ++y) { for (int x = 0; x < 320; ++x) { if ((x < 10 || y < 20 || x >= 210 || y >= 120) && at(x, y)) { ++outside; } } }
	CHECK(outside == 0);   // nothing drawn outside the map area

	// Opening the blocker reveals the rest of a on the next Handle()
	ext.SetBlockerOpen(_T("a"), 5, 1);
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(ext.MapXFromWorld(124), ext.MapYFromWorld(44)) == fusion(visited.fill));

	// Icons come from an Active object's current image (mock image bank: id 3 is 2x2 green, hot spot 1,1)
	DarkEdif::Surface::Bank()[3] = { 2, 2, fusion(0x00FF00), fusion(0x00FF00), fusion(0x00FF00), fusion(0x00FF00) };
	RunObject active;
	active.com.image = 3;
	active.ho.imgW = 2; active.ho.imgH = 2; active.ho.hotX = 1; active.ho.hotY = 1;
	ext.SetIconImage(_T("Player"), &active);
	CHECK(ext.iconImages.count("player") == 1 && ext.iconImages["player"].hotX == 1);
	clearFrame();
	ext.Display();
	const int px = ext.MapXFromWorld(44), py = ext.MapYFromWorld(44);
	CHECK(at(px - 1, py - 1) == fusion(0x00FF00) && at(px, py) == fusion(0x00FF00) && at(px + 1, py) != fusion(0x00FF00));

	// Kept inside the map area when it is outside
	ext.SetMarkerWorldPosition(_T("player"), 5000, 44);
	ext.SetMarkerVisibility(_T("player"), 2);
	clearFrame();
	ext.Display();
	CHECK(at(208, py - 1) == fusion(0x00FF00) && at(209, py) == fusion(0x00FF00));
	ext.SetMarkerVisibility(_T("player"), 3);
	clearFrame();
	ext.Display();
	CHECK(at(209, py) != fusion(0x00FF00));
	active.hasCom = false;
	ext.SetIconImage(_T("x"), &active);
	CHECK(ext.Error()[0] != 0 && ext.iconImages.count("x") == 0);

	// Background at 50 % over a white frame
	DarkEdif::Surface& frame = clearFrame();
	std::fill(frame.px.begin(), frame.px.end(), fusion(0xFFFFFF));
	ext.SetBackground(0x000000, 50);
	ext.Display();
	CHECK(at(209, 119) == fusion(0x7F7F7F) || at(209, 119) == fusion(0x808080));
	ext.SetBackground(0, 0);

	// Save / load
	const std::string saved = ext.State();
	CHECK(saved.rfind("TMM1;R,a,", 0) == 0 && saved.find(";B,a,5,1") != std::string::npos);
	ext.ResetMap();
	CHECK(ext.VisitedTiles() == 0 && !ext.IsRoomVisited(_T("a")));
	ext.LoadState(saved.c_str());
	CHECK(std::string(ext.State()) == saved && ext.IsRoomVisited(_T("a")));

	// Reveal actions
	CHECK(!ext.IsSectionRevealed(_T("castle")));
	ext.RevealSection(_T("castle"));
	CHECK(ext.IsSectionRevealed(_T("castle")) && ext.IsRoomKnown(_T("b")) && !ext.IsRoomVisited(_T("b")));
	CHECK(std::string(ext.RoomSection(_T("b"))) == "castle" && ext.RoomX(_T("b")) == 160 && ext.RoomWidth(_T("e")) == 80);

	// View actions
	ext.SetZoom(0.5f);
	ext.CenterOnWorld(100, 50);
	CHECK(ext.MapXFromWorld(100) == 10 + 100 && ext.ViewCenterX() == 100);
	ext.PanBy(10, 0);
	CHECK(ext.ViewCenterX() == 120);
	ext.ZoomBy(2);
	CHECK(ext.Zoom() == 1.0f);
	ext.SetMarkerWorldPosition(_T("enemy"), 30, 40);
	ext.FollowMarker(_T("Enemy"));
	ext.Handle();
	CHECK(ext.ViewCenterX() == 30 && ext.ViewCenterY() == 40);
	ext.FollowMarker(_T(""));
	ext.SetMapSize(100, 60);
	CHECK(obj.ho.width == 100 && ext.view.width == 100);

	// Errors: reported by Error$ and the "On error" trigger (from Handle)
	ext.Runtime.events.clear();
	ext.RevealRoom(_T("nowhere"));
	ext.SetPropertyName(42, _T("x"));
	ext.Handle();
	CHECK(std::count(ext.Runtime.events.begin(), ext.Runtime.events.end(), CondId::OnError) == 2);
	CHECK(std::string(ext.Error()).find("role 42") != std::string::npos);
	ext.LoadState(_T("rubbish"));
	CHECK(std::string(ext.Error()).find("not a saved") != std::string::npos);

	// Custom property names re-read the maps
	ext.SetCollisionLayers(_T("Walls"));
	CHECK(ext.world.ensureLoaded(4) && ext.world.rooms[4].isSolid(0, 0) && ext.world.ensureLoaded(0) && !ext.world.rooms[0].isSolid(0, 0));

	ext.Handle();   // fires the queued "not a saved" error
	ext.Runtime.events.clear();
	ext.LoadWorld(_T("data/missing.world"));
	ext.Handle();
	CHECK(!ext.IsWorldLoaded() && ext.Runtime.events.size() == 1 && std::string(ext.Error()).find("missing.world") != std::string::npos);
	CHECK(std::string(ext.DebugInfo()).find("rooms 0") != std::string::npos);
}

// World coordinates: the Fusion window position is a world position
static void testWorldCoordinates() {
	EDITDATA ed{ { 200, 100 }, {} };
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Reveal mode"] = "As visited";
	ed.Props.values["Fusion coordinates"] = "World";
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	ext.Handle();
	CHECK(ext.coordMode == 1 && ext.explorer.cellW == 640);   // cell size defaults to the window size
	ext.SetCellSize(80, 40);
	ext.SetMarkerWorldPosition(_T("player"), 170, 50);
	ext.Handle();   // as visited reveals the whole window (640 x 480 at 0,0): all of rooms a and b
	CHECK(std::string(ext.CurrentRoom()) == "b" && ext.IsCellVisited(_T("b"), 0, 0) && ext.IsCellVisited(_T("a"), 1, 1));
	ext.ResetMap();
	ext.SetVisibleArea(160, 40, 80, 40);
	ext.Handle();
	CHECK(ext.IsCellVisited(_T("b"), 0, 1) && !ext.IsCellVisited(_T("b"), 0, 0) && !ext.IsCellVisited(_T("a"), 1, 1));
	ext.UseFusionCamera();
	mockRunHeader().winX = 100;
	const minimap::WorldRect area = ext.VisibleArea();
	CHECK(area.x == 100 && area.w == 640);
	ext.SetVisibleArea(1, 2, 3, 4);
	CHECK(ext.VisibleArea().x == 1 && ext.VisibleArea().h == 4);
	mockRunHeader().winX = 0;
}

int main() {
	testJsonMatchesCpp();
	testRunning();
	testWorldCoordinates();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
