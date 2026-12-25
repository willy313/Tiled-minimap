// Runs the real extension code (extension/*.cpp) against the DarkEdif mock. Run with tests/run_ext.sh.
#include "Common.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <random>
#include <set>
#include <sstream>

#include "../third_party/json/json.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

using json = nlohmann::json;

static constexpr int kPinX = 8, kPinY = 15;   // the map pin's hot spot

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
	EDITDATA ed{ { 100, 50 }, {}, {} };
	ed.markers.Reset();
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
			// Conditions get an Object parameter as an OI list index (int)
			if (e.contains("Parameters")) { for (const auto& p : e["Parameters"]) { const char c = typeChar(p[0].get<std::string>()); want += k.kind == 'C' && c == 'o' ? 'i' : c; } }
			if (l.sig != want) { std::printf("  %c%d %s: C++ %s, JSON %s\n", k.kind, l.id, e["Title"].get<std::string>().c_str(), l.sig.c_str(), want.c_str()); }
			CHECK(l.sig == want);
			// Titles may only use parameters that exist
			const std::string title = e["Title"].get<std::string>();
			const size_t count = e.contains("Parameters") ? e["Parameters"].size() : 0;
			for (size_t i = 0; i < 10; ++i) { if (title.find("%" + std::to_string(i)) != std::string::npos) { CHECK(i < count); } }
		}
		CHECK(linked.size() == list.size());
		std::map<int, int> inMenu;
		std::vector<int> order;   // ids in menu order
		int headings = 0;
		std::function<void(const json&, bool)> walk = [&](const json& m, bool isSub) {
			for (const auto& item : m) {
				if (isSub && &item == &m[0]) { continue; }   // the submenu's name
				if (item.is_array() && item.size() >= 2 && item[0].is_number()) {
					CHECK(item[0].get<int>() >= 0 && item[0].get<int>() < (int)list.size() && item[1].is_string());
					if (item.size() == 3 && item[2] == true) { ++headings; } else { ++inMenu[item[0].get<int>()]; order.push_back(item[0].get<int>()); }
				}
				else if (item.is_array() && !item.empty() && item[0].is_string()) { walk(item, true); }
				else { CHECK(item == "Separator"); }
			}
		};
		walk(u[k.menu], false);
		// Every entry is in the menu once, and the ids follow the menu's order
		for (size_t i = 0; i < list.size(); ++i) { CHECK(inMenu[(int)i] == 1); }
		for (size_t i = 0; i < order.size(); ++i) { CHECK(order[i] == (int)i); }
		if (k.kind == 'A') { CHECK(headings == 5); }
	}
	// No property sets (the markers are in the Markers window); its button is an Edit button
	const json& props = u["Properties"];
	CHECK(!u.contains("PropertySets"));
	CHECK(props[PropId::MarkerListButton]["Type"] == "Edit button" && props[PropId::MarkerListButton].contains("DefaultState"));
	int openFolders = 0;
	std::set<std::string> titles;
	for (size_t i = 0; i < props.size(); ++i) {
		const json& p = props[i];
		const std::string t = p["Type"];
		CHECK(t == "Group" || t == "Editbox String" || t == "Combo Box" || t == "Checkbox" || t == "Editbox Number" || t == "Editbox Float" || t == "Color" || t == "Edit button" || t == "Image List" || t == "Folder" || t == "FolderEnd");
		if (t == "FolderEnd") { CHECK(--openFolders >= 0); continue; }
		CHECK(p.contains("Title") && titles.insert(p["Title"].get<std::string>()).second);   // titles are unique
		if (t == "Folder") { ++openFolders; continue; }
		if (t == "Image List") { CHECK(!p.contains("DefaultState") && p["NumImages"].get<int>() > 0); }
		else if (t != "Group") { CHECK(p.contains("DefaultState")); }
		if (t == "Editbox Float") { CHECK(p["DefaultState"].is_number_float()); }   // DarkEdif refuses an integer default
		if (t == "Combo Box") { CHECK(std::find(p["Items"].begin(), p["Items"].end(), p["DefaultState"]) != p["Items"].end()); }
	}
	CHECK(openFolders == 0);
	for (size_t i = 0; i < props.size(); ++i) { CHECK(props[i].value("Title", "") == PropId::Titles[i]); }
}

// Properties as Fusion gives them for a new object: the defaults of DarkExt.json, and no markers. With `named`, the Tiled names
// are filled in as the test maps (gen_data.py) use them.
static EDITDATA newObject(int w, int h, bool named = true) {
	EDITDATA ed{ { w, h }, {}, {} };
	ed.markers.Reset();
	const json doc = loadJson();
	for (const auto& p : doc["UK English"]["Properties"]) {
		if (!p.contains("DefaultState")) { continue; }
		const json& d = p["DefaultState"];
		const std::string v = d.is_boolean() ? (d.get<bool>() ? "1" : "0") : d.is_string() ? d.get<std::string>() : d.is_number_float() ? std::to_string(d.get<double>()) : std::to_string(d.get<long long>());
		ed.Props.values[p["Title"].get<std::string>()] = v;
	}
	if (named) {
		ed.Props.values["Collision Tiled layers"] = ed.Props.values["Collision Tiled object property"] = "Collision";
		ed.Props.values["Section property"] = "section";
		ed.Props.values["Fill colour property"] = "fill_color";
		ed.Props.values["Outline colour property"] = "outline_color";
	}
	return ed;
}

// A marker of the Markers window, written straight into the list (the window would refuse some of the tests' lists)
static void addMarker(MarkerSlots& list, const std::string& name, int imageId, int visibility, int showBy = 0, const std::string& value = "") {
	MarkerSlot& m = list.slots[list.count++];
	MarkerSlots::SetText(m.name, name);
	MarkerSlots::SetText(m.tiledValue, value);
	m.imageId = (std::uint16_t)imageId;
	m.visibility = (std::uint8_t)visibility;
	m.showBy = (std::uint8_t)showBy;
}

// A new application: no world shared from an earlier frame, no objects
// Sessions whose objects were still alive when a test started a new application (Fusion destroys every object first)
static std::vector<Extension::Session*>& retiredSessions() { static std::vector<Extension::Session*> s; return s; }

