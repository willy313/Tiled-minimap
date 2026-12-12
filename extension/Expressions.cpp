#include "Common.hpp"
#include <cmath>
#include <sstream>

// Expressions are evaluated often, so an unknown room or marker gives 0 / "" (no error message).
static int FindRoom(minimap::World& w, const TCHAR* name) { return w.findRoom(DarkEdif::TStringToUTF8(name)); }
static int Floor(double v) { return (int)std::floor(v); }

///
/// WORLD
///

int Extension::RoomCount() { return (int)world.rooms.size(); }

const TCHAR* Extension::RoomName(int index)
{
	return Text(index >= 0 && index < (int)world.rooms.size() ? world.rooms[index].name : std::string());
}

const TCHAR* Extension::CurrentRoom()
{
	return Text(currentRoom >= 0 && currentRoom < (int)world.rooms.size() ? world.rooms[currentRoom].name : std::string());
}

const TCHAR* Extension::RoomAtWorld(int x, int y)
{
	const int r = world.roomAt(x, y);
	return Text(r >= 0 ? world.rooms[r].name : std::string());
}

int Extension::RoomX(const TCHAR* room) { const int r = FindRoom(world, room); return r >= 0 ? world.rooms[r].x : 0; }
int Extension::RoomY(const TCHAR* room) { const int r = FindRoom(world, room); return r >= 0 ? world.rooms[r].y : 0; }
int Extension::RoomWidth(const TCHAR* room) { const int r = FindRoom(world, room); return r >= 0 ? world.rooms[r].width : 0; }
int Extension::RoomHeight(const TCHAR* room) { const int r = FindRoom(world, room); return r >= 0 ? world.rooms[r].height : 0; }

const TCHAR* Extension::RoomSection(const TCHAR* room)
{
	const int r = FindRoom(world, room);
	return Text(r >= 0 && world.ensureLoaded(r) ? world.rooms[r].section : std::string());
}

///
/// EXPLORED
///

int Extension::VisitedTiles()
{
	long long visited = 0, total = 0;
	minimap::countExplored(world, visited, total);
	return (int)visited;
}

int Extension::TotalTiles()
{
	long long visited = 0, total = 0;
	minimap::countExplored(world, visited, total);
	return (int)total;
}

float Extension::ExploredPercent()
{
	long long visited = 0, total = 0;
	minimap::countExplored(world, visited, total);
	return total > 0 ? (float)(100.0 * visited / total) : 0.0f;
}

///
/// VIEW AND POSITIONS
/// "Map" positions are Fusion frame coordinates on the layer of this object, so a Fusion object on the same layer placed
/// there appears at that spot of the map.
///

float Extension::Zoom() { return (float)view.zoom; }
int Extension::ViewCenterX() { return Floor(view.centerX); }
int Extension::ViewCenterY() { return Floor(view.centerY); }

int Extension::MapXFromWorld(int x) { return MapOriginX() + Floor(view.toScreenX(x)); }
int Extension::MapYFromWorld(int y) { return MapOriginY() + Floor(view.toScreenY(y)); }

int Extension::MapXFromRoom(const TCHAR* room, int x)
{
	const int r = FindRoom(world, room);
	return r >= 0 ? MapXFromWorld(world.rooms[r].x + x) : 0;
}

int Extension::MapYFromRoom(const TCHAR* room, int y)
{
	const int r = FindRoom(world, room);
	return r >= 0 ? MapYFromWorld(world.rooms[r].y + y) : 0;
}

int Extension::WorldXFromMap(int x) { return Floor(view.toWorldX(x - MapOriginX())); }
int Extension::WorldYFromMap(int y) { return Floor(view.toWorldY(y - MapOriginY())); }

const TCHAR* Extension::RoomAtMap(int x, int y)
{
	const int r = world.roomAt(view.toWorldX(x - MapOriginX()), view.toWorldY(y - MapOriginY()));
	return Text(r >= 0 && !world.isHidden(r) ? world.rooms[r].name : std::string());
}

int Extension::MarkerX(const TCHAR* name)
{
	const minimap::Marker* m = overlay.findMarker(DarkEdif::TStringToUTF8(name));
	return m ? Floor(m->x) : 0;
}

int Extension::MarkerY(const TCHAR* name)
{
	const minimap::Marker* m = overlay.findMarker(DarkEdif::TStringToUTF8(name));
	return m ? Floor(m->y) : 0;
}

///
/// SAVE AND DEBUG
///

const TCHAR* Extension::State() { return Text(minimap::saveState(world)); }

const TCHAR* Extension::Error() { return Text(lastError); }

extern const char* const kBuildId;
const TCHAR* Extension::DebugInfo()
{
	int lx = 0, ly = 0;
	const bool layerKnown = GetLayerScroll(lx, ly);
	int loaded = 0;
	for (const minimap::Room& r : world.rooms)
		loaded += r.loaded ? 1 : 0;
	std::ostringstream s;
	s << "Tiled Minimap " << kBuildId
	  << "\nworld: " << (worldPath.empty() ? "(none)" : worldPath) << ", rooms " << world.rooms.size() << " (" << loaded << " read)"
	  << "\nview: centre " << Floor(view.centerX) << "," << Floor(view.centerY) << " zoom " << view.zoom << " size " << viewW << "x" << viewH
	  << "\nobject at " << MapOriginX() << "," << MapOriginY() << ", layer scroll " << lx << "," << ly << (layerKnown ? "" : " (window origin)")
	  << "\nHandle " << handleCalls << ", Display " << displayCalls << ", blits " << blits << " (failed " << failedBlits << "), last rects " << rects.size() << ", icons " << icons.size()
	  << "\ncurrent room " << currentRoom << ", cell " << explorer.cellW << "x" << explorer.cellH;
	return Text(s.str());
}
