// Runs the real extension code (extension/*.cpp) against the DarkEdif mock. Run with tests/run_ext.sh.
#include "Common.hpp"

#include <cstdio>
#include <cstdlib>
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

// Every linked C++ function must match its JSON entry, every JSON entry must be linked, and every ID must be in a menu once
// (greyed headings borrow the id of an entry and do not count).
static void testJsonMatchesCpp() {
	EDITDATA ed{ { 100, 50 }, {} };
	ed.Props.sets["Markers"].resize(1);   // a set always has an entry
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
			// Titles may only use parameters that exist
			const std::string title = e["Title"].get<std::string>();
			const size_t count = e.contains("Parameters") ? e["Parameters"].size() : 0;
			for (size_t i = 0; i < 10; ++i) { if (title.find("%" + std::to_string(i)) != std::string::npos) { CHECK(i < count); } }
		}
		CHECK(linked.size() == list.size());
		std::map<int, int> inMenu;
		int headings = 0;
		std::function<void(const json&, bool)> walk = [&](const json& m, bool isSub) {
			for (const auto& item : m) {
				if (isSub && &item == &m[0]) { continue; }   // the submenu's name
				if (item.is_array() && item.size() >= 2 && item[0].is_number()) {
					CHECK(item[0].get<int>() >= 0 && item[0].get<int>() < (int)list.size() && item[1].is_string());
					if (item.size() == 3 && item[2] == true) { ++headings; } else { ++inMenu[item[0].get<int>()]; }
				}
				else if (item.is_array() && !item.empty() && item[0].is_string()) { walk(item, true); }
				else { CHECK(item == "Separator"); }
			}
		};
		walk(u[k.menu], false);
		for (size_t i = 0; i < list.size(); ++i) { CHECK(inMenu[(int)i] == 1); }
		if (k.kind == 'A') { CHECK(headings == 5); }
	}
	// Property sets, checked the way DarkEdif checks them when Fusion loads the extension
	const json& props = u["Properties"];
	const auto indexOf = [&](const json& title) { for (size_t i = 0; i < props.size(); ++i) { if (props[i].value("Title", "") == title.get<std::string>()) { return (int)i; } } return -1; };
	std::set<int> setLists;
	CHECK(u["PropertySets"].size() == 1);
	for (const auto& s : u["PropertySets"]) {
		const int add = indexOf(s["AddButton"]), del = indexOf(s["DeleteButton"]), list = indexOf(s["EntryList"]), name = indexOf(s["EntryName"]);
		const int start = indexOf(s["StartItem"]), end = indexOf(s["EndItem"]);
		CHECK(add >= 0 && del >= 0 && list >= 0 && name >= 0 && start >= 0 && end >= start && !s["SetName"].get<std::string>().empty());
		if (add < 0 || del < 0 || list < 0 || name < 0 || start < 0 || end < 0) { continue; }
		const auto inside = [&](int i) { return i >= start && i <= end; };
		CHECK(!inside(add) && !inside(del) && !inside(list) && inside(name) && add != del);
		CHECK(props[add]["Type"] == "Edit button" && props[del]["Type"] == "Edit button" && props[list]["Type"] == "Combo Box" && props[name]["Type"] == "Editbox String");
		CHECK(!props[list].contains("Items") && !props[list].contains("DefaultState"));
		for (int i = start; i <= end; ++i) { CHECK(props[i]["Type"] != "Group" && props[i]["Type"] != "Folder" && props[i]["Type"] != "FolderEnd"); }
		setLists.insert(list);
	}
	int openFolders = 0;
	std::set<std::string> titles;
	for (size_t i = 0; i < props.size(); ++i) {
		const json& p = props[i];
		const std::string t = p["Type"];
		CHECK(t == "Group" || t == "Editbox String" || t == "Combo Box" || t == "Checkbox" || t == "Editbox Number" || t == "Color" || t == "Edit button" || t == "Image List" || t == "Folder" || t == "FolderEnd");
		if (t == "FolderEnd") { CHECK(--openFolders >= 0); continue; }
		CHECK(p.contains("Title") && titles.insert(p["Title"].get<std::string>()).second);   // titles are unique
		if (t == "Folder") { ++openFolders; continue; }
		if (t == "Image List") { CHECK(!p.contains("DefaultState") && p["NumImages"].get<int>() > 0); }
		else if (t != "Group" && !setLists.count((int)i)) { CHECK(p.contains("DefaultState")); }
		if (t == "Combo Box" && !setLists.count((int)i)) { CHECK(std::find(p["Items"].begin(), p["Items"].end(), p["DefaultState"]) != p["Items"].end()); }
	}
	CHECK(openFolders == 0);
	for (size_t i = 0; i < props.size(); ++i) { CHECK(props[i].value("Title", "") == PropId::Titles[i]); }
}

