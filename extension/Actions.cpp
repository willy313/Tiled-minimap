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
void Extension::LoadWorld(const TCHAR* path)
{
	const std::string p = U8(path);
	if (session->world.isLoaded() && session->worldPath == p)
		return AttachWorld(true);
	std::string error;
	session->world.names = startNames;
	session->reportedMapErrors.clear();
	session->reportedPictureErrors.clear();
	session->worldPath.clear();
	if (!session->world.load(p, [this](const std::string& f, std::string& out) { return ReadFile(f, out); }, error))
	{
		currentMap = -2;
		renderer.clear();
		return SetError(error);
	}
	session->worldPath = p;
	session->lastDiscoveredMap.clear();
	session->lastDiscoveredSection.clear();
	enteredMap = -2;
	enteredSection.clear();
	exploredBounds.clear();
	AttachWorld(true);
	SyncDiscovered();
}

void Extension::SetCurrentMap(const TCHAR* name)
{
	const std::string n = U8(name);
	mapMode = MapMode::ByAction;
	if (n.empty())
		return SetCurrentMapIndex(-1);
	if (!world().isLoaded())
	{
		currentMapName = n;   // found when the world is loaded
		return;
	}
	const int r = world().findRoom(n);
	if (r < 0)
		return SetError("Set current map: there is no map called '" + n + "' in the world.");
	SetCurrentMapIndex(r);
}

///
/// MARKERS
///

// Copies the Active object's current image (animation frame).
void Extension::SetMarkerImage(const TCHAR* name, RunObject* object)
{
	const std::string marker = lowerCase(U8(name));
	if (marker.empty())
		return SetError("Set marker image: give the marker a name.");
	if (!object || !object->get_roc())
		return SetError("Set marker image '" + marker + "': the object has no image (use an Active object).");
	const int imageId = object->get_roc()->get_image();
	// The object's hot spot, if it belongs to this image; else the image's own
	HeaderObject* ho = object->get_rHo();
	const int hx = ho->get_ImgXSpot(), hy = ho->get_ImgYSpot(), w = ho->get_ImgWidth(), h = ho->get_ImgHeight();
	const bool hotSpotFits = w > 0 && h > 0 && hx >= 0 && hy >= 0 && hx <= w && hy <= h;
	if (!SetPicture(marker, (std::uint16_t)imageId, hotSpotFits ? hx : -1, hotSpotFits ? hy : -1))
		return SetError("Set marker image '" + marker + "': could not copy image " + std::to_string(imageId) + " of the object.");
	Session::Picture& pic = session->pictures[marker];
	if (hotSpotFits && (pic.w != w || pic.h != h))
		pic.hotX = pic.w / 2, pic.hotY = pic.h / 2;   // the object's size is not this image's
}

void Extension::SetMarkerVisibility(const TCHAR* name, int visibility)
{
	if (visibility < 0 || visibility > 4)
		return SetError("Set marker visibility: use 0 (always), 1 (when its map is discovered), 2 (when its position is discovered), 3 (always, kept at the edge) or 4 (hidden).");
	session->markers.visibility[lowerCase(U8(name))] = (minimap::MarkerVisibility)visibility;
}

void Extension::MakeMarkerInvisible(const TCHAR* name)
{
	const std::string m = lowerCase(U8(name));
	if (m.empty())
		return SetError("Make marker invisible: give the marker name.");
	session->markers.invisible.insert(m);
}

void Extension::MakeMarkerReappear(const TCHAR* name) { session->markers.invisible.erase(lowerCase(U8(name))); }

void Extension::ShowTiledObjects(const TCHAR* matchBy, const TCHAR* value, const TCHAR* marker)
{
	const int by = Choice(matchBy, { "class", "name" });
	if (by < 0)
		return SetError("Add marker on Tiled objects: match by \"class\" or \"name\".");
	if (U8(value).empty())
		return SetError("Add marker on Tiled objects: give the class or name to match.");
	session->markers.setRule(by, U8(value), U8(marker));
}

void Extension::SetTiledObjectMarker(int id, const TCHAR* marker, const TCHAR* map)
{
	const int r = MapParam(map, "Change marker on Tiled object");
	if (r >= 0 && CheckObject(r, id, "Change marker on Tiled object"))
		world().setObjectMarker(r, id, U8(marker));
}

void Extension::SetPlayerObject(RunObject* object, const TCHAR* marker)
{
	playerFixed = object ? Runtime.FixedFromRunObjPtr(object) : 0;
	playerMarker = U8(marker);   // as given (MarkerOnMinimapAt$ gives it back); matched ignoring letter case
	explorer.invalidate();
	UpdateObjects();   // conditions and expressions of the same event see the new position
}

// Fusion runs an action with an object parameter once for each selected instance: one marker per instance.
void Extension::ShowMarkerAtObject(const TCHAR* marker, RunObject* object)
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

void Extension::RemoveMarkerAtObject(RunObject* object)
{
	if (!object)
		return;
	const int fixed = Runtime.FixedFromRunObjPtr(object);
	objectMarkers.erase(std::remove_if(objectMarkers.begin(), objectMarkers.end(), [&](const ObjectMarker& o) { return o.fixed == fixed; }), objectMarkers.end());
}

///
/// REVEAL
///

void Extension::RevealMap(const TCHAR* map)
{
	const int r = MapParam(map, "Reveal map");
	if (r >= 0)
		minimap::revealRoom(world(), r);
}