static void newApp(const std::string& frameName) {
	for (const auto& g : Edif::Runtime::Globals())   // the extension frees the shared world when the application ends (EndApp)
		if (g.first == "TiledMinimap") {
			Extension::Session* s = (Extension::Session*)g.second;
			if (s->minimaps.empty()) { delete s; } else { retiredSessions().push_back(s); }
		}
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

// A marker picture from an Active object's image (with its hot spot), as the Markers window gives it
static void setPicture(Extension& ext, const std::string& marker, const RunObject& o) {
	ext.SetPicture(minimap::lowerCase(marker), (std::uint16_t)o.com.image, o.ho.hotX, o.ho.hotY);
}
// A marker visibility, as the Markers window gives it (0 always, 1 map discovered, 2 position discovered, 3 at the edge, 4 hidden)
static void setVisibility(Extension& ext, const std::string& marker, int visibility) {
	ext.session->markers.visibility[minimap::lowerCase(marker)] = (minimap::MarkerVisibility)visibility;
}

static void testNoWorld() {
	newApp("a");
	EDITDATA ed = newObject(200, 100);
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	CHECK(obj.ho.width == 200 && obj.ho.height == 100);   // manual display objects need a size
	CHECK(ext.style.showWalls && ext.style.knownOpacity == 50 && ext.style.everywhere.fill == 0x4070B0 && ext.style.blockTiles == 1);   // property defaults
	// No world: only the background, at the object's corner
	clearFrame();
	ext.Display();
	CHECK(at(10, 20) == 0);
	ext.SetMinimapBackground(bgr(0xFF0000), 100);
	clearFrame();
	ext.Display();
	CHECK(at(10, 20) == fusion(0xFF0000) && at(209, 119) == fusion(0xFF0000) && at(210, 20) == 0 && at(9, 20) == 0);
	// Scrolled window: Fusion moves the object along with it (also on a HUD layer), so it stays at the same place on screen
	mockRunHeader().winX = 100; mockRunHeader().winY = 50;
	obj.ho.x = 110; obj.ho.y = 70;
	clearFrame();
	ext.Display();
	CHECK(at(10, 20) == fusion(0xFF0000) && at(9, 20) == 0);
	ext.SetMinimapBackground(0, 0);
	// Size and zoom limits
	ext.SetMinimapSize(100000, -5);
	CHECK(ext.viewW == Extension::kMaxMinimapSize && ext.viewH == 1);
	ext.SetMinimapSize(200, 100);
	ext.SetZoom(1e30f);
	CHECK(ext.CurrentZoom() == (float)Extension::kMaxZoom);
	ext.ZoomBy(1e-30f);
	CHECK(ext.CurrentZoom() == (float)Extension::kMinZoom);
	ext.SetZoom(1);
	// Actions that need a map
	ext.RevealMap(_T("a"));
	ext.Handle();
	CHECK(countErrors(ext) == 1 && std::string(ext.LastError()).find("no world") != std::string::npos);
	CHECK(std::string(ext.CurrentMap()).empty() && ext.TotalExploredPercent() == 0 && !ext.IsMapDiscovered(_T("a")));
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
	CHECK(ext.explorer.mode == minimap::RevealMode::Sight && ext.world().maps.size() == 5);
	CHECK(std::string(ext.CurrentMap()) == "a");
	// Fit: the world is 320 x 120 from (-80,0); the minimap is 200 x 100, so the zoom is 200/320 and the world is centred vertically (the view snaps to whole pixels: 12.5 rounds to 13)
	CHECK(std::abs(ext.CurrentZoom() - 0.625f) < 1e-4f);
	CHECK(ext.MinimapXPosFromMapXPos(-80) == 10 && ext.MinimapXPosFromMapXPos(240) == 210 && ext.MinimapYPosFromMapYPos(0) == 20 + 13);
	CHECK(std::abs(ext.MapXPosFromMinimapXPos(ext.MinimapXPosFromMapXPos(120)) - 120) <= 2);
	CHECK(std::string(ext.MapNameAtMinimapPos(ext.MinimapXPosFromMapXPos(170), ext.MinimapYPosFromMapYPos(10))).empty());   // b: not discovered yet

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
	CHECK(ext.IsMapDiscovered(_T("A")) && ext.IsMapDiscovered(_T("")) && !ext.IsMapDiscovered(_T("b")) && !ext.IsMapDiscovered(_T("zz")));
	CHECK(ext.TotalExploredPercent() > 5 && ext.TotalExploredPercent() < 50);
	CHECK(ext.IsPositionDiscovered(44, 44) && !ext.IsPositionDiscovered(124, 44) && !ext.IsPositionDiscovered(20, 90));

	clearFrame();
	ext.Display();
	const std::uint32_t fill = fusion(0x4070B0);
	const std::uint32_t pin = DarkEdif::ColorRGB(174, 41, 41);
	const int pinX = ext.MinimapXPosFromMapXPos(44), pinY = ext.MinimapYPosFromMapYPos(44);
	CHECK(at(pinX, pinY) == pin && at(pinX, pinY - 15) == pin && at(pinX, pinY - 11) == fill && at(pinX + 8, pinY) == fill);   // no picture: the map pin, tip on the player
	CHECK(at(pinX - 1, pinY - 14) != fusion(0xFF00FF));   // the pin's background is transparent
	CHECK(at(ext.MinimapXPosFromMapXPos(124), ext.MinimapYPosFromMapYPos(44)) == 0);   // behind the closed door
	int outside = 0;
	for (int y = 0; y < 240; ++y) { for (int x = 0; x < 320; ++x) { if ((x < 10 || y < 20 || x >= 210 || y >= 120) && at(x, y)) { ++outside; } } }
	CHECK(outside == 0);   // nothing drawn outside the minimap

	// Tiled objects: found by position, marker set by the game
	CHECK(ext.TiledObjectIDAtMapPos(84, 44) == 5 && ext.TiledObjectIDAtMapPos(68, 20) == 9 && ext.TiledObjectIDAtMapPos(41, 39) == 7 && ext.TiledObjectIDAtMapPos(100, 10) == -1);
	ext.ChangeTiledObjectMarker(9, _T("Open"), _T(""));
	CHECK(std::string(ext.MarkerNameOfTiledObject(9, _T(""))) == "Open" && std::string(ext.MarkerNameOfTiledObject(9, _T("a"))) == "Open" && std::string(ext.MarkerNameOfTiledObject(5, _T(""))).empty());
	ext.ChangeTiledObjectMarker(42, _T("x"), _T(""));
	CHECK(std::string(ext.LastError()).find("no Tiled object with ID 42") != std::string::npos);

	// Opening the door (a solid object) reveals the rest of a on the next Handle()
	ext.TurnOffTiledObjectCollision(5, _T(""));
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXPosFromMapXPos(124), ext.MinimapYPosFromMapYPos(44)) == fill);

	// Marker pictures come from an Active object's current image
	RunObject green, blue, yellow;
	makeImage(green, 3, 0x00FF00);
	makeImage(blue, 4, 0x0000FF);
	makeImage(yellow, 5, 0xFFFF00);
	setPicture(ext, "Player", green);
	CHECK(ext.session->pictures.count("player") == 1 && ext.session->pictures["player"].hotX == 1);
	clearFrame();
	ext.Display();
	const int px = ext.MinimapXPosFromMapXPos(44), py = ext.MinimapYPosFromMapYPos(44);
	CHECK(at(px - 1, py - 1) == fusion(0x00FF00) && at(px, py) == fusion(0x00FF00) && at(px + 1, py) != fusion(0x00FF00));

	// Tiled objects shown as a marker; 'Set Tiled object marker' replaces it for one object
	ext.AddMarkerOnTiledObjects(_T("class"), _T("chest"), _T("Chest"));
	setPicture(ext, "chest", blue);
	setPicture(ext, "chest OPEN", yellow);
	const int cx = ext.MinimapXPosFromMapXPos(68), cy = ext.MinimapYPosFromMapYPos(20);
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == pin);   // "Open" has no picture: the map pin
	const std::uint32_t pinCorner = at(cx - kPinX, cy - kPinY), pinSide = at(cx - kPinX, cy - 4);   // transparent pixels of the pin
	ext.ChangeTiledObjectMarker(9, _T("Chest open"), _T("a"));
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == fusion(0xFFFF00));
	ext.ChangeTiledObjectMarker(9, _T(""), _T("a"));
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == fill && std::string(ext.MarkerNameOfTiledObject(9, _T(""))).empty());
	// The pin's transparent pixels showed what is under them: the minimap (not a magenta box)
	CHECK(pinCorner == at(cx - kPinX, cy - kPinY) && pinSide == at(cx - kPinX, cy - 4) && pinSide == fill);
	ext.ChangeTiledObjectMarker(9, _T("chest"), _T("a"));
	clearFrame();
	ext.Display();
	CHECK(at(cx, cy) == fusion(0x0000FF) && std::string(ext.MarkerNameOfTiledObject(9, _T(""))) == "chest");
	ext.world().states[0].objectMarkers.erase(9);   // back to the rule's marker
	CHECK(std::string(ext.MarkerNameOfTiledObject(9, _T(""))) == "Chest");
	ext.ChangeTiledObjectMarker(9, _T("locked"), _T("a"));
	ext.AddMarkerOnTiledObjects(_T("kind"), _T("chest"), _T("chest"));
	ext.AddMarkerOnTiledObjects(_T("class"), _T(""), _T("chest"));
	ext.Handle();
	CHECK(countErrors(ext) >= 2);

	// Fusion objects: one marker per instance, following it, gone with the object
	RunObject enemy;
	enemy.fixed = 2;
	enemy.ho.x = 30; enemy.ho.y = 40;
	Edif::Runtime::Objects()[2] = &enemy;
	setPicture(ext, "enemy", blue);
	setVisibility(ext, "enemy", 0);
	ext.AddMarkerOnFusionObject(_T("enemy"), &enemy);
	ext.AddMarkerOnFusionObject(_T("enemy"), &enemy);   // the same instance again
	CHECK(ext.objectMarkers.size() == 1);
	enemy.ho.x = 32;
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXPosFromMapXPos(32), ext.MinimapYPosFromMapYPos(40)) == fusion(0x0000FF));
	ext.RemoveMarkerFromFusionObject(&enemy);
	CHECK(ext.objectMarkers.empty());
	ext.AddMarkerOnFusionObject(_T("enemy"), &enemy);
	Edif::Runtime::Objects().erase(2);   // destroyed
	ext.Handle();
	CHECK(ext.objectMarkers.empty());

	// Kept at the edge of the minimap when it is outside
	player.ho.x = 5000;
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(209, py) != fusion(0x00FF00));   // default visibility: only where discovered
	setVisibility(ext, "player", 3);
	clearFrame();
	ext.Display();
	CHECK(at(208, py - 1) == fusion(0x00FF00) && at(209, py) == fusion(0x00FF00));
	setVisibility(ext, "player", 4);
	clearFrame();
	ext.Display();
	CHECK(at(209, py) != fusion(0x00FF00));
	// Make marker invisible / reappear: over the visibility; it comes back with the visibility it had
	setVisibility(ext, "player", 3);
	ext.MakeMarkerInvisible(_T("Player"));
	clearFrame();
	ext.Display();
	CHECK(at(209, py) != fusion(0x00FF00) && ext.session->markers.visibilityOf("player") == minimap::MarkerVisibility::AlwaysAtEdge);
	CHECK(std::string(ext.ExplorationAsText()).find(";H,player,1") != std::string::npos);
	ext.MakeMarkerReappear(_T("PLAYER"));
	clearFrame();
	ext.Display();
	CHECK(at(208, py - 1) == fusion(0x00FF00) && ext.session->markers.invisible.empty());
	ext.MakeMarkerInvisible(_T(""));
	CHECK(ext.session->markers.invisible.empty());
	setVisibility(ext, "player", 4);
	player.ho.x = 44;
	ext.Handle();

	// Background at 50 % over a white frame
	clearFrame(fusion(0xFFFFFF));
	ext.SetMinimapBackground(bgr(0x000000), 50);
	ext.Display();
	CHECK(at(209, 119) == fusion(0x7F7F7F) || at(209, 119) == fusion(0x808080));
	ext.SetMinimapBackground(0, 0);

	// Colours: the map's own colours win; -1 = no fill
	ext.SetMapColours(_T("a"), bgr(0x112233), -1);
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXPosFromMapXPos(44), ext.MinimapYPosFromMapYPos(44)) == fusion(0x112233));
	ext.SetMapColours(_T("a"), -1, -1);
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXPosFromMapXPos(44), ext.MinimapYPosFromMapYPos(44)) == 0);
	ext.SetColoursEverywhere(bgr(0x00FF00), bgr(0xFFFFFF));
	ext.SetMapColours(_T("nowhere"), 0, 0);
	ext.SetSectionColours(_T(""), 0, 0);
	ext.Handle();
	CHECK(std::string(ext.LastError()).find("Set section colours") != std::string::npos && ext.style.sections.empty());
	ext.SetSectionColours(_T("Castle"), bgr(0x010203), -1);
	CHECK(ext.style.sections["castle"].fill == 0x010203 && ext.style.sections["castle"].outline == -1);
	ext.style.sections.clear();
	ext.style.maps.clear();
	// Plain blocks: the collision corner is filled too
	ext.SetMinimapDetail(_T("Tiles without collisions"));
	clearFrame();
	ext.Display();
	CHECK(!ext.style.showWalls && ext.style.blockTiles == 1);
	CHECK(at(ext.MinimapXPosFromMapXPos(4), ext.MinimapYPosFromMapYPos(4)) == fusion(0x00FF00) || at(ext.MinimapXPosFromMapXPos(4), ext.MinimapYPosFromMapYPos(4)) == fusion(0xFFFFFF));
	ext.SetMinimapDetail(_T(" screens "));
	ext.Handle();
	CHECK(!ext.style.showWalls && ext.style.blockTiles == 0 && ext.style.blockW == 640);
	ext.SetMinimapDetail(_T("tiles with collisions"));
	CHECK(ext.style.showWalls && ext.style.blockTiles == 1);
	ext.SetMinimapDetail(_T("2"));
	ext.Handle();
	CHECK(std::string(ext.LastError()).find("Set minimap detail") != std::string::npos);
	ext.SetMinimapDetail(_T("tiles with collisions"));

	// Save and load, as text and as a file
	const std::string saved = ext.ExplorationAsText();
	CHECK(saved.rfind("TMM3;R,a,", 0) == 0 && saved.find(";S,a,5,0") != std::string::npos && saved.find(";O,a,9,locked") != std::string::npos);
	CHECK(saved.find(";T,0,chest,Chest") != std::string::npos && saved.find("enemy") == std::string::npos);   // what actions changed, not what the Markers window set
	ext.MakeMarkerInvisible(_T("Boss"));
	ext.ResetExploration();
	CHECK(ext.TotalExploredPercent() == 0 && !ext.IsMapDiscovered(_T("a")) && std::string(ext.MarkerNameOfTiledObject(9, _T(""))) == "Chest" && ext.world().maps[0].isSolid(10, 5));
	CHECK(ext.session->markers.invisible.empty());   // a new game: every marker drawn again
	ext.LoadExplorationFromText(saved.c_str());
	CHECK(std::string(ext.ExplorationAsText()) == saved && ext.IsMapDiscovered(_T("a")));
	const std::string file = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/minimap_test/saves/slot1.txt";
	std::remove(file.c_str());
	ext.SaveExploration(file.c_str());
	ext.ResetExploration();
	ext.LoadExploration(file.c_str());
	CHECK(std::string(ext.ExplorationAsText()) == saved && !std::ifstream(file + ".part"));
	ext.SaveExploration(file.c_str());   // over the earlier save
	ext.LoadExploration(file.c_str());
	CHECK(std::string(ext.ExplorationAsText()) == saved && !std::ifstream(file + ".part"));
	ext.Runtime.events.clear();
	ext.LoadExploration(_T("data/no_such_save.txt"));
	ext.LoadExplorationFromText(_T("rubbish"));
	ext.Handle();
	CHECK(countErrors(ext) == 2 && std::string(ext.LastError()).find("not a saved") != std::string::npos);

	// Reveal actions
	CHECK(!ext.AreAllMapsInSectionDiscovered(_T("caves")) && !ext.IsSectionDiscovered(_T("caves")) && !ext.AreAllMapsInWorldDiscovered());
	ext.RevealSection(_T("castle"));
	CHECK(ext.AreAllMapsInSectionDiscovered(_T("castle")) && ext.AreAllMapsInSectionDiscovered(_T("")) && ext.IsSectionDiscovered(_T("CASTLE")) && !ext.AreAllMapsInSectionDiscovered(_T("nothing")));
	CHECK(ext.IsMapDiscovered(_T("b")) && std::string(ext.MapNameAtMinimapPos(ext.MinimapXPosFromMapXPos(170), ext.MinimapYPosFromMapYPos(10))) == "b");   // revealed counts as discovered
	ext.RevealSection(_T("caves"));
	CHECK(ext.IsSectionDiscovered(_T("caves")) && ext.AreAllMapsInSectionDiscovered(_T("caves")));
	ext.RevealWholeWorld();
	CHECK(ext.AreAllMapsInWorldDiscovered());
	ext.RevealMap(_T(""));   // the current map
	ext.RevealMap(_T("nowhere"));
	ext.Handle();
	CHECK(std::string(ext.LastError()).find("'nowhere'") != std::string::npos);

	// View actions (without view limits: the view can go anywhere)
	ext.SetViewLimits(0, 0, _T("nothing"));
	ext.SetZoom(0.5f);
	ext.CentreViewOn(100, 50);
	CHECK(ext.MinimapXPosFromMapXPos(100) == 10 + 100);
	ext.PanBy(10, 0);
	CHECK(ext.MinimapXPosFromMapXPos(120) == 10 + 100);
	ext.ZoomBy(2);
	CHECK(ext.CurrentZoom() == 1.0f);
	ext.KeepViewCentredOnPlayer();
	player.ho.x = 30; player.ho.y = 40;
	ext.Handle();
	CHECK(ext.MinimapXPosFromMapXPos(30) == 10 + 100 && ext.MinimapYPosFromMapYPos(40) == 20 + 50);
	ext.StopCentringViewOnPlayer();
	ext.FitWholeWorldInView();
	CHECK(std::abs(ext.CurrentZoom() - 0.625f) < 1e-4f);
	ext.SetMinimapSize(100, 60);
	CHECK(obj.ho.width == 100 && ext.view.width == 100);

	// Errors: reported by Error$ and the "On error" trigger (from Handle)
	ext.Runtime.events.clear();
	ext.SetRevealMode(_T("1"));
	ext.Handle();
	CHECK(countErrors(ext) == 1 && std::string(ext.LastError()).find("reveal mode") != std::string::npos);

	// Tiled names: the maps are read again
	ext.AssignTiledCollisionLayers(_T("Walls"));
	CHECK(ext.world().ensureLoaded(4) && ext.world().maps[4].isSolid(0, 0) && ext.world().ensureLoaded(0) && !ext.world().maps[0].isSolid(0, 0));
	ext.AssignTiledCollisionObjectProperty(_T(""));
	ext.AssignSectionProperty(_T("zone"));
	CHECK(ext.world().ensureLoaded(0) && ext.world().maps[0].section.empty() && !ext.world().maps[0].isSolid(2, 2));
	ext.AssignFillColourProperty(_T("x"));
	ext.AssignOutlineColourProperty(_T("y"));
	CHECK(ext.world().names.fillColor == "x" && ext.world().names.outlineColor == "y");
	CHECK(std::string(ext.CurrentMap()) == "a");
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
		ext.TurnOffTiledObjectCollision(5, _T(""));
		ext.AddMarkerOnTiledObjects(_T(" Name "), _T("door"), _T("door"));
		ext.Handle();
		CHECK(ext.IsMapDiscovered(_T("a")));
	}
	// Next frame "b": same world file; its other Tiled names are not used (the world is already loaded)
	mockRunHeader().app.frame.name = "b";
	ed.Props.values["Collision Tiled layers"] = "Walls";
	{
		Extension ext(&obj, &ed, nullptr);
		CHECK(std::string(ext.CurrentMap()) == "b" && ext.IsMapDiscovered(_T("a")) && !ext.world().maps[0].isSolid(10, 5));
		CHECK(ext.session->markers.rules.size() == 1 && ext.world().names.collisionLayers == "Collision");
		CHECK(ext.playerFixed == 0 && !ext.hasPlayerPos);   // the player is set again in each frame
		// Positions are inside b now
		CHECK(ext.MinimapXPosFromMapXPos(0) - ext.MinimapXPosFromMapXPos(-160) == (int)std::floor(160 * ext.view.zoom));
	}
	// A frame without a world file uses the loaded world; a frame name that is not a map is an error
	ed.Props.values["World file"] = "";
	mockRunHeader().app.frame.name = "Title screen";
	{
		Extension ext(&obj, &ed, nullptr);
		ext.Handle();
		CHECK(ext.IsMapDiscovered(_T("a")) && std::string(ext.CurrentMap()).empty() && std::string(ext.LastError()).find("'Title screen'") != std::string::npos);
		ext.SetCurrentMap(_T("C"));
		CHECK(std::string(ext.CurrentMap()) == "c");
		// Loading another world replaces it (and its state); a world that cannot be read leaves none
		ext.LoadWorldFile(_T("data/missing.world"));
		ext.Handle();
		CHECK(!ext.world().isLoaded() && std::string(ext.LastError()).find("missing.world") != std::string::npos);
		CHECK(ext.world().maps.empty());
		ext.LoadWorldFile(_T("data/test.world"));
		CHECK(ext.world().isLoaded() && !ext.IsMapDiscovered(_T("a")) && ext.world().names.collisionLayers == "Walls" && std::string(ext.CurrentMap()) == "c");
	}
}

