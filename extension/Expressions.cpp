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

const TCHAR* Extension::DiscoveredMapText() { return Text(minimap::saveState(world(), session->markers)); }

///
/// TILED OBJECTS
///

// The Tiled object at a game position: the last one in the map (drawn on top) whose box holds it. Points and lines count
// within half a tile.
int Extension::TiledObjectAt(int x, int y)
{
	double wx, wy;
	int tx, ty;
	if (!ToWorld(x, y, wx, wy))
		return 0;
	const int r = world().tileAt(wx, wy, tx, ty);
	if (r < 0)
		return 0;
	const minimap::Room& room = world().rooms[r];
	for (auto it = room.objects.rbegin(); it != room.objects.rend(); ++it)
	{
		const double padX = it->right - it->left < 1 ? room.tileW / 2.0 : 0, padY = it->bottom - it->top < 1 ? room.tileH / 2.0 : 0;
		if (wx >= it->left - padX && wx < it->right + padX && wy >= it->top - padY && wy < it->bottom + padY)
			return it->id;
	}
	return 0;
}

// The marker the Tiled object shows (set by 'Set Tiled object marker', else by 'Show Tiled objects'); blank if none.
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
/// there appears at that spot of the minimap. Game positions are inside the current map (or world positions).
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

int Extension::GameXAt(int x)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.toWorldX(x - MapOriginX()) - ox);
}

int Extension::GameYAt(int y)
{
	double ox, oy;
	MapOrigin(ox, oy);
	return Floor(view.toWorldY(y - MapOriginY()) - oy);
}

const TCHAR* Extension::MapAt(int x, int y)
{
	const int r = world().roomAt(view.toWorldX(x - MapOriginX()), view.toWorldY(y - MapOriginY()));
	return Text(r >= 0 && world().states[r].discovered ? world().rooms[r].name : std::string());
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
	  << "\nHandle " << handleCalls << ", Display " << displayCalls << ", blits " << blits << " (failed " << failedBlits << "), last rects " << rects.size() << ", markers " << markersToDraw.size();
	return Text(s.str());
}
