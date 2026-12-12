#include "Common.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

///
/// EXTENSION CONSTRUCTOR/DESTRUCTOR
///

#ifdef _WIN32
Extension::Extension(RunObject* const _rdPtr, const EDITDATA* const edPtr, const CreateObjectInfo* const cobPtr) :
	rdPtr(_rdPtr), rhPtr(_rdPtr->get_rHo()->get_AdRunHeader()), Runtime(this)
#elif defined(__ANDROID__)
Extension::Extension(const EDITDATA* const edPtr, const jobject javaExtPtr, const CreateObjectInfo* const cobPtr) :
	javaExtPtr(javaExtPtr, "Extension::javaExtPtr from Extension ctor"), Runtime(this, this->javaExtPtr)
#else
Extension::Extension(const EDITDATA* const edPtr, void* const objCExtPtr, const CreateObjectInfo* const cobPtr) :
	objCExtPtr(objCExtPtr), Runtime(this, objCExtPtr)
#endif
{
	(void)cobPtr;
	// BEGIN LINKS (generated)
	LinkAction(0, LoadWorld);
	LinkAction(1, ResetMap);
	LinkAction(2, UnloadWorld);
	LinkAction(3, SetPropertyName);
	LinkAction(4, SetCollisionLayers);
	LinkAction(5, SetRevealMode);
	LinkAction(6, SetCellSize);
	LinkAction(7, RevealRoom);
	LinkAction(8, RevealSection);
	LinkAction(9, RevealAll);
	LinkAction(10, SetBlockerOpen);
	LinkAction(11, SetCoordinateMode);
	LinkAction(12, SetVisibleArea);
	LinkAction(13, UseFusionCamera);
	LinkAction(14, SetMarkerRoomPosition);
	LinkAction(15, SetMarkerWorldPosition);
	LinkAction(16, SetMarkerIcon);
	LinkAction(17, SetMarkerVisibility);
	LinkAction(18, RemoveMarker);
	LinkAction(19, SetIconImage);
	LinkAction(20, AddIconWorld);
	LinkAction(21, AddIconRoom);
	LinkAction(22, RemoveIcon);
	LinkAction(23, SetObjectIconType);
	LinkAction(24, SetMapShape);
	LinkAction(25, SetShapeResolution);
	LinkAction(26, SetFillMode);
	LinkAction(27, SetOutlineWidth);
	LinkAction(28, SetColors);
	LinkAction(29, SetSectionColors);
	LinkAction(30, SetBackground);
	LinkAction(31, SetZoom);
	LinkAction(32, ZoomBy);
	LinkAction(33, PanBy);
	LinkAction(34, CenterOnWorld);
	LinkAction(35, CenterOnMarker);
	LinkAction(36, FollowMarker);
	LinkAction(37, FitWorld);
	LinkAction(38, SetMapSize);
	LinkAction(39, LoadState);
	LinkCondition(0, IsWorldLoaded);
	LinkCondition(1, OnError);
	LinkCondition(2, IsRoomVisited);
	LinkCondition(3, IsRoomKnown);
	LinkCondition(4, IsCellVisited);
	LinkCondition(5, IsSectionRevealed);
	LinkExpression(0, RoomCount);
	LinkExpression(1, RoomName);
	LinkExpression(2, CurrentRoom);
	LinkExpression(3, RoomAtWorld);
	LinkExpression(4, VisitedTiles);
	LinkExpression(5, TotalTiles);
	LinkExpression(6, ExploredPercent);
	LinkExpression(7, Zoom);
	LinkExpression(8, ViewCenterX);
	LinkExpression(9, ViewCenterY);
	LinkExpression(10, State);
	LinkExpression(11, MapXFromRoom);
	LinkExpression(12, MapYFromRoom);
	LinkExpression(13, MapXFromWorld);
	LinkExpression(14, MapYFromWorld);
	LinkExpression(15, WorldXFromMap);
	LinkExpression(16, WorldYFromMap);
	LinkExpression(17, RoomAtMap);
	LinkExpression(18, RoomX);
	LinkExpression(19, RoomY);
	LinkExpression(20, RoomWidth);
	LinkExpression(21, RoomHeight);
	LinkExpression(22, RoomSection);
	LinkExpression(23, MarkerX);
	LinkExpression(24, MarkerY);
	LinkExpression(25, Error);
	LinkExpression(26, DebugInfo);
	// END LINKS

	// Start-up settings from the Properties pane
	const auto& props = edPtr->Props;
	pendingLoad = DarkEdif::TStringToUTF8(props.GetPropertyStr("World file"sv));
	const std::string reveal = DarkEdif::TStringToUTF8(props.GetPropertyStr("Reveal mode"sv));
	explorer.mode = reveal == "Sight" ? minimap::RevealMode::Sight : reveal == "By action only" ? minimap::RevealMode::ActionOnly : minimap::RevealMode::AsVisited;
	style.shape = DarkEdif::TStringToUTF8(props.GetPropertyStr("Map shape"sv)) == "Collision shape" ? minimap::Style::Shape::Collision : minimap::Style::Shape::Cells;
	coordMode = DarkEdif::TStringToUTF8(props.GetPropertyStr("Fusion coordinates"sv)) == "World" ? 1 : 0;

	// The map area is the object's size from the frame editor. With manual display nothing else gives the object a size, and
	// Fusion does not call Display() for a 0x0 object.
	viewW = std::max(1, (int)edPtr->objSize.width);
	viewH = std::max(1, (int)edPtr->objSize.height);
	view.width = viewW;
	view.height = viewH;
	if (rdPtr)
		rdPtr->get_rHo()->SetSize(viewW, viewH);
}

