#include "Common.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>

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
	LinkAction(0, LoadWorldFile);
	LinkAction(1, SetCurrentMap);
	LinkAction(2, MakeMarkerInvisible);
	LinkAction(3, MakeMarkerReappear);
	LinkAction(4, AddMarkerOnTiledObjects);
	LinkAction(5, ChangeTiledObjectMarker);
	LinkAction(6, SetPlayerObject);
	LinkAction(7, AddMarkerOnFusionObject);
	LinkAction(8, RemoveMarkerFromFusionObject);
	LinkAction(9, RevealMap);
	LinkAction(10, RevealSection);
	LinkAction(11, RevealWholeWorld);
	LinkAction(12, ResetExploration);
	LinkAction(13, SetRevealMode);
	LinkAction(14, SetMinimapDetail);
	LinkAction(15, ShowTiledLayersAsRoomBackground);
	LinkAction(16, ShowFillColourOnly);
	LinkAction(17, SetColoursEverywhere);
	LinkAction(18, SetSectionColours);
	LinkAction(19, SetMapColours);
	LinkAction(20, SetOpacity);
	LinkAction(21, SetOutlineWidth);
	LinkAction(22, SetUnexploredOpacity);
	LinkAction(23, SetMinimapBackground);
	LinkAction(24, AssignTiledLayersAsSolid);
	LinkAction(25, AssignTiledObjectsAsSolid);
	LinkAction(26, MakeTiledObjectSolid);
	LinkAction(27, MakeTiledObjectOpen);
	LinkAction(28, AssignSectionProperty);
	LinkAction(29, AssignFillColourProperty);
	LinkAction(30, AssignOutlineColourProperty);
	LinkAction(31, SetZoom);
	LinkAction(32, ZoomBy);
	LinkAction(33, PanBy);
	LinkAction(34, CentreViewOn);
	LinkAction(35, KeepViewCentredOnPlayer);
	LinkAction(36, StopCentringViewOnPlayer);
	LinkAction(37, FitWholeWorldInView);
	LinkAction(38, SetViewLimits);
	LinkAction(39, SetMinimapSize);
	LinkAction(40, SaveExploration);
	LinkAction(41, LoadExploration);
	LinkAction(42, LoadExplorationFromText);
	LinkCondition(0, ObjectOverlapsMarker);
	LinkCondition(1, OnSectionDiscovered);
	LinkCondition(2, OnMapDiscovered);
	LinkCondition(3, OnSectionEntered);
	LinkCondition(4, OnMapEntered);
	LinkCondition(5, IsSectionDiscovered);
	LinkCondition(6, IsMapDiscovered);
	LinkCondition(7, AreAllMapsInWorldDiscovered);
	LinkCondition(8, AreAllMapsInSectionDiscovered);
	LinkCondition(9, IsPositionDiscovered);
	LinkCondition(10, OnError);
	LinkExpression(0, CurrentWorld);
	LinkExpression(1, CurrentMap);
	LinkExpression(2, CurrentSection);
	LinkExpression(3, TiledObjectIDAtMapPos);
	LinkExpression(4, MarkerNameFromTiledObjectID);
	LinkExpression(5, TiledObjectXPos);
	LinkExpression(6, TiledObjectYPos);
	LinkExpression(7, MarkerNameAtMinimapPos);
	LinkExpression(8, TiledObjectIDAtMinimapPos);
	LinkExpression(9, TotalExploredPercent);
	LinkExpression(10, SectionExploredPercent);
	LinkExpression(11, MapExploredPercent);
	LinkExpression(12, LastDiscoveredSection);
	LinkExpression(13, LastDiscoveredMap);
	LinkExpression(14, CurrentZoom);
	LinkExpression(15, MinimapXPosFromMap);
	LinkExpression(16, MinimapYPosFromMap);
	LinkExpression(17, MapXPosFromMinimap);
	LinkExpression(18, MapYPosFromMinimap);
	LinkExpression(19, SectionNameFromMinimapPos);
	LinkExpression(20, MapNameFromMinimapPos);
	LinkExpression(21, ExploredAreaAsText);
	LinkExpression(22, LastError);
	// END LINKS

	const auto& props = edPtr->Props;
	const auto str = [&](int id) { return DarkEdif::TStringToUTF8(props.GetPropertyStr(id)); };
	const auto num = [&](int id) { return (int)std::lround(props.GetPropertyNum(id)); };
	const auto rgb = [](int c) { return (std::int32_t)(((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF)); };   // Fusion 0x00BBGGRR

	// Style and reveal mode: this object's own
	const std::string reveal = str(PropId::RevealMode);
	explorer.mode = reveal == "Sight" ? minimap::RevealMode::Sight : reveal == "By action only" ? minimap::RevealMode::ActionOnly : minimap::RevealMode::AsVisited;
	const std::string detail = str(PropId::MinimapDetail);
	SetMinimapDetail(DarkEdif::UTF8ToTString(detail).c_str());   // the property's choices are the action's words
	style.tileBackground = props.IsPropChecked(PropId::ShowTiledLayersAsRoomBackground);
	compressBackground = props.IsPropChecked(PropId::CompressTiledBackgroundUse256Colours);
	style.fillOpacity = std::clamp(num(PropId::FillOpacity), 0, 100);
	style.outlineOpacity = std::clamp(num(PropId::OutlineOpacity), 0, 100);
	style.everywhere = minimap::Colors{ rgb(num(PropId::FillColour)), rgb(num(PropId::OutlineColour)) };
	style.outlineWidth = std::max(0, num(PropId::OutlineWidth));
	style.knownOpacity = std::clamp(num(PropId::UnexploredOpacity), 0, 100);
	background = (std::uint32_t)rgb(num(PropId::BackgroundColour));
	backgroundOpacity = std::clamp(num(PropId::BackgroundOpacity), 0, 100);
	mapMode = MapMode::FrameName;   // until 'Set current map'
	startNames.collisionLayers = str(PropId::SolidTiledLayers);
	startNames.solidObject = str(PropId::SolidTiledObjectProperty);
	startNames.section = str(PropId::SectionProperty);
	startNames.fillColor = str(PropId::FillColourProperty);
	startNames.outlineColor = str(PropId::OutlineColourProperty);
	startNames.backgroundLayers = str(PropId::RoomBackgroundLayers);
	const std::string keep = str(PropId::KeepViewInside);
	minZoom = std::max(0.0f, props.GetPropertyNum(PropId::MinimumZoom));
	maxZoom = std::max(0.0f, props.GetPropertyNum(PropId::MaximumZoom));
	keepInside = keep == "Nothing" ? 0 : keep == "Explored area" ? 2 : 1;

	// The minimap is the object's size from the frame editor. With manual display nothing else gives the object a size, and
	// Fusion does not call Display() for a 0x0 object.
	viewW = std::clamp((int)edPtr->objSize.width, 1, kMaxMinimapSize);
	viewH = std::clamp((int)edPtr->objSize.height, 1, kMaxMinimapSize);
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
		LoadWorldFile(DarkEdif::UTF8ToTString(path).c_str());
	else if (world().isLoaded())
		AttachWorld(true);
	SyncDiscovered();   // maps discovered in earlier frames do not fire "On map discovered" again
}

