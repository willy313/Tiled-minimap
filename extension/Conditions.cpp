#include "Common.hpp"
#include <map>
#include <vector>

// Conditions are tested often, so an unknown map name is simply false (no error message).

// Triggered from Handle() for each error, see SetError
bool Extension::OnError() { return true; }

bool Extension::IsMapVisited(const TCHAR* map)
{
	const std::string n = DarkEdif::TStringToUTF8(map);
	const int r = n.empty() ? currentMap : world().findRoom(n);
	return r >= 0 && world().states[r].entered;
}

bool Extension::IsSectionRevealed(const TCHAR* section)
{
	return minimap::isSectionRevealed(world(), DarkEdif::TStringToUTF8(section));
}

bool Extension::IsDiscoveredAt(int x, int y)
{
	double wx, wy;
	return ToWorld(x, y, wx, wy) && minimap::isRevealedAt(world(), wx, wy);
}

// Triggered from Handle(); TriggeringMap$ gives the map
bool Extension::OnMapEntered() { return true; }
bool Extension::OnMapDiscovered() { return true; }

// The instances of the object whose box (image size around the hot spot) overlaps a marker drawn on the minimap in the last
// frame stay selected. Where markers overlap, the top one counts (the one the player sees). When no instance overlaps,
// the selection is left as it was (so "not" acts on every instance).
bool Extension::ObjectOverlapsMarker(int oiList, const TCHAR* marker)
{
	if (!MarkersShown() || markersToDraw.empty())
		return false;
	const std::string want = minimap::lowerCase(DarkEdif::TStringToUTF8(marker ? marker : _T("")));
	struct Box { int x0, y0, x1, y1; const std::string* marker; };
	std::vector<Box> boxes;   // top first, in frame coordinates
	const int ox = MapOriginX(), oy = MapOriginY();
	for (auto it = markersToDraw.rbegin(); it != markersToDraw.rend(); ++it)
	{
		int x0, y0, x1, y1;
		if (MarkerBox(*it, x0, y0, x1, y1))
			boxes.push_back({ x0 + ox, y0 + oy, x1 + ox, y1 + oy, &it->marker });
	}
	std::vector<RunObjectMultiPlatPtr> hits;
	for (RunObjectMultiPlatPtr o : DarkEdif::ObjectIterator(rhPtr, (short)oiList, DarkEdif::Selection::Implicit))
	{
		HeaderObject* const ho = o->get_rHo();
		const int x0 = ho->get_X() - ho->get_ImgXSpot(), y0 = ho->get_Y() - ho->get_ImgYSpot();
		const int x1 = x0 + std::max(1, (int)ho->get_ImgWidth()), y1 = y0 + std::max(1, (int)ho->get_ImgHeight());
		for (const Box& b : boxes)
		{
			if (x0 >= b.x1 || y0 >= b.y1 || x1 <= b.x0 || y1 <= b.y0)
				continue;
			if (want.empty() || *b.marker == want)
				hits.push_back(o);
			break;   // only the top marker it overlaps counts
		}
	}
	if (hits.empty())
		return false;
	// Select only the hits; a qualifier holds several object types, each selected on its own
	Runtime.ObjectSelection.SelectNone((short)oiList);
	std::map<short, std::vector<RunObjectMultiPlatPtr>> byType;
	for (RunObjectMultiPlatPtr o : hits)
		byType[o->get_rHo()->get_Oi()].push_back(o);
	for (auto& t : byType)
		Runtime.ObjectSelection.SelectObjects(t.first, t.second.data(), t.second.size());
	return true;
}