Extension::~Extension()
{
}

///
/// HELPERS
///

extern const char* const kBuildId = "@BUILD_ID@";   // replaced by ci/assemble.ps1

void Extension::SetError(const std::string& utf8)
{
	lastError = utf8;
	pendingErrors.push_back(utf8);
}

bool Extension::ReadFile(const std::string& utf8Path, std::string& out)
{
	std::tstring p = DarkEdif::MakePathUnembeddedIfNeeded(this, DarkEdif::UTF8ToTString(utf8Path));
	if (!p.empty() && p[0] == _T('>'))   // DarkEdif's way of reporting an error
		return false;
	std::ifstream f(p.c_str(), std::ios::binary);
	if (!f)
		return false;
	std::ostringstream ss;
	ss << f.rdbuf();
	out = ss.str();
	return true;
}

const TCHAR* Extension::Text(const std::string& utf8)
{
	return Runtime.CopyString(DarkEdif::UTF8ToTString(utf8).c_str());
}

minimap::Marker& Extension::MarkerFor(const std::string& utf8Name)
{
	const std::string key = minimap::lowerCase(utf8Name);
	const bool isNew = overlay.markers.find(key) == overlay.markers.end();
	minimap::Marker& m = overlay.markers[key];
	if (isNew)
		m.type = key;   // a marker shows the icon type of its own name until told otherwise
	return m;
}

int Extension::RoomParam(const TCHAR* name)
{
	const std::string n = DarkEdif::TStringToUTF8(name);
	const int r = world.findRoom(n);
	if (r < 0)
		SetError(world.isLoaded() ? "There is no room called '" + n + "' in the world." : "No world is loaded (room '" + n + "').");
	return r;
}

// Scroll of the Fusion layer this object is on: the map area is drawn at (object position - layer scroll) in the window.
bool Extension::GetLayerScroll(int& lx, int& ly)
{
	lx = rhPtr ? rhPtr->get_WindowX() : 0;
	ly = rhPtr ? rhPtr->get_WindowY() : 0;
#ifdef FUSION_INTERNAL_ACCESS
	if (rhPtr && rdPtr && rhPtr->rhFrame && rhPtr->rhFrame->LayerAccess)
	{
		auto* ros = rdPtr->get_ros();
		const int layer = ros ? (int)ros->get_layer() : -1;
		if (layer >= 0 && layer < rhPtr->rhFrame->NumberOfLayers)
		{
			const auto& L = rhPtr->rhFrame->LayerAccess[layer];
			lx = (int)std::floor(rhPtr->get_WindowX() * L.xCoef);
			ly = (int)std::floor(rhPtr->get_WindowY() * L.yCoef);
			return true;
		}
	}
#endif
	return false;
}

void Extension::GetWindowSize(int& w, int& h)
{
	w = 640; h = 480;
#ifdef FUSION_INTERNAL_ACCESS
	if (rhPtr && rhPtr->rh3.rh3WindowSx > 0 && rhPtr->rh3.rh3WindowSy > 0)
	{
		w = rhPtr->rh3.rh3WindowSx;
		h = rhPtr->rh3.rh3WindowSy;
	}
#endif
}

