#include "Common.hpp"
#include <algorithm>
#include <cmath>

using minimap::lowerCase;
static std::string U8(const TCHAR* s) { return DarkEdif::TStringToUTF8(s ? s : _T("")); }
// Fusion colours are 0x00BBGGRR; the core works in 0xRRGGBB
static std::uint32_t FromFusionColor(int c) { return ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF); }

///
/// WORLD
///

void Extension::LoadWorld(const TCHAR* path)
{
	const std::string p = U8(path);
	std::string error;
	renderer.clear();
	overlay.tiledTypes.clear();
	reportedRoomErrors.clear();
	currentRoom = -1;
	if (!world.load(p, [this](const std::string& f, std::string& out) { return ReadFile(f, out); }, error))
	{
		worldPath.clear();
		SetError(error);
		return;
	}
	worldPath = p;
	explorer.invalidate();
	FitWorld();
}

void Extension::ResetMap()
{
	minimap::resetReveal(world);
	explorer.invalidate();
}

void Extension::UnloadWorld()
{
	world.clear();
	renderer.clear();
	worldPath.clear();
	currentRoom = -1;
}

void Extension::SetPropertyName(int role, const TCHAR* name)
{
	minimap::PropertyNames& n = world.names;
	std::string* fields[] = { &n.section, &n.mapColor, &n.outlineColor, &n.secret, &n.blocker, &n.icon, &n.iconAlways, &n.solidObject };
	if (role < 0 || role >= (int)std::size(fields))
		return SetError("Set Tiled property name: role " + std::to_string(role) + " does not exist (use 0 to 7).");
	*fields[role] = U8(name);
	world.forgetMaps();   // read the maps again with the new name
	explorer.invalidate();
}

void Extension::SetCollisionLayers(const TCHAR* names)
{
	world.names.collisionLayers = U8(names);
	world.forgetMaps();
	explorer.invalidate();
}

///
/// REVEAL
///

void Extension::SetRevealMode(int mode)
{
	if (mode < 0 || mode > 2)
		return SetError("Set reveal mode: use 0 (as visited), 1 (sight) or 2 (by action only).");
	explorer.mode = (minimap::RevealMode)mode;
	explorer.invalidate();
}

void Extension::SetCellSize(int w, int h)
{
	cellSizeW = std::max(0, w);
	cellSizeH = std::max(0, h);
	ApplyCellSize();
}

void Extension::RevealRoom(const TCHAR* room)
{
	const int r = RoomParam(room);
	if (r >= 0)
		minimap::revealRoom(world, r);
}

void Extension::RevealSection(const TCHAR* section) { minimap::revealSection(world, U8(section)); }
void Extension::RevealAll() { minimap::revealAll(world); }

void Extension::SetBlockerOpen(const TCHAR* room, int objectId, int open)
{
	const int r = RoomParam(room);
	if (r < 0)
		return;
	world.states[r].openBlockers[objectId] = open != 0;
	world.touch(r);
	explorer.invalidate();   // sight may now reach further
}

void Extension::SetCoordinateMode(int mode)
{
	coordMode = mode == 1 ? 1 : 0;
	explorer.invalidate();
}

void Extension::SetVisibleArea(int x, int y, int w, int h)
{
	customArea = true;
	customAreaRect = minimap::WorldRect{ (double)x, (double)y, (double)std::max(0, w), (double)std::max(0, h) };
	explorer.invalidate();
}

void Extension::UseFusionCamera()
{
	customArea = false;
	explorer.invalidate();
}

///
/// MARKERS
///

void Extension::SetMarkerRoomPosition(const TCHAR* name, const TCHAR* room, int x, int y)
{
	const int r = RoomParam(room);
	if (r < 0)
		return;
	minimap::Marker& m = MarkerFor(U8(name));
	m.x = world.rooms[r].x + x;
	m.y = world.rooms[r].y + y;
	m.placed = true;
	if (lowerCase(U8(name)) == "player")
		currentRoom = r;
}

void Extension::SetMarkerWorldPosition(const TCHAR* name, int x, int y)
{
	minimap::Marker& m = MarkerFor(U8(name));
	m.x = x;
	m.y = y;
	m.placed = true;
	if (lowerCase(U8(name)) == "player")
	{
		const int r = world.roomAt(x, y);
		if (r >= 0)
			currentRoom = r;
	}
}

void Extension::SetMarkerIcon(const TCHAR* name, const TCHAR* type) { MarkerFor(U8(name)).type = U8(type); }

void Extension::SetMarkerVisibility(const TCHAR* name, int mode)
{
	if (mode < 0 || mode > 3)
		return SetError("Set marker visibility: use 0 (always), 1 (only where discovered), 2 (kept inside the map) or 3 (hidden).");
	minimap::Marker& m = MarkerFor(U8(name));
	m.shown = mode != 3;
	if (mode != 3)
		m.visibility = (minimap::MarkerVisibility)mode;
}

void Extension::RemoveMarker(const TCHAR* name) { overlay.markers.erase(lowerCase(U8(name))); }

///
/// ICONS
///