// Properties as Fusion gives them for a new object: the defaults of DarkExt.json. A property set has one entry.
static EDITDATA newObject(int w, int h) {
	EDITDATA ed{ { w, h }, {} };
	const json doc = loadJson();
	const json& props = doc["UK English"]["Properties"];
	std::map<std::string, std::string> inSet;   // title -> set name
	for (const auto& s : doc["UK English"]["PropertySets"]) {
		bool on = false;
		for (const auto& p : props) {
			const std::string title = p.value("Title", "");
			on = on || title == s["StartItem"].get<std::string>();
			if (on) { inSet[title] = s["SetName"].get<std::string>(); }
			if (title == s["EndItem"].get<std::string>()) { break; }
		}
		ed.Props.sets[s["SetName"].get<std::string>()].resize(1);
	}
	for (const auto& p : props) {
		if (!p.contains("DefaultState")) { continue; }
		const json& d = p["DefaultState"];
		const std::string title = p["Title"].get<std::string>();
		const std::string v = d.is_boolean() ? (d.get<bool>() ? "1" : "0") : d.is_string() ? d.get<std::string>() : std::to_string(d.get<long long>());
		if (inSet.count(title)) { ed.Props.sets[inSet[title]][0][title] = v; } else { ed.Props.values[title] = v; }
	}
	return ed;
}

// A Markers entry of the Properties panel
static std::map<std::string, std::string> markerEntry(const std::string& name, int imageId, const std::string& visibility, const std::string& show = "No", const std::string& value = "") {
	return { { "Marker name", name }, { "Marker picture", std::to_string(imageId) }, { "Marker visibility", visibility }, { "Show Tiled objects", show }, { "Tiled class or name", value } };
}

// A new application: no world shared from an earlier frame, no objects
static void newApp(const std::string& frameName) {
	Edif::Runtime::Globals().clear();
	Edif::Runtime::Objects().clear();
	mockRunHeader() = RunHeader();
	mockRunHeader().app.frame.name = frameName;
}

static DarkEdif::Surface& clearFrame(std::uint32_t c = 0) {
	DarkEdif::Surface& f = DarkEdif::Surface::CreateFromMainWindow(nullptr);
	std::fill(f.px.begin(), f.px.end(), c);
	return f;
}
static std::uint32_t at(int x, int y) { return DarkEdif::Surface::CreateFromMainWindow(nullptr).px[(size_t)y * 320 + x]; }
static std::uint32_t fusion(std::uint32_t rgb) { return DarkEdif::ColorRGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }
static int bgr(std::uint32_t rgb) { return (int)(((rgb & 0xFF) << 16) | (rgb & 0xFF00) | (rgb >> 16)); }   // like Fusion's RGB()
static int countErrors(Extension& ext) { return (int)std::count(ext.Runtime.events.begin(), ext.Runtime.events.end(), CondId::OnError); }

// An Active object whose current image is a 2x2 square of one colour (mock image bank), hot spot in its middle
static void makeImage(RunObject& o, std::uint16_t id, std::uint32_t rgb) {
	DarkEdif::Surface::Bank()[id] = { 2, 2, fusion(rgb), fusion(rgb), fusion(rgb), fusion(rgb) };
	o.com.image = id;
	o.ho.imgW = 2; o.ho.imgH = 2; o.ho.hotX = 1; o.ho.hotY = 1;
}

