// Everything that only works with Fusion's Windows runtime and editor: reading files, the frame's name and window, images of
// the image bank, putting the minimap on the frame, and the hooks Fusion and DarkEdif call. The rest of the extension is portable C++ on DarkEdif. A port to
// another runtime gives these functions a version of its own (the tests use tests/mock/Platform.cpp).
#include "Common.hpp"
#ifdef _WIN32
#include <algorithm>
#include <fstream>
#include <memory>

using minimap::PixelBox;

// Fusion calls this when an application ends or restarts (subapplications too). The shared world of the top application is
// freed, so a test run from the editor gives its memory back, and a restarted game starts with nothing discovered, like
// Fusion's own global values. Runtime.WriteGlobal keeps the Session in DarkEdif's list of globals; that list's layout is
// copied from DarkEdif's Edif.Runtime.cpp (struct EdifGlobal).
extern HINSTANCE hInstLib;
void FusionAPI EndApp(mv* mV, CRunApp* app)
{
	#pragma DllExportHint
	if (!mV || !app || app->get_ParentApp())
		return;
	struct EdifGlobal { TCHAR name[256]; void* Value; EdifGlobal* Next; };
	for (EdifGlobal* g = (EdifGlobal*)mV->mvGetExtUserData(app, hInstLib); g; g = g->Next)
	{
		Extension::Session* const session = (Extension::Session*)g->Value;
		if (_tcsicmp(g->name, _T("TiledMinimap")) != 0 || !session || !session->minimaps.empty())
			continue;
		delete session;
		g->Value = nullptr;
	}
}

// A path inside the folder Windows gives programs for their temporary files, where Fusion extracts embedded files
static bool IsTemporary(const std::wstring& path)
{
	wchar_t folder[MAX_PATH + 1] = {}, full[MAX_PATH + 1] = {}, file[MAX_PATH + 1] = {};
	const DWORD length = GetTempPathW(MAX_PATH, folder);
	if (length == 0 || length > MAX_PATH || !GetLongPathNameW(folder, full, MAX_PATH) || !GetLongPathNameW(path.c_str(), file, MAX_PATH))
		return false;
	return _wcsnicmp(file, full, wcslen(full)) == 0;
}

// Fusion finds the file: the path itself, or a temporary copy of a file embedded in the EXE, which is deleted again after
// reading (a world can have hundreds of maps). Never told to delete anything but such a copy.
bool Extension::ReadFile(const std::string& utf8Path, std::string& out)
{
	mv* const mV = Edif::SDK->mV;
	const std::wstring path = DarkEdif::UTF8ToWide(utf8Path);
	if (path.empty() || path.size() > MAX_PATH)
		return false;
	std::wstring found(MAX_PATH + 1, L'\0');
	if (!mV->mvGetFileW(path.c_str(), &found[0], 0))
		return false;
	found.resize(wcslen(found.c_str()));
	bool ok = false;
	{
		std::ifstream f(found.c_str(), std::ios::binary | std::ios::ate);
		const std::streamoff size = f ? (std::streamoff)f.tellg() : -1;
		if (size >= 0)
		{
			out.resize((std::size_t)size);   // read straight into `out`: no second copy of the file in memory
			f.seekg(0);
			ok = size == 0 || (bool)f.read(&out[0], size);
		}
	}
	const bool ownFile = _wcsicmp(found.c_str(), path.c_str()) == 0 || GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
	if (!ownFile && IsTemporary(found))
		mV->mvReleaseFileW(path.c_str());
	return ok;
}