Extension::~Extension()
{
}

///
/// HELPERS
///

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
	// Read straight into `out`, at its full size: no second copy of the file in memory
	std::ifstream f(p.c_str(), std::ios::binary | std::ios::ate);
	if (!f)
		return false;
	const std::streamoff size = f.tellg();
	if (size < 0)
		return false;
	out.resize((std::size_t)size);
	f.seekg(0);
	return size == 0 || (bool)f.read(&out[0], size);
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


// Copies an image of Fusion's image bank as the marker's picture: its pixels, with straight alpha (see Session::Picture)
bool Extension::SetPicture(const std::string& marker, std::uint16_t imageId, int hotX, int hotY)
{
	Session::Picture pic;
#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
	// A software copy with an alpha channel (DarkEdif's CreateFromImageBankID loses the alpha channel), then its pixels.
	// Images without alpha get alpha 0 on their transparent colour.
	cSurface locked;
	if (!LockImageSurface(rhPtr->rhIdAppli, imageId, locked, (int)LockImageSurfaceMode::ReadBlitOnly))
		return false;
	const bool alpha = locked.HasAlpha() != FALSE;
	const int w = locked.GetWidth(), h = locked.GetHeight();
	if (w > 0 && h > 0)
	{
		DarkEdif::Surface copy(rhPtr, true, false, w, h, true);
		cSurface& s = *copy.surf;
		if (locked.Blit(s, 0, 0, BlitMode::BMODE_OPAQUE, BlitOp::BOP_COPY, 0, alpha ? (ULONG)WinSurf_BlitOptions::CopyAlpha : 0))
		{
			const COLORREF key = locked.GetTransparentColor() & 0xFFFFFF;
			pic.w = w;
			pic.h = h;
			pic.px.resize((std::size_t)w * h);
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
				{
					COLORREF c = 0;
					s.GetPixel(x, y, c);
					c &= 0xFFFFFF;
					pic.px[(std::size_t)y * w + x] = (!alpha && c == key ? 0u : 0xFF000000u) | ((std::uint32_t)GetRValue(c) << 16) | ((std::uint32_t)GetGValue(c) << 8) | GetBValue(c);
				}
			if (alpha)
			{
				LPBYTE a = s.LockAlpha();
				if (a)
				{
					const int pitch = s.GetAlphaPitch();   // negative when the rows are stored bottom-up
					for (int y = 0; y < h; ++y)
						for (int x = 0; x < w; ++x)
						{
							std::uint32_t& p = pic.px[(std::size_t)y * w + x];
							p = (p & 0xFFFFFF) | ((std::uint32_t)a[(std::ptrdiff_t)y * pitch + x] << 24);
						}
					s.UnlockAlpha();
				}
			}
		}
	}
	UnlockImageSurface(locked);
#else
	// The mock's image bank: pixels as DarkEdif ColorRGB (0xFFBBGGRR); 0 and magenta are transparent
	const auto surf = DarkEdif::Surface::CreateFromImageBankID(rhPtr, imageId, true, false);
	if (surf)
	{
		pic.w = (int)surf->GetWidth();
		pic.h = (int)surf->GetHeight();
		for (std::uint32_t c : surf->px)
		{
			const std::uint32_t rgb = ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
			pic.px.push_back(c == 0 || rgb == 0xFF00FF ? rgb : 0xFF000000u | rgb);
		}
	}
#endif
	if (pic.w <= 0 || pic.h <= 0)
		return false;
	if (hotX < 0)
	{
		hotX = pic.w / 2, hotY = pic.h / 2;
#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
		Img info = {};
		if (GetImageInfos(rhPtr->rhIdAppli, imageId, &info) && info.imgWidth == pic.w && info.imgHeight == pic.h)
			hotX = info.imgXSpot, hotY = info.imgYSpot;
#endif
	}
	pic.hotX = std::clamp(hotX, 0, pic.w);
	pic.hotY = std::clamp(hotY, 0, pic.h);
	session->pictures[marker] = std::move(pic);
	++session->pictureVersion;
	return true;
}