static void testNoWorld() {
	newApp("a");
	EDITDATA ed = newObject(200, 100);
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	CHECK(obj.ho.width == 200 && obj.ho.height == 100);   // manual display objects need a size
	CHECK(ext.style.showWalls && ext.style.knownOpacity == 50 && ext.style.everywhere.fill == 0x4070B0 && ext.blockTiles == 1);   // property defaults
	// No world: red status square at the object's corner
	clearFrame();
	ext.Display();
	CHECK(at(10, 20) == fusion(0xFF0000) && at(25, 35) == fusion(0xFF0000) && at(26, 20) == 0);
	// Scrolled window: Fusion moves the object along with it (also on a HUD layer), so it stays at the same place on screen
	mockRunHeader().winX = 100; mockRunHeader().winY = 50;
	obj.ho.x = 110; obj.ho.y = 70;
	clearFrame();
	ext.Display();
	CHECK(at(10, 20) == fusion(0xFF0000) && at(9, 20) == 0);
	// Actions that need a map
	ext.RevealMap(_T("a"));
	ext.Handle();
	CHECK(countErrors(ext) == 1 && std::string(ext.Error()).find("no world") != std::string::npos);
	CHECK(std::string(ext.CurrentMap()).empty() && ext.ExploredPercent() == 0 && !ext.IsMapVisited(_T("a")));
}