minimap::WorldRect Extension::VisibleArea()
{
	if (customArea)
		return customAreaRect;
	minimap::WorldRect r;
	int w = 0, h = 0;
	GetWindowSize(w, h);
	r.x = rhPtr ? rhPtr->get_WindowX() : 0;
	r.y = rhPtr ? rhPtr->get_WindowY() : 0;
	r.w = w; r.h = h;
	if (coordMode == 0)
	{
		// Fusion coordinates are local to the current room
		if (currentRoom < 0 || currentRoom >= (int)world.rooms.size())
			return minimap::WorldRect();
		r.x += world.rooms[currentRoom].x;
		r.y += world.rooms[currentRoom].y;
	}
	return r;
}

void Extension::ApplyCellSize()
{
	int ww = 0, wh = 0;
	GetWindowSize(ww, wh);
	const int w = cellSizeW > 0 ? cellSizeW : ww, h = cellSizeH > 0 ? cellSizeH : wh;
	if (w == style.cellW && h == style.cellH && w == explorer.cellW && h == explorer.cellH)
		return;
	style.cellW = explorer.cellW = w;
	style.cellH = explorer.cellH = h;
	++style.version;
	explorer.invalidate();
}

int Extension::MapOriginX() { return rdPtr ? rdPtr->get_rHo()->get_X() : 0; }
int Extension::MapOriginY() { return rdPtr ? rdPtr->get_rHo()->get_Y() : 0; }

///
/// RUNTIME
///

REFLAG Extension::Handle()
{
	++handleCalls;
	if (!pendingLoad.empty())
	{
		const std::string path = pendingLoad;
		pendingLoad.clear();
		LoadWorld(DarkEdif::UTF8ToTString(path).c_str());
	}

	if (world.isLoaded())
	{
		ApplyCellSize();
		if (!followMarker.empty())
		{
			const minimap::Marker* m = overlay.findMarker(followMarker);
			if (m && m->placed) { view.centerX = m->x; view.centerY = m->y; }
		}
		const minimap::Marker* player = overlay.findMarker("player");
		if (player && player->placed)
			explorer.update(world, player->x, player->y, VisibleArea());
		// Maps are read lazily (also while drawing): report the ones that failed
		for (std::size_t i = 0; i < world.rooms.size(); ++i)
			if (!world.rooms[i].loadError.empty() && reportedRoomErrors.insert((int)i).second)
				SetError(world.rooms[i].loadError);
	}

	if (!pendingErrors.empty())
	{
		const std::vector<std::string> errors = std::move(pendingErrors);
		pendingErrors.clear();
		for (const std::string& e : errors)
		{
			lastError = e;
			Runtime.GenerateEvent(CondId::OnError);
		}
	}
	// Manual display: Fusion calls Display() when the frame is redrawn. Ask for that every frame, the map is cheap to draw
	// (room shapes are cached as merged rectangles).
	return REFLAG::DISPLAY;
}

// Fills a rectangle of the frame surface by stretching a 1x1 surface of that colour (DarkEdif's DrawRectangle and
// FillSectionWith throw "Not implemented").
void Extension::FillRect(DarkEdif::Surface& frame, int x, int y, int w, int h, std::uint32_t rgb, int opacity)
{
	const int x0 = std::max(x, 0), y0 = std::max(y, 0);
	const int x1 = std::min(x + w, (int)frame.GetWidth()), y1 = std::min(y + h, (int)frame.GetHeight());
	if (x1 <= x0 || y1 <= y0 || opacity <= 0)
		return;
	std::unique_ptr<DarkEdif::Surface>& s = colorSurfs[rgb];
	if (!s)
	{
		s = std::make_unique<DarkEdif::Surface>(rhPtr, true, false, (std::size_t)1, (std::size_t)1, false);
		s->SetPixel(DarkEdif::Point(0, 0), DarkEdif::ColorRGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF), false);
	}
	// Blend parameter: 0 = all source colour, 128 = all destination
	const bool blend = opacity < 100;
	const std::uint8_t coef = blend ? (std::uint8_t)((100 - opacity) * 128 / 100) : 0;
	const bool ok = s->CopySection(DarkEdif::Rect(0, 0, 1, 1), frame, DarkEdif::Rect(x0, y0, x1, y1), false,
		DarkEdif::BlitOptions::None, blend ? BlitOperation::Blend : BlitOperation::Copy, coef);
	ok ? ++blits : ++failedBlits;
}

