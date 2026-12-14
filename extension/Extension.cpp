#include "Common.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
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
	LinkAction(1, SetCurrentMap);
	LinkAction(2, SetMarkerImage);
	LinkAction(3, SetMarkerVisibility);
	LinkAction(4, ShowTiledObjects);
	LinkAction(5, SetTiledObjectMarker);
	LinkAction(6, SetPlayerObject);
	LinkAction(7, ShowMarkerAtObject);
	LinkAction(8, RemoveMarkerAtObject);
	LinkAction(9, RevealMap);
	LinkAction(10, RevealSection);
	LinkAction(11, RevealAll);
	LinkAction(12, ResetMap);
	LinkAction(13, SetRevealMode);
	LinkAction(14, SetShowWalls);
	LinkAction(15, SetBlockSize);
	LinkAction(16, SetColors);
	LinkAction(17, SetOutlineWidth);
	LinkAction(18, SetKnownOpacity);
	LinkAction(19, SetBackground);
	LinkAction(20, SetCollisionLayers);
	LinkAction(21, SetSolidObjectProperty);
	LinkAction(22, SetTiledObjectSolid);
	LinkAction(23, SetSectionProperty);
	LinkAction(24, SetFillColourProperty);
	LinkAction(25, SetOutlineColourProperty);
	LinkAction(26, SetZoom);
	LinkAction(27, ZoomBy);
	LinkAction(28, PanBy);
	LinkAction(29, CenterOn);
	LinkAction(30, FollowPlayer);
	LinkAction(31, FitWorld);
	LinkAction(32, SetMinimapSize);
	LinkAction(33, SaveToFile);
	LinkAction(34, LoadFromFile);
	LinkAction(35, LoadState);
	LinkCondition(0, OnError);
	LinkCondition(1, IsMapVisited);
	LinkCondition(2, IsSectionRevealed);
	LinkCondition(3, IsDiscoveredAt);
	LinkExpression(0, CurrentMap);
	LinkExpression(1, ExploredPercent);
	LinkExpression(2, Zoom);
	LinkExpression(3, DiscoveredMapText);
	LinkExpression(4, TiledObjectAt);
	LinkExpression(5, TiledObjectMarker);
	LinkExpression(6, MinimapXOf);
	LinkExpression(7, MinimapYOf);
	LinkExpression(8, GameXAt);
	LinkExpression(9, GameYAt);
	LinkExpression(10, MapAt);
	LinkExpression(11, Error);
	LinkExpression(12, DebugInfo);
	// END LINKS

	const auto& props = edPtr->Props;
	const auto str = [&](int id) { return DarkEdif::TStringToUTF8(props.GetPropertyStr(id)); };
	const auto num = [&](int id) { return (int)std::lround(props.GetPropertyNum(id)); };
	const auto rgb = [](int c) { return (std::int32_t)(((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF)); };   // Fusion 0x00BBGGRR

	// Style and reveal mode: this object's own
	const std::string reveal = str(PropId::RevealMode);
	explorer.mode = reveal == "Sight" ? minimap::RevealMode::Sight : reveal == "By action only" ? minimap::RevealMode::ActionOnly : minimap::RevealMode::AsVisited;
	const std::string detail = str(PropId::MapDetail);
	style.showWalls = detail != "Tiles without walls" && detail != "Screens";
	blockTiles = detail == "Screens" ? 0 : 1;
	style.everywhere = minimap::Colors{ rgb(num(PropId::FillColour)), rgb(num(PropId::OutlineColour)) };
	style.outlineWidth = std::max(0, num(PropId::OutlineWidth));
	style.knownOpacity = std::clamp(num(PropId::KnownOpacity), 0, 100);
	background = (std::uint32_t)rgb(num(PropId::BackgroundColour));
	backgroundOpacity = std::clamp(num(PropId::BackgroundOpacity), 0, 100);
	mapMode = MapMode::FrameName;   // until 'Set current map'
	startNames.collisionLayers = str(PropId::SolidTiledLayers);
	startNames.solidObject = str(PropId::SolidTiledObjectProperty);
	startNames.section = str(PropId::SectionProperty);
	startNames.fillColor = str(PropId::FillColourProperty);
	startNames.outlineColor = str(PropId::OutlineColourProperty);

	// The minimap is the object's size from the frame editor. With manual display nothing else gives the object a size, and
	// Fusion does not call Display() for a 0x0 object.
	viewW = std::max(1, (int)edPtr->objSize.width);
	viewH = std::max(1, (int)edPtr->objSize.height);
	view.width = viewW;
	view.height = viewH;
	if (rdPtr)
		rdPtr->get_rHo()->SetSize(viewW, viewH);

	// The world is shared by every minimap object and kept between frames
	session = (Session*)Runtime.ReadGlobal(_T("TiledMinimap"));
	if (!session)
	{
		session = new Session();
		Runtime.WriteGlobal(_T("TiledMinimap"), session);
	}
	ReadMarkerProperties(edPtr);
	const std::string path = str(PropId::WorldFile);
	if (!path.empty())
		LoadWorld(DarkEdif::UTF8ToTString(path).c_str());
	else if (world().isLoaded())
		AttachWorld(true);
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

std::string Extension::FrameName()
{
#ifdef FUSION_INTERNAL_ACCESS
	if (rhPtr && rhPtr->get_App() && rhPtr->get_App()->get_Frame())
		return DarkEdif::TStringToUTF8(rhPtr->get_App()->get_Frame()->get_name());
#endif
	return std::string();
}

// Each marker of the Markers window is set up by the first object of the session that has it; later objects (in this frame
// or the next ones) leave it as it is, so changes made by actions stay.
void Extension::ReadMarkerProperties(const EDITDATA* edPtr)
{
	const MarkerSlots& list = edPtr->markers;
	for (int i = 0; i < list.Count(); ++i)
	{
		const MarkerSlot& slot = list.slots[i];
		const std::string name = MarkerSlots::GetText(slot.name), key = minimap::lowerCase(name);
		if (key.empty() || !session->knownMarkers.insert(key).second)
			continue;
		// Image 0: no picture of its own, the map pin is drawn
		if (slot.imageId != 0 && slot.imageId != UINT16_MAX && !SetPicture(key, slot.imageId, -1, -1))
			SetError("Marker '" + name + "': could not load its picture (image " + std::to_string(slot.imageId) + ").");
		if (slot.visibility <= 4)
			session->markers.visibility[key] = (minimap::MarkerVisibility)slot.visibility;
		const std::string value = MarkerSlots::GetText(slot.tiledValue);
		if ((slot.showBy == MarkerSlots::ShowByClass || slot.showBy == MarkerSlots::ShowByName) && !value.empty())
			session->markers.setRule(slot.showBy == MarkerSlots::ShowByName ? minimap::MarkerRule::Name : minimap::MarkerRule::Class, value, name);
	}
}

#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
// Drawn into Fusion's frame, a software surface is only transparent where its alpha channel says so: a transparent colour
// is ignored (the magenta around pins was drawn), and so is the blend of a blit. So every surface drawn with see-through
// parts gets an alpha channel; `alphaOf(x, y)` gives each pixel's alpha (0 = transparent, 255 = opaque).
template <class AlphaOf>
static void WriteAlpha(cSurface& s, AlphaOf alphaOf)
{
	const int w = s.GetWidth(), h = s.GetHeight();
	std::vector<std::uint8_t> values((std::size_t)w * h);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
			values[(std::size_t)y * w + x] = alphaOf(x, y);
	LPBYTE a = s.LockAlpha();
	if (!a)
		return;
	const int pitch = s.GetAlphaPitch();   // negative when the rows are stored bottom-up
	for (int y = 0; y < h; ++y)
		std::memcpy(a + (std::ptrdiff_t)y * pitch, &values[(std::size_t)y * w], w);
	s.UnlockAlpha();
}
#endif

// Copies an image of Fusion's image bank as the marker's picture, as a GPU texture when the display mode has them.
bool Extension::SetPicture(const std::string& marker, std::uint16_t imageId, int hotX, int hotY)
{
	// A software bitmap: copying the image into a GPU texture sometimes left the texture with garbage in it
	std::unique_ptr<DarkEdif::Surface> surf;
#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
	// DarkEdif's CreateFromImageBankID copies the colours but not the alpha channel (transparent parts became black): copy
	// both, and the transparent colour of images without alpha.
	cSurface locked;
	if (!LockImageSurface(rhPtr->rhIdAppli, imageId, locked, (int)LockImageSurfaceMode::ReadBlitOnly))
		return false;
	const bool alpha = locked.HasAlpha() != FALSE;
	if (locked.GetWidth() > 0 && locked.GetHeight() > 0)
	{
		// Always with an alpha channel (see WriteAlpha): images with a transparent colour get alpha 0 on that colour
		surf = std::make_unique<DarkEdif::Surface>(rhPtr, true, false, locked.GetWidth(), locked.GetHeight(), true);
		if (!locked.Blit(*surf->surf, 0, 0, BlitMode::BMODE_OPAQUE, BlitOp::BOP_COPY, 0, alpha ? (ULONG)WinSurf_BlitOptions::CopyAlpha : 0))
			surf.reset();
		else if (!alpha)
		{
			const COLORREF key = locked.GetTransparentColor() & 0xFFFFFF;
			cSurface& s = *surf->surf;
			WriteAlpha(s, [&](int x, int y) {
				COLORREF c = 0;
				s.GetPixel(x, y, c);
				return (std::uint8_t)((c & 0xFFFFFF) == key ? 0 : 255);
			});
		}
	}
	UnlockImageSurface(locked);
#else
	surf = DarkEdif::Surface::CreateFromImageBankID(rhPtr, imageId, true, false);
#endif
	if (!surf || surf->GetWidth() == 0)
		return false;
	const int w = (int)surf->GetWidth(), h = (int)surf->GetHeight();
	if (hotX < 0)
	{
		hotX = w / 2, hotY = h / 2;
#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
		Img info = {};
		if (GetImageInfos(rhPtr->rhIdAppli, imageId, &info) && info.imgWidth == w && info.imgHeight == h)
			hotX = info.imgXSpot, hotY = info.imgYSpot;
#endif
	}
	Session::Picture& pic = session->pictures[marker];
	pic.hotX = std::clamp(hotX, 0, w);
	pic.hotY = std::clamp(hotY, 0, h);
	pic.surf = std::move(surf);
	return true;
}

// The picture of markers that have none of their own
const Extension::Session::Picture& Extension::DefaultPicture()
{
	Session::Picture& pic = session->defaultPicture;
	if (pic.surf)
		return pic;
#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
	// With an alpha channel, transparent around the pin (see WriteAlpha)
	pic.surf = std::make_unique<DarkEdif::Surface>(rhPtr, true, false, MapPin::Size, MapPin::Size, true);
	for (int y = 0; y < MapPin::Size; ++y)
		for (int x = 0; x < MapPin::Size; ++x)
		{
			const std::uint32_t rgb = MapPin::Pixel(x, y);
			pic.surf->surf->SetPixel(x, y, RGB(rgb >> 16, (rgb >> 8) & 255, rgb & 255));
		}
	WriteAlpha(*pic.surf->surf, [](int x, int y) { return (std::uint8_t)(MapPin::Pixel(x, y) == MapPin::Transparent ? 0 : 255); });
#else
	// The mock skips magenta in transparent copies
	pic.surf = std::make_unique<DarkEdif::Surface>(rhPtr, true, false, MapPin::Size, MapPin::Size, false);
	for (int y = 0; y < MapPin::Size; ++y)
		for (int x = 0; x < MapPin::Size; ++x)
		{
			const std::uint32_t rgb = MapPin::Pixel(x, y);
			pic.surf->SetPixel(DarkEdif::Point(x, y), DarkEdif::ColorRGB(rgb >> 16, (rgb >> 8) & 255, rgb & 255), false);
		}
#endif
	pic.hotX = MapPin::HotX;
	pic.hotY = MapPin::HotY;
	return pic;
}

#if defined(_WIN32) && !defined(NOPROPS)
// Called by DarkEdif's EnumElts (patched by ci/assemble.ps1) after its own Image List properties: gives Fusion the image IDs
// of the Markers window, so the images are kept when the MFA is saved or the game is built, and renumbered when merged.
int DarkEdifExt_EnumImages(EDITDATA* edPtr, ENUMELTPROC enumProc, LPARAM p1, LPARAM p2, std::vector<std::pair<std::uint16_t*, int>>& done)
{
	MarkerSlots& list = edPtr->markers;
	for (int i = 0; i < list.Count(); ++i)
	{
		std::uint16_t& id = list.slots[i].imageId;
		if (id == 0 || id == UINT16_MAX)
			continue;
		const int error = enumProc(&id, IMG_TAB, p1, p2);
		if (error)
			return error;
		done.push_back(std::make_pair(&id, (int)IMG_TAB));   // undone by DarkEdif if a later one fails
	}
	return 0;
}
#endif

#if EditorBuild && defined(_WIN32)
// Puts the map pin in Fusion's image bank, as the picture of a new marker of the Markers window. Returns its image ID, 0 if
// it failed.
std::uint16_t DarkEdifExt_CreatePinImage(mv* mV)
{
	if (!mV || !mV->mvIdAppli)
		return 0;
	constexpr int stride = MapPin::Size * 3;   // 24-bit rows; 48 bytes is already a multiple of 4
	std::vector<std::uint8_t> dib(sizeof(BITMAPINFOHEADER) + stride * MapPin::Size);
	BITMAPINFOHEADER& h = *(BITMAPINFOHEADER*)dib.data();
	h.biSize = sizeof(BITMAPINFOHEADER);
	h.biWidth = MapPin::Size;
	h.biHeight = MapPin::Size;   // bottom-up rows
	h.biPlanes = 1;
	h.biBitCount = 24;
	h.biCompression = BI_RGB;
	h.biSizeImage = stride * MapPin::Size;
	for (int y = 0; y < MapPin::Size; ++y)
		for (int x = 0; x < MapPin::Size; ++x)
		{
			const std::uint32_t rgb = MapPin::Pixel(x, y);
			std::uint8_t* p = dib.data() + sizeof(BITMAPINFOHEADER) + (MapPin::Size - 1 - y) * stride + x * 3;
			p[0] = rgb & 255; p[1] = (rgb >> 8) & 255; p[2] = (rgb >> 16) & 255;   // BGR
		}
	Img img = {};
	img.imgXSpot = MapPin::HotX;
	img.imgYSpot = MapPin::HotY;
	const DWORD id = DibToImageEx((Appli*)mV->mvIdAppli, &img, &h, RGB(255, 0, 255), 0);
	return id > 0 && id < 0xFFFF ? (std::uint16_t)id : 0;
}
#endif

// A world was loaded, or this object found the one of an earlier frame: find the current map again and show everything.
void Extension::AttachWorld(bool fit)
{
	renderer.clear();
	explorer.invalidate();
	if (mapMode == MapMode::WholeWorld)
		currentMap = -1;
	else if (mapMode == MapMode::FrameName)
	{
		const std::string frame = FrameName();
		currentMap = world().findRoom(frame);
		currentMapName = currentMap >= 0 ? world().rooms[currentMap].name : std::string();
		if (currentMap < 0)
		{
			currentMap = -2;
			SetError("This frame is called '" + frame + "', but the world has no map of that name. Rename the frame or the map, or change the 'Current map' property.");
		}
	}
	else if (!currentMapName.empty())   // set by action before the world was loaded
	{
		currentMap = world().findRoom(currentMapName);
		if (currentMap < 0)
		{
			currentMap = -2;
			SetError("Set current map: the world has no map called '" + currentMapName + "'.");
		}
	}
	if (fit)
		FitWorld();
}

void Extension::SetCurrentMapIndex(int index)
{
	currentMap = index;
	currentMapName = index >= 0 ? world().rooms[index].name : std::string();
	explorer.invalidate();
}

bool Extension::MapOrigin(double& x, double& y)
{
	x = y = 0;
	if (currentMap == -1)
		return true;
	if (currentMap < 0 || currentMap >= (int)world().rooms.size())
		return false;
	x = world().rooms[currentMap].x;
	y = world().rooms[currentMap].y;
	return true;
}

bool Extension::ToWorld(double x, double y, double& wx, double& wy)
{
	double ox, oy;
	const bool ok = MapOrigin(ox, oy);
	wx = x + ox;
	wy = y + oy;
	return ok;
}

int Extension::MapParam(const TCHAR* name, const char* what)
{
	const std::string n = DarkEdif::TStringToUTF8(name ? name : _T(""));
	if (!world().isLoaded())
		return SetError(std::string(what) + ": no world is loaded."), -1;
	if (n.empty())
	{
		if (currentMap >= 0)
			return currentMap;
		return SetError(std::string(what) + ": give a map name (there is no current map" + (currentMap == -1 ? ", the frame holds the whole world)." : ").")), -1;
	}
	const int r = world().findRoom(n);
	if (r < 0)
		SetError(std::string(what) + ": there is no map called '" + n + "' in the world.");
	return r;
}

bool Extension::CheckObject(int map, int id, const char* what)
{
	if (!world().ensureLoaded(map) || world().rooms[map].findObject(id))
		return true;   // a map that cannot be read reports its own error
	SetError(std::string(what) + ": map '" + world().rooms[map].name + "' has no Tiled object with ID " + std::to_string(id) + ".");
	return false;
}

// Where the window is in the frame. The minimap is drawn at (object position - window position) on every layer: Fusion
// itself moves the objects of a layer with a scroll coefficient other than 1 as the window scrolls (a HUD layer's
// objects keep the same distance to the window's corner), so the layer's coefficient must not be applied again here.
void Extension::GetWindowPosition(int& wx, int& wy)
{
	wx = rhPtr ? rhPtr->get_WindowX() : 0;
	wy = rhPtr ? rhPtr->get_WindowY() : 0;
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
	minimap::WorldRect r;
	int w = 0, h = 0, x = 0, y = 0;
	GetWindowSize(w, h);
	GetWindowPosition(x, y);
	if (!ToWorld(x, y, r.x, r.y))
		return minimap::WorldRect();
	r.w = w; r.h = h;
	return r;
}

// Fusion objects are found again each frame by their fixed value; one that is gone loses its marker (the player keeps its
// last position).
void Extension::UpdateObjects()
{
	if (playerFixed)
	{
		RunObject* o = Runtime.RunObjPtrFromFixed(playerFixed);
		if (!o)
			playerFixed = 0;
		else if (ToWorld(o->get_rHo()->get_X(), o->get_rHo()->get_Y(), playerX, playerY))
			hasPlayerPos = true;
	}
	for (std::size_t i = 0; i < objectMarkers.size(); )
	{
		RunObject* o = Runtime.RunObjPtrFromFixed(objectMarkers[i].fixed);
		if (!o)
		{
			objectMarkers.erase(objectMarkers.begin() + (long)i);
			continue;
		}
		ToWorld(o->get_rHo()->get_X(), o->get_rHo()->get_Y(), objectMarkers[i].x, objectMarkers[i].y);
		++i;
	}
}

int Extension::MapOriginX() { return rdPtr ? rdPtr->get_rHo()->get_X() : 0; }
int Extension::MapOriginY() { return rdPtr ? rdPtr->get_rHo()->get_Y() : 0; }

///
/// RUNTIME
///

REFLAG Extension::Handle()
{
	++handleCalls;
	if (world().isLoaded())
	{
		int ww = 0, wh = 0;
		GetWindowSize(ww, wh);
		style.blockTiles = blockTiles;
		style.blockW = ww;
		style.blockH = wh;
		UpdateObjects();
		if (followPlayer && hasPlayerPos)
		{
			view.centerX = playerX;
			view.centerY = playerY;
		}
		if (hasPlayerPos && currentMap != -2)
			explorer.update(world(), playerX, playerY, VisibleArea());
		else if (!playerFixed && currentMap != -2)
			explorer.updateWithoutPlayer(world(), VisibleArea(), currentMap);   // as visited: the Fusion window, even without a player
		// Maps are read lazily (also while drawing): report the ones that failed, once
		for (std::size_t i = 0; i < world().rooms.size(); ++i)
			if (!world().rooms[i].loadError.empty() && session->reportedMapErrors.insert((int)i).second)
				SetError(world().rooms[i].loadError);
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
	// Manual display: Fusion calls Display() when the frame is redrawn. Ask for that every frame, the minimap is cheap to draw
	// (map shapes are cached as merged rectangles).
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
	opacity = std::min(opacity, 100);
#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
	// A 1x1 pixel with the opacity in its alpha channel, stretched over the rectangle: Fusion ignores the blend of a blit
	// into the frame (any opacity drew fully opaque), but it does mix by alpha (see WriteAlpha)
	std::unique_ptr<DarkEdif::Surface>& s = colorSurfs[(rgb & 0xFFFFFF) | ((std::uint32_t)opacity << 24)];
	if (!s)
	{
		s = std::make_unique<DarkEdif::Surface>(rhPtr, true, false, (std::size_t)1, (std::size_t)1, true);
		s->surf->SetPixel(0, 0, RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF));
		WriteAlpha(*s->surf, [&](int, int) { return (std::uint8_t)(opacity * 255 / 100); });
	}
	const bool ok = s->CopySection(DarkEdif::Rect(0, 0, 1, 1), frame, DarkEdif::Rect(x0, y0, x1, y1), opacity < 100,
		DarkEdif::BlitOptions::None, BlitOperation::Copy, 0);
#else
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
#endif
	ok ? ++blits : ++failedBlits;
}

void Extension::DrawMarker(DarkEdif::Surface& frame, const minimap::MarkerToDraw& marker, int left, int top)
{
	const auto it = session->pictures.find(marker.marker);
	const Session::Picture& pic = it != session->pictures.end() && it->second.surf ? it->second : DefaultPicture();
	if (!pic.surf)
		return;
	DarkEdif::Surface& img = *pic.surf;
	const int w = (int)img.GetWidth(), h = (int)img.GetHeight();
	int cx = (int)std::floor(marker.x), cy = (int)std::floor(marker.y);
	if (marker.keepAtEdge)
	{
		cx = std::max(pic.hotX, std::min(cx, viewW - (w - pic.hotX)));
		cy = std::max(pic.hotY, std::min(cy, viewH - (h - pic.hotY)));
	}
	// Destination, clipped to the minimap and the frame; the source rectangle is clipped the same way (no scaling)
	int dx0 = left + cx - pic.hotX, dy0 = top + cy - pic.hotY;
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
	GetWindowPosition(lx, ly);
	const int left = MapOriginX() - lx, top = MapOriginY() - ly;
	view.width = viewW;
	view.height = viewH;

	if (!world().isLoaded())
	{
		// Red square: Display() runs but no world is loaded (visible without any events)
		FillRect(frame, left, top, std::min(16, viewW), std::min(16, viewH), 0xFF0000, 100);
		return;
	}
	FillRect(frame, left, top, viewW, viewH, background, backgroundOpacity);
	renderer.build(world(), style, view, rects);
	for (const minimap::DrawRect& r : rects)
		FillRect(frame, left + r.x, top + r.y, r.w, r.h, r.color, r.opacity);

	// Markers: Tiled objects, Fusion objects, then the player on top
	std::vector<minimap::PlacedMarker> placed;
	for (const ObjectMarker& m : objectMarkers)
		placed.push_back({ m.marker, m.x, m.y });
	if (hasPlayerPos && !playerMarker.empty())
		placed.push_back({ playerMarker, playerX, playerY });
	session->markers.collect(world(), view, 64, placed, markersToDraw);
	for (const minimap::MarkerToDraw& m : markersToDraw)
		DrawMarker(frame, m, left, top);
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