// The picture of markers that have none of their own
const Extension::Session::Picture& Extension::DefaultPicture()
{
	Session::Picture& pic = session->defaultPicture;
	if (pic.ok())
		return pic;
	pic.w = pic.h = MapPin::Size;
	pic.hotX = MapPin::HotX;
	pic.hotY = MapPin::HotY;
	pic.px.resize((std::size_t)pic.w * pic.h);
	for (int y = 0; y < pic.h; ++y)
		for (int x = 0; x < pic.w; ++x)
		{
			const std::uint32_t rgb = MapPin::Pixel(x, y);
			pic.px[(std::size_t)y * pic.w + x] = rgb == MapPin::Transparent ? 0 : 0xFF000000u | rgb;
		}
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
	exploredBounds.clear();
	explorer.invalidate();
	if (mapMode == MapMode::WholeWorld)
		currentMap = -1;
	else if (mapMode == MapMode::FrameName)
	{
		const std::string frame = FrameName();
		currentMap = world().findMap(frame);
		currentMapName = currentMap >= 0 ? world().maps[currentMap].name : std::string();
		if (currentMap < 0)
		{
			currentMap = -2;
			SetError("This frame is called '" + frame + "', but the world has no map of that name. Rename the frame or the map, or change the 'Current map' property.");
		}
	}
	else if (!currentMapName.empty())   // set by action before the world was loaded
	{
		currentMap = world().findMap(currentMapName);
		if (currentMap < 0)
		{
			currentMap = -2;
			SetError("Set current map: the world has no map called '" + currentMapName + "'.");
		}
	}
	if (fit)
		FitWholeWorldInView();
}

