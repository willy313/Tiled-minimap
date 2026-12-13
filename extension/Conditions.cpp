#include "Common.hpp"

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
