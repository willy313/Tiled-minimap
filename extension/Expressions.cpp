#include "Common.hpp"
#include <cmath>
#include <cstdio>
#include <sstream>

// Expressions are evaluated often, so an unknown map gives 0 / "" (no error message).
static int Floor(double v) { return (int)std::floor(v); }

const TCHAR* Extension::CurrentMap()
{
	return Text(currentMap >= 0 && currentMap < (int)world().rooms.size() ? world().rooms[currentMap].name : std::string());
}

float Extension::ExploredPercent()
{
	long long visited = 0, total = 0;
	minimap::countExplored(world(), visited, total);
	return total > 0 ? (float)(100.0 * visited / total) : 0.0f;
}


float Extension::Zoom() { return (float)view.zoom; }

const TCHAR* Extension::ExplorationText() { return Text(minimap::saveState(world(), session->markers)); }

///
/// TILED OBJECTS
///

// The Tiled object at a position of the current map: the last one in the map (drawn on top) whose box holds it. Points and
// lines count within half a tile. -1 if none (0 is not a Tiled object ID either, but -1 reads as "none" in events).
int Extension::TiledObjectAt(int x, int y)
{
	double wx, wy;
	int tx, ty;
	if (!ToWorld(x, y, wx, wy))
		return -1;
	const int r = world().tileAt(wx, wy, tx, ty);
	if (r < 0)
		return -1;
	const minimap::Room& room = world().rooms[r];
	for (auto it = room.objects.rbegin(); it != room.objects.rend(); ++it)
	{
		const double padX = it->right - it->left < 1 ? room.tileW / 2.0 : 0, padY = it->bottom - it->top < 1 ? room.tileH / 2.0 : 0;
		if (wx >= it->left - padX && wx < it->right + padX && wy >= it->top - padY && wy < it->bottom + padY)
			return it->id;
	}
	return -1;
}

// The marker the Tiled object shows (set by 'Change marker on one Tiled object', else by 'Add marker on Tiled objects by class or name'); blank if none.
const TCHAR* Extension::TiledObjectMarker(int id, const TCHAR* map)
{
	const std::string n = DarkEdif::TStringToUTF8(map);
	const int r = n.empty() ? currentMap : world().findRoom(n);
	const minimap::TiledObject* o = r >= 0 && world().ensureLoaded(r) ? world().rooms[r].findObject(id) : nullptr;
	return Text(o ? session->markers.shownMarker(world(), r, *o) : std::string());
}

///
/// POSITIONS
/// Minimap positions are Fusion frame coordinates on the layer of this object, so a Fusion object on the same layer placed
/// there appears at that spot of the minimap. Map positions are inside the current map (or world positions).
///

int Extension::MinimapXOf(int x)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return MapOriginX() + Floor(view.toScreenX(x + ox));
}

int Extension::MinimapYOf(int y)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return MapOriginY() + Floor(view.toScreenY(y + oy));
}

int Extension::MapXAt(int x)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.toWorldX(x - MapOriginX()) - ox);
}

int Extension::MapYAt(int y)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.toWorldY(y - MapOriginY()) - oy);
}

// The discovered map at a point of the minimap, -1 if none
static int DiscoveredMapAt(Extension& ext, int x, int y)
{
	const int r = ext.world().roomAt(ext.view.toWorldX(x - ext.MapOriginX()), ext.view.toWorldY(y - ext.MapOriginY()));
	return r >= 0 && ext.world().states[r].discovered ? r : -1;
}

const TCHAR* Extension::MapAt(int x, int y)
{
	const int r = DiscoveredMapAt(*this, x, y);
	return Text(r >= 0 ? world().rooms[r].name : std::string());
}

const TCHAR* Extension::SectionAt(int x, int y)
{
	const int r = DiscoveredMapAt(*this, x, y);
	return Text(r >= 0 && world().ensureLoaded(r) ? world().rooms[r].section : std::string());
}

///
/// MARKERS ON THE MINIMAP: as drawn in the last frame, the top one wins
///

const TCHAR* Extension::MarkerOnMinimapAt(int x, int y)
{
	const minimap::MarkerToDraw* m = MarkerAt(x, y, false);
	return Text(m ? m->name : std::string());
}

int Extension::TiledObjectOnMinimapAt(int x, int y)
{
	const minimap::MarkerToDraw* m = MarkerAt(x, y, true);
	return m ? m->objectId : -1;
}

// A Tiled object's centre in its map (blank map = the current map); 0 if there is no such object
static const minimap::TiledObject* FindObject(Extension& ext, int id, const TCHAR* map, int& room)
{
	const std::string n = DarkEdif::TStringToUTF8(map ? map : _T(""));
	room = n.empty() ? ext.currentMap : ext.world().findRoom(n);
	return room >= 0 && ext.world().ensureLoaded(room) ? ext.world().rooms[room].findObject(id) : nullptr;
}