// Copies the Active object's current image (animation frame) from Fusion's image bank, as a GPU texture when the display
// mode has them.
void Extension::SetIconImage(const TCHAR* type, RunObject* object)
{
	const std::string t = lowerCase(U8(type));
	if (!object || !object->get_roc())
		return SetError("Set icon image '" + t + "': the object has no image (use an Active object).");
	const int imageId = object->get_roc()->get_image();
	std::unique_ptr<DarkEdif::Surface> surf = DarkEdif::Surface::CreateFromImageBankID(rhPtr, (std::uint16_t)imageId, false, false);
	if (!surf || surf->GetWidth() == 0)
		return SetError("Set icon image '" + t + "': could not copy image " + std::to_string(imageId) + " of the object.");
	IconImage& icon = iconImages[t];
	const int w = (int)surf->GetWidth(), h = (int)surf->GetHeight();
	// Use the object's hot spot if it belongs to this image, else the image's centre
	HeaderObject* ho = object->get_rHo();
	const int hx = ho->get_ImgXSpot(), hy = ho->get_ImgYSpot();
	const bool hotSpotFits = ho->get_ImgWidth() == w && ho->get_ImgHeight() == h && hx >= 0 && hy >= 0 && hx <= w && hy <= h;
	icon.hotX = hotSpotFits ? hx : w / 2;
	icon.hotY = hotSpotFits ? hy : h / 2;
	icon.surf = std::move(surf);
}

void Extension::AddIconWorld(const TCHAR* id, const TCHAR* type, int x, int y, int always)
{
	overlay.icons[lowerCase(U8(id))] = minimap::AddedIcon{ U8(type), (double)x, (double)y, always != 0 };
}

void Extension::AddIconRoom(const TCHAR* id, const TCHAR* type, const TCHAR* room, int x, int y, int always)
{
	const int r = RoomParam(room);
	if (r >= 0)
		overlay.icons[lowerCase(U8(id))] = minimap::AddedIcon{ U8(type), (double)world.rooms[r].x + x, (double)world.rooms[r].y + y, always != 0 };
}

void Extension::RemoveIcon(const TCHAR* id) { overlay.icons.erase(lowerCase(U8(id))); }

void Extension::SetObjectIconType(const TCHAR* room, int objectId, const TCHAR* type)
{
	const int r = RoomParam(room);
	if (r >= 0)
		overlay.tiledTypes[minimap::Overlay::tiledKey(world.rooms[r].name, objectId)] = U8(type);
}

///
/// STYLE
///

void Extension::SetMapShape(int shape)
{
	style.shape = shape == 1 ? minimap::Style::Shape::Collision : minimap::Style::Shape::Cells;
	++style.version;
}

void Extension::SetShapeResolution(int tilesPerDot)
{
	style.tilesPerDot = std::max(1, tilesPerDot);
	++style.version;
}

void Extension::SetFillMode(int filled)
{
	style.filled = filled != 0;
	++style.version;
}

void Extension::SetOutlineWidth(int width)
{
	style.outlineWidth = std::max(1, width);
	++style.version;
}

void Extension::SetColors(int shape, int state, int fill, int outline)
{
	minimap::Style::StateColors& c = shape == 1 ? style.shapeColors : style.cellColors;
	c[state == 0 ? 0 : 1] = minimap::Colors{ FromFusionColor(fill), FromFusionColor(outline) };
	++style.version;
}

void Extension::SetSectionColors(const TCHAR* section, int state, int fill, int outline)
{
	const std::string key = lowerCase(U8(section));
	auto it = style.sections.find(key);
	if (it == style.sections.end())   // start from the default cell colours for the other state
		it = style.sections.emplace(key, style.cellColors).first;
	it->second[state == 0 ? 0 : 1] = minimap::Colors{ FromFusionColor(fill), FromFusionColor(outline) };
	++style.version;
}

void Extension::SetBackground(int color, int opacity)
{
	hasBackground = opacity > 0;
	background = FromFusionColor(color);
	backgroundOpacity = std::min(100, std::max(0, opacity));
}

///
/// VIEW
///

void Extension::SetZoom(float zoom)
{
	if (zoom > 0 && std::isfinite(zoom))
		view.zoom = zoom;
}

void Extension::ZoomBy(float factor)
{
	if (factor > 0 && std::isfinite(factor))
		view.zoom *= factor;
}

void Extension::PanBy(int dx, int dy)
{
	view.centerX += dx / view.zoom;
	view.centerY += dy / view.zoom;
}

void Extension::CenterOnWorld(int x, int y)
{
	view.centerX = x;
	view.centerY = y;
}

void Extension::CenterOnMarker(const TCHAR* name)
{
	const minimap::Marker* m = overlay.findMarker(U8(name));
	if (m && m->placed)
		CenterOnWorld((int)m->x, (int)m->y);
}

void Extension::FollowMarker(const TCHAR* name) { followMarker = lowerCase(U8(name)); }

void Extension::FitWorld()
{
	double x, y, w, h;
	view.width = viewW;
	view.height = viewH;
	if (world.bounds(x, y, w, h, true))
		view.fit(x, y, w, h);
}

void Extension::SetMapSize(int w, int h)
{
	viewW = std::max(1, w);
	viewH = std::max(1, h);
	view.width = viewW;
	view.height = viewH;
	if (rdPtr)
		rdPtr->get_rHo()->SetSize(viewW, viewH);
}

///
/// SAVE
///

void Extension::LoadState(const TCHAR* text)
{
	std::string warning;
	if (!minimap::loadState(world, U8(text), warning))
		return SetError("Load discovered map: the text is not a saved map state.");
	if (!warning.empty())
		SetError("Load discovered map: " + warning);
	explorer.invalidate();
}
