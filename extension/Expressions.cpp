// Expressions, in the order of the expression menu. Expressions are evaluated often, so an unknown map gives 0 / "" (no
// error message).
#include "Common.hpp"
#include <cmath>

static int Floor(double v) { return (int)std::floor(v); }
static float Percent(long long visited, long long total) { return total > 0 ? (float)(100.0 * visited / total) : 0.0f; }

///
/// WORLD > WORLD, SECTIONS AND MAPS
///

const TCHAR* Extension::CurrentWorld() { return Text(world().isLoaded() ? session->worldPath : std::string()); }

const TCHAR* Extension::CurrentSection()
{
	return Text(currentMap >= 0 && currentMap < (int)world().maps.size() && world().ensureLoaded(currentMap) ? world().maps[currentMap].section : std::string());
}

const TCHAR* Extension::CurrentMap()
{
	return Text(currentMap >= 0 && currentMap < (int)world().maps.size() ? world().maps[currentMap].name : std::string());
}

// The discovered map at a point of the minimap, -1 if none
static int DiscoveredMapAt(Extension& ext, int x, int y)
{
	const int r = ext.world().mapAt(ext.view.toWorldX(x - ext.MinimapLeft()), ext.view.toWorldY(y - ext.MinimapTop()));
	return r >= 0 && ext.world().states[r].discovered ? r : -1;
}

const TCHAR* Extension::SectionNameAtMinimapPos(int x, int y)
{
	const int r = DiscoveredMapAt(*this, x, y);
	return Text(r >= 0 && world().ensureLoaded(r) ? world().maps[r].section : std::string());
}

const TCHAR* Extension::MapNameAtMinimapPos(int x, int y)
{
	const int r = DiscoveredMapAt(*this, x, y);
	return Text(r >= 0 ? world().maps[r].name : std::string());
}

///
/// WORLD > MAP AND MINIMAP POSITIONS
/// Minimap positions are Fusion frame coordinates on the layer of this object, so a Fusion object on the same layer placed
/// there appears at that spot of the minimap. Map positions are inside the current map (or world positions).
///

int Extension::MapXPosFromMinimapXPos(int x)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.toWorldX(x - MinimapLeft()) - ox);
}

int Extension::MapYPosFromMinimapYPos(int y)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.toWorldY(y - MinimapTop()) - oy);
}

int Extension::MinimapXPosFromMapXPos(int x)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return MinimapLeft() + view.pixelX(x + ox);
}

int Extension::MinimapYPosFromMapYPos(int y)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return MinimapTop() + view.pixelY(y + oy);
}

///
/// MARKERS
/// The overlapped marker: the one the last true 'Object overlaps marker on minimap' found, in this frame only. A Tiled
/// object's marker is in the object's own map, even where it is drawn over a neighbouring map; any other marker (the player,
/// a Fusion object) is in the map under its position.
///

int Extension::OverlappedMap()
{
	const minimap::MarkerToDraw* m = Overlapped();
	if (!m)
		return -1;
	const int r = m->map >= 0 ? m->map : world().mapAt(m->worldX, m->worldY);
	return r >= 0 && r < (int)world().maps.size() ? r : -1;
}

const TCHAR* Extension::OverlappedMarkerName()
{
	const minimap::MarkerToDraw* m = Overlapped();
	return Text(m ? m->name : std::string());
}

int Extension::OverlappedMarkerTiledObjectID()
{
	const minimap::MarkerToDraw* m = Overlapped();
	return m && m->map >= 0 ? m->objectId : -1;
}

const TCHAR* Extension::OverlappedMarkerSectionName()
{
	const int r = OverlappedMap();
	return Text(r >= 0 && world().ensureLoaded(r) ? world().maps[r].section : std::string());
}

const TCHAR* Extension::OverlappedMarkerMapName()
{
	const int r = OverlappedMap();
	return Text(r >= 0 ? world().maps[r].name : std::string());
}

int Extension::OverlappedMarkerXPosInItsMap()
{
	const int r = OverlappedMap();
	return r >= 0 ? Floor(overlapped.worldX - world().maps[r].x) : 0;
}