// Whole world in one frame, and the current map set by action
static void testWholeWorld() {
	newApp("Level");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	RunObject obj, player;
	player.fixed = 7;
	Edif::Runtime::Objects()[7] = &player;
	Extension ext(&obj, &ed, nullptr);
	ext.SetCurrentMap(_T(""));   // the whole world
	ext.Handle();
	CHECK(std::string(ext.CurrentMap()).empty());   // (an error said no map is named like the frame, "Level")
	player.ho.x = 170; player.ho.y = 50;
	ext.SetPlayerObject(&player, _T(""));
	ext.Handle();   // as visited: everything in the Fusion window (640 x 480 at 0,0)
	CHECK(ext.IsMapDiscovered(_T("b")) && ext.IsMapDiscovered(_T("a")) && ext.world().states[1].entered && !ext.world().states[0].entered && ext.IsPositionDiscovered(10, 10) && ext.IsPositionDiscovered(170, 50) && !ext.IsPositionDiscovered(-40, 10));
	mockRunHeader().winX = 100;
	CHECK(ext.VisibleArea().x == 100 && ext.VisibleArea().w == 640);
	mockRunHeader().rh3.rh3WindowSx = 320;
	CHECK(ext.VisibleArea().w == 320);
	mockRunHeader().winX = 0;
	ext.TurnOnTiledObjectCollision(5, _T(""));
	ext.Handle();
	CHECK(std::string(ext.LastError()).find("give a map name") != std::string::npos);
	CHECK(ext.TiledObjectIDAtMapPos(84, 44) == 5);

	// Set by action: positions inside that map
	const int worldX = ext.MinimapXPosFromMapXPos(160);
	ext.SetCurrentMap(_T("b"));
	CHECK(std::string(ext.CurrentMap()) == "b" && ext.MinimapXPosFromMapXPos(0) == worldX && ext.MapXPosFromMinimapXPos(worldX) == 0);
	ext.SetCurrentMap(_T(""));
	CHECK(std::string(ext.CurrentMap()).empty() && ext.MinimapXPosFromMapXPos(160) == worldX);
	ext.SetCurrentMap(_T("nowhere"));
	ext.Handle();
	CHECK(std::string(ext.LastError()).find("'nowhere'") != std::string::npos);

	// A frame named like no map, before 'Set current map': nothing is revealed
	newApp("Level");
	Edif::Runtime::Objects()[7] = &player;
	Extension ext2(&obj, &ed, nullptr);
	ext2.SetPlayerObject(&player, _T(""));
	ext2.Handle();
	CHECK(!ext2.IsMapDiscovered(_T("b")) && !ext2.IsMapDiscovered(_T("a")));
	ext2.SetCurrentMap(_T("a"));
	player.ho.x = 44; player.ho.y = 44;
	ext2.Handle();
	CHECK(!ext2.world().states[1].entered && ext2.IsMapDiscovered(_T("a")));
}

// "Show Tiled layers as room background": each tile drawn in the average colour of its picture, over the fill
// (see tiles_world in gen_data.py)
static void testMapBackground() {
	newApp("x");
	EDITDATA ed = newObject(40, 20);
	ed.Props.values["World file"] = "data/tiles/tiles.world";
	ed.Props.values["Show Tiled layers as room background"] = "1";
	ed.Props.values["Fill opacity (%)"] = "0";   // tiles only
	ed.Props.values["Reveal mode"] = "By action only";
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	CHECK(ext.style.tileBackground && ext.style.fillOpacity == 0 && ext.style.outlineOpacity == 100);
	CHECK(ext.compressBackground && ext.world().compressPictures);   // "Compress Tiled background" is checked by default
	ext.SetCurrentMap(_T(""));
	ext.SetZoom(2);
	ext.CentreViewOn(10, 5);   // world (0,0) at minimap (0,0): 8 pixels per tile
	ext.RevealWholeWorld();
	ext.SetUnexploredOpacity(100);   // revealed by action: "known"
	ext.Handle();
	clearFrame();
	ext.Display();
	CHECK(at(4, 4) == fusion(0xFF0000) && at(20, 4) == fusion(0x0000FF) && at(12, 12) == fusion(0xFFFFFF));
	CHECK(at(28, 4) == 0);   // a transparent tile, no fill
	ext.SetOpacity(100, 100);
	clearFrame();
	ext.Display();
	CHECK(at(28, 4) == fusion(0x4070B0) && at(4, 4) == fusion(0xFF0000));   // the fill shows through the transparent tile only
	CHECK(at(34, 2) == fusion(0x4070B0));   // t3: its tileset image is missing, so the fill only...
	ext.Handle();
	CHECK(std::string(ext.LastError()).find("Room background") != std::string::npos && std::string(ext.LastError()).find("missing.png") != std::string::npos);   // ...and an error
	const int errors = countErrors(ext);
	ext.Handle();
	CHECK(countErrors(ext) == errors);   // reported once

	ext.SetOpacity(0, 100);
	ext.ShowTiledLayersAsRoomBackground(_T("Hidden"));
	clearFrame();
	ext.Display();
	CHECK(at(4, 4) == fusion(0x0000FF) && at(20, 4) == 0);
	ext.Handle();   // t3's error again (the pictures were made again)
	ext.SetUnexploredOpacity(50);
	clearFrame();
	ext.Display();
	CHECK(at(4, 4) == fusion(0x000080));   // half see-through, over the black frame
	ext.ShowFillColourOnly();
	ext.SetUnexploredOpacity(100);
	clearFrame();
	ext.Display();
	CHECK(at(4, 4) == 0);   // fill only, at opacity 0
	ext.SetOpacity(50, 0);
	clearFrame();
	ext.Display();
	CHECK(at(4, 4) == fusion(0x203858) && at(20, 4) == fusion(0x203858));   // fill 0x4070B0 at half opacity over black
	ext.ShowTiledLayersAsRoomBackground(_T(""));
	CHECK(ext.style.tileBackground && ext.world().names.backgroundLayers.empty());
	ext.ShowFillColourOnly();
	CHECK(ext.world().ensurePicture(0) && ext.world().maps[0].picture.paletteSize() > 0);   // 1 byte a tile

	// Unchecked: 4 bytes a tile, the same colours (this map has fewer than 256)
	newApp("x");
	ed.Props.values["Compress Tiled background (Use 256 colours)"] = "0";
	RunObject obj2;
	Extension plain(&obj2, &ed, nullptr);
	plain.RevealWholeWorld();
	CHECK(!plain.world().compressPictures && plain.world().ensurePicture(0) && plain.world().maps[0].picture.paletteSize() == 0);
	CHECK(plain.world().maps[0].picture.at(0) == 0xFFFF0000u);
}

// The Markers window's list model (MarkerSlots.hpp): the editing the window does, and what makes OK refuse a list
static void testMarkerSlots() {
	static_assert(sizeof(MarkerSlot) == 120 && sizeof(MarkerSlots) == 8 + 64 * 120, "EDITDATA layout is saved in MFAs: do not change it");
	MarkerSlots list;
	list.Reset();
	CHECK(list.IsValid() && list.Count() == 0 && list.magic == MarkerSlots::Magic);
	CHECK(list.Add("marker", 0) == 0 && list.Add("marker", 5) == 1 && list.Add("Marker", 0) == 2);
	CHECK(MarkerSlots::GetText(list.slots[1].name) == "marker 2" && MarkerSlots::GetText(list.slots[2].name) == "Marker 3");   // letter case ignored
	CHECK(list.slots[1].imageId == 5 && list.slots[1].visibility == 2 && list.slots[1].showBy == MarkerSlots::ShowNone);
	int index = 0;
	CHECK(list.Problem(index).empty() && index == -1);

	// Duplicate: right after the original, with " copy"
	list.slots[0].showBy = MarkerSlots::ShowByClass;
	MarkerSlots::SetText(list.slots[0].tiledValue, "chest");
	CHECK(list.Duplicate(0) == 1 && list.Count() == 4);
	CHECK(MarkerSlots::GetText(list.slots[1].name) == "marker copy" && MarkerSlots::GetText(list.slots[1].tiledValue) == "chest" && MarkerSlots::GetText(list.slots[2].name) == "marker 2");
	CHECK(list.Duplicate(0) == 1 && MarkerSlots::GetText(list.slots[1].name) == "marker copy 2");

	// Move and Remove return the marker to select
	CHECK(list.Move(1, -1) == 0 && MarkerSlots::GetText(list.slots[0].name) == "marker copy 2" && list.Move(0, -1) == -1 && list.Move(4, 1) == -1);
	CHECK(list.Remove(4) == 3 && list.Count() == 4 && list.slots[4].name[0] == 0);   // the last one: select the new last
	CHECK(list.Remove(0) == 0 && MarkerSlots::GetText(list.slots[0].name) == "marker");
	CHECK(list.Remove(7) == -1 && list.Count() == 3);

	// Names: blank or repeated (letter case ignored) stop OK
	MarkerSlots::SetText(list.slots[2].name, "  ");
	CHECK(list.Problem(index).find("no name") != std::string::npos && index == 2);
	MarkerSlots::SetText(list.slots[2].name, "MARKER");
	CHECK(list.Problem(index).find("\"MARKER\"") != std::string::npos && index == 2 && list.Find("marker", 0) == 2);
	MarkerSlots::SetText(list.slots[2].name, "door");
	CHECK(list.Problem(index).empty());

	// Text fields keep whole UTF-8 characters
	MarkerSlots::SetText(list.slots[0].name, std::string(46, 'a') + "\xC3\xA9");   // 48 bytes: the 2-byte character does not fit
	CHECK(MarkerSlots::GetText(list.slots[0].name) == std::string(46, 'a'));
	MarkerSlots::SetText(list.slots[0].name, std::string(45, 'a') + "\xC3\xA9x");
	CHECK(MarkerSlots::GetText(list.slots[0].name) == std::string(45, 'a') + "\xC3\xA9");
	MarkerSlots::SetText(list.slots[0].tiledValue, std::string(100, 'z'));
	CHECK(MarkerSlots::GetText(list.slots[0].tiledValue).size() == 63);

	// Full at 64
	while (list.Add("m", 0) >= 0) {}
	CHECK(list.Count() == MarkerSlots::Max && list.Duplicate(0) == -1 && MarkerSlots::GetText(list.slots[63].name) == "m 61");

	// Not a list (an object saved before the Markers window): empty, and editing does nothing
	MarkerSlots bad;
	std::memset(&bad, 0xAB, sizeof(bad));
	CHECK(!bad.IsValid() && bad.Count() == 0 && bad.Add("x", 0) == -1 && bad.Remove(0) == -1);

	// The map pin: transparent around it, hot spot on its tip
	const Picture pin = MapPin();
	CHECK(pin.ok() && pin.w == MapPinSize && pin.h == MapPinSize && pin.hotX == kPinX && pin.hotY == kPinY);
	CHECK(pin.px[0] == 0 && pin.px[(size_t)kPinY * pin.w + kPinX - 1] == 0xFFAE2929);
}

