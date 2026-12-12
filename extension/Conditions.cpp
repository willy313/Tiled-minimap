#include "Common.hpp"

// Conditions are tested often, so an unknown room name is simply false (no error message).
static int FindRoom(minimap::World& w, const TCHAR* name) { return w.findRoom(DarkEdif::TStringToUTF8(name)); }

bool Extension::IsWorldLoaded() { return world.isLoaded(); }

// Triggered from Handle() for each error, see SetError
bool Extension::OnError() { return true; }

bool Extension::IsRoomVisited(const TCHAR* room)
{
	const int r = FindRoom(world, room);
	return r >= 0 && world.states[r].entered;
}

bool Extension::IsRoomKnown(const TCHAR* room)
{
	const int r = FindRoom(world, room);
	return r >= 0 && (world.states[r].entered || world.states[r].revealed);
}

bool Extension::IsCellVisited(const TCHAR* room, int cx, int cy)
{
	const int r = FindRoom(world, room);
	return r >= 0 && minimap::isCellVisited(world, r, cx, cy, explorer.cellW, explorer.cellH);
}

bool Extension::IsSectionRevealed(const TCHAR* section)
{
	return minimap::isSectionRevealed(world, DarkEdif::TStringToUTF8(section));
}