void Extension::SetCurrentMapIndex(int index)
{
	currentMap = index;
	currentMapName = index >= 0 ? world().maps[index].name : std::string();
	explorer.invalidate();
}

bool Extension::MapOrigin(double& x, double& y)
{
	x = y = 0;
	if (currentMap == -1)
		return true;
	if (currentMap < 0 || currentMap >= (int)world().maps.size())
		return false;
	x = world().maps[currentMap].x;
	y = world().maps[currentMap].y;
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
	const int r = world().findMap(n);
	if (r < 0)
		SetError(std::string(what) + ": there is no map called '" + n + "' in the world.");
	return r;
}

int Extension::FindMap(const TCHAR* name)
{
	const std::string n = DarkEdif::TStringToUTF8(name ? name : _T(""));
	return n.empty() ? currentMap : world().findMap(n);
}

bool Extension::CheckObject(int map, int id, const char* what)
{
	if (!world().ensureLoaded(map) || world().maps[map].findObject(id))
		return true;   // a map that cannot be read reports its own error
	SetError(std::string(what) + ": map '" + world().maps[map].name + "' has no Tiled object with ID " + std::to_string(id) + ".");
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
		world().wantPictures = style.tileBackground;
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
		ClampView();   // also after following the player, and as the explored area grows

		// Maps discovered since the last frame (by the player or by a reveal action), then the map the player moved into.
		// A section is discovered with its first map, and entered when the player moves into a map of another section.
		std::vector<int> discovered;
		if (knownDiscovered.size() != world().states.size())
			SyncDiscovered();
		for (std::size_t i = 0; i < knownDiscovered.size(); ++i)
			if (world().states[i].discovered && !knownDiscovered[i])
				discovered.push_back((int)i);
		std::set<std::string> sectionsKnown;   // lower case; sections discovered before this frame
		if (!discovered.empty())
			for (std::size_t i = 0; i < knownDiscovered.size(); ++i)
				if (knownDiscovered[i] && world().maps[i].loaded && !world().maps[i].section.empty())
					sectionsKnown.insert(minimap::lowerCase(world().maps[i].section));
		for (std::size_t i = 0; i < knownDiscovered.size(); ++i)
			knownDiscovered[i] = world().states[i].discovered;
		const int in = hasPlayerPos ? world().mapAt(playerX, playerY) : !playerFixed ? currentMap : -1;
		const bool entered = in >= 0 && in != enteredMap;
		if (entered)
			enteredMap = in;
		const auto sectionOf = [&](int r) { return world().ensureLoaded(r) ? world().maps[r].section : std::string(); };
		for (int r : discovered)
		{
			session->lastDiscoveredMap = world().maps[r].name;
			session->lastDiscoveredSection = sectionOf(r);
			if (!session->lastDiscoveredSection.empty() && sectionsKnown.insert(minimap::lowerCase(session->lastDiscoveredSection)).second)
				Runtime.GenerateEvent(CondId::OnSectionDiscovered);
			Runtime.GenerateEvent(CondId::OnMapDiscovered);
		}
		if (entered)
		{
			const std::string key = minimap::lowerCase(sectionOf(in));
			const bool newSection = !key.empty() && key != enteredSection;
			enteredSection = key;
			if (newSection)
				Runtime.GenerateEvent(CondId::OnSectionEntered);
			Runtime.GenerateEvent(CondId::OnMapEntered);
		}
		// Maps (and their tile colours) are read lazily, also while drawing: report the ones that failed, once
		for (std::size_t i = 0; i < world().maps.size(); ++i)
		{
			const minimap::Map& r = world().maps[i];
			if (!r.loadError.empty() && session->reportedMapErrors.insert((int)i).second)
				SetError(r.loadError);
			if (!r.pictureError.empty() && session->reportedPictureErrors.insert((int)i).second)
				SetError("Room background: " + r.pictureError + " The map is filled with the fill colour only.");
		}
		for (const std::string& w : world().warnings)
			SetError(w);
		world().warnings.clear();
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
	// Manual display: Fusion calls Display() when the frame is redrawn. Ask for that every frame: Display() only draws the
	// minimap again when something on it changed, else it puts the same picture on the frame.
	return REFLAG::DISPLAY;
}