// The Markers window's list: each marker is set up by the first object that has it
static void testMarkerProperties() {
	newApp("a");
	{
		EDITDATA ed = newObject(200, 100);
		RunObject obj;
		Extension ext(&obj, &ed, nullptr);
		CHECK(ext.session->pictures.empty() && ext.session->knownMarkers.empty() && ext.session->markers.rules.empty());   // a new object has none
	}
	newApp("a");
	{
		EDITDATA ed = newObject(200, 100);
		ed.markers.magic = 0;   // not a marker list (cannot happen once Fusion upgraded the object): ignored
		ed.markers.count = 3;
		RunObject obj;
		Extension ext(&obj, &ed, nullptr);
		CHECK(ext.session->knownMarkers.empty());
	}
	newApp("a");
	DarkEdif::Surface::Bank()[10] = { 2, 2, fusion(0x0000FF), fusion(0x0000FF), fusion(0x0000FF), fusion(0x0000FF) };
	DarkEdif::Surface::Bank()[11] = { 2, 2, fusion(0x00FF00), fusion(0x00FF00), fusion(0x00FF00), fusion(0x00FF00) };
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	addMarker(ed.markers, "Chest", 10, 0, MarkerSlots::ShowByClass, "CHEST");
	addMarker(ed.markers, "Player", 11, 3);
	addMarker(ed.markers, "", 11, 4);
	addMarker(ed.markers, "chest", 11, 4);
	addMarker(ed.markers, "door", 0, 4, MarkerSlots::ShowByName, "door");
	addMarker(ed.markers, "lost", 99, 0);
	addMarker(ed.markers, "empty rule", 0, 9, MarkerSlots::ShowByClass, "");   // no text: no rule; unknown visibility: the default
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	const auto& m = ext.session->markers;
	CHECK(ext.session->pictures.size() == 2 && ext.session->pictures.count("chest") && ext.session->pictures["chest"].hotX == 1);   // the mock has no image hot spots: the centre
	CHECK(m.visibilityOf("chest") == minimap::MarkerVisibility::Always && m.visibilityOf("player") == minimap::MarkerVisibility::AlwaysAtEdge && m.visibilityOf("door") == minimap::MarkerVisibility::Hidden);
	CHECK(m.rules.size() == 2 && m.rules[0].matchBy == minimap::MarkerRule::Class && m.rules[0].value == "CHEST" && m.rules[0].marker == "Chest" && m.rules[1].matchBy == minimap::MarkerRule::Name);
	CHECK(std::string(ext.LastError()).find("'lost'") != std::string::npos && ext.session->knownMarkers.count("lost") == 1);
	CHECK(ext.session->knownMarkers.size() == 5 && m.visibilityOf("empty rule") == minimap::MarkerVisibility::SpotDiscovered);
	CHECK(std::string(ext.MarkerNameOfTiledObject(9, _T(""))) == "Chest" && std::string(ext.MarkerNameOfTiledObject(5, _T(""))) == "door");
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXPosFromMapXPos(68), ext.MinimapYPosFromMapYPos(20)) == fusion(0x0000FF));   // shown before anything is discovered
	setVisibility(ext, "chest", 4);

	// The next frame: an object with the same marker names changes nothing; a new name is added
	mockRunHeader().app.frame.name = "b";
	EDITDATA ed2 = newObject(200, 100);
	ed2.Props.values["World file"] = "data/test.world";
	addMarker(ed2.markers, "CHEST", 11, 0, MarkerSlots::ShowByClass, "save");
	addMarker(ed2.markers, "save", 11, 0);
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
	ext.LoadWorldFile(_T("data/test.world"));
	for (int i = 0; i < 3; ++i) { ext.SetCurrentMap(_T("a")); ext.Handle(); }
	clearFrame();
	ext.Display();
	int drawn = 0;
	for (int y = 20; y < 120; ++y) { for (int x = 10; x < 210; ++x) { drawn += at(x, y) != 0; } }
	CHECK(drawn > 1000 && std::string(ext.CurrentMap()) == "a" && ext.IsMapDiscovered(_T("a")));   // as visited needs no player
	CHECK(ext.style.everywhere.fill == 0x4070B0 && ext.style.everywhere.outline == 0xE0E8FF && ext.style.outlineWidth == 1 && ext.style.showWalls);
	// Sight needs the player
	ext.ResetExploration();
	ext.SetRevealMode(_T("Sight"));
	ext.Handle();
	CHECK(ext.TotalExploredPercent() == 0);
}

// "Keep view inside" (World by default) and the zoom range
static void testViewLimits() {
	newApp("A");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	CHECK(ext.keepInside == 1 && ext.minZoom == 0 && ext.maxZoom == 0);
	double wx, wy, ww, wh;
	CHECK(ext.world().bounds(wx, wy, ww, wh));
	// Zoom 2: the minimap shows 100 x 50 world pixels; the view stops at the world's edges
	ext.SetZoom(2);
	ext.CentreViewOn(-1000, -1000);
	CHECK(ext.view.centerX == wx + 50 && ext.view.centerY == wy + 25);
	ext.CentreViewOn(5000, 5000);
	CHECK(ext.view.centerX == wx + ww - 50 && ext.view.centerY == wy + wh - 25);
	ext.PanBy(-100000, 0);
	CHECK(ext.view.centerX == wx + 50);
	// Smaller than the minimap: centred
	ext.ZoomBy(0.01f);
	CHECK(ext.view.centerX == wx + ww / 2 && ext.view.centerY == wy + wh / 2);
	// Zoom range
	ext.SetViewLimits(0.5f, 1, _T("World"));
	CHECK(ext.CurrentZoom() == 0.5f);
	ext.SetZoom(5);
	CHECK(ext.CurrentZoom() == 1);
	ext.ZoomBy(0.1f);
	CHECK(ext.CurrentZoom() == 0.5f);
	ext.FitWholeWorldInView();
	CHECK(std::abs(ext.CurrentZoom() - 0.625f) < 1e-4f);
	ext.SetViewLimits(0.7f, 0, _T("world"));
	ext.FitWholeWorldInView();
	CHECK(std::abs(ext.CurrentZoom() - 0.7f) < 1e-4f);
	ext.SetViewLimits(0, 0, _T("the world"));
	CHECK(std::string(ext.LastError()).find("Set view limits") != std::string::npos && ext.keepInside == 1);
	// Nothing: anywhere
	ext.SetViewLimits(0, 0, _T("nothing"));
	ext.SetZoom(2);
	ext.CentreViewOn(-1000, -1000);
	CHECK(ext.view.centerX == -1000 && ext.view.centerY == -1000);
	// Discovered area: nothing discovered yet, so no limit; then the box around the discovered tiles
	ext.SetViewLimits(0, 0, _T("discovered area"));
	CHECK(ext.view.centerX == -1000);
	RunObject player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 44; player.ho.y = 44;
	ext.SetPlayerObject(&player, _T(""));
	ext.SetRevealMode(_T("sight"));   // sight: a part of map a
	ext.Handle();
	double ex, ey, ew, eh;
	CHECK(minimap::discoveredBounds(ext.world(), ex, ey, ew, eh) && ex >= 0 && ew < 160 && eh <= 80);
	ext.SetZoom(8);   // 25 x 12.5 world pixels
	ext.CentreViewOn(1000, 1000);
	CHECK(ext.view.centerX == ex + ew - 12.5 && ext.view.centerY == ey + eh - 6.25);
	// Following the player keeps to the limits too
	ext.KeepViewCentredOnPlayer();
	player.ho.x = 9; player.ho.y = 9;
	ext.Handle();
	CHECK(ext.view.centerX == std::max(9.0, ex + 12.5) && ext.view.centerY == std::max(9.0, ey + 6.25));
	// Properties
	newApp("A");
	EDITDATA ed2 = newObject(200, 100);
	ed2.Props.values["World file"] = "data/test.world";
	ed2.Props.values["Minimum zoom"] = "0.75";
	ed2.Props.values["Maximum zoom"] = "3";
	ed2.Props.values["Keep view inside"] = "Discovered area";
	Extension ext2(&obj, &ed2, nullptr);
	CHECK(ext2.minZoom == 0.75f && ext2.maxZoom == 3 && ext2.keepInside == 2 && ext2.CurrentZoom() == 0.75f);
}