// One frame per map: the frame "a" shows map a; positions are inside it
static void testFrameMap() {
	newApp("A");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Reveal mode"] = "Sight";
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	CHECK(ext.explorer.mode == minimap::RevealMode::Sight && ext.world().rooms.size() == 5);
	CHECK(std::string(ext.CurrentMap()) == "a");
	// Fit: the world is 320 x 120 from (-80,0); the minimap is 200 x 100, so the zoom is 200/320 and the world is centred vertically
	CHECK(std::abs(ext.Zoom() - 0.625f) < 1e-4f);
	CHECK(ext.MinimapXOf(-80) == 10 && ext.MinimapXOf(240) == 210 && ext.MinimapYOf(0) == 20 + 12);
	CHECK(std::abs(ext.GameXAt(ext.MinimapXOf(120)) - 120) <= 2);
	CHECK(std::string(ext.MapAt(ext.MinimapXOf(170), ext.MinimapYOf(10))).empty());   // b: not discovered yet

	// Nothing discovered yet: nothing drawn
	clearFrame();
	ext.Display();
	CHECK(at(60, 50) == 0);

	// The player: its position drives the reveal (sight inside the Fusion window, 640 x 480 at 0,0)
	RunObject player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 44; player.ho.y = 44;
	ext.SetPlayerObject(&player, _T("Player"));
	ext.Handle();
	CHECK(ext.IsMapVisited(_T("A")) && ext.IsMapVisited(_T("")) && !ext.IsMapVisited(_T("b")) && !ext.IsMapVisited(_T("zz")));
	CHECK(ext.ExploredPercent() > 5 && ext.ExploredPercent() < 50);
	CHECK(ext.IsDiscoveredAt(44, 44) && !ext.IsDiscoveredAt(124, 44) && !ext.IsDiscoveredAt(20, 90));

	clearFrame();
	ext.Display();
	const std::uint32_t fill = fusion(0x4070B0);
	const std::uint32_t pin = DarkEdif::ColorRGB(174, 41, 41);
	const int pinX = ext.MinimapXOf(44), pinY = ext.MinimapYOf(44);
	CHECK(at(pinX, pinY) == pin && at(pinX, pinY - 15) == pin && at(pinX, pinY - 11) == fill && at(pinX + 8, pinY) == fill);   // no picture: the map pin, tip on the player
	CHECK(at(pinX - 1, pinY - 14) != fusion(0xFF00FF));   // the pin's background is transparent
	CHECK(at(ext.MinimapXOf(124), ext.MinimapYOf(44)) == 0);   // behind the closed door
	int outside = 0;
	for (int y = 0; y < 240; ++y) { for (int x = 0; x < 320; ++x) { if ((x < 10 || y < 20 || x >= 210 || y >= 120) && at(x, y)) { ++outside; } } }
	CHECK(outside == 0);   // nothing drawn outside the minimap

	// Tiled objects: found by position, marker set by the game
	CHECK(ext.TiledObjectAt(84, 44) == 5 && ext.TiledObjectAt(68, 20) == 9 && ext.TiledObjectAt(41, 39) == 7 && ext.TiledObjectAt(100, 10) == 0);
	ext.SetTiledObjectMarker(9, _T("Open"), _T(""));
	CHECK(std::string(ext.TiledObjectMarker(9, _T(""))) == "Open" && std::string(ext.TiledObjectMarker(9, _T("a"))) == "Open" && std::string(ext.TiledObjectMarker(5, _T(""))).empty());
	ext.SetTiledObjectMarker(42, _T("x"), _T(""));
	CHECK(std::string(ext.Error()).find("no Tiled object with ID 42") != std::string::npos);

	// Opening the door (a solid object) reveals the rest of a on the next Handle()
	ext.SetTiledObjectSolid(5, 0, _T(""));
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXOf(124), ext.MinimapYOf(44)) == fill);

	// Marker pictures come from an Active object's current image
	RunObject green, blue, yellow;
	makeImage(green, 3, 0x00FF00);
	makeImage(blue, 4, 0x0000FF);
	makeImage(yellow, 5, 0xFFFF00);
	ext.SetMarkerImage(_T("Player"), &green);
	CHECK(ext.session->pictures.count("player") == 1 && ext.session->pictures["player"].hotX == 1);
	clearFrame();
	ext.Display();
	const int px = ext.MinimapXOf(44), py = ext.MinimapYOf(44);
	CHECK(at(px - 1, py - 1) == fusion(0x00FF00) && at(px, py) == fusion(0x00FF00) && at(px + 1, py) != fusion(0x00FF00));

	// Tiled objects shown as a marker; 'Set Tiled object marker' replaces it for one object
	ext.ShowTiledObjects(0, _T("chest"), _T("Chest"));
	ext.SetMarkerImage(_T("chest"), &blue);
	ext.SetMarkerImage(_T("chest OPEN"), &yellow);
	const int cx = ext.MinimapXOf(68), cy = ext.MinimapYOf(20);
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == pin);   // "Open" has no picture: the map pin
	ext.SetTiledObjectMarker(9, _T("Chest open"), _T("a"));
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == fusion(0xFFFF00));
	ext.SetTiledObjectMarker(9, _T(""), _T("a"));
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == fill && std::string(ext.TiledObjectMarker(9, _T(""))).empty());
	ext.SetTiledObjectMarker(9, _T("chest"), _T("a"));
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == fusion(0x0000FF) && std::string(ext.TiledObjectMarker(9, _T(""))) == "chest");
	ext.world().states[0].objectMarkers.erase(9);   // back to the rule's marker
	CHECK(std::string(ext.TiledObjectMarker(9, _T(""))) == "Chest");
	ext.SetTiledObjectMarker(9, _T("locked"), _T("a"));
	ext.ShowTiledObjects(2, _T("chest"), _T("chest"));
	ext.ShowTiledObjects(0, _T(""), _T("chest"));
	ext.Handle();
	CHECK(countErrors(ext) >= 2);

	// Fusion objects: one marker per instance, following it, gone with the object
	RunObject enemy;
	enemy.fixed = 2;
	enemy.ho.x = 30; enemy.ho.y = 40;
	Edif::Runtime::Objects()[2] = &enemy;
	ext.SetMarkerImage(_T("enemy"), &blue);
	ext.SetMarkerVisibility(_T("enemy"), 0);
	ext.ShowMarkerAtObject(_T("enemy"), &enemy);
	ext.ShowMarkerAtObject(_T("enemy"), &enemy);   // the same instance again
	CHECK(ext.objectMarkers.size() == 1);
	enemy.ho.x = 32;
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXOf(32), ext.MinimapYOf(40)) == fusion(0x0000FF));
	ext.RemoveMarkerAtObject(&enemy);
	CHECK(ext.objectMarkers.empty());
	ext.ShowMarkerAtObject(_T("enemy"), &enemy);
	Edif::Runtime::Objects().erase(2);   // destroyed
	ext.Handle();
	CHECK(ext.objectMarkers.empty());

	// Kept at the edge of the minimap when it is outside
	player.ho.x = 5000;
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(209, py) != fusion(0x00FF00));   // default visibility: only where discovered
	ext.SetMarkerVisibility(_T("player"), 3);
	clearFrame();
	ext.Display();
	CHECK(at(208, py - 1) == fusion(0x00FF00) && at(209, py) == fusion(0x00FF00));
	ext.SetMarkerVisibility(_T("player"), 4);
	clearFrame();
	ext.Display();
	CHECK(at(209, py) != fusion(0x00FF00));
	green.hasCom = false;
	ext.SetMarkerImage(_T("x"), &green);
	CHECK(ext.Error()[0] != 0 && ext.session->pictures.count("x") == 0);
	player.ho.x = 44;
	ext.Handle();

	// Background at 50 % over a white frame
	clearFrame(fusion(0xFFFFFF));
	ext.SetBackground(bgr(0x000000), 50);
	ext.Display();
	CHECK(at(209, 119) == fusion(0x7F7F7F) || at(209, 119) == fusion(0x808080));
	ext.SetBackground(0, 0);

	// Colours: the map's own colours win; -1 = no fill
	ext.SetColors(2, _T("a"), bgr(0x112233), -1);
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXOf(44), ext.MinimapYOf(44)) == fusion(0x112233));
	ext.SetColors(2, _T("a"), -1, -1);
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXOf(44), ext.MinimapYOf(44)) == 0);
	ext.SetColors(0, _T(""), bgr(0x00FF00), bgr(0xFFFFFF));
	ext.SetColors(2, _T("nowhere"), 0, 0);
	ext.SetColors(5, _T(""), 0, 0);
	ext.style.maps.clear();
	// Plain blocks: the wall corner is filled too
	ext.SetShowWalls(0);
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXOf(4), ext.MinimapYOf(4)) == fusion(0x00FF00) || at(ext.MinimapXOf(4), ext.MinimapYOf(4)) == fusion(0xFFFFFF));
	ext.SetShowWalls(1);
	ext.SetBlockSize(0);
	ext.Handle();
	CHECK(ext.style.blockTiles == 0 && ext.style.blockW == 640);
	ext.SetBlockSize(1);

	// Save and load, as text and as a file
	const std::string saved = ext.DiscoveredMapText();
	CHECK(saved.rfind("TMM2;R,a,", 0) == 0 && saved.find(";S,a,5,0") != std::string::npos && saved.find(";O,a,9,locked") != std::string::npos);
	CHECK(saved.find(";T,0,chest,Chest") != std::string::npos && saved.find(";V,enemy,0") != std::string::npos);
	ext.ResetMap();
	CHECK(ext.ExploredPercent() == 0 && !ext.IsMapVisited(_T("a")) && std::string(ext.TiledObjectMarker(9, _T(""))) == "Chest" && ext.world().rooms[0].isSolid(10, 5));
	ext.LoadState(saved.c_str());
	CHECK(std::string(ext.DiscoveredMapText()) == saved && ext.IsMapVisited(_T("a")));
	const std::string file = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/minimap_test/saves/slot1.txt";
	std::remove(file.c_str());
	ext.SaveToFile(file.c_str());
	ext.ResetMap();
	ext.LoadFromFile(file.c_str());
	CHECK(std::string(ext.DiscoveredMapText()) == saved);
	ext.Runtime.events.clear();
	ext.LoadFromFile(_T("data/no_such_save.txt"));
	ext.LoadState(_T("rubbish"));
	ext.Handle();
	CHECK(countErrors(ext) == 2 && std::string(ext.Error()).find("not a saved") != std::string::npos);

	// Reveal actions
	CHECK(!ext.IsSectionRevealed(_T("castle")));
	ext.RevealSection(_T("castle"));
	CHECK(ext.IsSectionRevealed(_T("castle")) && !ext.IsMapVisited(_T("b")) && std::string(ext.MapAt(ext.MinimapXOf(170), ext.MinimapYOf(10))) == "b");
	ext.RevealMap(_T(""));   // the current map
	ext.RevealMap(_T("nowhere"));
	ext.Handle();
	CHECK(std::string(ext.Error()).find("'nowhere'") != std::string::npos);

	// View actions
	ext.SetZoom(0.5f);
	ext.CenterOn(100, 50);
	CHECK(ext.MinimapXOf(100) == 10 + 100);
	ext.PanBy(10, 0);
	CHECK(ext.MinimapXOf(120) == 10 + 100);
	ext.ZoomBy(2);
	CHECK(ext.Zoom() == 1.0f);
	ext.FollowPlayer(1);
	player.ho.x = 30; player.ho.y = 40;
	ext.Handle();
	CHECK(ext.MinimapXOf(30) == 10 + 100 && ext.MinimapYOf(40) == 20 + 50);
	ext.FollowPlayer(0);
	ext.FitWorld();
	CHECK(std::abs(ext.Zoom() - 0.625f) < 1e-4f);
	ext.SetMinimapSize(100, 60);
	CHECK(obj.ho.width == 100 && ext.view.width == 100);

	// Errors: reported by Error$ and the "On error" trigger (from Handle)
	ext.Runtime.events.clear();
	ext.SetRevealMode(9);
	ext.SetMarkerVisibility(_T("x"), 7);
	ext.Handle();
	CHECK(countErrors(ext) == 2 && std::string(ext.Error()).find("visibility") != std::string::npos);

	// Tiled names: the maps are read again
	ext.SetCollisionLayers(_T("Walls"));
	CHECK(ext.world().ensureLoaded(4) && ext.world().rooms[4].isSolid(0, 0) && ext.world().ensureLoaded(0) && !ext.world().rooms[0].isSolid(0, 0));
	ext.SetSolidObjectProperty(_T(""));
	ext.SetSectionProperty(_T("zone"));
	CHECK(ext.world().ensureLoaded(0) && ext.world().rooms[0].section.empty() && !ext.world().rooms[0].isSolid(2, 2));
	ext.SetFillColourProperty(_T("x"));
	ext.SetOutlineColourProperty(_T("y"));
	CHECK(ext.world().names.fillColor == "x" && ext.world().names.outlineColor == "y");
	CHECK(std::string(ext.DebugInfo()).find("current map: a") != std::string::npos);
}

