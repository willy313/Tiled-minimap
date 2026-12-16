#include "Common.hpp"
#include <map>
#include <vector>

// Conditions are tested often, so an unknown map name is simply false (no error message).

// Triggered from Handle() for each error, see SetError
bool Extension::OnError() { return true; }

// "Map has been discovered": some of it seen, or revealed by an action
bool Extension::IsMapDiscovered(const TCHAR* map)
{
	const int r = FindMap(map);
	return r >= 0 && world().states[r].discovered;
}

std::string Extension::SectionParam(const TCHAR* section)
{
	const std::string n = DarkEdif::TStringToUTF8(section ? section : _T(""));
	if (!n.empty() || currentMap < 0 || !world().ensureLoaded(currentMap))
		return n;
	return world().maps[currentMap].section;
}

// "All maps in section have been discovered"
bool Extension::AreAllMapsInSectionDiscovered(const TCHAR* section)
{
	const std::string n = SectionParam(section);
	return !n.empty() && minimap::isSectionRevealed(world(), n);
}

bool Extension::IsSectionDiscovered(const TCHAR* section)
{
	const std::string n = SectionParam(section);
	return !n.empty() && minimap::isSectionDiscovered(world(), n);
}

bool Extension::AreAllMapsInWorldDiscovered() { return world().isLoaded() && minimap::isWorldDiscovered(world()); }

// Triggered from Handle(). LastDiscoveredMapName$ / LastDiscoveredSectionName$ give what was discovered; for the entered events,
// CurrentMap$ / CurrentSection$ give where the player is (one map per frame)
bool Extension::OnSectionDiscovered() { return true; }
bool Extension::OnSectionEntered() { return true; }

bool Extension::IsPositionDiscovered(int x, int y)
{
	double wx, wy;
	return ToWorld(x, y, wx, wy) && minimap::isRevealedAt(world(), wx, wy);
}

// Triggered from Handle(), see OnSectionDiscovered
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
	struct Box { int x0, y0, x1, y1; const minimap::MarkerToDraw* marker; };
	std::vector<Box> boxes;   // top first, in frame coordinates
	const int ox = MapOriginX(), oy = MapOriginY();
	for (auto it = markersToDraw.rbegin(); it != markersToDraw.rend(); ++it)
	{
		int x0, y0, x1, y1;
		if (MarkerBox(*it, x0, y0, x1, y1))
			boxes.push_back({ x0 + ox, y0 + oy, x1 + ox, y1 + oy, &*it });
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
			if (want.empty() || b.marker->marker == want)
			{
				if (hits.empty())   // the Overlapped marker expressions give the marker of the first object found
				{
					overlapped = *b.marker;
					overlapHandle = handleCalls;
				}
				hits.push_back(o);
			}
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