// "On map/section discovered" and "On map/section entered"; LastDiscoveredMapName$ / LastDiscoveredSectionName$
static void testMapTriggers() {
	newApp("A");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Reveal mode"] = "Sight";
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	std::vector<std::string> fired;
	ext.Runtime.onEvent = [&](int id) {
		const auto entered = [&]() { return ext.world().maps[ext.enteredMap].name; };   // the player's map (the current map in a one-map frame)
		if (id == CondId::OnMapDiscovered) { fired.push_back("discovered " + std::string(ext.LastDiscoveredMapName())); }
		if (id == CondId::OnMapEntered) { fired.push_back("entered " + entered()); }
		if (id == CondId::OnSectionDiscovered) { fired.push_back("section discovered " + std::string(ext.LastDiscoveredSectionName()) + " by " + ext.LastDiscoveredMapName()); }
		if (id == CondId::OnSectionEntered) { fired.push_back("section entered " + ext.world().maps[ext.enteredMap].section); }
	};
	CHECK(ext.OnMapEntered() && ext.OnMapDiscovered() && ext.OnSectionEntered() && ext.OnSectionDiscovered());
	RunObject player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 44; player.ho.y = 44;
	ext.SetPlayerObject(&player, _T(""));
	ext.Handle();
	CHECK((fired == std::vector<std::string>{ "section discovered castle by a", "discovered a", "section entered castle", "entered a" }));
	fired.clear();
	ext.Handle();
	CHECK(fired.empty());
	// Into map b (world x 160..240): discovered, then entered; same section (castle), so no section events
	player.ho.x = 200; player.ho.y = 40;
	ext.Handle();
	CHECK((fired == std::vector<std::string>{ "discovered b", "entered b" }));
	fired.clear();
	// Back to a: entered only. Outside every map: nothing
	player.ho.x = 44;
	ext.Handle();
	player.ho.x = 1000;
	ext.Handle();
	CHECK((fired == std::vector<std::string>{ "entered a" }));
	CHECK(std::string(ext.LastDiscoveredMapName()) == "b" && std::string(ext.LastDiscoveredSectionName()) == "castle");   // kept after the events
	CHECK(std::string(ext.CurrentMap()) == "a" && std::string(ext.CurrentSection()) == "castle");
	fired.clear();
	// Reveal actions fire "On map discovered" on the next Handle()
	ext.RevealMap(_T("c"));
	ext.RevealSection(_T("castle"));
	CHECK(fired.empty());
	ext.Handle();
	CHECK((fired == std::vector<std::string>{ "section discovered caves by c", "discovered c" }));
	CHECK(std::string(ext.LastDiscoveredMapName()) == "c" && std::string(ext.LastDiscoveredSectionName()) == "caves");
	fired.clear();
	// Loading an exploration does not fire; resetting it and discovering again does
	const std::string saved = ext.ExplorationAsText();
	ext.ResetExploration();
	CHECK(std::string(ext.LastDiscoveredMapName()).empty() && std::string(ext.LastDiscoveredSectionName()).empty());
	ext.Handle();
	CHECK(fired.empty());
	ext.LoadExplorationFromText(saved.c_str());
	ext.Handle();
	CHECK(fired.empty());
	ext.ResetExploration();
	player.ho.x = 44;
	ext.Handle();
	CHECK((fired == std::vector<std::string>{ "section discovered castle by a", "discovered a", "section entered castle", "entered a" }));   // back from outside
	fired.clear();
	// Resetting while the player stands in a map discovers it again, but the player did not come in again
	ext.ResetExploration();
	ext.Handle();
	ext.Handle();
	CHECK((fired == std::vector<std::string>{ "section discovered castle by a", "discovered a" }));
	fired.clear();
	// Out of every map and back: entered again, each time
	for (int i = 0; i < 2; ++i)
	{
		player.ho.x = 1000;
		ext.Handle();
		player.ho.x = 44;
		ext.Handle();
		ext.Handle();
	}
	CHECK((fired == std::vector<std::string>{ "section entered castle", "entered a", "section entered castle", "entered a" }));
	fired.clear();
	// Another section and back (map c is under a: caves)
	player.ho.y = 84;
	ext.Handle();
	player.ho.y = 44;
	ext.Handle();
	CHECK((fired == std::vector<std::string>{ "section discovered caves by c", "discovered c", "section entered caves", "entered c", "section entered castle", "entered a" }));
	fired.clear();
	// A new object (next frame, same world): the player's map is entered, but not its section, which the player did not leave;
	// maps found earlier do not fire again
	Extension next(&obj, &ed, nullptr);
	next.Runtime.onEvent = ext.Runtime.onEvent;
	next.SetPlayerObject(&player, _T(""));
	next.Handle();
	CHECK((fired == std::vector<std::string>{ "entered a" }));
	// After a reset at the start of a frame (a new game), the section is entered again
	fired.clear();
	Extension newGame(&obj, &ed, nullptr);
	newGame.Runtime.onEvent = ext.Runtime.onEvent;
	newGame.ResetExploration();
	newGame.SetPlayerObject(&player, _T(""));
	newGame.Handle();
	CHECK((fired == std::vector<std::string>{ "section discovered castle by a", "discovered a", "section entered castle", "entered a" }));
	// Without a player object: the current map counts as entered
	fired.clear();
	Extension noPlayer(&obj, &ed, nullptr);
	noPlayer.Runtime.onEvent = [&](int id) { if (id == CondId::OnMapEntered) { fired.push_back("entered " + std::string(noPlayer.CurrentMap()) + " " + noPlayer.CurrentSection()); } };
	noPlayer.Handle();
	CHECK((fired == std::vector<std::string>{ "entered a castle" }));
}

// "Object overlaps marker on minimap" and the expressions for markers on the minimap
static void testMarkersOnMinimap() {
	newApp("A");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Keep view inside"] = "Nothing";
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	ext.SetZoom(1);
	ext.CentreViewOn(68, 20);   // the chest (Tiled object 9) in the middle of the minimap
	ext.AddMarkerOnTiledObjects(_T("class"), _T("chest"), _T("Chest"));
	setVisibility(ext, "chest", 0);   // always
	ext.Handle();
	ext.Display();
	const int cx = ext.MinimapXPosFromMapXPos(68), cy = ext.MinimapYPosFromMapYPos(20);
	CHECK(cx == 110 && cy == 70);
	CHECK(std::string(ext.MarkerNameAtMinimapPos(cx, cy)) == "Chest" && ext.TiledObjectIDAtMinimapPos(cx, cy) == 9);
	CHECK(std::string(ext.MarkerNameAtMinimapPos(cx + 40, cy)).empty() && ext.TiledObjectIDAtMinimapPos(cx + 40, cy) == -1);
	// The pin: its box is around the hot spot
	CHECK(ext.TiledObjectIDAtMinimapPos(cx - kPinX, cy - kPinY) == 9 && ext.TiledObjectIDAtMinimapPos(cx - kPinX - 1, cy) == -1);
	CHECK(ext.TiledObjectXPosInItsMap(9, _T("")) == 68 && ext.TiledObjectYPosInItsMap(9, _T("a")) == 20 && ext.TiledObjectXPosInItsMap(42, _T("")) == 0 && ext.TiledObjectXPosInItsMap(9, _T("zz")) == 0);

	// Two pointer objects (OI 1): one on the chest, one away from it
	MockSelection::Instances().clear();
	MockSelection::Selected().clear();
	MockSelection::Qualifiers().clear();
	RunObject on, off, other;
	on.ho.oi = off.ho.oi = 1;
	other.ho.oi = 2;
	on.ho.x = cx; on.ho.y = cy; on.ho.imgW = on.ho.imgH = 1;
	off.ho.x = cx + 40; off.ho.y = cy; off.ho.imgW = off.ho.imgH = 1;
	other.ho.x = cx - 3; other.ho.y = cy - 3; other.ho.imgW = other.ho.imgH = 4;
	MockSelection::Instances()[1] = { &on, &off };
	MockSelection::Instances()[2] = { &other };
	CHECK(ext.ObjectOverlapsMarker(1, _T("")));
	CHECK((MockSelection::Selected()[1] == std::vector<RunObject*>{ &on }));
	MockSelection::Selected().clear();
	CHECK(ext.ObjectOverlapsMarker(1, _T("CHEST")));
	MockSelection::Selected().clear();
	CHECK(!ext.ObjectOverlapsMarker(1, _T("door")) && MockSelection::Selected().empty());   // no hit: selection left as it was
	// An object box (image size around the hot spot) that touches the marker's picture
	off.ho.x = cx + 20; off.ho.imgW = 40; off.ho.hotX = 30;
	CHECK(ext.ObjectOverlapsMarker(1, _T("chest")) && MockSelection::Selected()[1].size() == 2);
	off.ho.x = cx + 40; off.ho.imgW = 1; off.ho.hotX = 0;
	MockSelection::Selected().clear();
	// Earlier conditions of the event narrowed the selection: only those instances are tested
	MockSelection::Selected()[1] = { &off };
	CHECK(!ext.ObjectOverlapsMarker(1, _T("")));
	MockSelection::Selected().clear();
	// A qualifier (OI list with bit 0x8000): each of its types keeps its own hits
	MockSelection::Qualifiers()[(short)0x8001] = { 1, 2 };
	CHECK(ext.ObjectOverlapsMarker((short)0x8001, _T("chest")));
	CHECK((MockSelection::Selected()[1] == std::vector<RunObject*>{ &on }) && (MockSelection::Selected()[2] == std::vector<RunObject*>{ &other }));
	MockSelection::Selected().clear();

	// The player's marker on top of the chest: it is the one that counts
	RunObject player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 68; player.ho.y = 20;
	ext.SetPlayerObject(&player, _T("Player"));
	setVisibility(ext, "player", 0);
	ext.Handle();
	ext.Display();
	CHECK(std::string(ext.MarkerNameAtMinimapPos(cx, cy)) == "Player" && ext.TiledObjectIDAtMinimapPos(cx, cy) == 9);
	CHECK(!ext.ObjectOverlapsMarker(1, _T("chest")) && ext.ObjectOverlapsMarker(1, _T("player")));
	MockSelection::Selected().clear();
	// Hidden markers are not drawn, so they do not count
	setVisibility(ext, "player", 4);
	setVisibility(ext, "chest", 4);
	ext.Handle();
	ext.Display();
	CHECK(!ext.ObjectOverlapsMarker(1, _T("")) && std::string(ext.MarkerNameAtMinimapPos(cx, cy)).empty() && ext.TiledObjectIDAtMinimapPos(cx, cy) == -1);
	// Out of view: neither
	setVisibility(ext, "chest", 0);
	ext.CentreViewOn(-1000, 0);
	ext.Handle();
	ext.Display();
	CHECK(ext.markersToDraw.empty() && !ext.ObjectOverlapsMarker(1, _T("")));
	// Not drawn in the last frame (Fusion does not call Display() for a hidden object): nothing counts
	ext.CentreViewOn(68, 20);
	ext.Handle();
	ext.Display();
	CHECK(ext.TiledObjectIDAtMinimapPos(cx, cy) == 9);
	ext.Handle();
	ext.Handle();
	CHECK(ext.TiledObjectIDAtMinimapPos(cx, cy) == -1 && !ext.ObjectOverlapsMarker(1, _T("")));
	Edif::Runtime::Objects().erase(1);
}

// The Overlapped marker expressions: the marker the last true 'Object overlaps marker on minimap' found, for this frame only
static void testOverlappedMarker() {
	newApp("A");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Keep view inside"] = "Nothing";
	RunObject obj;
	obj.ho.x = 0; obj.ho.y = 0;
	Extension ext(&obj, &ed, nullptr);
	ext.SetZoom(0.5);
	ext.CentreViewOn(152, 24);   // Tiled object 8, near the right side of map a (b is 8 map pixels, 4 minimap pixels away)
	CHECK(ext.CurrentViewCentreXPos() == 152 && ext.CurrentViewCentreYPos() == 24);
	ext.ChangeTiledObjectMarker(8, _T("Gate"), _T("a"));
	setVisibility(ext, "gate", 0);
	ext.Handle();
	ext.Display();
	const auto none = [&] {
		return std::string(ext.OverlappedMarkerName()).empty() && ext.OverlappedMarkerTiledObjectID() == -1 && std::string(ext.OverlappedMarkerMapName()).empty()
			&& std::string(ext.OverlappedMarkerSectionName()).empty() && ext.OverlappedMarkerXPosInItsMap() == 0 && ext.OverlappedMarkerYPosInItsMap() == 0;
	};
	CHECK(none());
	const int cx = ext.MinimapXPosFromMapXPos(152), cy = ext.MinimapYPosFromMapYPos(24);

	// The pointer touches the right side of the pin, over map b: the marker is still in map a
	MockSelection::Instances().clear();
	MockSelection::Selected().clear();
	MockSelection::Qualifiers().clear();
	RunObject pointer;
	pointer.ho.oi = 1;
	pointer.ho.x = cx + 6; pointer.ho.y = cy - 4; pointer.ho.imgW = pointer.ho.imgH = 1;
	MockSelection::Instances()[1] = { &pointer };
	CHECK(ext.MapXPosFromMinimapXPos(pointer.ho.x) >= 160);   // the pointer is over map b
	CHECK(!ext.ObjectOverlapsMarker(1, _T("chest")) && none());   // a false condition finds nothing
	CHECK(ext.ObjectOverlapsMarker(1, _T("gate")));
	CHECK(std::string(ext.OverlappedMarkerName()) == "Gate" && ext.OverlappedMarkerTiledObjectID() == 8);
	CHECK(std::string(ext.OverlappedMarkerMapName()) == "a" && std::string(ext.OverlappedMarkerSectionName()) == "castle");
	CHECK(ext.OverlappedMarkerXPosInItsMap() == 152 && ext.OverlappedMarkerYPosInItsMap() == 24);
	// A later false condition in the same frame keeps them
	CHECK(!ext.ObjectOverlapsMarker(1, _T("chest")) && ext.OverlappedMarkerTiledObjectID() == 8);
	// Cleared on the next frame, even while the overlap goes on (the condition is then true again)
	ext.Handle();
	ext.Display();
	CHECK(none());
	CHECK(ext.ObjectOverlapsMarker(1, _T("")) && ext.OverlappedMarkerTiledObjectID() == 8);
	ext.Handle();
	CHECK(none());

	// The player's marker (not a Tiled object): the map under it, and no Tiled object ID
	RunObject player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 170; player.ho.y = 30;   // in map b (the current map is a, at 0,0)
	ext.SetPlayerObject(&player, _T("Player"));
	setVisibility(ext, "player", 0);
	ext.CentreViewOn(170, 30);
	ext.Handle();
	ext.Display();
	pointer.ho.x = ext.MinimapXPosFromMapXPos(170); pointer.ho.y = ext.MinimapYPosFromMapYPos(30) - 2;
	CHECK(ext.ObjectOverlapsMarker(1, _T("player")));
	CHECK(std::string(ext.OverlappedMarkerName()) == "Player" && ext.OverlappedMarkerTiledObjectID() == -1);
	CHECK(std::string(ext.OverlappedMarkerMapName()) == "b" && std::string(ext.OverlappedMarkerSectionName()) == "castle");
	CHECK(ext.OverlappedMarkerXPosInItsMap() == 10 && ext.OverlappedMarkerYPosInItsMap() == 30);
	// Outside every map: the name only
	player.ho.x = 500; player.ho.y = 500;
	ext.CentreViewOn(500, 500);
	ext.Handle();
	ext.Display();
	pointer.ho.x = ext.MinimapXPosFromMapXPos(500); pointer.ho.y = ext.MinimapYPosFromMapYPos(500) - 2;
	CHECK(ext.ObjectOverlapsMarker(1, _T("player")) && std::string(ext.OverlappedMarkerName()) == "Player");
	CHECK(std::string(ext.OverlappedMarkerMapName()).empty() && ext.OverlappedMarkerTiledObjectID() == -1 && ext.OverlappedMarkerXPosInItsMap() == 0);
	MockSelection::Selected().clear();
	Edif::Runtime::Objects().erase(1);

	// The view centre is in the current map's pixels, as 'Centre view on' takes them
	ext.SetCurrentMap(_T("b"));
	ext.Handle();
	ext.CentreViewOn(-3, 41);
	CHECK(ext.CurrentViewCentreXPos() == -3 && ext.CurrentViewCentreYPos() == 41 && ext.view.centerX == 157);
	ext.PanBy(10, 0);
	CHECK(ext.CurrentViewCentreXPos() == -3 + 20);   // 10 minimap pixels at zoom 0.5
}