std::string Extension::FrameName()
{
#ifdef FUSION_INTERNAL_ACCESS
	if (rhPtr && rhPtr->get_App() && rhPtr->get_App()->get_Frame())
		return DarkEdif::TStringToUTF8(rhPtr->get_App()->get_Frame()->get_name());
#endif
	return std::string();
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

// An image of Fusion's image bank: its pixels with straight alpha, and its hot spot. A software copy with an alpha channel is
// made first (DarkEdif's CreateFromImageBankID loses the alpha channel). Images without alpha get alpha 0 on their
// transparent colour.
bool Extension::ReadBankImage(std::uint16_t imageId, Picture& pic)
{
#ifdef FUSION_INTERNAL_ACCESS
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
	if (!pic.ok())
		return false;
	pic.hotX = pic.w / 2, pic.hotY = pic.h / 2;
	Img info = {};
	if (GetImageInfos(rhPtr->rhIdAppli, imageId, &info) && info.imgWidth == pic.w && info.imgHeight == pic.h)
		pic.hotX = info.imgXSpot, pic.hotY = info.imgYSpot;
	return true;
#else
	(void)imageId; (void)pic;
	return false;
#endif
}

// Puts the canvas on the frame at (left, top), clipped to the frame. The canvas goes through a software surface with an
// alpha channel, the one kind of blit into the frame that is drawn see-through correctly. Only the areas of the canvas that
// changed are copied into it again (all of it when it is new or a copy failed), also when the minimap is outside the frame,
// so it never falls behind the canvas.
void Extension::Present(DarkEdif::Surface& frame, int left, int top, const std::vector<PixelBox>& changed)
{
#ifdef FUSION_INTERNAL_ACCESS
	if (!canvasSurf || (int)canvasSurf->GetWidth() != viewW || (int)canvasSurf->GetHeight() != viewH)
	{
		canvasSurf = std::make_unique<DarkEdif::Surface>(rhPtr, true, false, viewW, viewH, true);
		canvasSurfBehind = true;
	}
	if (canvasSurfBehind)
		canvasSurfBehind = !CopyCanvas({ 0, 0, viewW, viewH });
	else
		for (const PixelBox& area : changed)
			if (!CopyCanvas(area))
			{
				canvasSurfBehind = true;
				break;
			}
	if (canvasSurfBehind)
		return;
	const int x0 = std::max(left, 0), y0 = std::max(top, 0);
	const int x1 = std::min(left + viewW, (int)frame.GetWidth()), y1 = std::min(top + viewH, (int)frame.GetHeight());
	if (x1 <= x0 || y1 <= y0)
		return;
	canvasSurf->CopySection(DarkEdif::Rect(x0 - left, y0 - top, x1 - left, y1 - top), frame,
		DarkEdif::Rect(x0, y0, x1, y1), true, DarkEdif::BlitOptions::None, BlitOperation::Copy, 0);
#else
	(void)frame; (void)left; (void)top; (void)changed;
#endif
}

#ifdef FUSION_INTERNAL_ACCESS
// An area of the canvas into its software surface: colours, then alpha
bool Extension::CopyCanvas(const PixelBox& area)
{
	cSurface& s = *canvasSurf->surf;
	LPBYTE buf = s.LockBuffer();
	if (!buf)
		return false;
	const int pitch = s.GetPitch(), bytes = std::max(3, s.GetDepth() / 8);   // pitch < 0: rows stored bottom-up
	for (int y = area.y0; y < area.y1; ++y)
	{
		std::uint8_t* row = buf + (std::ptrdiff_t)y * pitch;
		const std::uint32_t* src = &canvas.pixels[(std::size_t)y * canvas.width];
		for (int x = area.x0; x < area.x1; ++x)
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
	for (int y = area.y0; y < area.y1; ++y)
	{
		std::uint8_t* row = a + (std::ptrdiff_t)y * alphaPitch;
		const std::uint32_t* src = &canvas.pixels[(std::size_t)y * canvas.width];
		for (int x = area.x0; x < area.x1; ++x)
			row[x] = (std::uint8_t)(src[x] >> 24);
	}
	s.UnlockAlpha();
	canvasSurf->WasAltered();
	return true;
}
#endif

#ifndef NOPROPS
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

#if EditorBuild
// Puts the map pin in Fusion's image bank, as the picture of a new marker of the Markers window. Returns its image ID, 0 if
// it failed.
std::uint16_t DarkEdifExt_CreatePinImage(mv* mV)
{
	if (!mV || !mV->mvIdAppli)
		return 0;
	const Picture pin = MapPin();
	constexpr int stride = MapPinSize * 3;   // 24-bit rows; 48 bytes is already a multiple of 4
	std::vector<std::uint8_t> dib(sizeof(BITMAPINFOHEADER) + stride * MapPinSize);
	BITMAPINFOHEADER& h = *(BITMAPINFOHEADER*)dib.data();
	h.biSize = sizeof(BITMAPINFOHEADER);
	h.biWidth = MapPinSize;
	h.biHeight = MapPinSize;   // bottom-up rows
	h.biPlanes = 1;
	h.biBitCount = 24;
	h.biCompression = BI_RGB;
	h.biSizeImage = stride * MapPinSize;
	for (int y = 0; y < MapPinSize; ++y)
		for (int x = 0; x < MapPinSize; ++x)
		{
			const std::uint32_t c = pin.px[y * MapPinSize + x], rgb = c >> 24 ? c : 0xFF00FF;   // magenta: transparent
			std::uint8_t* p = dib.data() + sizeof(BITMAPINFOHEADER) + (MapPinSize - 1 - y) * stride + x * 3;
			p[0] = rgb & 255; p[1] = (rgb >> 8) & 255; p[2] = (rgb >> 16) & 255;   // BGR
		}
	Img img = {};
	img.imgXSpot = pin.hotX;
	img.imgYSpot = pin.hotY;
	const DWORD id = DibToImageEx((Appli*)mV->mvIdAppli, &img, &h, RGB(255, 0, 255), 0);
	return id > 0 && id < 0xFFFF ? (std::uint16_t)id : 0;
}

// Covers a rectangle with copies of a picture, cut off at the right and bottom. `seeThrough`: how much of what is behind
// stays visible (0 = nothing to 128 = all).
static void Tile(const DarkEdif::Surface& picture, DarkEdif::Surface& frame, int left, int top, int right, int bottom, int seeThrough)
{
	const int pw = (int)picture.GetWidth(), ph = (int)picture.GetHeight();
	for (int y = top; y < bottom; y += ph)
		for (int x = left; x < right; x += pw)
		{
			const int w = std::min(pw, right - x), h = std::min(ph, bottom - y);
			picture.CopySection(DarkEdif::Rect(0, 0, w, h), frame, DarkEdif::Rect(x, y, x + w, y + h, true), false,
				DarkEdif::BlitOptions::None, seeThrough ? BlitOperation::Blend : BlitOperation::Copy, (std::uint8_t)seeThrough);
		}
}

// The minimap's area in the frame editor, drawn as TiledFusion draws its own: a faint checkerboard, a red border, and the
// icon in the middle. (DarkEdif's functions that draw rectangles and lines throw 'Not implemented', so it is all copied.)
void DrawEditorArea(DarkEdif::Surface& frame, const DarkEdif::Surface& icon, const DarkEdif::Rect& area)
{
	constexpr int cell = 8, size = 128, border = 2, seeThrough = 96;   // the checkerboard is 25% opaque
	const auto plain = [](int side, std::uint32_t color)
	{
		auto s = std::make_unique<DarkEdif::Surface>(nullptr, true, false, (std::size_t)side, (std::size_t)side, false);
		s->FillImageWith(DarkEdif::SurfaceFill::Solid(color));
		return s;
	};
	const auto checkers = plain(size, DarkEdif::ColorRGB(255, 255, 255));
	const auto dark = plain(cell, DarkEdif::ColorRGB(112, 112, 112));
	for (int y = 0; y < size; y += cell)
		for (int x = y / cell % 2 * cell; x < size; x += cell * 2)
			Tile(*dark, *checkers, x, y, x + cell, y + cell, 0);
	Tile(*checkers, frame, area.left, area.top, area.right, area.bottom, seeThrough);

	const auto line = plain(size, DarkEdif::ColorRGB(176, 32, 32));
	Tile(*line, frame, area.left, area.top, area.right, area.top + border, 0);
	Tile(*line, frame, area.left, area.bottom - border, area.right, area.bottom, 0);
	Tile(*line, frame, area.left, area.top + border, area.left + border, area.bottom - border, 0);
	Tile(*line, frame, area.right - border, area.top + border, area.right, area.bottom - border, 0);

	const int w = area.right - area.left, h = area.bottom - area.top;
	icon.CopyToPoint(frame, DarkEdif::Point(area.left + std::max(0, (w - (int)icon.GetWidth()) / 2),
		area.top + std::max(0, (h - (int)icon.GetHeight()) / 2), true));
}
#endif

#endif  // _WIN32
