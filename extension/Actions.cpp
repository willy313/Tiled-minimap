#include "Common.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>

using minimap::lowerCase;
static std::string U8(const TCHAR* s) { return DarkEdif::TStringToUTF8(s ? s : _T("")); }
// Fusion colours are 0x00BBGGRR; the core works in 0xRRGGBB. -1 (none) stays -1.
static std::int32_t FromFusionColor(int c) { return c < 0 ? -1 : (std::int32_t)(((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF)); }

// A choice given as a word (e.g. "sight"): its index in `words`, or -1. Letter case and spaces at the ends are ignored.
static int Choice(const TCHAR* text, std::initializer_list<const char*> words)
{
	std::string s = lowerCase(U8(text));
	const size_t b = s.find_first_not_of(" \t"), e = s.find_last_not_of(" \t");
	s = b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
	int i = 0;
	for (const char* w : words)
	{
		if (s == w)
			return i;
		++i;
	}
	return -1;
}

///
/// WORLD
///

// The same world file as the one already loaded (by this frame or an earlier one) keeps everything that was discovered.
void Extension::LoadWorldFile(const TCHAR* path)
{
	const std::string p = U8(path);
	if (session->world.isLoaded() && session->worldPath == p)
		return AttachWorld(true);
	std::string error;
	++session->replaced;
	session->world.names = tiledNames;
	session->world.compressPictures = compressBackground;
	session->reportedMapErrors.clear();
	session->reportedPictureErrors.clear();
	session->worldPath.clear();
	session->lastDiscoveredMap.clear();
	session->lastDiscoveredSection.clear();
	session->enteredSection.clear();
	const bool loaded = session->world.load(p, &Extension::ReadFile, error);
	if (loaded)
		session->worldPath = p;
	else
		SetError(error);
	ForEachMinimap([&](Extension& e) { e.WorldReplaced(loaded); });
}

void Extension::SetCurrentMap(const TCHAR* name)
{
	const std::string n = U8(name);
	int map = -1;   // the whole world
	if (!n.empty() && world().isLoaded())
	{
		map = world().findMap(n);
		if (map < 0)
			return SetError("Set current map: there is no map called '" + n + "' in the world.");
	}
	currentMapByAction = true;
	if (!world().isLoaded())
		currentMapName = n;   // found when the world is loaded
	else
		SetCurrentMapIndex(map);
}

///
/// MARKERS
///

void Extension::MakeMarkerInvisible(const TCHAR* name)
{
	const std::string m = lowerCase(U8(name));
	if (m.empty())
		return SetError("Make marker invisible: give the marker name.");
	session->markers.invisible.insert(m);
}

void Extension::MakeMarkerReappear(const TCHAR* name) { session->markers.invisible.erase(lowerCase(U8(name))); }

void Extension::AddMarkerOnTiledObjects(const TCHAR* matchBy, const TCHAR* value, const TCHAR* marker)
{
	const int by = Choice(matchBy, { "class", "name" });
	if (by < 0)
		return SetError("Add marker on Tiled objects: match by \"class\" or \"name\".");
	if (U8(value).empty())
		return SetError("Add marker on Tiled objects: give the class or name to match.");
	session->markers.changeRule(by, U8(value), U8(marker));
}

void Extension::ChangeTiledObjectMarker(int id, const TCHAR* marker, const TCHAR* map)
{
	const int r = MapParam(map, "Change marker on Tiled object");
	if (r >= 0 && CheckObject(r, id, "Change marker on Tiled object"))
		world().setObjectMarker(r, id, U8(marker));
}

// Fusion runs an action with an object parameter once for each selected instance: one marker per instance.
void Extension::AddMarkerOnFusionObject(const TCHAR* marker, RunObject* object)
{
	if (!object)
		return;
	const int fixed = Runtime.FixedFromRunObjPtr(object);
	const std::string m = U8(marker);
	const auto it = std::find_if(objectMarkers.begin(), objectMarkers.end(), [&](const ObjectMarker& o) { return o.fixed == fixed; });
	if (it != objectMarkers.end())
		it->marker = m;
	else
		objectMarkers.push_back({ fixed, m, 0, 0 });
	UpdateObjects();
}

void Extension::RemoveMarkerFromFusionObject(RunObject* object)
{
	if (!object)
		return;
	const int fixed = Runtime.FixedFromRunObjPtr(object);
	objectMarkers.erase(std::remove_if(objectMarkers.begin(), objectMarkers.end(), [&](const ObjectMarker& o) { return o.fixed == fixed; }), objectMarkers.end());
}

///
/// EXPLORATION
///

void Extension::SetPlayerObject(RunObject* object, const TCHAR* marker)
{
	playerFixed = object ? Runtime.FixedFromRunObjPtr(object) : 0;
	playerMarker = U8(marker);   // as given (MarkerNameAtMinimapPos$ gives it back); matched ignoring letter case
	explorer.invalidate();
	UpdateObjects();   // conditions and expressions of the same event see the new position
}

void Extension::RevealMap(const TCHAR* map)
{
	const int r = MapParam(map, "Reveal map");
	if (r >= 0)
		minimap::revealMap(world(), r);
}

void Extension::RevealSection(const TCHAR* section) { minimap::revealSection(world(), U8(section)); }
void Extension::RevealWholeWorld() { minimap::revealAll(world()); }

void Extension::ResetExploration()
{
	minimap::resetReveal(world());
	session->markers.invisible.clear();   // a new game: every marker drawn again
	ReplaceExploration();
	session->lastDiscoveredMap.clear();
	session->lastDiscoveredSection.clear();
}

void Extension::SetRevealMode(const TCHAR* text)
{
	const int mode = Choice(text, { "as visited", "sight", "by action only" });
	if (mode < 0)
		return SetError("Set reveal mode: use \"as visited\", \"sight\" or \"by action only\".");
	explorer.mode = (minimap::RevealMode)mode;
	explorer.invalidate();
}

///
/// STYLE
///

void Extension::SetColoursEverywhere(int fill, int outline) { style.everywhere = { FromFusionColor(fill), FromFusionColor(outline) }; }

void Extension::SetSectionColours(const TCHAR* section, int fill, int outline)
{
	const std::string n = lowerCase(U8(section));
	if (n.empty())
		return SetError("Set section colours: give the section name.");
	style.sections[n] = { FromFusionColor(fill), FromFusionColor(outline) };
}

void Extension::SetMapColours(const TCHAR* map, int fill, int outline)
{
	const int r = MapParam(map, "Set map colours");
	if (r >= 0)
		style.maps[lowerCase(world().maps[r].name)] = { FromFusionColor(fill), FromFusionColor(outline) };
}

void Extension::SetOutlineWidth(int width) { style.outlineWidth = std::max(0, width); }
void Extension::SetUnexploredOpacity(int opacity) { style.knownOpacity = std::clamp(opacity, 0, 100); }

void Extension::ShowFillColourOnly() { style.tileBackground = false; }

void Extension::ShowTiledLayersAsRoomBackground(const TCHAR* layers)
{
	style.tileBackground = true;
	const std::string names = U8(layers);
	tiledNames.backgroundLayers = names;
	if (names != world().names.backgroundLayers)
	{
		world().names.backgroundLayers = names;
		world().forgetPictures();   // made again with the new layers when next drawn
		session->reportedPictureErrors.clear();
	}
}

// Minimap detail: the property's three choices, as show walls and block size
void Extension::SetMinimapDetail(const TCHAR* text)
{
	const int detail = Choice(text, { "tiles with collisions", "tiles without collisions", "screens" });
	if (detail < 0)
		return SetError("Set minimap detail: use \"tiles with collisions\", \"tiles without collisions\" or \"screens\".");
	style.showWalls = detail == 0;
	style.blockTiles = detail == 2 ? 0 : 1;   // 0: blocks the size of the Fusion window
}

void Extension::SetOpacity(int fill, int outline)
{
	style.fillOpacity = std::clamp(fill, 0, 100);
	style.outlineOpacity = std::clamp(outline, 0, 100);
}

void Extension::SetMinimapBackground(int color, int opacity)
{
	background = (std::uint32_t)std::max(0, FromFusionColor(color));
	backgroundOpacity = std::clamp(opacity, 0, 100);
}

///
/// COLLISIONS
///

void Extension::SetObjectSolid(int id, const TCHAR* map, bool solid, const char* what)
{
	const int r = MapParam(map, what);
	if (r < 0 || !CheckObject(r, id, what))
		return;
	world().setObjectSolid(r, id, solid);
	ForEachMinimap([](Extension& e) { e.explorer.invalidate(); });   // sight may now reach further
}

void Extension::TurnOnTiledObjectCollision(int id, const TCHAR* map) { SetObjectSolid(id, map, true, "Turn on Tiled object collision"); }
void Extension::TurnOffTiledObjectCollision(int id, const TCHAR* map) { SetObjectSolid(id, map, false, "Turn off Tiled object collision"); }

///
/// ASSIGN TILED PROPERTIES
///

// Kept for the next world this object loads. The maps of this world are read again; what was discovered is kept.
void Extension::AssignTiledName(std::string minimap::PropertyNames::* name, const TCHAR* value)
{
	tiledNames.*name = U8(value);
	if (world().names.*name == tiledNames.*name)
		return;
	world().names.*name = tiledNames.*name;
	world().forgetMaps();
	ForEachMinimap([](Extension& e) { e.explorer.invalidate(); });
}

void Extension::AssignTiledCollisionLayers(const TCHAR* names) { AssignTiledName(&minimap::PropertyNames::collisionLayers, names); }
void Extension::AssignTiledCollisionObjectProperty(const TCHAR* name) { AssignTiledName(&minimap::PropertyNames::solidObject, name); }
void Extension::AssignSectionProperty(const TCHAR* name) { AssignTiledName(&minimap::PropertyNames::section, name); }
void Extension::AssignFillColourProperty(const TCHAR* name) { AssignTiledName(&minimap::PropertyNames::fillColor, name); }
void Extension::AssignOutlineColourProperty(const TCHAR* name) { AssignTiledName(&minimap::PropertyNames::outlineColor, name); }

///
/// VIEW
///

// Each view action applies the view limits at once, so expressions of the same event see the result
void Extension::SetZoom(float zoom)
{
	if (zoom > 0 && std::isfinite(zoom))
		view.zoom = zoom;
	ClampView();
}

void Extension::ZoomBy(float factor)
{
	if (factor > 0 && std::isfinite(factor))
		view.zoom *= factor;
	ClampView();
}

void Extension::PanBy(int dx, int dy)
{
	view.centerX += dx / view.zoom;
	view.centerY += dy / view.zoom;
	ClampView();
}

void Extension::CentreViewOn(int x, int y)
{
	ToWorld(x, y, view.centerX, view.centerY);
	ClampView();
}

void Extension::KeepViewCentredOnPlayer() { followPlayer = true; }
void Extension::StopCentringViewOnPlayer() { followPlayer = false; }

void Extension::FitWholeWorldInView()
{
	double x, y, w, h;
	view.width = viewW;
	view.height = viewH;
	if (world().bounds(x, y, w, h))
		view.fit(x, y, w, h);
	ClampView();
}

void Extension::SetMinimapSize(int w, int h)
{
	viewW = std::clamp(w, 1, kMaxMinimapSize);
	viewH = std::clamp(h, 1, kMaxMinimapSize);
	view.width = viewW;
	view.height = viewH;
	if (rdPtr)
		rdPtr->get_rHo()->SetSize(viewW, viewH);
	ClampView();
}

void Extension::SetViewLimits(float minimum, float maximum, const TCHAR* keepText)
{
	const int keep = Choice(keepText, { "nothing", "world", "discovered area" });
	if (keep < 0)
		return SetError("Set view limits: keep view inside \"nothing\", \"world\" or \"discovered area\".");
	minZoom = std::isfinite(minimum) ? std::max(0.0f, minimum) : 0.0f;
	maxZoom = std::isfinite(maximum) ? std::max(0.0f, maximum) : 0.0f;
	keepInside = keep;
	ClampView();
}

///
/// SAVE
///

void Extension::SaveExploration(const TCHAR* path)
{
	const std::tstring p = path ? path : _T("");
	if (p.empty())
		return SetError("Save exploration: give a file path.");
	if (!world().isLoaded())   // there is nothing to save: an older save in that file must stay
		return SetError("Save exploration: no world is loaded.");
	// Written next to the file, then put in its place: if the game stops while saving, the last save is still whole
	std::error_code ec;
	const std::filesystem::path file(p), part(p + _T(".part"));
	if (file.has_parent_path())
		std::filesystem::create_directories(file.parent_path(), ec);
	bool ok;
	{
		std::ofstream f(part, std::ios::binary | std::ios::trunc);
		ok = f && (f << minimap::saveState(world(), session->markers)) && f.flush();
	}
	if (ok)
		std::filesystem::rename(part, file, ec), ok = !ec;
	if (!ok)
	{
		std::filesystem::remove(part, ec);
		SetError("Save exploration: could not write the file " + U8(path) + ".");
	}
}

void Extension::LoadExploration(const TCHAR* path)
{
	std::string text;
	if (!ReadFile(U8(path), text))
		return SetError("Load exploration: could not read the file " + U8(path) + ".");
	LoadExplorationText(text);
}

void Extension::LoadExplorationFromText(const TCHAR* text) { LoadExplorationText(U8(text)); }

void Extension::LoadExplorationText(const std::string& text)
{
	if (!world().isLoaded())
		return SetError("Load exploration: no world is loaded. Load the world file first.");
	std::string warning;
	if (!minimap::loadState(world(), session->markers, text, warning))
		return SetError("Load exploration: this is not a saved exploration (from Save exploration or Get exploration as text).");
	if (!warning.empty())
		SetError("Load exploration: " + warning);
	ReplaceExploration();   // loaded maps do not fire "On map discovered"
}