void Extension::SyncDiscovered()
{
	knownDiscovered.assign(world().states.size(), 0);
	for (std::size_t i = 0; i < knownDiscovered.size(); ++i)
		knownDiscovered[i] = world().states[i].discovered;
}

// Zoom range, then the centre so the view stays inside the area; an area smaller than the minimap is centred
void Extension::ClampView()
{
	view.width = viewW;
	view.height = viewH;
	view.zoom = std::isfinite(view.zoom) ? std::clamp(view.zoom, kMinZoom, kMaxZoom) : 1.0;
	if (minZoom > 0 && view.zoom < minZoom)
		view.zoom = minZoom;
	if (maxZoom > 0 && view.zoom > maxZoom)
		view.zoom = maxZoom;
	double x = 0, y = 0, w = 0, h = 0;
	if (view.zoom <= 0 || !world().isLoaded() || (keepInside == 1 ? !world().bounds(x, y, w, h) : keepInside == 2 ? !exploredBounds.get(world(), x, y, w, h) : true))
		return;
	const auto keep = [](double& centre, double start, double size, double visible) {
		centre = size <= visible ? start + size / 2 : std::clamp(centre, start + visible / 2, start + size - visible / 2);
	};
	keep(view.centerX, x, w, viewW / view.zoom);
	keep(view.centerY, y, h, viewH / view.zoom);
}

// The minimap is drawn into `canvas` (pixels 0xAARRGGBB, straight alpha), then put on the frame in one blit (Present).
// Blitting each rectangle and marker into Fusion's frame did not work: their blend settings and transparent colours were
// ignored, and marker pixels with alpha 0 drawn over the minimap's own rectangles showed their colour.

using minimap::over;   // `src` (0xAARRGGBB) over `dst`, both straight alpha

void Extension::FillRect(int x, int y, int w, int h, std::uint32_t rgb, int opacity)
{
	const int x0 = std::max(x, 0), y0 = std::max(y, 0), x1 = std::min(x + w, viewW), y1 = std::min(y + h, viewH);
	if (x1 <= x0 || y1 <= y0 || opacity <= 0)
		return;
	const std::uint32_t src = ((std::uint32_t)(std::min(opacity, 100) * 255 + 50) / 100 << 24) | (rgb & 0xFFFFFF);
	for (int py = y0; py < y1; ++py)
	{
		std::uint32_t* row = &canvas[(std::size_t)py * viewW];
		if (src >> 24 == 255)
			std::fill(row + x0, row + x1, src);
		else
			for (int px = x0; px < x1; ++px)
				row[px] = over(row[px], src);
	}
}