// A single Tiled map loaded without a .world file: it is the current map whatever the frame is called
static void testSingleMap() {
	newApp("Level 1");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/a.tmx";
	ed.Props.values["Reveal mode"] = "Sight";
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	CHECK(ext.world().maps.size() == 1 && std::string(ext.CurrentMap()) == "a" && std::string(ext.CurrentSection()) == "castle");
	CHECK(std::string(ext.CurrentWorld()) == "data/a.tmx" && std::string(ext.LastError()).empty());
	RunObject player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 44; player.ho.y = 44;
	ext.SetPlayerObject(&player, _T(""));
	ext.Handle();
	CHECK(ext.IsMapDiscovered(_T("")) && ext.MapExploredPercent(_T("a")) > 5 && ext.TotalExploredPercent() == ext.MapExploredPercent(_T("")));
	clearFrame();
	ext.Display();
	CHECK(at(ext.MinimapXPosFromMapXPos(44) + 2, ext.MinimapYPosFromMapYPos(44)) != 0);
	// Saved and loaded like a world
	const std::string saved = DarkEdif::TStringToUTF8(ext.ExplorationAsText());
	ext.ResetExploration();
	CHECK(!ext.IsMapDiscovered(_T("")));
	ext.LoadExplorationFromText(DarkEdif::UTF8ToTString(saved).c_str());
	CHECK(ext.IsMapDiscovered(_T("")) && std::string(ext.LastError()).empty());
	// Then a world: the frame name picks the map again
	ext.LoadWorldFile(_T("data/test.world"));
	CHECK(ext.world().maps.size() == 5 && std::string(ext.CurrentMap()).empty() && !std::string(ext.LastError()).empty());
	ext.LoadWorldFile(_T("data/b.tmx"));
	CHECK(ext.world().maps.size() == 1 && std::string(ext.CurrentMap()) == "b");
	ext.LoadWorldFile(_T("data/missing.tmj"));
	CHECK(ext.world().maps.empty() && std::string(ext.LastError()).find("missing.tmj") != std::string::npos);
	Edif::Runtime::Objects().erase(1);
}

// Two minimap objects share the world: when one loads another world, the other follows it (its current map, its caches)
static void testSharedWorldReload() {
	newApp("c");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	RunObject hud, pause;
	Extension a(&hud, &ed, nullptr), b(&pause, &ed, nullptr);
	CHECK(std::string(b.CurrentMap()) == "c" && b.currentMap == 2);
	b.Handle();
	b.Display();
	a.LoadWorldFile(_T("data/b.tmx"));
	// b's current map is the one map of the new world, as if it had loaded it
	CHECK(b.world().maps.size() == 1 && std::string(b.CurrentMap()) == "b");
	CHECK(!b.IsMapDiscovered(_T("")) && b.MapExploredPercent(_T("")) == 0);
	b.RevealMap(_T(""));
	b.Handle();
	b.Display();
	CHECK(b.IsMapDiscovered(_T("")) && std::string(b.CurrentSection()) == "castle");
	CHECK(b.MinimapXPosFromMapXPos(0) == b.MinimapXPosFromMapXPos(0));
	// Back to the world: b finds its frame's map again
	a.LoadWorldFile(_T("data/test.world"));
	CHECK(std::string(b.CurrentMap()) == "c");
	b.Handle();
	b.Display();
}

// World and exploration expressions; the minimap is only drawn again when something changed
static void testWorldExpressions() {
	newApp("A");
	EDITDATA ed = newObject(200, 100);
	ed.Props.values["World file"] = "data/test.world";
	ed.Props.values["Reveal mode"] = "Sight";
	RunObject obj;
	obj.ho.x = 10; obj.ho.y = 20;
	Extension ext(&obj, &ed, nullptr);
	CHECK(std::string(ext.CurrentWorld()) == "data/test.world");
	CHECK(ext.MapExploredPercent(_T("")) == 0 && ext.SectionExploredPercent(_T("")) == 0);
	CHECK(std::string(ext.SectionNameAtMinimapPos(ext.MinimapXPosFromMapXPos(44), ext.MinimapYPosFromMapYPos(44))).empty());   // not discovered yet
	RunObject player;
	player.fixed = 1;
	Edif::Runtime::Objects()[1] = &player;
	player.ho.x = 44; player.ho.y = 44;
	ext.SetPlayerObject(&player, _T(""));
	ext.Handle();
	const float inA = ext.MapExploredPercent(_T("")), castle = ext.SectionExploredPercent(_T(""));
	CHECK(inA > 5 && inA < 100 && ext.MapExploredPercent(_T("A")) == inA && ext.MapExploredPercent(_T("b")) == 0 && ext.MapExploredPercent(_T("zz")) == 0);
	CHECK(castle > 0 && castle < inA && ext.SectionExploredPercent(_T("Castle")) == castle && ext.SectionExploredPercent(_T("caves")) == 0);
	CHECK(ext.TotalExploredPercent() < castle);
	CHECK(std::string(ext.SectionNameAtMinimapPos(ext.MinimapXPosFromMapXPos(44), ext.MinimapYPosFromMapYPos(44))) == "castle" && std::string(ext.SectionNameAtMinimapPos(ext.MinimapXPosFromMapXPos(200), ext.MinimapYPosFromMapYPos(40))).empty());

	// Drawn again only when something changed; the same picture is put on the frame each time
	clearFrame();
	ext.Display();
	const long long r = ext.redraws;
	const std::uint32_t px = at(ext.MinimapXPosFromMapXPos(44) + 2, ext.MinimapYPosFromMapYPos(44));
	CHECK(px == fusion(0x4070B0));
	clearFrame();
	ext.Handle();
	ext.Display();
	CHECK(ext.redraws == r && at(ext.MinimapXPosFromMapXPos(44) + 2, ext.MinimapYPosFromMapYPos(44)) == px);
	ext.SetColoursEverywhere(bgr(0x00FF00), -1);
	ext.Display();
	CHECK(ext.redraws == r + 1 && at(ext.MinimapXPosFromMapXPos(44) + 2, ext.MinimapYPosFromMapYPos(44)) == fusion(0x00FF00));
	ext.SetMinimapBackground(bgr(0x101010), 50);
	ext.Display();
	CHECK(ext.redraws == r + 2);
	ext.ZoomBy(2);
	ext.Display();
	CHECK(ext.redraws == r + 3);
	RunObject green;
	makeImage(green, 3, 0x00FF00);
	setPicture(ext, "anything", green);   // a marker picture changed, but no marker shown uses it
	ext.Display();
	CHECK(ext.redraws == r + 3 && ext.markersToDraw.empty());
	ext.TurnOffTiledObjectCollision(5, _T(""));   // the door opens: more is discovered
	ext.Handle();
	ext.Display();
	CHECK(ext.redraws == r + 4);
	ext.Display();
	CHECK(ext.redraws == r + 4);
	Edif::Runtime::Objects().erase(1);
}

// The minimap keeps its picture between frames and paints only what changed (minimap::ScrollCanvas). Random frames move
// the view by whole and part pixels, zoom, resize, walk the player (sight reveal), open and close a door, reveal maps and
// change the look and the markers. After each frame the picture must be exactly the one painted from scratch.
static void testPaintsOnlyWhatChanged() {
	for (const char* worldFile : { "data/test.world", "data/tiles/tiles.world" }) {
		newApp("a");
		EDITDATA ed = newObject(120, 80);
		ed.Props.values["World file"] = worldFile;
		ed.Props.values["Reveal mode"] = "Sight";
		ed.Props.values["Keep view inside"] = "Nothing";
		RunObject objA, objB, player, thing;
		player.fixed = 1;
		thing.fixed = 2;
		Edif::Runtime::Objects()[1] = &player;
		Edif::Runtime::Objects()[2] = &thing;
		makeImage(player, 1, 0xFF00FF);
		makeImage(thing, 2, 0x00FFFF);
		Extension scrolled(&objA, &ed, nullptr), fresh(&objB, &ed, nullptr);
		Extension* both[] = { &scrolled, &fresh };
		for (Extension* e : both) {
			e->SetCurrentMap(_T(""));
			e->SetPlayerObject(&player, _T("Player"));
			e->AddMarkerOnFusionObject(_T("Thing"), &thing);
			e->AddMarkerOnTiledObjects(_T("class"), _T("chest"), _T("Chest"));
			setPicture(*e, "player", player);
			setPicture(*e, "thing", thing);
			setVisibility(*e, "chest", 3);   // kept at the edge when out of view
		}
		const double zooms[] = { 0.03, 0.11, 0.25, 0.5, 0.7, 1, 1.3, 2, 3.7 };
		unsigned seed = 12345;
		const auto random = [&](int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (unsigned)n); };
		player.ho.x = 44; player.ho.y = 44;
		thing.ho.x = 100; thing.ho.y = 30;
		int painted = 0, mismatches = 0;
		for (int frame = 0; frame < 1500 && mismatches == 0; ++frame) {
			const int what = random(20);
			std::string did;
			if (what < 8) {   // the view moves a little (whole and part minimap pixels)
				const double dx = (random(41) - 20) / 4.0, dy = (random(41) - 20) / 4.0;
				for (Extension* e : both) { e->view.centerX += dx / e->view.zoom; e->view.centerY += dy / e->view.zoom; }
				did = "pan";
			} else if (what == 8) {
				const double z = zooms[random(9)];
				for (Extension* e : both) { e->SetZoom((float)z); }
				did = "zoom";
			} else if (what == 9) {   // jumps far
				const int x = random(400) - 100, y = random(160) - 20;
				for (Extension* e : both) { e->view.centerX = x; e->view.centerY = y; }
				did = "jump";
			} else if (what == 10) {
				const int w = 20 + random(140), h = 10 + random(100);
				for (Extension* e : both) { e->SetMinimapSize(w, h); }
				did = "size";
			} else if (what < 14) {   // the player walks
				player.ho.x = std::clamp(player.ho.x + random(17) - 8, -80, 250);
				player.ho.y = std::clamp(player.ho.y + random(17) - 8, 0, 120);
				thing.ho.x = std::clamp(thing.ho.x + random(9) - 4, -80, 250);
				did = "walk";
			} else if (what == 14) {
				random(2) ? scrolled.TurnOffTiledObjectCollision(5, _T("a")) : scrolled.TurnOnTiledObjectCollision(5, _T("a"));
				did = "door";
			} else if (what == 15) {
				const TCHAR* maps[] = { _T("a"), _T("b"), _T("c"), _T("d"), _T("t1"), _T("t4") };
				scrolled.RevealMap(maps[random(6)]);
				did = "reveal";
			} else if (what == 16) {
				const int c = random(3), colour = bgr(0x102030 * (1 + random(5))), fill = random(101), outline = random(101);
				for (Extension* e : both) {
					if (c == 0) { e->SetColoursEverywhere(colour, -1); }
					if (c == 1) { e->SetOpacity(fill, outline); }
					if (c == 2) { e->SetMinimapBackground(bgr(0x101010), fill); }
				}
				did = "look";
			} else if (what == 17) {
				const int t = random(4), walls = random(2), width = random(4);
				for (Extension* e : both) {
					if (t == 0) { e->ShowTiledLayersAsRoomBackground(_T("")); }
					if (t == 1) { e->ShowFillColourOnly(); }
					if (t == 2) { e->SetMinimapDetail(walls ? _T("tiles with collisions") : _T("tiles without collisions")); }
					if (t == 3) { e->SetOutlineWidth(width); }
				}
				did = "style";
			} else if (what == 18) {
				const int m = random(3), opacity = random(101);
				for (Extension* e : both) { m == 0 ? e->MakeMarkerInvisible(_T("Thing")) : m == 1 ? e->MakeMarkerReappear(_T("Thing")) : e->SetUnexploredOpacity(opacity); }
				did = "markers";
			} else {
				if (random(8) == 0) { scrolled.ResetExploration(); }
				did = "still";
			}
			for (Extension* e : both) { e->Handle(); }
			const long long before = scrolled.redraws;
			scrolled.Display();
			painted += scrolled.redraws != before;
			fresh.canvas.repaintAll();
			fresh.Display();
			if (scrolled.canvas.pixels != fresh.canvas.pixels) {
				++mismatches;
				size_t i = 0;
				while (scrolled.canvas.pixels[i] == fresh.canvas.pixels[i]) { ++i; }
				std::printf("  %s frame %d (%s, zoom %g, %dx%d): pixel (%d,%d) is %08X, painted from scratch %08X\n", worldFile, frame, did.c_str(),
					scrolled.view.zoom, scrolled.canvas.width, scrolled.canvas.height, (int)(i % scrolled.canvas.width), (int)(i / scrolled.canvas.width),
					scrolled.canvas.pixels[i], fresh.canvas.pixels[i]);
			}
		}
		CHECK(mismatches == 0);
		CHECK(painted > 300 && painted < 1500);   // not every frame: still frames paint nothing
		Edif::Runtime::Objects().clear();
	}
}