void Extension::RevealSection(const TCHAR* section) { minimap::revealSection(world(), U8(section)); }
void Extension::RevealAll() { minimap::revealAll(world()); }

void Extension::ResetExploration()
{
	minimap::resetReveal(world());
	explorer.invalidate();
	SyncDiscovered();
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

void Extension::SetShowWalls(int show) { style.showWalls = show != 0; }
void Extension::SetBlockSize(int tiles) { blockTiles = style.blockTiles = std::max(0, tiles); }

void Extension::SetColors(int fill, int outline) { style.everywhere = { FromFusionColor(fill), FromFusionColor(outline) }; }

void Extension::SetSectionColors(const TCHAR* section, int fill, int outline)
{
	const std::string n = lowerCase(U8(section));
	if (n.empty())
		return SetError("Set section colours: give the section name.");
	style.sections[n] = { FromFusionColor(fill), FromFusionColor(outline) };
}

void Extension::SetMapColors(const TCHAR* map, int fill, int outline)
{
	const int r = MapParam(map, "Set map colours");
	if (r >= 0)
		style.maps[lowerCase(world().rooms[r].name)] = { FromFusionColor(fill), FromFusionColor(outline) };
}

void Extension::SetOutlineWidth(int width) { style.outlineWidth = std::max(0, width); }
void Extension::SetKnownOpacity(int opacity) { style.knownOpacity = std::clamp(opacity, 0, 100); }

void Extension::ShowFillColourOnly() { style.tileBackground = false; }

void Extension::SetRoomBackground(const TCHAR* layers)
{
	style.tileBackground = true;
	const std::string names = U8(layers);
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
	const int detail = Choice(text, { "tiles with walls", "tiles without walls", "screens" });
	if (detail < 0)
		return SetError("Set minimap detail: use \"tiles with walls\", \"tiles without walls\" or \"screens\".");
	style.showWalls = detail == 0;
	blockTiles = detail == 2 ? 0 : 1;
	style.blockTiles = blockTiles;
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
/// TILED PROPERTIES
///

// The maps are read again with the new names; what was discovered is kept.
void Extension::TiledNamesChanged()
{
	world().forgetMaps();
	renderer.clear();
	explorer.invalidate();
}

void Extension::SetCollisionLayers(const TCHAR* names) { world().names.collisionLayers = U8(names); TiledNamesChanged(); }
void Extension::SetSolidObjectProperty(const TCHAR* name) { world().names.solidObject = U8(name); TiledNamesChanged(); }
void Extension::SetSectionProperty(const TCHAR* name) { world().names.section = U8(name); TiledNamesChanged(); }
void Extension::SetFillColourProperty(const TCHAR* name) { world().names.fillColor = U8(name); TiledNamesChanged(); }
void Extension::SetOutlineColourProperty(const TCHAR* name) { world().names.outlineColor = U8(name); TiledNamesChanged(); }

void Extension::SetObjectSolid(int id, const TCHAR* map, bool solid, const char* what)
{
	const int r = MapParam(map, what);
	if (r < 0 || !CheckObject(r, id, what))
		return;
	world().setObjectSolid(r, id, solid);
	explorer.invalidate();   // sight may now reach further
}

void Extension::SetTiledObjectSolid(int id, const TCHAR* map) { SetObjectSolid(id, map, true, "Make Tiled object solid"); }
void Extension::MakeTiledObjectOpen(int id, const TCHAR* map) { SetObjectSolid(id, map, false, "Make Tiled object open"); }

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

void Extension::CenterOn(int x, int y)
{
	ToWorld(x, y, view.centerX, view.centerY);
	ClampView();
}

void Extension::FollowPlayer() { followPlayer = true; }
void Extension::StopFollowingPlayer() { followPlayer = false; }

void Extension::FitWorld()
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
	viewW = std::max(1, w);
	viewH = std::max(1, h);
	view.width = viewW;
	view.height = viewH;
	if (rdPtr)
		rdPtr->get_rHo()->SetSize(viewW, viewH);
	ClampView();
}

void Extension::SetViewLimits(float minimum, float maximum, const TCHAR* keepText)
{
	const int keep = Choice(keepText, { "nothing", "world", "explored area" });
	if (keep < 0)
		return SetError("Set view limits: keep view inside \"nothing\", \"world\" or \"explored area\".");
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
	std::error_code ec;
	const std::filesystem::path file(p);
	if (file.has_parent_path())
		std::filesystem::create_directories(file.parent_path(), ec);
	std::ofstream f(file, std::ios::binary | std::ios::trunc);
	if (f)
		f << minimap::saveState(world(), session->markers);
	if (!f)
		SetError("Save exploration: could not write the file " + U8(path) + ".");
}

void Extension::LoadExploration(const TCHAR* path)
{
	std::string text;
	if (!ReadFile(U8(path), text))
		return SetError("Load exploration: could not read the file " + U8(path) + ".");
	LoadExplorationText(DarkEdif::UTF8ToTString(text).c_str());
}

void Extension::LoadExplorationText(const TCHAR* text)
{
	std::string warning;
	if (!minimap::loadState(world(), session->markers, U8(text), warning))
		return SetError("Load exploration: this is not a saved exploration (from Save exploration or ExplorationText$).");
	if (!warning.empty())
		SetError("Load exploration: " + warning);
	explorer.invalidate();
	SyncDiscovered();   // loaded maps do not fire "On map discovered"
}