// The world is kept between frames while the same world file is used
static void testFrames() {
	newApp("a");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	RunObject obj, player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 44; player.ho.y = 44;
	{
		Extension ext(&obj, &ed, nullptr);
		ext.SetPlayerObject(&player, _T("player"));
		ext.SetTiledObjectSolid(5, 0, _T(""));
		ext.ShowTiledObjects(1, _T("door"), _T("door"));
		ext.Handle();
		CHECK(ext.IsMapVisited(_T("a")));
	}
	// Next frame "b": same world file; its other Tiled names are not used (the world is already loaded)
	mockRunHeader().app.frame.name = "b";
	ed.Props.values["Solid Tiled layers"] = "Walls";
	{
		Extension ext(&obj, &ed, nullptr);
		CHECK(std::string(ext.CurrentMap()) == "b" && ext.IsMapVisited(_T("a")) && !ext.world().rooms[0].isSolid(10, 5));
		CHECK(ext.session->markers.rules.size() == 1 && ext.world().names.collisionLayers == "Collision");
		CHECK(ext.playerFixed == 0 && !ext.hasPlayerPos);   // the player is set again in each frame
		// Positions are inside b now
		CHECK(ext.MinimapXOf(0) - ext.MinimapXOf(-160) == (int)std::floor(160 * ext.view.zoom));
	}
	// A frame without a world file uses the loaded world; a frame name that is not a map is an error
	ed.Props.values["World file"] = "";
	mockRunHeader().app.frame.name = "Title screen";
	{
		Extension ext(&obj, &ed, nullptr);
		ext.Handle();
		CHECK(ext.IsMapVisited(_T("a")) && std::string(ext.CurrentMap()).empty() && std::string(ext.Error()).find("'Title screen'") != std::string::npos);
		ext.SetCurrentMap(_T("C"));
		CHECK(std::string(ext.CurrentMap()) == "c");
		// Loading another world replaces it (and its state); a world that cannot be read leaves none
		ext.LoadWorld(_T("data/missing.world"));
		ext.Handle();
		CHECK(!ext.world().isLoaded() && std::string(ext.Error()).find("missing.world") != std::string::npos);
		CHECK(std::string(ext.DebugInfo()).find("maps 0") != std::string::npos);
		ext.LoadWorld(_T("data/test.world"));
		CHECK(ext.world().isLoaded() && !ext.IsMapVisited(_T("a")) && ext.world().names.collisionLayers == "Walls" && std::string(ext.CurrentMap()) == "c");
	}
}

