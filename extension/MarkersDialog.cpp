// The Markers window: opened by double-clicking the object in the frame editor, or by the "Edit markers..." button of the
// Properties panel. It edits a copy of EDITDATA::markers (MarkerSlots.hpp), written back when OK is clicked.
// The window is built in code (no .rc file): a dialog template with no controls, filled in WM_INITDIALOG.
#include "Common.hpp"

#if EditorBuild && defined(_WIN32)
#include <commctrl.h>
#include "ImageFlt.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#pragma comment(lib, "comctl32.lib")

std::uint16_t DarkEdifExt_CreatePinImage(mv* mV);   // Extension.cpp
struct ObjInfo;

namespace {

// ---------------------------------------------------------------------------------------------------------------------
// Text

std::wstring Wide(const std::string& s)
{
	if (s.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring w(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
	return w;
}
std::string Utf8(const std::wstring& w)
{
	if (w.empty())
		return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
	return s;
}
std::wstring GetText(HWND h)
{
	std::wstring w(GetWindowTextLengthW(h) + 1, L'\0');
	w.resize(GetWindowTextW(h, &w[0], (int)w.size()));
	return w;
}

const wchar_t* const kVisibility[] = {
	L"Always",
	L"When its map is discovered",
	L"When its position is discovered",
	L"Always, kept at the edge",
	L"Hidden",
};
const wchar_t* const kShowBy[] = { L"No, only events place it", L"By Tiled class", L"By Tiled object name" };

// ---------------------------------------------------------------------------------------------------------------------
// Pictures: read from Fusion's image bank and drawn with our own pixels, so transparency always looks the same.

struct Picture
{
	int w = 0, h = 0, hotX = 0, hotY = 0;
	std::vector<std::uint32_t> px;   // 0xAARRGGBB, straight alpha
	bool ok() const { return w > 0 && h > 0; }
};

Picture PinPicture()
{
	Picture p;
	p.w = p.h = MapPin::Size;
	p.hotX = MapPin::HotX;
	p.hotY = MapPin::HotY;
	p.px.resize(p.w * p.h);
	for (int y = 0; y < p.h; ++y)
		for (int x = 0; x < p.w; ++x)
		{
			const std::uint32_t rgb = MapPin::Pixel(x, y);
			p.px[y * p.w + x] = rgb == MapPin::Transparent ? 0 : 0xFF000000u | rgb;
		}
	return p;
}

Picture ReadImage(mv* mV, std::uint16_t id)
{
	if (id == 0)
		return PinPicture();
	Picture p;
	cSurface locked;
	if (!mV->mvIdAppli || !LockImageSurface(mV->mvIdAppli, id, locked, (int)LockImageSurfaceMode::ReadBlitOnly))
		return p;
	const int w = locked.GetWidth(), h = locked.GetHeight();
	const bool alpha = locked.HasAlpha() != FALSE;
	const COLORREF transparent = locked.GetTransparentColor();
	cSurface* proto = nullptr;
	if (w > 0 && h > 0 && w <= 4096 && h <= 4096 &&
		GetSurfacePrototype(&proto, 32, (int)SurfaceType::Memory_DeviceContext, (int)SurfaceDriver::Bitmap) && proto)
	{
		cSurface copy;
		copy.Create(w, h, proto);
		if (alpha)
			copy.CreateAlpha();
		if (locked.Blit(copy, 0, 0, BlitMode::BMODE_OPAQUE, BlitOp::BOP_COPY, 0, alpha ? (ULONG)WinSurf_BlitOptions::CopyAlpha : 0))
		{
			p.w = w;
			p.h = h;
			p.px.resize(w * h);
			LPBYTE a = alpha ? copy.LockAlpha() : nullptr;
			const int pitch = a ? copy.GetAlphaPitch() : 0;   // negative when the rows are stored bottom-up
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
				{
					COLORREF c = 0;
					copy.GetPixel(x, y, c);
					const std::uint32_t av = a ? a[(std::ptrdiff_t)y * pitch + x] : (c == transparent ? 0 : 255);
					p.px[y * w + x] = (av << 24) | ((std::uint32_t)GetRValue(c) << 16) | ((std::uint32_t)GetGValue(c) << 8) | GetBValue(c);
				}
			if (a)
				copy.UnlockAlpha();
		}
	}
	UnlockImageSurface(locked);
	if (!p.ok())
		return p;
	p.hotX = w / 2;
	p.hotY = h / 2;
	Img info = {};
	if (GetImageInfos(mV->mvIdAppli, id, &info) && info.imgWidth == w && info.imgHeight == h)
		p.hotX = info.imgXSpot, p.hotY = info.imgYSpot;
	return p;
}

// A copy made from a bitmap, the way the map pin is added (DibToImageEx): partly transparent pixels become fully transparent
// or opaque. Used when the PNG copy below fails.
std::uint16_t CopyImageAsBitmap(mv* mV, std::uint16_t id)
{
	Img info = {};
	if (!mV->mvIdAppli || !GetImageInfos(mV->mvIdAppli, id, &info))
		return 0;
	const Picture p = ReadImage(mV, id);
	if (!p.ok())
		return 0;
	// Transparent colour: magenta, or a colour the picture does not use
	std::uint32_t key = 0xFF00FF;
	for (bool used = true; used; )
	{
		used = false;
		for (std::uint32_t c : p.px)
			if ((c >> 24) >= 128 && (c & 0xFFFFFF) == key)
			{
				used = true;
				key = (key + 0x010203) & 0xFFFFFF;
				break;
			}
	}
	const int stride = (p.w * 3 + 3) & ~3;
	std::vector<std::uint8_t> dib(sizeof(BITMAPINFOHEADER) + (std::size_t)stride * p.h);
	BITMAPINFOHEADER& h = *(BITMAPINFOHEADER*)dib.data();
	h.biSize = sizeof(BITMAPINFOHEADER);
	h.biWidth = p.w;
	h.biHeight = p.h;   // bottom-up rows
	h.biPlanes = 1;
	h.biBitCount = 24;
	h.biCompression = BI_RGB;
	h.biSizeImage = (DWORD)stride * p.h;
	for (int y = 0; y < p.h; ++y)
		for (int x = 0; x < p.w; ++x)
		{
			const std::uint32_t c = p.px[(std::size_t)y * p.w + x], rgb = (c >> 24) >= 128 ? c & 0xFFFFFF : key;
			std::uint8_t* d = dib.data() + sizeof(BITMAPINFOHEADER) + (std::size_t)(p.h - 1 - y) * stride + x * 3;
			d[0] = rgb & 255; d[1] = (rgb >> 8) & 255; d[2] = (rgb >> 16) & 255;   // BGR
		}
	Img img = {};
	img.imgXSpot = info.imgXSpot;
	img.imgYSpot = info.imgYSpot;
	img.imgXAction = info.imgXAction;
	img.mgYAction = info.mgYAction;
	const DWORD out = DibToImageEx((Appli*)mV->mvIdAppli, &img, &h, RGB(key >> 16, (key >> 8) & 255, key & 255), 0);
	return out > 0 && out < 0xFFFF ? (std::uint16_t)out : 0;
}

// A copy of a bank image under a new ID, with its hot spot and action point; 0 if it failed. Fusion's picture editor frees
// the image it replaces, so markers never share an image (Duplicate copies it), and the editor gets a copy, never an image
// of the saved list (which must stay intact if the window is cancelled). Saved through a PNG file, the way Fusion's own
// objects add images from files.
std::uint16_t CopyImage(mv* mV, std::uint16_t id)
{
	if (id == 0 || !mV->mvIdAppli)
		return 0;
	Img info = {};
	if (!mV->mvImgFilterMgr || !GetImageInfos(mV->mvIdAppli, id, &info))
		return CopyImageAsBitmap(mV, id);
	CImageFilterMgr* const mgr = mV->mvImgFilterMgr;
	DWORD png = 0;
	bool found = false;
	for (int i = 0; i < mgr->GetFilterCount() && !found; ++i)
	{
		const char** exts = mgr->GetFilterExtsA(i);
		for (int j = 0; exts && exts[j]; ++j)
			if (_stricmp(exts[j] + strspn(exts[j], "*."), "png") == 0)   // "png", ".png" or "*.png"
			{
				png = mgr->GetFilterID(i);
				found = true;
				break;
			}
	}
	if (!found)
		return CopyImageAsBitmap(mV, id);

	static unsigned serial = 0;
	wchar_t dir[MAX_PATH];
	const DWORD n = GetTempPathW(MAX_PATH, dir);
	if (n == 0 || n >= MAX_PATH)
		return CopyImageAsBitmap(mV, id);
	const std::wstring path = std::wstring(dir) + L"TiledMinimap-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
		std::to_wstring(GetTickCount()) + L"-" + std::to_wstring(++serial) + L".png";

	int saved = -1;
	COLORREF transparent = RGB(255, 0, 255);
	cSurface locked;
	if (!LockImageSurface(mV->mvIdAppli, id, locked, (int)LockImageSurfaceMode::ReadBlitOnly))
		return CopyImageAsBitmap(mV, id);
	const int w = locked.GetWidth(), h = locked.GetHeight();
	const bool alpha = locked.HasAlpha() != FALSE;
	if (!alpha)
		transparent = locked.GetTransparentColor();
	cSurface* proto = nullptr;
	if (w > 0 && h > 0 && GetSurfacePrototype(&proto, alpha ? 32 : 24, (int)SurfaceType::Memory_DeviceContext, (int)SurfaceDriver::Bitmap) && proto)
	{
		cSurface copy;
		copy.Create(w, h, proto);
		if (alpha)
			copy.CreateAlpha();
		if (locked.Blit(copy, 0, 0, BlitMode::BMODE_OPAQUE, BlitOp::BOP_COPY, 0, alpha ? (ULONG)WinSurf_BlitOptions::CopyAlpha : 0))
		{
			CImageFilter filter(mgr);
			filter.UseSpecificFilterID(png);
			LPBYTE buf = copy.LockBuffer();
			LPBYTE a = alpha ? copy.LockAlpha() : nullptr;
			if (buf)   // as DarkEdif's Surface::SaveImageToFilePath does
				saved = filter.Save((const UShortWCHAR*)path.c_str(), buf, w, h, alpha ? 32 : 24, copy.GetPitch(),
					(LPLOGPALETTE)copy.GetPalette(), a, a ? copy.GetAlphaPitch() : 0);
			if (a)
				copy.UnlockAlpha();
			if (buf)
				copy.UnlockBuffer(buf);
		}
	}
	UnlockImageSurface(locked);

	std::uint16_t out = 0;
	if (saved == IF_OK)
	{
		alignas(CreateImageFromFileInfo) unsigned char raw[sizeof(CreateImageFromFileInfo)] = {};
		CreateImageFromFileInfo& ci = *(CreateImageFromFileInfo*)raw;
		ci.nSize = sizeof(CreateImageFromFileInfo);
		ci.xHS = info.imgXSpot;
		ci.yHS = info.imgYSpot;
		ci.xAP = info.imgXAction;
		ci.yAP = info.mgYAction;
		ci.trspColor = transparent;
		WORD newId = 0;
		if (mvCreateImageFromFileW(mV, &newId, path.c_str(), &ci) && newId != 0 && newId != 0xFFFF)
			out = newId;
	}
	DeleteFileW(path.c_str());
	return out != 0 ? out : CopyImageAsBitmap(mV, id);
}

std::uint32_t Mix(std::uint32_t under, std::uint32_t over, unsigned a)   // a: 0..255 of `over`
{
	std::uint32_t out = 0;
	for (int shift = 0; shift <= 16; shift += 8)
	{
		const unsigned u = (under >> shift) & 255, o = (over >> shift) & 255;
		out |= ((u * (255 - a) + o * a + 127) / 255) << shift;
	}
	return out;
}
std::uint32_t Rgb(COLORREF c) { return ((std::uint32_t)GetRValue(c) << 16) | ((std::uint32_t)GetGValue(c) << 8) | GetBValue(c); }

void Present(HDC dc, const RECT& r, const std::vector<std::uint32_t>& buf)
{
	const int w = r.right - r.left, h = r.bottom - r.top;
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;   // top-down
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	SetDIBitsToDevice(dc, r.left, r.top, w, h, 0, 0, 0, h, buf.data(), &bi, DIB_RGB_COLORS);
}

// Draws the picture centred in r: enlarged by whole steps when small (crisp pixels), reduced when too big. Over a
// checkerboard (the picture preview) or a solid colour (the list). With `hotSpot`, a cross marks the hot spot.
void DrawPicture(HDC dc, const RECT& r, const Picture& p, bool checker, COLORREF bg, bool hotSpot, int maxScale)
{
	const int rw = r.right - r.left, rh = r.bottom - r.top;
	if (rw <= 0 || rh <= 0)
		return;
	std::vector<std::uint32_t> buf(rw * rh);
	const int cell = std::max(4, rw / 12);
	for (int y = 0; y < rh; ++y)
		for (int x = 0; x < rw; ++x)
			buf[y * rw + x] = checker ? (((x / cell + y / cell) & 1) ? 0xE6E6E6 : 0xFFFFFF) : Rgb(bg);
	if (p.ok())
	{
		double s = std::min((double)rw / p.w, (double)rh / p.h);
		if (s >= 1)
			s = std::min<double>(std::floor(s), maxScale);
		const int dw = std::max(1, (int)(p.w * s)), dh = std::max(1, (int)(p.h * s));
		const int ox = (rw - dw) / 2, oy = (rh - dh) / 2;
		for (int y = 0; y < dh; ++y)
			for (int x = 0; x < dw; ++x)
			{
				const int sx = std::min(p.w - 1, (int)(x / s)), sy = std::min(p.h - 1, (int)(y / s));
				const std::uint32_t c = p.px[sy * p.w + sx];
				std::uint32_t& d = buf[(oy + y) * rw + ox + x];
				d = Mix(d, c, c >> 24);
			}
		if (hotSpot)
		{
			const int hx = ox + (int)((p.hotX + 0.5) * s), hy = oy + (int)((p.hotY + 0.5) * s);
			const int arm = std::max(4, rw / 10);
			auto put = [&](int x, int y, std::uint32_t c) { if (x >= 0 && y >= 0 && x < rw && y < rh) buf[y * rw + x] = c; };
			for (int i = -arm; i <= arm; ++i)   // white outline, then a blue cross
			{
				put(hx + i, hy - 1, 0xFFFFFF); put(hx + i, hy + 1, 0xFFFFFF);
				put(hx - 1, hy + i, 0xFFFFFF); put(hx + 1, hy + i, 0xFFFFFF);
			}
			for (int i = -arm; i <= arm; ++i)
			{
				put(hx + i, hy, 0x0067C0);
				put(hx, hy + i, 0x0067C0);
			}
		}
	}
	Present(dc, r, buf);
}

// The round "i" of an info button, antialiased
void DrawInfoIcon(HDC dc, const RECT& r, COLORREF bg, bool hot, HFONT font)
{
	const int w = r.right - r.left, h = r.bottom - r.top;
	std::vector<std::uint32_t> buf(w * h, Rgb(bg));
	const double size = std::min(w, h), cx = w / 2.0, cy = h / 2.0, rad = size / 2.0 - 0.5;
	const std::uint32_t fill = hot ? 0x004E9A : 0x0067C0;
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
			const double cover = std::clamp(rad + 0.5 - d, 0.0, 1.0);
			buf[y * w + x] = Mix(buf[y * w + x], fill, (unsigned)(cover * 255));
		}
	Present(dc, r, buf);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, RGB(255, 255, 255));
	HGDIOBJ old = SelectObject(dc, font);
	RECT t = r;
	DrawTextW(dc, L"i", 1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	SelectObject(dc, old);
}

// ---------------------------------------------------------------------------------------------------------------------
// The window

enum Id : int
{
	IdTitle = 100, IdSubtitle, IdListLabel, IdListInfo, IdCount, IdList, IdAdd, IdDuplicate, IdDelete, IdUp, IdDown,
	IdGroup, IdEmpty,
	IdNameLabel, IdNameInfo, IdName,
	IdPictureLabel, IdPictureInfo, IdPreview, IdEditPicture, IdPictureCaption,
	IdVisibilityLabel, IdVisibilityInfo, IdVisibility,
	IdTiledHeader, IdTiledLine, IdMatchLabel, IdMatchInfo, IdMatch, IdValueLabel, IdValueInfo, IdValue,
	IdHint, IdStatus,
};

struct Layout { int id; const wchar_t* cls; const wchar_t* text; DWORD style; DWORD exStyle; int x, y, w, h; };

// Dialog units (the dialog font: Segoe UI 9). Left: the list. Right: the selected marker.
const Layout kLayout[] = {
	{ IdTitle, L"STATIC", L"Markers", SS_LEFT | SS_NOPREFIX, 0, 10, 7, 200, 14 },
	{ IdSubtitle, L"STATIC", L"Named pictures drawn on the minimap. Events use a marker by its name; Tiled objects can show one too.", SS_LEFT | SS_NOPREFIX, 0, 10, 22, 380, 9 },

	{ IdListLabel, L"STATIC", L"Marker list", SS_LEFT | SS_NOPREFIX | SS_NOTIFY, 0, 10, 40, 50, 9 },
	{ IdListInfo, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, 0, 53, 39, 9, 9 },
	{ IdCount, L"STATIC", L"", SS_RIGHT | SS_NOPREFIX, 0, 90, 40, 70, 9 },
	{ IdList, L"LISTBOX", L"", LBS_OWNERDRAWFIXED | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 10, 51, 150, 170 },
	{ IdAdd, L"BUTTON", L"&Add", BS_PUSHBUTTON | WS_TABSTOP, 0, 10, 225, 38, 14 },
	{ IdDuplicate, L"BUTTON", L"D&uplicate", BS_PUSHBUTTON | WS_TABSTOP, 0, 51, 225, 44, 14 },
	{ IdDelete, L"BUTTON", L"&Delete", BS_PUSHBUTTON | WS_TABSTOP, 0, 98, 225, 36, 14 },
	{ IdUp, L"BUTTON", L"\x2191", BS_PUSHBUTTON | WS_TABSTOP, 0, 137, 225, 11, 14 },
	{ IdDown, L"BUTTON", L"\x2193", BS_PUSHBUTTON | WS_TABSTOP, 0, 149, 225, 11, 14 },

	{ IdGroup, L"BUTTON", L"Selected marker", BS_GROUPBOX, 0, 170, 36, 220, 203 },
	{ IdEmpty, L"STATIC", L"No marker selected.\n\nClick Add to create a marker, then give it a name and a picture.", SS_CENTER | SS_NOPREFIX, 0, 185, 110, 190, 40 },

	{ IdNameLabel, L"STATIC", L"&Name", SS_LEFT | SS_NOTIFY, 0, 180, 52, 50, 9 },
	{ IdNameInfo, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, 0, 234, 51, 9, 9 },
	{ IdName, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 246, 50, 136, 13 },

	{ IdPictureLabel, L"STATIC", L"Picture", SS_LEFT | SS_NOPREFIX | SS_NOTIFY, 0, 180, 70, 50, 9 },
	{ IdPictureInfo, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, 0, 234, 69, 9, 9 },
	{ IdPreview, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, WS_EX_CLIENTEDGE, 246, 68, 52, 52 },
	{ IdEditPicture, L"BUTTON", L"&Edit picture...", BS_PUSHBUTTON | WS_TABSTOP, 0, 304, 68, 78, 14 },
	{ IdPictureCaption, L"STATIC", L"", SS_LEFT | SS_NOPREFIX, 0, 305, 86, 78, 18 },

	{ IdVisibilityLabel, L"STATIC", L"&Visibility", SS_LEFT | SS_NOTIFY, 0, 180, 130, 50, 9 },
	{ IdVisibilityInfo, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, 0, 234, 129, 9, 9 },
	{ IdVisibility, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 246, 128, 136, 100 },

	{ IdTiledHeader, L"STATIC", L"Show on Tiled objects", SS_LEFT | SS_NOPREFIX, 0, 180, 150, 120, 9 },
	{ IdTiledLine, L"STATIC", L"", SS_ETCHEDHORZ, 0, 180, 161, 202, 1 },
	{ IdMatchLabel, L"STATIC", L"Ma&tch", SS_LEFT | SS_NOTIFY, 0, 180, 168, 50, 9 },
	{ IdMatchInfo, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, 0, 234, 167, 9, 9 },
	{ IdMatch, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 246, 166, 136, 80 },
	{ IdValueLabel, L"STATIC", L"C&lass", SS_LEFT | SS_NOTIFY, 0, 180, 186, 52, 9 },
	{ IdValueInfo, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, 0, 234, 185, 9, 9 },
	{ IdValue, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 246, 184, 136, 13 },
	{ IdHint, L"STATIC", L"", SS_LEFT | SS_NOPREFIX, 0, 180, 206, 202, 30 },

	{ IdStatus, L"STATIC", L"", SS_LEFT | SS_NOPREFIX, 0, 10, 250, 268, 18 },
	{ IDOK, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 284, 250, 50, 14 },
	{ IDCANCEL, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, 0, 340, 250, 50, 14 },
};
constexpr int kDialogW = 400, kDialogH = 274;

// What each info button (and its label) explains
struct Tip { int info; int label; const wchar_t* text; };
const Tip kTips[] = {
	{ IdListInfo, IdListLabel,
		L"Each marker is a named picture for the minimap, up to 64.\r\n\r\n"
		L"Events show a marker by its name (Add marker on Fusion object, Make marker invisible, ...), and Tiled objects of your "
		L"maps can show one by themselves (see Show on Tiled objects).\r\n\r\n"
		L"The list is saved with this object. When several Tiled Minimap objects are used, the first one created sets up "
		L"each marker." },
	{ IdNameInfo, IdNameLabel,
		L"The name events use for this marker, for example chest or boss.\r\n\r\n"
		L"Letter case is ignored (Chest and chest are the same marker), so every marker needs a different name.\r\n\r\n"
		L"If you rename a marker, change the events that use the old name too." },
	{ IdPictureInfo, IdPictureLabel,
		L"The picture drawn on the minimap at the marker's position, at its own size (it is not scaled with the minimap).\r\n\r\n"
		L"The hot spot (the blue cross) is the point placed on the position: put it on the tip of a pin, or in the middle of "
		L"an icon.\r\n\r\n"
		L"Edit picture opens Fusion's picture editor, where you can draw or import an image and move its hot spot. "
		L"New markers start with a red map pin." },
	{ IdVisibilityInfo, IdVisibilityLabel,
		L"When the marker is drawn:\r\n\r\n"
		L"\x2022 Always: from the start, even on undiscovered parts of the map.\r\n"
		L"\x2022 When its map is discovered: once the player has seen any part of the map it is on.\r\n"
		L"\x2022 When its position is discovered: once the player has seen the position itself (the default).\r\n"
		L"\x2022 Always, kept at the edge: always, and held at the edge of the minimap when its position is outside the view, "
		L"so it points the way (quest goals).\r\n"
		L"\x2022 Hidden: not drawn.\r\n\r\n"
		L"The Make marker invisible action hides a marker whatever its visibility, until Make marker reappear." },
	{ IdMatchInfo, IdMatchLabel,
		L"Places this marker by itself on objects of your Tiled maps, so you don't need an event for each one:\r\n\r\n"
		L"\x2022 No: only events place this marker.\r\n"
		L"\x2022 By Tiled class: every object whose Class (Type in older Tiled versions) is the text below.\r\n"
		L"\x2022 By Tiled object name: every object whose Name is the text below.\r\n\r\n"
		L"A Tiled object can show one marker, so two markers cannot match the same class or name." },
	{ IdValueInfo, IdValueLabel,
		L"The class or object name to look for, as written in Tiled, for example chest. Letter case is ignored.\r\n\r\n"
		L"Every matching object on every map of the world shows this marker. The action Add marker on Tiled objects by class or name does the same from events." },
};

struct State
{
	mv* mV = nullptr;
	EDITDATA* edPtr = nullptr;
	MarkerSlots list = {};
	std::map<std::uint16_t, Picture> pictures;
	HWND dlg = nullptr, tooltip = nullptr;
	HFONT font = nullptr, titleFont = nullptr, boldFont = nullptr, iconFont = nullptr;
	int rowHeight = 32;
	bool loading = false;
	HWND hotIcon = nullptr;

	HWND Item(int id) const { return GetDlgItem(dlg, id); }
	int Selected() const
	{
		const int i = (int)SendMessageW(Item(IdList), LB_GETCURSEL, 0, 0);
		return i >= 0 && i < list.Count() ? i : -1;
	}
	const Picture& PictureOf(std::uint16_t id)
	{
		auto it = pictures.find(id);
		if (it == pictures.end())
			it = pictures.emplace(id, ReadImage(mV, id)).first;
		return it->second;
	}
};

State* Get(HWND dlg) { return (State*)GetWindowLongPtrW(dlg, DWLP_USER); }

std::wstring Quoted(const std::string& s) { return L"\x201C" + Wide(s) + L"\x201D"; }

// The sentence under the fields, saying in words what the selected marker does
std::wstring Summary(const MarkerSlot& m)
{
	const std::string name = MarkerSlots::GetText(m.name), value = MarkerSlots::GetText(m.tiledValue);
	std::wstring s = name.empty() ? std::wstring(L"This marker") : Quoted(name);
	static const wchar_t* const when[] = {
		L" is always drawn.",
		L" is drawn once its map is discovered.",
		L" is drawn once its position is discovered.",
		L" is always drawn, and kept at the minimap's edge when it is out of view.",
		L" is hidden.",
	};
	s += when[m.visibility <= 4 ? m.visibility : 2];
	if (m.showBy == MarkerSlots::ShowNone)
		s += L" Events place it, for example with Add marker on Fusion object.";
	else if (value.empty())
		s += m.showBy == MarkerSlots::ShowByClass ? L" Type the Tiled class to match." : L" Type the Tiled object name to match.";
	else
		s += (m.showBy == MarkerSlots::ShowByClass ? L" Shown on every Tiled object of class " : L" Shown on every Tiled object named ")
			+ Quoted(value) + L", and where events place it.";
	return s;
}

// The first problem that stops OK: blank or repeated names, a Tiled match with no text, two markers on the same match
std::wstring Problem(const MarkerSlots& list, int& index)
{
	const std::string p = list.Problem(index);
	if (!p.empty())
		return Wide(p);
	for (int i = 0; i < list.Count(); ++i)
	{
		const MarkerSlot& m = list.slots[i];
		if (m.showBy == MarkerSlots::ShowNone)
			continue;
		const std::string value = MarkerSlots::GetText(m.tiledValue);
		index = i;
		if (value.find_first_not_of(' ') == std::string::npos)
			return L"Marker " + Quoted(MarkerSlots::GetText(m.name)) + L" shows Tiled objects " +
				(m.showBy == MarkerSlots::ShowByClass ? L"by class" : L"by name") + L" but has no text to match. Type one, or set Match to No.";
		for (int j = 0; j < i; ++j)
			if (list.slots[j].showBy == m.showBy &&
				MarkerSlots::Lower(MarkerSlots::GetText(list.slots[j].tiledValue)) == MarkerSlots::Lower(value))
				return L"Markers " + Quoted(MarkerSlots::GetText(list.slots[j].name)) + L" and " + Quoted(MarkerSlots::GetText(m.name)) +
					L" both match Tiled " + (m.showBy == MarkerSlots::ShowByClass ? L"class " : L"name ") + Quoted(value) +
					L". A Tiled object shows one marker: change one of them.";
	}
	index = -1;
	return std::wstring();
}

void UpdateStatus(State& st)
{
	int index = -1;
	const std::wstring p = Problem(st.list, index);
	SetWindowTextW(st.Item(IdStatus), p.empty() ? L"" : (L"\x26A0 " + p).c_str());
}

void UpdateButtons(State& st)
{
	const int sel = st.Selected(), n = st.list.Count();
	EnableWindow(st.Item(IdAdd), n < MarkerSlots::Max);
	EnableWindow(st.Item(IdDuplicate), sel >= 0 && n < MarkerSlots::Max);
	EnableWindow(st.Item(IdDelete), sel >= 0);
	EnableWindow(st.Item(IdUp), sel > 0);
	EnableWindow(st.Item(IdDown), sel >= 0 && sel < n - 1);
	SetWindowTextW(st.Item(IdCount), (std::to_wstring(n) + L" of " + std::to_wstring(MarkerSlots::Max)).c_str());
}

void UpdatePictureCaption(State& st, const MarkerSlot& m)
{
	const Picture& p = st.PictureOf(m.imageId);
	std::wstring c;
	if (p.ok())
		c += std::to_wstring(p.w) + L" \x00D7 " + std::to_wstring(p.h) + L" px, hot spot " + std::to_wstring(p.hotX) + L", " + std::to_wstring(p.hotY);
	else
		c += L"Image " + std::to_wstring(m.imageId) + L" could not be read";
	SetWindowTextW(st.Item(IdPictureCaption), c.c_str());
	InvalidateRect(st.Item(IdPreview), nullptr, FALSE);
}

void UpdateValueField(State& st, const MarkerSlot& m)
{
	const bool on = m.showBy != MarkerSlots::ShowNone;
	SetWindowTextW(st.Item(IdValueLabel), m.showBy == MarkerSlots::ShowByName ? L"Object na&me" : L"C&lass");
	EnableWindow(st.Item(IdValue), on);
	EnableWindow(st.Item(IdValueLabel), on);
	SendMessageW(st.Item(IdValue), EM_SETCUEBANNER, TRUE,
		(LPARAM)(m.showBy == MarkerSlots::ShowByName ? L"Tiled object name, e.g. Boss" : on ? L"Tiled class, e.g. chest" : L""));
}

const int kFieldIds[] = {
	IdNameLabel, IdNameInfo, IdName, IdPictureLabel, IdPictureInfo, IdPreview, IdEditPicture, IdPictureCaption,
	IdVisibilityLabel, IdVisibilityInfo, IdVisibility, IdTiledHeader, IdTiledLine, IdMatchLabel, IdMatchInfo, IdMatch,
	IdValueLabel, IdValueInfo, IdValue, IdHint,
};

// Fills the right side with the selected marker, or shows the empty message
void ShowSelected(State& st)
{
	const int sel = st.Selected();
	for (int id : kFieldIds)
		ShowWindow(st.Item(id), sel >= 0 ? SW_SHOW : SW_HIDE);
	ShowWindow(st.Item(IdEmpty), sel >= 0 ? SW_HIDE : SW_SHOW);
	SetWindowTextW(st.Item(IdEmpty), st.list.Count() == 0
		? L"No markers yet.\n\nClick Add to create one, then give it a name and a picture."
		: L"Select a marker in the list to edit it.");
	UpdateButtons(st);
	if (sel < 0)
		return;
	const MarkerSlot& m = st.list.slots[sel];
	st.loading = true;
	SetWindowTextW(st.Item(IdName), Wide(MarkerSlots::GetText(m.name)).c_str());
	SendMessageW(st.Item(IdVisibility), CB_SETCURSEL, m.visibility <= 4 ? m.visibility : 2, 0);
	SendMessageW(st.Item(IdMatch), CB_SETCURSEL, m.showBy <= 2 ? m.showBy : 0, 0);
	SetWindowTextW(st.Item(IdValue), Wide(MarkerSlots::GetText(m.tiledValue)).c_str());
	st.loading = false;
	UpdateValueField(st, m);
	UpdatePictureCaption(st, m);
	SetWindowTextW(st.Item(IdHint), Summary(m).c_str());
}

void RefreshList(State& st, int select)
{
	HWND lb = st.Item(IdList);
	SendMessageW(lb, WM_SETREDRAW, FALSE, 0);
	SendMessageW(lb, LB_RESETCONTENT, 0, 0);
	for (int i = 0; i < st.list.Count(); ++i)
		SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)i);
	SendMessageW(lb, LB_SETCURSEL, select, 0);
	SendMessageW(lb, WM_SETREDRAW, TRUE, 0);
	InvalidateRect(lb, nullptr, TRUE);
	ShowSelected(st);
	UpdateStatus(st);
}