// A rectangle filled with a map's tile colours ("Show Tiled layers as room background")
void Extension::FillTiles(const minimap::DrawRect& r)
{
	const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0), x1 = std::min(r.x + r.w, viewW), y1 = std::min(r.y + r.h, viewH);
	if (x1 <= x0 || y1 <= y0 || r.opacity <= 0 || r.map < 0 || r.map >= (int)world().maps.size())
		return;
	const minimap::Map& map = world().maps[r.map];
	if (map.picture.empty() || map.tileW <= 0 || map.tileH <= 0)
		return;
	const std::uint32_t scale = (std::uint32_t)(std::min(r.opacity, 100) * 255 + 50) / 100;
	// The tile of each pixel column and row (as minimap::tileColorAt works it out), -1 outside the map
	tileCols.resize((std::size_t)(x1 - x0));
	for (int px = x0; px < x1; ++px)
	{
		const int tx = (int)std::floor((px + 0.5 - r.mapX) / view.zoom / map.tileW);
		tileCols[px - x0] = tx >= 0 && tx < map.cols ? tx : -1;
	}
	tileRows.resize((std::size_t)(y1 - y0));
	for (int py = y0; py < y1; ++py)
	{
		const int ty = (int)std::floor((py + 0.5 - r.mapY) / view.zoom / map.tileH);
		tileRows[py - y0] = ty >= 0 && ty < map.rows ? ty : -1;
	}
	for (int py = y0; py < y1; ++py)
	{
		if (tileRows[py - y0] < 0)
			continue;
		const std::size_t rowStart = (std::size_t)tileRows[py - y0] * map.cols;
		std::uint32_t* row = &canvas[(std::size_t)py * viewW];
		for (int px = x0; px < x1; ++px)
		{
			const int tx = tileCols[px - x0];
			if (tx < 0)
				continue;
			std::uint32_t c = map.picture.at(rowStart + tx);
			if (scale < 255)
				c = (c & 0xFFFFFF) | ((((c >> 24) * scale + 127) / 255) << 24);
			row[px] = over(row[px], c);
		}
	}
}

const Extension::Session::Picture& Extension::PictureOf(const minimap::MarkerToDraw& marker)
{
	const auto it = session->pictures.find(marker.marker);
	return it != session->pictures.end() && it->second.ok() ? it->second : DefaultPicture();
}

// The top-left corner of a marker's picture in the minimap; markers kept at the edge are moved inside it
static void PictureCorner(const minimap::MarkerToDraw& marker, const Extension::Session::Picture& pic, int viewW, int viewH, int& dx, int& dy)
{
	int cx = (int)std::floor(marker.x), cy = (int)std::floor(marker.y);
	if (marker.keepAtEdge)
	{
		cx = std::max(pic.hotX, std::min(cx, viewW - (pic.w - pic.hotX)));
		cy = std::max(pic.hotY, std::min(cy, viewH - (pic.h - pic.hotY)));
	}
	dx = cx - pic.hotX;
	dy = cy - pic.hotY;
}

bool Extension::MarkerBox(const minimap::MarkerToDraw& marker, int& x0, int& y0, int& x1, int& y1)
{
	const Session::Picture& pic = PictureOf(marker);
	int dx, dy;
	PictureCorner(marker, pic, viewW, viewH, dx, dy);
	x0 = std::max(dx, 0);
	y0 = std::max(dy, 0);
	x1 = std::min(dx + pic.w, viewW);
	y1 = std::min(dy + pic.h, viewH);
	return x1 > x0 && y1 > y0;
}

void Extension::DrawMarker(const minimap::MarkerToDraw& marker)
{
	int x0, y0, x1, y1, dx, dy;
	if (!MarkerBox(marker, x0, y0, x1, y1))
		return;
	const Session::Picture& pic = PictureOf(marker);
	PictureCorner(marker, pic, viewW, viewH, dx, dy);
	for (int y = y0; y < y1; ++y)
	{
		std::uint32_t* row = &canvas[(std::size_t)y * viewW];
		const std::uint32_t* src = &pic.px[(std::size_t)(y - dy) * pic.w];
		for (int x = x0; x < x1; ++x)
			row[x] = over(row[x], src[x - dx]);
	}
}