int Extension::TiledObjectX(int id, const TCHAR* map)
{
	int r;
	const minimap::TiledObject* o = FindObject(*this, id, map, r);
	return o ? Floor(o->x - world().rooms[r].x) : 0;
}

int Extension::TiledObjectY(int id, const TCHAR* map)
{
	int r;
	const minimap::TiledObject* o = FindObject(*this, id, map, r);
	return o ? Floor(o->y - world().rooms[r].y) : 0;
}

///
/// WORLD AND EXPLORATION
///

const TCHAR* Extension::CurrentWorld() { return Text(world().isLoaded() ? session->worldPath : std::string()); }
const TCHAR* Extension::LastDiscoveredMap() { return Text(session->lastDiscoveredMap); }
const TCHAR* Extension::LastDiscoveredSection() { return Text(session->lastDiscoveredSection); }

const TCHAR* Extension::CurrentSection()
{
	return Text(currentMap >= 0 && currentMap < (int)world().rooms.size() && world().ensureLoaded(currentMap) ? world().rooms[currentMap].section : std::string());
}

static float Percent(long long visited, long long total) { return total > 0 ? (float)(100.0 * visited / total) : 0.0f; }

float Extension::MapExploredPercent(const TCHAR* map)
{
	const std::string n = DarkEdif::TStringToUTF8(map ? map : _T(""));
	const int r = n.empty() ? currentMap : world().findRoom(n);
	long long visited = 0, total = 0;
	minimap::countExplored(world(), r, visited, total);
	return Percent(visited, total);
}

float Extension::SectionExploredPercent(const TCHAR* section)
{
	const std::string n = SectionParam(section);
	if (n.empty())
		return 0;
	long long visited = 0, total = 0;
	minimap::countSectionExplored(world(), n, visited, total);
	return Percent(visited, total);
}

///
/// DEBUG
///

const TCHAR* Extension::Error() { return Text(lastError); }

extern const char* const kBuildId;
static std::string Hex(std::int32_t rgb)
{
	if (rgb < 0)
		return "none";
	char b[8];
	std::snprintf(b, sizeof b, "#%06X", (unsigned)rgb & 0xFFFFFFu);
	return b;
}
const TCHAR* Extension::DebugInfo()
{
	int lx = 0, ly = 0, ww = 0, wh = 0;
	GetWindowPosition(lx, ly);
	GetWindowSize(ww, wh);
	int loaded = 0;
	for (const minimap::Room& r : world().rooms)
		loaded += r.loaded ? 1 : 0;
	std::ostringstream s;
	s << "Tiled Minimap " << kBuildId
	  << "\nworld: " << (session->worldPath.empty() ? "(none)" : session->worldPath) << ", maps " << world().rooms.size() << " (" << loaded << " read)"
	  << "\ncurrent map: " << (currentMap >= 0 ? world().rooms[currentMap].name : currentMap == -1 ? "(whole world)" : "(none)") << ", frame '" << FrameName() << "'"
	  << "\nview: centre " << Floor(view.centerX) << "," << Floor(view.centerY) << " zoom " << view.zoom << " size " << viewW << "x" << viewH
	  << "\nobject at " << MapOriginX() << "," << MapOriginY() << ", window at " << lx << "," << ly << " size " << ww << "x" << wh
	  << "\nplayer: " << (playerFixed ? "set" : "none") << (hasPlayerPos ? ", at " + std::to_string(Floor(playerX)) + "," + std::to_string(Floor(playerY)) : std::string())
	  << ", object markers " << objectMarkers.size() << ", marker rules " << session->markers.rules.size() << ", pictures " << session->pictures.size()
	  << "\nstyle: fill " << Hex(style.everywhere.fill) << " outline " << Hex(style.everywhere.outline) << " width " << style.outlineWidth
	  << ", walls " << (style.showWalls ? "on" : "off") << ", block " << blockTiles << ", known opacity " << style.knownOpacity
	  << "%, background " << Hex((std::int32_t)background) << " at " << backgroundOpacity << "%, reveal mode " << (int)explorer.mode << ", map mode " << (int)mapMode
	  << "\nview limits: zoom " << minZoom << " to " << maxZoom << ", keep inside " << keepInside
	  << "\nHandle " << handleCalls << ", Display " << displayCalls << " (drawn again " << redraws << "), blits " << blits << " (failed " << failedBlits << "), last rects " << rects.size() << ", markers " << markersToDraw.size();
	return Text(s.str());
}