// Writes a world of `maps` maps (32 x 32 pixels each, side by side) into the temporary folder. The names are long, so that
// using one after it was freed shows up. `section(i)`: the section of each map.
static std::string writeWorld(const std::string& name, int maps, const std::function<std::string(int)>& section = {}, const std::string& inside = "") {
	const std::string folder = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/minimap_test_";
	std::string list;
	for (int i = 0; i < maps; ++i) {
		const std::string map = name + "_a_map_with_quite_a_long_name_" + std::to_string(i) + ".tmx";
		std::ofstream(folder + map) << "<map width=\"4\" height=\"4\" tilewidth=\"8\" tileheight=\"8\"><properties><property name=\"section\" value=\""
			<< (section ? section(i) : std::string()) << "\"/></properties>" << inside << "</map>";
		list += (i ? "," : "") + ("{\"fileName\":\"minimap_test_" + map + "\",\"x\":" + std::to_string(i * 32) + ",\"y\":0,\"width\":32,\"height\":32}");
	}
	std::ofstream(folder + name + ".world") << "{\"maps\":[" << list << "]}";
	return folder + name + ".world";
}

// Events run the game's actions at once: those may load another world, reset the exploration or load a save in the middle of
// what Handle() reports
static void testActionsInsideEvents() {
	const std::string six = writeWorld("six", 6, [](int i) { return "a section with a long name too " + std::to_string(i / 2); });
	const std::string two = writeWorld("two", 2);
	for (const int eventId : { CondId::OnMapDiscovered, CondId::OnSectionDiscovered, CondId::OnMapEntered, CondId::OnSectionEntered }) {
		for (const std::string& next : { two, std::string("no such.world"), std::string("reset"), std::string("load") }) {
			newApp("anything");
			EDITDATA ed = newObject(200, 100);
			RunObject obj, player;
			player.fixed = 1;
			player.ho.x = 10; player.ho.y = 10;
			Edif::Runtime::Objects()[1] = &player;
			Extension ext(&obj, &ed, nullptr), other(&obj, &ed, nullptr);
			for (Extension* e : { &ext, &other }) { e->SetCurrentMap(_T("")); e->SetPlayerObject(&player, _T("")); }
			ext.LoadWorldFile(six.c_str());
			const std::string empty = ext.ExplorationAsText();
			int left = 1, entered = 0;
			ext.Runtime.onEvent = [&](int id) {
				CHECK(id == CondId::OnError || !std::string(ext.LastDiscoveredMapName()).empty() || !ext.world().isLoaded() || id == CondId::OnMapEntered || id == CondId::OnSectionEntered);
				entered += id == CondId::OnMapEntered;
				if (id != eventId || left-- <= 0) { return; }
				if (next == "reset") { ext.ResetExploration(); }
				else if (next == "load") { ext.LoadExplorationFromText(empty.c_str()); }
				else { ext.LoadWorldFile(next.c_str()); }
			};
			ext.RevealWholeWorld();
			for (int i = 0; i < 4; ++i) { ext.Handle(); other.Handle(); ext.Display(); other.Display(); }
			CHECK(left <= 0);
			CHECK(ext.world().maps.size() == (next == two ? 2u : next == "no such.world" ? 0u : 6u));
			// The player's map is always entered: again in the new world, once when only the exploration changed
			if (next == "reset" || next == "load") { CHECK(entered == 1); }
			else if (next == two) { CHECK(entered == (eventId == CondId::OnMapEntered ? 2 : 1)); }
			CHECK(ext.currentMap == (ext.world().isLoaded() ? -1 : -2));
		}
	}
}

// Whole-world mode (Set current map with a blank name) lasts when a world fails to load, and an unknown name changes nothing
static void testCurrentMapKept() {
	const std::string six = writeWorld("six", 6);
	newApp("anything");
	EDITDATA ed = newObject(200, 100);
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	ext.LoadWorldFile(six.c_str());
	CHECK(ext.currentMap == -2 && ext.lastError.find("'Set current map' action") != std::string::npos);
	ext.SetCurrentMap(_T("nope"));
	CHECK(ext.currentMap == -2 && !ext.currentMapByAction);
	ext.SetCurrentMap(_T(""));
	CHECK(ext.currentMap == -1);
	ext.LoadWorldFile(_T("no such.world"));
	CHECK(ext.currentMap == -2 && std::string(ext.ExplorationAsText()).empty());
	ext.LoadWorldFile(six.c_str());
	CHECK(ext.currentMap == -1);
	ext.SetCurrentMap(ext.world().maps[3].name.c_str());
	CHECK(ext.currentMap == 3);
	ext.SetCurrentMap(_T("nope"));
	CHECK(ext.currentMap == 3);
	ext.LoadWorldFile(_T("no such.world"));
	ext.LoadWorldFile(six.c_str());
	CHECK(ext.currentMap == 3);
	// Before the world is loaded, too
	newApp("anything");
	Extension early(&obj, &ed, nullptr);
	early.SetCurrentMap(_T(""));
	early.LoadWorldFile(six.c_str());
	CHECK(early.currentMap == -1 && early.pendingErrors.empty());
}

// Saving without a world must not replace a good save with an empty one
static void testSaveWithoutWorld() {
	newApp("a");
	EDITDATA ed = newObject(200, 100);
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	const std::string file = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/minimap_test_save.txt";
	std::ofstream(file) << "a good save";
	ext.SaveExploration(file.c_str());
	std::string kept;
	CHECK(Extension::ReadFile(file, kept) && kept == "a good save" && ext.lastError.find("no world is loaded") != std::string::npos);
	ext.LoadExploration(file.c_str());
	CHECK(ext.lastError.find("no world is loaded") != std::string::npos && ext.lastError.find("Load exploration") == 0);
}

// A new object has no Tiled names: nothing of the maps counts as a collision, a section or a colour, and rooms are plain
static void testNoTiledNames() {
	newApp("A");
	EDITDATA ed = newObject(200, 100, false);
	ed.Props.values["World file"] = "data/test.world";
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	const minimap::PropertyNames& n = ext.world().names;
	CHECK(n.collisionLayers.empty() && n.solidObject.empty() && n.section.empty() && n.fillColor.empty() && n.outlineColor.empty());
	ext.Handle();
	ext.Display();
	ext.world().ensureAllLoaded();
	CHECK(ext.OnMapEntered() && ext.IsMapDiscovered(_T("a")) && ext.pendingErrors.empty());
	for (const minimap::Map& m : ext.world().maps) {
		CHECK(m.section.empty() && !m.hasFillColor && !m.hasOutlineColor);
		for (int y = 0; y < m.rows; ++y) { for (int x = 0; x < m.cols; ++x) { if (m.isSolid(x, y)) { CHECK(!"solid tile"); } } }
	}
	ext.TurnOnTiledObjectCollision(5, _T("a"));   // an object can still be turned on by its ID
	CHECK(ext.world().states[0].solidOverrides.at(5));
	ext.AssignTiledCollisionLayers(_T("Collision"));
	CHECK(ext.world().ensureLoaded(0) && ext.world().maps[0].isSolid(0, 0));
}

// Names of Tiled layers and properties given before the world is loaded count, also for the worlds this object loads later
static void testTiledNamesBeforeLoad() {
	newApp("a");
	EDITDATA ed = newObject(200, 100);
	RunObject obj;
	Extension ext(&obj, &ed, nullptr);
	ext.AssignTiledCollisionLayers(_T("Walls"));
	ext.AssignSectionProperty(_T("zone"));
	ext.ShowTiledLayersAsRoomBackground(_T("Ground"));
	ext.LoadWorldFile(_T("data/test.world"));
	CHECK(ext.world().names.collisionLayers == "Walls" && ext.world().names.section == "zone" && ext.world().names.backgroundLayers == "Ground");
	CHECK(ext.world().ensureLoaded(4) && ext.world().maps[4].isSolid(0, 0) && ext.world().ensureLoaded(0) && ext.world().maps[0].section.empty());
	const unsigned read = ext.world().mapsRead;
	ext.AssignTiledCollisionLayers(_T("Walls"));   // the same again, for example every frame: the maps are not read again
	CHECK(ext.world().maps[0].loaded && ext.world().mapsRead == read);
	ext.LoadWorldFile(writeWorld("two", 2).c_str());
	CHECK(ext.world().names.collisionLayers == "Walls");
}

// The object that loaded the world may be gone (another frame) when the world reads its next map
static void testReadsAfterLoaderIsGone() {
	const std::string six = writeWorld("six", 6);
	newApp("anything");
	EDITDATA ed = newObject(200, 100);
	RunObject obj;
	auto first = std::make_unique<Extension>(&obj, &ed, nullptr);
	first->LoadWorldFile(six.c_str());
	first.reset();
	Extension second(&obj, &ed, nullptr);
	CHECK(second.world().maps.size() == 6 && !second.world().maps[5].loaded);
	for (int i = 0; i < 6; ++i) { second.Handle(); }   // one map a frame
	CHECK(second.world().maps[5].loaded && second.world().maps[5].loadError.empty());
}