// Whole world in one frame, and the current map set by action
static void testWholeWorld() {
	newApp("Level");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Current map"] = "Whole world";
	RunObject obj, player;
	player.fixed = 7;
	Edif::Runtime::Objects()[7] = &player;
	Extension ext(&obj, &ed, nullptr);
	ext.Handle();
	CHECK(std::string(ext.CurrentMap()).empty() && countErrors(ext) == 0);
	player.ho.x = 170; player.ho.y = 50;
	ext.SetPlayerObject(&player, _T(""));
	ext.Handle();   // as visited: everything in the Fusion window (640 x 480 at 0,0)
	CHECK(ext.IsMapVisited(_T("b")) && !ext.IsMapVisited(_T("a")) && ext.IsDiscoveredAt(10, 10) && ext.IsDiscoveredAt(170, 50) && !ext.IsDiscoveredAt(-40, 10));
	mockRunHeader().winX = 100;
	CHECK(ext.VisibleArea().x == 100 && ext.VisibleArea().w == 640);
	mockRunHeader().rh3.rh3WindowSx = 320;
	CHECK(ext.VisibleArea().w == 320);
	mockRunHeader().winX = 0;
	ext.SetTiledObjectSolid(5, 1, _T(""));
	ext.Handle();
	CHECK(std::string(ext.Error()).find("give a map name") != std::string::npos);
	CHECK(ext.TiledObjectAt(84, 44) == 5);

	// Set by action: positions inside that map
	const int worldX = ext.MinimapXOf(160);
	ext.SetCurrentMap(_T("b"));
	CHECK(std::string(ext.CurrentMap()) == "b" && ext.MinimapXOf(0) == worldX && ext.GameXAt(worldX) == 0);
	ext.SetCurrentMap(_T(""));
	CHECK(std::string(ext.CurrentMap()).empty() && ext.MinimapXOf(160) == worldX);
	ext.SetCurrentMap(_T("nowhere"));
	ext.Handle();
	CHECK(std::string(ext.Error()).find("'nowhere'") != std::string::npos);

	// "Set by action" with no map set yet: nothing is revealed
	newApp("Level");
	ed.Props.values["Current map"] = "Set by action";
	Edif::Runtime::Objects()[7] = &player;
	Extension ext2(&obj, &ed, nullptr);
	ext2.SetPlayerObject(&player, _T(""));
	ext2.Handle();
	CHECK(!ext2.IsMapVisited(_T("b")) && countErrors(ext2) == 0);
	ext2.SetCurrentMap(_T("a"));
	player.ho.x = 44; player.ho.y = 44;
	ext2.Handle();
	CHECK(!ext2.IsMapVisited(_T("b")) && ext2.IsMapVisited(_T("a")));
}