// A field of the selected marker changed: redraw its row, the sentence and the status
void Changed(State& st)
{
	const int sel = st.Selected();
	if (sel < 0)
		return;
	RECT r;
	if (SendMessageW(st.Item(IdList), LB_GETITEMRECT, sel, (LPARAM)&r) != LB_ERR)
		InvalidateRect(st.Item(IdList), &r, FALSE);
	SetWindowTextW(st.Item(IdHint), Summary(st.list.slots[sel]).c_str());
	UpdateStatus(st);
}

void DrawRow(State& st, const DRAWITEMSTRUCT& di)
{
	const bool selected = (di.itemState & ODS_SELECTED) != 0;
	const COLORREF bg = selected ? RGB(204, 232, 255) : GetSysColor(COLOR_WINDOW);
	HBRUSH brush = CreateSolidBrush(bg);
	FillRect(di.hDC, &di.rcItem, brush);
	DeleteObject(brush);
	if ((int)di.itemID < 0 || (int)di.itemID >= st.list.Count())
		return;
	const MarkerSlot& m = st.list.slots[di.itemID];
	const int pad = std::max(3, st.rowHeight / 10), thumb = st.rowHeight - pad * 2;
	RECT pic = { di.rcItem.left + pad + 1, di.rcItem.top + pad, di.rcItem.left + pad + 1 + thumb, di.rcItem.top + pad + thumb };
	DrawPicture(di.hDC, pic, st.PictureOf(m.imageId), false, bg, false, 2);

	SetBkMode(di.hDC, TRANSPARENT);
	RECT text = { pic.right + pad * 2, di.rcItem.top + pad, di.rcItem.right - pad, di.rcItem.top + st.rowHeight / 2 + 1 };
	const std::string name = MarkerSlots::GetText(m.name);
	const bool bad = name.find_first_not_of(' ') == std::string::npos || st.list.Find(name, (int)di.itemID) >= 0;
	SetTextColor(di.hDC, bad ? RGB(196, 43, 28) : GetSysColor(COLOR_WINDOWTEXT));
	HGDIOBJ old = SelectObject(di.hDC, st.boldFont);
	const std::wstring shown = name.empty() ? L"(no name)" : Wide(name);
	DrawTextW(di.hDC, shown.c_str(), (int)shown.size(), &text, DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

	std::wstring detail = kVisibility[m.visibility <= 4 ? m.visibility : 2];
	const std::string value = MarkerSlots::GetText(m.tiledValue);
	if (m.showBy != MarkerSlots::ShowNone)
		detail += (m.showBy == MarkerSlots::ShowByClass ? L"  \x00B7  class " : L"  \x00B7  name ") + (value.empty() ? L"?" : Wide(value));
	SelectObject(di.hDC, st.font);
	SetTextColor(di.hDC, RGB(100, 100, 100));
	text.top = di.rcItem.top + st.rowHeight / 2 + 1;
	text.bottom = di.rcItem.bottom - pad;
	DrawTextW(di.hDC, detail.c_str(), (int)detail.size(), &text, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
	SelectObject(di.hDC, old);
	if ((di.itemState & ODS_FOCUS) && GetFocus() == di.hwndItem)
		DrawFocusRect(di.hDC, &di.rcItem);
}

void EditPicture(State& st)
{
	const int sel = st.Selected();
	if (sel < 0)
		return;
	MarkerSlot& m = st.list.slots[sel];
	// The editor frees the image it replaces: give it a copy, so the saved list keeps its image if the window is cancelled
	// and no other marker loses its picture
	std::uint16_t ids[2] = { m.imageId == 0 ? DarkEdifExt_CreatePinImage(st.mV) : CopyImage(st.mV, m.imageId), 0 };
	if (ids[0] == 0 && m.imageId != 0)
	{
		bool shared = false;
		for (int i = 0; i < st.list.Count(); ++i)
			shared = shared || (i != sel && st.list.slots[i].imageId == m.imageId);
		if (shared)
		{
			MessageBoxW(st.dlg, L"This marker shares its image with another marker, and the image could not be copied: editing it would break the other marker's picture.",
				L"Markers", MB_OK | MB_ICONWARNING);
			return;
		}
		ids[0] = m.imageId;   // no copy: edit the image itself
	}
	if (ids[0] == 0)
	{
		MessageBoxW(st.dlg, L"The picture could not be added to the image bank.", L"Markers", MB_OK | MB_ICONWARNING);
		return;
	}
	const std::wstring title = L"Marker picture: " + Wide(MarkerSlots::GetText(m.name));
	EditAnimationParams<TCHAR> eap = {};
	eap.size = sizeof(eap);
	eap.windowTitle = title.c_str();
	eap.numImages = 1;
	eap.maxNumImages = 2;   // with one, Fusion's editor shows a simpler window that does not keep the hot spot
	eap.startIndexToEdit = 0;
	eap.imageIDs = ids;
	eap.imageTitles = nullptr;
	eap.options = PictureEditOptions::EditableHotSpot | PictureEditOptions::EditableActionPoint | PictureEditOptions::FixedNumOfImages;
	eap.defaultImageWidth = MapPin::Size;
	eap.defaultImageHeight = MapPin::Size;
	if (st.mV->mvEditAnimation(st.edPtr, &eap, st.dlg) != TRUE || eap.numImages < 1 || ids[0] == 0)
		return;
	st.pictures.erase(m.imageId);
	st.pictures.erase(ids[0]);
	m.imageId = ids[0];
	UpdatePictureCaption(st, m);
	Changed(st);
}

void AddTip(State& st, HWND target, const wchar_t* text)
{
	TOOLINFOW ti = {};
	ti.cbSize = TTTOOLINFOW_V2_SIZE;
	ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
	ti.hwnd = st.dlg;
	ti.uId = (UINT_PTR)target;
	ti.lpszText = (LPWSTR)text;
	SendMessageW(st.tooltip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
}

bool IsInfoIcon(int id)
{
	for (const Tip& t : kTips)
		if (t.info == id)
			return true;
	return false;
}

void InitDialog(State& st)
{
	HWND dlg = st.dlg;
	st.font = (HFONT)SendMessageW(dlg, WM_GETFONT, 0, 0);
	LOGFONTW lf = {};
	GetObjectW(st.font, sizeof(lf), &lf);
	LOGFONTW big = lf;
	big.lfHeight = lf.lfHeight * 5 / 3;
	big.lfWeight = FW_SEMIBOLD;
	st.titleFont = CreateFontIndirectW(&big);
	LOGFONTW bold = lf;
	bold.lfWeight = FW_SEMIBOLD;
	st.boldFont = CreateFontIndirectW(&bold);
	LOGFONTW icon = lf;
	icon.lfWeight = FW_BOLD;
	icon.lfHeight = lf.lfHeight * 4 / 5;
	wcscpy_s(icon.lfFaceName, L"Segoe UI");
	st.iconFont = CreateFontIndirectW(&icon);

	RECT row = { 0, 0, 0, 22 };
	MapDialogRect(dlg, &row);
	st.rowHeight = row.bottom;

	HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(dlg, GWLP_HINSTANCE);
	for (const Layout& c : kLayout)
	{
		RECT r = { c.x, c.y, c.x + c.w, c.y + c.h };
		MapDialogRect(dlg, &r);
		HWND h = CreateWindowExW(c.exStyle, c.cls, c.text, WS_CHILD | WS_VISIBLE | c.style, r.left, r.top, r.right - r.left,
			r.bottom - r.top, dlg, (HMENU)(INT_PTR)c.id, inst, nullptr);
		SendMessageW(h, WM_SETFONT, (WPARAM)(c.id == IdTitle ? st.titleFont : c.id == IdTiledHeader ? st.boldFont : st.font), FALSE);
	}
	SendMessageW(st.Item(IdName), EM_LIMITTEXT, sizeof(MarkerSlot::name) - 1, 0);
	SendMessageW(st.Item(IdName), EM_SETCUEBANNER, TRUE, (LPARAM)L"e.g. chest");
	SendMessageW(st.Item(IdValue), EM_LIMITTEXT, sizeof(MarkerSlot::tiledValue) - 1, 0);
	for (const wchar_t* v : kVisibility)
		SendMessageW(st.Item(IdVisibility), CB_ADDSTRING, 0, (LPARAM)v);
	for (const wchar_t* v : kShowBy)
		SendMessageW(st.Item(IdMatch), CB_ADDSTRING, 0, (LPARAM)v);

	st.tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
		CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, dlg, nullptr, inst, nullptr);
	RECT tipWidth = { 0, 0, 190, 0 };
	MapDialogRect(dlg, &tipWidth);
	SendMessageW(st.tooltip, TTM_SETMAXTIPWIDTH, 0, tipWidth.right);
	SendMessageW(st.tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 250);
	SendMessageW(st.tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 32000);
	for (const Tip& t : kTips)
	{
		AddTip(st, st.Item(t.info), t.text);
		AddTip(st, st.Item(t.label), t.text);
	}
	AddTip(st, st.Item(IdAdd), L"Adds a marker with a red map pin as its picture.");
	AddTip(st, st.Item(IdDuplicate), L"Adds a copy of the selected marker.");
	AddTip(st, st.Item(IdDelete), L"Removes the selected marker. Events that use its name will no longer find it.");
	AddTip(st, st.Item(IdUp), L"Moves the selected marker up the list.");
	AddTip(st, st.Item(IdDown), L"Moves the selected marker down the list.");
	AddTip(st, st.Item(IdPreview), L"The picture, enlarged here when small. The blue cross is its hot spot.");
	RefreshList(st, st.list.Count() > 0 ? 0 : -1);
}

INT_PTR CALLBACK DialogProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	State* st = Get(dlg);
	switch (msg)
	{
	case WM_INITDIALOG:
		SetWindowLongPtrW(dlg, DWLP_USER, lParam);
		st = (State*)lParam;
		st->dlg = dlg;
		InitDialog(*st);
		SetFocus(st->Item(st->list.Count() > 0 ? IdList : IdAdd));
		return FALSE;   // focus set here

	case WM_MEASUREITEM:
		if (st && wParam == IdList)
		{
			((MEASUREITEMSTRUCT*)lParam)->itemHeight = st->rowHeight;
			SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
			return TRUE;
		}
		break;

	case WM_DRAWITEM:
	{
		if (!st)
			break;
		const DRAWITEMSTRUCT& di = *(DRAWITEMSTRUCT*)lParam;
		if (wParam == IdList)
			DrawRow(*st, di);
		else if (wParam == IdPreview)
		{
			const int sel = st->Selected();
			if (sel >= 0)
				DrawPicture(di.hDC, di.rcItem, st->PictureOf(st->list.slots[sel].imageId), true, 0, true, 3);
		}
		else if (IsInfoIcon((int)wParam))
			DrawInfoIcon(di.hDC, di.rcItem, GetSysColor(COLOR_BTNFACE), di.hwndItem == st->hotIcon, st->iconFont);
		else
			break;
		SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
		return TRUE;
	}

	case WM_CTLCOLORSTATIC:
	{
		const int id = GetDlgCtrlID((HWND)lParam);
		HDC dc = (HDC)wParam;
		if (id == IdSubtitle || id == IdPictureCaption || id == IdHint || id == IdCount || id == IdEmpty)
			SetTextColor(dc, RGB(96, 96, 96));
		else if (id == IdStatus)
			SetTextColor(dc, RGB(196, 43, 28));
		else
			break;
		SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
		return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
	}

	case WM_SETCURSOR:
		if (st && IsInfoIcon(GetDlgCtrlID((HWND)wParam)))
		{
			SetCursor(LoadCursor(nullptr, IDC_HELP));
			if (st->hotIcon != (HWND)wParam)
			{
				HWND old = st->hotIcon;
				st->hotIcon = (HWND)wParam;
				if (old)
					InvalidateRect(old, nullptr, FALSE);
				InvalidateRect(st->hotIcon, nullptr, FALSE);
			}
			SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
			return TRUE;
		}
		if (st && st->hotIcon)
		{
			InvalidateRect(st->hotIcon, nullptr, FALSE);
			st->hotIcon = nullptr;
		}
		break;

	case WM_COMMAND:
	{
		if (!st)
			break;
		const int id = LOWORD(wParam), code = HIWORD(wParam);
		const int sel = st->Selected();
		switch (id)
		{
		case IdList:
			if (code == LBN_SELCHANGE)
				ShowSelected(*st);
			else if (code == LBN_DBLCLK && sel >= 0)
			{
				SetFocus(st->Item(IdName));
				SendMessageW(st->Item(IdName), EM_SETSEL, 0, -1);
			}
			return TRUE;
		case IdAdd:
		{
			const int i = st->list.Add("marker", DarkEdifExt_CreatePinImage(st->mV));
			if (i >= 0)
			{
				RefreshList(*st, i);
				SetFocus(st->Item(IdName));
				SendMessageW(st->Item(IdName), EM_SETSEL, 0, -1);
			}
			return TRUE;
		}
		case IdDuplicate:
		{
			const int i = st->list.Duplicate(sel);
			if (i >= 0)
			{
				// Its own image: sharing one, editing the picture of either would break the other's
				if (const std::uint16_t copy = CopyImage(st->mV, st->list.slots[i].imageId))
					st->list.slots[i].imageId = copy;
				RefreshList(*st, i);
			}
			return TRUE;
		}
		case IdDelete:
		{
			if (sel < 0)
				return TRUE;
			const int i = st->list.Remove(sel);
			RefreshList(*st, i);
			SetFocus(st->Item(i >= 0 ? IdList : IdAdd));
			return TRUE;
		}
		case IdUp:
		case IdDown:
		{
			const int i = st->list.Move(sel, id == IdUp ? -1 : 1);
			if (i >= 0)
				RefreshList(*st, i);
			return TRUE;
		}
		case IdName:
			if (code == EN_CHANGE && !st->loading && sel >= 0)
			{
				MarkerSlots::SetText(st->list.slots[sel].name, Utf8(GetText(st->Item(IdName))));
				InvalidateRect(st->Item(IdList), nullptr, FALSE);   // other rows may stop or start being duplicates
				Changed(*st);
			}
			return TRUE;
		case IdValue:
			if (code == EN_CHANGE && !st->loading && sel >= 0)
			{
				MarkerSlots::SetText(st->list.slots[sel].tiledValue, Utf8(GetText(st->Item(IdValue))));
				Changed(*st);
			}
			return TRUE;
		case IdVisibility:
		case IdMatch:
			if (code == CBN_SELCHANGE && !st->loading && sel >= 0)
			{
				const int v = (int)SendMessageW(st->Item(id), CB_GETCURSEL, 0, 0);
				MarkerSlot& m = st->list.slots[sel];
				if (id == IdVisibility)
					m.visibility = (std::uint8_t)std::clamp(v, 0, 4);
				else
				{
					m.showBy = (std::uint8_t)std::clamp(v, 0, 2);
					UpdateValueField(*st, m);
					if (m.showBy != MarkerSlots::ShowNone && GetWindowTextLengthW(st->Item(IdValue)) == 0)
						SetFocus(st->Item(IdValue));
				}
				Changed(*st);
			}
			return TRUE;
		case IdEditPicture:
			EditPicture(*st);
			return TRUE;
		case IdPreview:
			if (code == STN_DBLCLK)
				EditPicture(*st);
			return TRUE;
		case IDOK:
		{
			int index = -1;
			const std::wstring p = Problem(st->list, index);
			if (!p.empty())
			{
				MessageBeep(MB_ICONWARNING);
				UpdateStatus(*st);
				if (index >= 0)
				{
					SendMessageW(st->Item(IdList), LB_SETCURSEL, index, 0);
					ShowSelected(*st);
					SetFocus(st->Item(p.find(L"match") != std::wstring::npos ? IdValue : IdName));
				}
				return TRUE;
			}
			EndDialog(dlg, IDOK);
			return TRUE;
		}
		case IDCANCEL:
			EndDialog(dlg, IDCANCEL);
			return TRUE;
		}
		break;
	}

	case WM_DESTROY:
		if (st)
		{
			DeleteObject(st->titleFont);
			DeleteObject(st->boldFont);
			DeleteObject(st->iconFont);
		}
		break;
	}
	return FALSE;
}

// An empty dialog template: Segoe UI 9, centred, with a title bar. The controls are added in WM_INITDIALOG.
std::vector<WORD> DialogTemplate()
{
	std::vector<WORD> t(sizeof(DLGTEMPLATE) / sizeof(WORD), 0);
	DLGTEMPLATE& d = *(DLGTEMPLATE*)t.data();
	d.style = DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
	d.cdit = 0;
	d.cx = kDialogW;
	d.cy = kDialogH;
	auto str = [&](const wchar_t* s) { do t.push_back((WORD)*s); while (*s++); };
	t.push_back(0);   // no menu
	t.push_back(0);   // standard class
	str(L"Tiled Minimap: Markers");
	t.push_back(9);   // point size
	str(L"Segoe UI");
	return t;
}

// Themed controls (common controls 6), as in the rest of Windows, even when Fusion's own manifest does not ask for them:
// shell32.dll has a manifest for them (resource 124), the method Microsoft documents for DLLs.
struct ThemeScope
{
	HANDLE ctx = INVALID_HANDLE_VALUE;
	ULONG_PTR cookie = 0;
	ThemeScope()
	{
		wchar_t dir[MAX_PATH];
		const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
		if (n == 0 || n >= MAX_PATH)
			return;
		ACTCTXW act = {};
		act.cbSize = sizeof(act);
		act.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
		act.lpSource = L"shell32.dll";
		act.lpAssemblyDirectory = dir;
		act.lpResourceName = MAKEINTRESOURCEW(124);
		ctx = CreateActCtxW(&act);
		if (ctx != INVALID_HANDLE_VALUE && !ActivateActCtx(ctx, &cookie))
		{
			ReleaseActCtx(ctx);
			ctx = INVALID_HANDLE_VALUE;
		}
	}
	~ThemeScope()
	{
		if (ctx != INVALID_HANDLE_VALUE)
		{
			DeactivateActCtx(0, cookie);
			ReleaseActCtx(ctx);
		}
	}
};

// Shows the window; true if OK was clicked (the markers were replaced)
bool ShowMarkersWindow(mv* mV, EDITDATA* edPtr, HWND parent)
{
	ThemeScope theme;
	INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES };
	InitCommonControlsEx(&icc);

	State st;
	st.mV = mV;
	st.edPtr = edPtr;
	if (edPtr->markers.IsValid())
		st.list = edPtr->markers;
	else
		st.list.Reset();
	for (int i = 0; i < st.list.Count(); ++i)   // markers saved without an image get the pin as an image, like new ones
		if (st.list.slots[i].imageId == 0)
			st.list.slots[i].imageId = DarkEdifExt_CreatePinImage(mV);
	const std::vector<WORD> tpl = DialogTemplate();
	HINSTANCE inst = nullptr;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&DialogProc, &inst);
	const INT_PTR result = DialogBoxIndirectParamW(inst, (const DLGTEMPLATE*)tpl.data(), parent, DialogProc, (LPARAM)&st);
	if (result != IDOK)
		return false;
	edPtr->markers = st.list;
	return true;
}

} // namespace

// Double-clicking the object in the frame editor, or Edit in its menu
BOOL FusionAPI EditObject(mv* mV, ObjInfo* oiPtr, LevelObject* loPtr, EDITDATA* edPtr)
{
#pragma DllExportHint
	(void)oiPtr;
	(void)loPtr;
	if (!Edif::IS_COMPATIBLE(mV))
		return FALSE;
	return ShowMarkersWindow(mV, edPtr, mV->mvHEditWin) ? TRUE : FALSE;
}

// Called by DarkEdif (patched by ci/assemble.ps1) for an Edit button of the Properties panel that is not part of a
// property set: the "Edit markers..." button.
BOOL DarkEdifExt_EditButton(mv* mV, EDITDATA*& edPtr, unsigned int propId)
{
	if (propId != (unsigned int)PropId::MarkerListButton)
		return FALSE;
	return ShowMarkersWindow(mV, edPtr, mV->mvHEditWin) ? TRUE : FALSE;
}

#endif // EditorBuild && _WIN32