// Markers count as shown (for the overlap condition and the marker expressions) only if the minimap was drawn in the last
// frame: Fusion does not call Display() for a hidden object.
bool Extension::MarkersShown() { return lastDisplayHandle >= 0 && lastDisplayHandle + 1 >= handleCalls; }

const minimap::MarkerToDraw* Extension::MarkerAt(int frameX, int frameY, bool tiledObjectsOnly)
{
	if (!MarkersShown())
		return nullptr;
	const int x = frameX - MapOriginX(), y = frameY - MapOriginY();
	int x0, y0, x1, y1;
	for (auto it = markersToDraw.rbegin(); it != markersToDraw.rend(); ++it)
		if ((!tiledObjectsOnly || it->map >= 0) && MarkerBox(*it, x0, y0, x1, y1) && x >= x0 && y >= y0 && x < x1 && y < y1)
			return &*it;
	return nullptr;
}

// Puts the canvas on the frame at (left, top), clipped to the frame. `changed`: the canvas was drawn again since the last time.
void Extension::Present(DarkEdif::Surface& frame, int left, int top, bool changed)
{
	const int x0 = std::max(left, 0), y0 = std::max(top, 0);
	const int x1 = std::min(left + viewW, (int)frame.GetWidth()), y1 = std::min(top + viewH, (int)frame.GetHeight());
	if (x1 <= x0 || y1 <= y0)
		return;
#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
	// A software surface with an alpha channel, the one kind of blit into the frame that is drawn see-through correctly.
	// Its pixels are only copied again when the canvas changed.
	if (!canvasSurf || (int)canvasSurf->GetWidth() != viewW || (int)canvasSurf->GetHeight() != viewH)
		canvasSurf = std::make_unique<DarkEdif::Surface>(rhPtr, true, false, viewW, viewH, true), changed = true;
	if (changed && !CopyCanvas())
		return;
	canvasSurf->CopySection(DarkEdif::Rect(x0 - left, y0 - top, x1 - left, y1 - top), frame,
		DarkEdif::Rect(x0, y0, x1, y1), true, DarkEdif::BlitOptions::None, BlitOperation::Copy, 0);
#else
	(void)changed;
	// The test mock's frame: mixed by alpha straight into its pixels (DarkEdif ColorRGB, 0xFFBBGGRR)
	for (int y = y0; y < y1; ++y)
		for (int x = x0; x < x1; ++x)
		{
			const std::uint32_t c = canvas[(std::size_t)(y - top) * viewW + x - left], a = c >> 24;
			if (a == 0)
				continue;
			std::uint32_t& t = frame.px[(std::size_t)y * frame.w + x];
			const std::uint32_t under = ((t & 0xFF) << 16) | (t & 0xFF00) | ((t >> 16) & 0xFF);
			const std::uint32_t mixed = over(0xFF000000u | under, c);
			t = DarkEdif::ColorRGB((mixed >> 16) & 255, (mixed >> 8) & 255, mixed & 255);
		}
#endif
}

#if defined(_WIN32) && defined(FUSION_INTERNAL_ACCESS)
// The canvas into its software surface: colours, then alpha
bool Extension::CopyCanvas()
{
	cSurface& s = *canvasSurf->surf;
	LPBYTE buf = s.LockBuffer();
	if (!buf)
		return false;
	const int pitch = s.GetPitch(), bytes = std::max(3, s.GetDepth() / 8);   // pitch < 0: rows stored bottom-up
	for (int y = 0; y < viewH; ++y)
	{
		std::uint8_t* row = buf + (std::ptrdiff_t)y * pitch;
		const std::uint32_t* src = &canvas[(std::size_t)y * viewW];
		for (int x = 0; x < viewW; ++x)
		{
			std::uint8_t* p = row + x * bytes;
			p[0] = src[x] & 255;           // B
			p[1] = (src[x] >> 8) & 255;    // G
			p[2] = (src[x] >> 16) & 255;   // R
		}
	}
	s.UnlockBuffer(buf);
	LPBYTE a = s.LockAlpha();
	if (!a)
		return false;
	const int alphaPitch = s.GetAlphaPitch();
	for (int y = 0; y < viewH; ++y)
	{
		std::uint8_t* row = a + (std::ptrdiff_t)y * alphaPitch;
		const std::uint32_t* src = &canvas[(std::size_t)y * viewW];
		for (int x = 0; x < viewW; ++x)
			row[x] = (std::uint8_t)(src[x] >> 24);
	}
	s.UnlockAlpha();
	canvasSurf->WasAltered();
	return true;
}
#endif