void Extension::DrawIcon(DarkEdif::Surface& frame, const minimap::IconToDraw& icon, int left, int top)
{
	const auto it = iconImages.find(minimap::lowerCase(icon.type));
	if (it == iconImages.end() || !it->second.surf)
		return;
	DarkEdif::Surface& img = *it->second.surf;
	const int w = (int)img.GetWidth(), h = (int)img.GetHeight();
	int cx = (int)std::floor(icon.x), cy = (int)std::floor(icon.y);
	if (icon.keepInView)
	{
		cx = std::max(it->second.hotX, std::min(cx, viewW - (w - it->second.hotX)));
		cy = std::max(it->second.hotY, std::min(cy, viewH - (h - it->second.hotY)));
	}
	// Destination, clipped to the map area and the frame; the source rectangle is clipped the same way (no scaling)
	int dx0 = left + cx - it->second.hotX, dy0 = top + cy - it->second.hotY;
	int sx0 = 0, sy0 = 0, cw = w, ch = h;
	const int clipX0 = std::max(left, 0), clipY0 = std::max(top, 0);
	const int clipX1 = std::min(left + viewW, (int)frame.GetWidth()), clipY1 = std::min(top + viewH, (int)frame.GetHeight());
	if (dx0 < clipX0) { sx0 += clipX0 - dx0; cw -= clipX0 - dx0; dx0 = clipX0; }
	if (dy0 < clipY0) { sy0 += clipY0 - dy0; ch -= clipY0 - dy0; dy0 = clipY0; }
	cw = std::min(cw, clipX1 - dx0);
	ch = std::min(ch, clipY1 - dy0);
	if (cw <= 0 || ch <= 0)
		return;
	const DarkEdif::BlitOptions options = img.IsHWA() ? DarkEdif::BlitOptions::CopyAlpha : DarkEdif::BlitOptions::None;
	const bool ok = img.CopySection(DarkEdif::Rect(sx0, sy0, sx0 + cw, sy0 + ch), frame, DarkEdif::Rect(dx0, dy0, dx0 + cw, dy0 + ch), true,
		options, BlitOperation::Copy, 0);
	ok ? ++blits : ++failedBlits;
}

#if DARKEDIF_DISPLAY_TYPE == DARKEDIF_DISPLAY_MANUAL
void Extension::Display()
{
	++displayCalls;
	if (!rhPtr || !rdPtr)
		return;
	DarkEdif::Surface& frame = DarkEdif::Surface::CreateFromMainWindow(rhPtr);
	int lx = 0, ly = 0;
	GetLayerScroll(lx, ly);
	const int left = MapOriginX() - lx, top = MapOriginY() - ly;
	view.width = viewW;
	view.height = viewH;

	if (!world.isLoaded())
	{
		// Red square: Display() runs but no world is loaded (visible without any events)
		FillRect(frame, left, top, std::min(16, viewW), std::min(16, viewH), 0xFF0000, 100);
		return;
	}
	if (hasBackground)
		FillRect(frame, left, top, viewW, viewH, background, backgroundOpacity);
	renderer.build(world, style, view, rects);
	for (const minimap::DrawRect& r : rects)
		FillRect(frame, left + r.x, top + r.y, r.w, r.h, r.color, 100);
	overlay.collect(world, view, 64, icons);
	for (const minimap::IconToDraw& icon : icons)
		DrawIcon(frame, icon, left, top);
}

void Extension::GetZoneInfos() {}
DarkEdif::Surface* Extension::GetDisplaySurface() { return nullptr; }
DarkEdif::CollisionMask* Extension::GetCollisionMask(std::uint32_t) { return nullptr; }
#endif

///
/// FALLBACKS
///

void Extension::UnlinkedAction(int ID)
{
	DarkEdif::MsgBox::Error(_T("Extension::UnlinkedAction() called"), _T("Running a fallback for action ID %d. Make sure you ran LinkAction()."), ID);
}

long Extension::UnlinkedCondition(int ID)
{
	DarkEdif::MsgBox::Error(_T("Extension::UnlinkedCondition() called"), _T("Running a fallback for condition ID %d. Make sure you ran LinkCondition()."), ID);
	return 0;
}

long Extension::UnlinkedExpression(int ID)
{
	DarkEdif::MsgBox::Error(_T("Extension::UnlinkedExpression() called"), _T("Running a fallback for expression ID %d. Make sure you ran LinkExpression()."), ID);
	if ((std::size_t)ID < Edif::SDK->ExpressionInfos.size() && Edif::SDK->ExpressionInfos[ID]->Flags.ef == ExpReturnType::String)
		return (long)Runtime.CopyString(_T(""));
	return 0;
}