// The Markers list of the Properties panel: each marker is set up by the first object that has it
static void testMarkerProperties() {
	newApp("a");
	{
		EDITDATA ed = newObject(200, 100);
		RunObject obj;
		Extension ext(&obj, &ed, nullptr);
		CHECK(ext.session->pictures.empty() && ext.session->knownMarkers.count("marker") == 1 && ext.session->markers.rules.empty());   // the default entry
	}
	newApp("a");
	DarkEdif::Surface::Bank()[10] = { 2, 2, fusion(0x0000FF), fusion(0x0000FF), fusion(0x0000FF), fusion(0x0000FF) };
	DarkEdif::Surface::Bank()[11] = { 2, 2, fusion(0x00FF00), fusion(0x00FF00), fusion(0x00FF00), fusion(0x00FF00) };
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.sets["Markers"] = { markerEntry("Chest", 10, "Always", "By class", "CHEST"), markerEntry("Player", 11, "Always, kept at the edge"),
		markerEntry("", 11, "Hidden"), markerEntry("chest", 11, "Hidden"), markerEntry("door", 0, "Hidden", "By name", "door"), markerEntry("lost", 99, "Always") };
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	const auto& m = ext.session->markers;
	CHECK(ext.session->pictures.size() == 2 && ext.session->pictures.count("chest") && ext.session->pictures["chest"].hotX == 1);   // the mock has no image hot spots: the centre
	CHECK(m.visibilityOf("chest") == minimap::MarkerVisibility::Always && m.visibilityOf("player") == minimap::MarkerVisibility::AlwaysAtEdge && m.visibilityOf("door") == minimap::MarkerVisibility::Hidden);
	CHECK(m.rules.size() == 2 && m.rules[0].matchBy == minimap::MarkerRule::Class && m.rules[0].value == "CHEST" && m.rules[0].marker == "Chest" && m.rules[1].matchBy == minimap::MarkerRule::Name);
	CHECK(std::string(ext.Error()).find("'lost'") != std::string::npos && ext.session->knownMarkers.count("lost") == 1);
	CHECK(std::string(ext.TiledObjectMarker(9, _T(""))) == "Chest" && std::string(ext.TiledObjectMarker(5, _T(""))) == "door");
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXOf(68), ext.MinimapYOf(20)) == fusion(0x0000FF));   // shown before anything is discovered
	ext.SetMarkerVisibility(_T("chest"), 4);

	// The next frame: an object with the same marker names changes nothing; a new name is added
	mockRunHeader().app.frame.name = "b";
	EDITDATA ed2 = newObject(200, 100);
	ed2.Props.values["World file"] = "data/test.world";
	ed2.Props.sets["Markers"] = { markerEntry("CHEST", 11, "Always", "By class", "save"), markerEntry("save", 11, "Always") };
	RunObject obj2;
	Extension ext2(&obj2, &ed2, nullptr);
	CHECK(ext2.session == ext.session && m.visibilityOf("chest") == minimap::MarkerVisibility::Hidden && m.rules.size() == 2);
	CHECK(ext.session->pictures.size() == 3 && m.visibilityOf("save") == minimap::MarkerVisibility::Always);
}