int Extension::OverlappedMarkerYPosInItsMap()
{
	const int r = OverlappedMap();
	return r >= 0 ? Floor(overlapped.worldY - world().maps[r].y) : 0;
}

// Markers as drawn in the last frame; the top one wins
const TCHAR* Extension::MarkerNameAtMinimapPos(int x, int y)
{
	const minimap::MarkerToDraw* m = MarkerAt(x, y, false);
	return Text(m ? m->name : std::string());
}

///
/// TILED OBJECTS
///

int Extension::TiledObjectIDAtMinimapPos(int x, int y)
{
	const minimap::MarkerToDraw* m = MarkerAt(x, y, true);
	return m ? m->objectId : -1;
}

// The Tiled object at a position of the current map: the last one in the map (drawn on top) whose box holds it. Points and
// lines count within half a tile. -1 if none (0 is not a Tiled object ID either, but -1 reads as "none" in events).
int Extension::TiledObjectIDAtMapPos(int x, int y)
{
	double wx, wy;
	int tx, ty;
	if (!ToWorld(x, y, wx, wy))
		return -1;
	const int r = world().tileAt(wx, wy, tx, ty);
	if (r < 0)
		return -1;
	const minimap::Map& map = world().maps[r];
	for (auto it = map.objects.rbegin(); it != map.objects.rend(); ++it)
	{
		const double padX = it->right - it->left < 1 ? map.tileW / 2.0 : 0, padY = it->bottom - it->top < 1 ? map.tileH / 2.0 : 0;
		if (wx >= it->left - padX && wx < it->right + padX && wy >= it->top - padY && wy < it->bottom + padY)
			return it->id;
	}
	return -1;
}

// A Tiled object of a map (blank = the current map); null if there is no such object
static const minimap::TiledObject* FindObject(Extension& ext, int id, const TCHAR* mapName, int& map)
{
	map = ext.FindMap(mapName);
	return map >= 0 && ext.world().ensureLoaded(map) ? ext.world().maps[map].findObject(id) : nullptr;
}

int Extension::TiledObjectXPosInItsMap(int id, const TCHAR* map)
{
	int r;
	const minimap::TiledObject* o = FindObject(*this, id, map, r);
	return o ? Floor(o->x - world().maps[r].x) : 0;
}

int Extension::TiledObjectYPosInItsMap(int id, const TCHAR* map)
{
	int r;
	const minimap::TiledObject* o = FindObject(*this, id, map, r);
	return o ? Floor(o->y - world().maps[r].y) : 0;
}

// The marker the Tiled object shows (set by 'Change marker on one Tiled object', else by 'Add marker on Tiled objects by
// class or name'); blank if none.
const TCHAR* Extension::MarkerNameOfTiledObject(int id, const TCHAR* map)
{
	int r;
	const minimap::TiledObject* o = FindObject(*this, id, map, r);
	return Text(o ? session->markers.shownMarker(world(), r, *o) : std::string());
}

///
/// EXPLORATION
///

float Extension::TotalExploredPercent()
{
	long long visited = 0, total = 0;
	minimap::countExplored(world(), visited, total);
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

float Extension::MapExploredPercent(const TCHAR* map)
{
	const int r = FindMap(map);
	long long visited = 0, total = 0;
	minimap::countExplored(world(), r, visited, total);
	return Percent(visited, total);
}

const TCHAR* Extension::LastDiscoveredSectionName() { return Text(session->lastDiscoveredSection); }
const TCHAR* Extension::LastDiscoveredMapName() { return Text(session->lastDiscoveredMap); }

///
/// VIEW
///

float Extension::CurrentZoom() { return (float)view.zoom; }

// The world position at the middle of the minimap, in the current map's pixels (as 'Centre view on' takes them)
int Extension::CurrentViewCentreXPos()
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.centerX - ox);
}

int Extension::CurrentViewCentreYPos()
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.centerY - oy);
}

///
/// SAVE
///

const TCHAR* Extension::ExplorationAsText() { return Text(world().isLoaded() ? minimap::saveState(world(), session->markers) : std::string()); }

///
/// DEBUG MINIMAP
///

const TCHAR* Extension::LastError() { return Text(lastError); }