#if DARKEDIF_DISPLAY_TYPE == DARKEDIF_DISPLAY_MANUAL
void Extension::Display()
{
	if (!rhPtr || !rdPtr)
		return;
	DarkEdif::Surface& frame = DarkEdif::Surface::CreateFromMainWindow(rhPtr);
	int lx = 0, ly = 0;
	GetWindowPosition(lx, ly);
	const int left = MapOriginX() - lx, top = MapOriginY() - ly;
	view.width = viewW;
	view.height = viewH;

	if (viewW <= 0 || viewH <= 0)
		return;
	lastDisplayHandle = handleCalls;
	if (!world().isLoaded())
	{
		// No world yet: only the background
		const bool changed = !drawn.valid || drawn.worldLoaded || drawn.w != viewW || drawn.h != viewH
			|| drawn.background != background || drawn.backgroundOpacity != backgroundOpacity;
		if (changed)
		{
			canvas.assign((std::size_t)viewW * viewH, 0);
			FillRect(0, 0, viewW, viewH, background, backgroundOpacity);
			drawn = Drawn();
			drawn.valid = true;
			drawn.w = viewW;
			drawn.h = viewH;
			drawn.background = background;
			drawn.backgroundOpacity = backgroundOpacity;
			++redraws;
		}
		markersToDraw.clear();
		return Present(frame, left, top, changed);
	}
	renderer.build(world(), style, view, rects);   // makes the maps' tile colours when needed (World::picturesMade)
	// Markers: Tiled objects, Fusion objects, then the player on top
	std::vector<minimap::PlacedMarker> placed;
	for (const ObjectMarker& m : objectMarkers)
		placed.push_back({ m.marker, m.x, m.y });
	if (hasPlayerPos && !playerMarker.empty())
		placed.push_back({ playerMarker, playerX, playerY });
	session->markers.collect(world(), view, 64, placed, markersToDraw);

	// Drawn again only when something on it changed
	const bool changed = !drawn.valid || !drawn.worldLoaded || drawn.w != viewW || drawn.h != viewH || drawn.background != background
		|| drawn.backgroundOpacity != backgroundOpacity || drawn.zoom != view.zoom || drawn.picturesMade != world().picturesMade
		|| drawn.markerPictures != session->pictureVersion || drawn.rects != rects || drawn.markers != markersToDraw;
	if (changed)
	{
		canvas.assign((std::size_t)viewW * viewH, 0);
		FillRect(0, 0, viewW, viewH, background, backgroundOpacity);
		for (const minimap::DrawRect& r : rects)
			r.map >= 0 ? FillTiles(r) : FillRect(r.x, r.y, r.w, r.h, r.color, r.opacity);
		for (const minimap::MarkerToDraw& m : markersToDraw)
			DrawMarker(m);
		drawn.valid = drawn.worldLoaded = true;
		drawn.w = viewW;
		drawn.h = viewH;
		drawn.background = background;
		drawn.backgroundOpacity = backgroundOpacity;
		drawn.zoom = view.zoom;
		drawn.picturesMade = world().picturesMade;
		drawn.markerPictures = session->pictureVersion;
		drawn.rects = rects;
		drawn.markers = markersToDraw;
		++redraws;
	}
	Present(frame, left, top, changed);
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