// A section is discovered once, also when the maps discovered earlier (in a loaded save) were not read yet
static void testSectionDiscoveredOnce() {
	const std::string six = writeWorld("six", 6, [](int i) { return i < 3 ? "caves" : "castle"; });
	std::string saved;
	for (int run = 0; run < 2; ++run) {
		newApp("anything");
		EDITDATA ed = newObject(200, 100);
		RunObject obj;
		Extension ext(&obj, &ed, nullptr);
		int sections = 0;
		ext.Runtime.onEvent = [&](int id) { sections += id == CondId::OnSectionDiscovered; };
		ext.SetCurrentMap(_T(""));
		ext.SetRevealMode(_T("by action only"));
		ext.LoadWorldFile(six.c_str());
		if (run == 0) {
			ext.RevealMap(ext.world().maps[2].name.c_str());
			ext.Handle();
			CHECK(sections == 1);
			saved = ext.ExplorationAsText();
			continue;
		}
		ext.LoadExplorationFromText(saved.c_str());
		CHECK(!ext.world().maps[2].loaded);
		ext.RevealMap(ext.world().maps[0].name.c_str());
		ext.Handle();
		CHECK(sections == 0);   // the caves were discovered in the save
		ext.RevealMap(ext.world().maps[4].name.c_str());
		ext.Handle();
		CHECK(sections == 1);
	}
}

// A game that does everything at random: every action, also from inside the events that the extension runs; two minimaps;
// frames that end (the objects are destroyed and made again) and restarts. After each frame the minimap, painted only where
// something changed, must be the one painted from scratch, and the events must keep to their rules.
// MINIMAP_LONG_TESTS=1 tests/run_ext.sh: 100 runs instead of 6
static void testRandomGame() {
	const std::string folder = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp");
	const std::string worlds[] = { "data/test.world", "data/test.world", "data/tiles/tiles.world", "data/a.tmx", "data/maze/maze.world", "data/empty.world", "no such.world",
		writeWorld("sections", 12, [](int i) { return "section " + std::to_string(i / 3); }) };
	const std::string mapNames[] = { "", "a", "b", "c", "d", "e", "nowhere", "sections_a_map_with_quite_a_long_name_4" };
	const std::string markers[] = { "", "chest", "door", "player", "Unknown" };
	const std::string values[] = { "chest", "door", "Door", "Save", "" };
	const std::string details[] = { "tiles with collisions", "tiles without collisions", "screens" };
	const std::string modes[] = { "as visited", "sight", "by action only" };
	const std::string layers[] = { "", "Collision", "Walls", "Ground" };
	for (unsigned seed = 1; seed <= (std::getenv("MINIMAP_LONG_TESTS") ? 100u : 6u); ++seed) {
		std::mt19937 random(seed);
		const auto R = [&](int n) { return (int)(random() % (unsigned)n); };
		const auto pick = [&](const auto& list) { return list[R((int)std::size(list))].c_str(); };
		newApp("A");
		RunObject objs[2], player, enemies[3];
		std::map<int, RunObject*>& objects = Edif::Runtime::Objects();
		player.fixed = 1;
		makeImage(player, 900, 0x00FF00);
		objects[1] = &player;
		for (int i = 0; i < 3; ++i) { enemies[i].fixed = 2 + i; objects[2 + i] = &enemies[i]; }
		EDITDATA ed = newObject(120, 90);
		addMarker(ed.markers, "chest", 0, 0, 1, "chest");
		addMarker(ed.markers, "door", 900, 3, 1, "Door");
		addMarker(ed.markers, "player", 900, 0);
		std::unique_ptr<Extension> ext[2];
		// The event rules
		unsigned replaced = 0;
		std::set<std::string> discovered, sectionsDiscovered;
		std::string saved;
		int depth = 0;
		std::function<void()> act;
		const auto create = [&](int i) {
			objs[i].ho.x = 5 + i * 150; objs[i].ho.y = 7;
			ext[i] = std::make_unique<Extension>(&objs[i], &ed, nullptr);
			Extension* const e = ext[i].get();
			if (replaced != e->session->replaced) { replaced = e->session->replaced; discovered.clear(); sectionsDiscovered.clear(); }
			e->Runtime.onEvent = [&, e, i](int id) {
				if (i == 0 && replaced != e->session->replaced) { replaced = e->session->replaced; discovered.clear(); sectionsDiscovered.clear(); }
				if (i == 0 && id == CondId::OnMapDiscovered) { CHECK(discovered.insert(e->LastDiscoveredMapName()).second); }
				if (i == 0 && id == CondId::OnSectionDiscovered) { CHECK(sectionsDiscovered.insert(minimap::lowerCase(e->LastDiscoveredSectionName())).second); }
				if (id == CondId::OnMapEntered) { CHECK(e->enteredMap >= 0 && e->enteredMap < (int)e->world().maps.size()); }
				if (id == CondId::OnSectionEntered) { CHECK(!e->enteredSection.empty()); }
				if (id == CondId::OnError) { CHECK(!std::string(e->LastError()).empty()); }
				if (depth < 2 && R(3) == 0) { ++depth; act(); --depth; }
			};
		};
		act = [&]() {
			Extension& e = *ext[R(2)];
			switch (R(46)) {
				case 0: e.LoadWorldFile(pick(worlds)); break;
				case 1: e.SetCurrentMap(pick(mapNames)); break;
				case 2: e.MakeMarkerInvisible(pick(markers)); break;
				case 3: e.MakeMarkerReappear(pick(markers)); break;
				case 4: e.AddMarkerOnTiledObjects(R(2) ? "class" : "name", pick(values), pick(markers)); break;
				case 5: e.ChangeTiledObjectMarker(R(12), pick(markers), pick(mapNames)); break;
				case 6: e.AddMarkerOnFusionObject(pick(markers), &enemies[R(3)]); break;
				case 7: e.RemoveMarkerFromFusionObject(&enemies[R(3)]); break;
				case 8: case 9: e.SetPlayerObject(&player, pick(markers)); break;
				case 10: case 11: e.RevealMap(pick(mapNames)); break;
				case 12: e.RevealSection(R(2) ? "section 1" : "castle"); break;
				case 13: if (R(3) == 0) { e.RevealWholeWorld(); } break;
				case 14: e.ResetExploration(); break;
				case 15: case 16: e.SetRevealMode(pick(modes)); break;
				case 17: e.SetMinimapDetail(pick(details)); break;
				case 18: e.ShowTiledLayersAsRoomBackground(pick(layers)); break;
				case 19: e.ShowFillColourOnly(); break;
				case 20: e.SetColoursEverywhere(R(0x1000000), R(3) ? R(0x1000000) : -1); break;
				case 21: e.SetSectionColours("castle", R(0x1000000), -1); break;
				case 22: e.SetMapColours(pick(mapNames), R(3) ? R(0x1000000) : -1, R(0x1000000)); break;
				case 23: e.SetOpacity(R(101), R(101)); break;
				case 24: e.SetOutlineWidth(R(5)); break;
				case 25: e.SetUnexploredOpacity(R(101)); break;
				case 26: e.SetMinimapBackground(R(0x1000000), R(101)); break;
				case 27: if (R(4) == 0) { e.AssignTiledCollisionLayers(pick(layers)); } break;
				case 28: if (R(4) == 0) { e.AssignSectionProperty(R(2) ? "section" : "zone"); } break;
				case 29: e.TurnOnTiledObjectCollision(R(12), pick(mapNames)); break;
				case 30: e.TurnOffTiledObjectCollision(R(12), pick(mapNames)); break;
				case 31: e.SetZoom((float)(1 + R(200)) / 50); break;
				case 32: e.ZoomBy(R(2) ? 1.25f : 0.8f); break;
				case 33: case 34: e.PanBy(R(41) - 20, R(41) - 20); break;
				case 35: e.CentreViewOn(R(400) - 100, R(300) - 100); break;
				case 36: e.KeepViewCentredOnPlayer(); break;
				case 37: e.StopCentringViewOnPlayer(); break;
				case 38: e.FitWholeWorldInView(); break;
				case 39: e.SetViewLimits(R(2) ? 0.0f : 0.2f, R(2) ? 0.0f : 3.0f, R(2) ? "discovered area" : "nothing"); break;
				case 40: e.SetMinimapSize(20 + R(110), 20 + R(110)); break;
				case 41: e.SaveExploration((folder + "/minimap_random_save.txt").c_str()); break;
				case 42: e.LoadExploration((folder + "/minimap_random_save.txt").c_str()); break;
				case 43: saved = e.ExplorationAsText(); break;
				case 44: e.LoadExplorationFromText(saved.c_str()); break;
				case 45: if (R(2)) { objects.erase(1); } else { objects[1] = &player; } break;
			}
		};
		create(0);
		create(1);
		for (int frame = 0; frame < 1500; ++frame) {
			for (int n = R(3); n > 0; --n) { act(); }
			if (R(40) == 0) { player.ho.x = R(1200) - 200; player.ho.y = R(400) - 100; }   // jumps, also out of the world
			else { player.ho.x += R(9) - 4; player.ho.y += R(9) - 4; }
			for (RunObject& o : enemies) { o.ho.x += R(5) - 2; o.ho.y += R(5) - 2; }
			mockRunHeader().winX = std::max(0, player.ho.x - 320);
			mockRunHeader().winY = std::max(0, player.ho.y - 240);
			for (int i = 0; i < 2; ++i) { objs[i].ho.x = mockRunHeader().winX + 5 + i * 150; objs[i].ho.y = mockRunHeader().winY + 7; }
			for (auto& e : ext) { e->Handle(); }
			if (R(8) == 0) { continue; }   // Fusion can skip drawing a frame
			for (unsigned read = ~0u; read != ext[0]->world().mapsRead;) {   // drawing can read a map, whose markers come a frame later
				read = ext[0]->world().mapsRead;
				clearFrame(0xFF102030);
				for (auto& e : ext) { e->Display(); }
			}
			const std::vector<std::uint32_t> shown = DarkEdif::Surface::CreateFromMainWindow(nullptr).px;
			if (R(5) == 0) {
				for (auto& e : ext) { e->canvas = minimap::ScrollCanvas(); e->renderer = minimap::Renderer(); }
				clearFrame(0xFF102030);
				for (auto& e : ext) { e->Display(); }
				CHECK(shown == DarkEdif::Surface::CreateFromMainWindow(nullptr).px);
			}
			Extension& e = *ext[R(2)];
			const float percent = e.TotalExploredPercent();
			CHECK(percent >= 0 && percent <= 100);
			MockSelection::Instances()[0] = { &player };
			e.ObjectOverlapsMarker(0, "");
			e.OverlappedMarkerMapName(); e.OverlappedMarkerXPosInItsMap();
			e.MapNameAtMinimapPos(R(320), R(240)); e.TiledObjectIDAtMinimapPos(R(320), R(240)); e.MarkerNameOfTiledObject(R(12), pick(mapNames));
			e.AreAllMapsInWorldDiscovered(); e.IsPositionDiscovered(R(400), R(200)); e.SectionExploredPercent("");
			if (R(50) == 0) {   // what was discovered survives saving and loading
				const std::string text = e.ExplorationAsText();
				e.LoadExplorationFromText(text.c_str());
				CHECK(text == e.ExplorationAsText());
			}
			e.Runtime.strings.clear();
			if (R(100) == 0) {   // the next Fusion frame: all objects are destroyed, then made again
				for (auto& o : ext) { o.reset(); }
				MockSelection::Selected().clear();
				if (R(4) == 0) {   // or the application restarts
					newApp("A");
					objects[1] = &player;
					for (RunObject& o : enemies) { objects[o.fixed] = &o; }
					replaced = 0; discovered.clear(); sectionsDiscovered.clear();
				}
				mockRunHeader().app.frame.name = pick(mapNames);
				create(0);
				create(1);
			}
		}
		for (auto& e : ext) { e.reset(); }
		MockSelection::Selected().clear();
		MockSelection::Instances().clear();
	}
}

int main() {
	DarkEdif::Properties::titles = PropId::Titles;
	testJsonMatchesCpp();
	testNoWorld();
	testFrameMap();
	testFrames();
	testWholeWorld();
	testMapBackground();
	testMarkerSlots();
	testMarkerProperties();
	testUserEvents();
	testViewLimits();
	testMapTriggers();
	testMarkersOnMinimap();
	testOverlappedMarker();
	testSingleMap();
	testSharedWorldReload();
	testWorldExpressions();
	testPaintsOnlyWhatChanged();
	testActionsInsideEvents();
	testCurrentMapKept();
	testSaveWithoutWorld();
	testNoTiledNames();
	testTiledNamesBeforeLoad();
	testReadsAfterLoaderIsGone();
	testSectionDiscoveredOnce();
	testRandomGame();
	newApp("");   // frees the last shared world
	for (Extension::Session* s : retiredSessions()) { delete s; }
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