// A user's events: Load world file at the start of the frame, Set current map every frame; default properties
static void testUserEvents() {
	newApp("Frame 1");
	EDITDATA ed = newObject(200, 100);
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	ext.LoadWorld(_T("data/test.world"));
	for (int i = 0; i < 3; ++i) { ext.SetCurrentMap(_T("a")); ext.Handle(); }
	clearFrame();
	ext.Display();
	int drawn = 0;
	for (int y = 20; y < 120; ++y) { for (int x = 10; x < 210; ++x) { drawn += at(x, y) != 0; } }
	CHECK(drawn > 1000 && std::string(ext.CurrentMap()) == "a" && ext.IsMapVisited(_T("a")));   // as visited needs no player
	CHECK(std::string(ext.DebugInfo()).find("style: fill #4070B0 outline #E0E8FF width 1, walls on") != std::string::npos);
	// Sight needs the player
	ext.ResetMap();
	ext.SetRevealMode(1);
	ext.Handle();
	CHECK(ext.ExploredPercent() == 0);
}

int main() {
	DarkEdif::Properties::titles = PropId::Titles;
	testJsonMatchesCpp();
	testNoWorld();
	testFrameMap();
	testFrames();
	testWholeWorld();
	testMarkerProperties();
	testUserEvents();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
