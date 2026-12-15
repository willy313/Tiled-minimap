// MOCK of the parts of DarkEdif that extension/*.cpp uses, so the real extension code compiles and runs on Linux.
// It is NOT the SDK: it proves the extension's logic, not that a DarkEdif call works in Fusion. Behaviour mirrored here was
// read from the SDK source (DarkEdif/Lib/Shared/SurfaceMultiPlat.cpp); where it is a guess, it says so.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <deque>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "MarkerSlots.hpp"
using namespace std::string_view_literals;

#define _T(x) x
typedef char TCHAR;
namespace std { using tstring = std::string; using tstring_view = std::string_view; }
#define DARKEDIF_DISPLAY_SIMPLE 2
#define DARKEDIF_DISPLAY_MANUAL 3
#define DARKEDIF_DISPLAY_TYPE DARKEDIF_DISPLAY_MANUAL

enum class BlitOperation { Copy = 0, Blend = 1 };
enum class REFLAG { NONE = 0, ONE_SHOT = 1, DISPLAY = 2 };
enum class OEFLAGS : std::uint32_t { NONE = 0, BACK_SAVE = 4, SPRITES = 0x200, MANUAL_DISPLAY_EXT = 0x1000, NEVER_KILL = 0x2000, NEVER_SLEEP = 0x4000 };
enum class OEPREFS : std::uint32_t { NONE = 0, BACK_SAVE = 1 };
constexpr OEFLAGS operator|(OEFLAGS a, OEFLAGS b) { return (OEFLAGS)((std::uint32_t)a | (std::uint32_t)b); }
enum class ExpReturnType { Integer, Float, String };

class Extension;
struct CRunFrame { std::string name; const TCHAR* get_name() const { return name.c_str(); } };
struct CRunApp { CRunFrame frame; CRunFrame* get_Frame() { return &frame; } };
struct RunHeader {
	int winX = 0, winY = 0;
	struct { int rh3WindowSx = 640, rh3WindowSy = 480; } rh3;   // FUSION_INTERNAL_ACCESS fields
	CRunApp app;
	int get_WindowX() const { return winX; }
	int get_WindowY() const { return winY; }
	CRunApp* get_App() { return &app; }
};

namespace DarkEdif {
	struct Point { int x, y; Point(int x_, int y_, bool = false) : x(x_), y(y_) {} };
	struct Size { int width, height; };
	struct Rect {
		int left, top, right, bottom;
		Rect(int l, int t, int r, int b, bool allowNeg = false) : left(l), top(t), right(r), bottom(b) {
			if (!allowNeg && (l < 0 || t < 0)) { throw std::runtime_error("mock: negative Rect (real DarkEdif refuses it)"); }
		}
	};
	constexpr std::uint32_t ColorRGB(std::uint8_t r, std::uint8_t g, std::uint8_t b) { return 0xFF000000u | (b << 16) | (g << 8) | r; }
	enum class BlitOptions { None = 0, AntiAliasing = 1, CopyAlpha = 2 };
	inline std::string TStringToUTF8(std::string_view s) { return std::string(s); }
	inline std::string UTF8ToTString(std::string_view s) { return std::string(s); }
	inline std::string MakePathUnembeddedIfNeeded(const Extension*, std::string_view p) { return std::string(p); }
	namespace MsgBox { template <class... A> void Error(const TCHAR*, const TCHAR*, A...) {} }
	struct CollisionMask {};

	// Pixels are kept as ColorRGB values (0xFF BB GG RR). The mock image bank holds images by ID.
	class Surface {
	public:
		int w = 0, h = 0;
		bool hwa = false;
		std::vector<std::uint32_t> px;
		Surface(RunHeader*, bool needBitmap, bool needText, std::size_t w_, std::size_t h_, bool) : w((int)w_), h((int)h_), hwa(!needBitmap && !needText), px(w_ * h_, 0) {}
		std::size_t GetWidth() const { return (std::size_t)w; }
		std::size_t GetHeight() const { return (std::size_t)h; }
		bool IsHWA() const { return hwa; }
		void SetPixel(Point p, std::uint32_t c, bool includeAlpha = true) {
			if (hwa) { throw std::runtime_error("mock: SetPixel on a GPU texture"); }
			if (includeAlpha) { throw std::runtime_error("mock: SetPixel includeAlpha on a surface without alpha logs errors"); }
			px.at((size_t)p.y * w + p.x) = c;
		}
		// Real: cSurface::Stretch. The mock stretches a 1x1 source and copies same-size rectangles; Blend mixes with coef/128 of
		// the destination (guess, matches DarkEdif's 0..128 range); transparent copies skip pixels equal to 0 (the mock's "no pixel")
		// and magenta (DarkEdif's transparent colour for surfaces without alpha).
		bool CopySection(Rect s, Surface& d, Rect dr, bool transparent, BlitOptions, BlitOperation op, std::uint8_t coef) const {
			const int sw = s.right - s.left, sh = s.bottom - s.top, dw = dr.right - dr.left, dh = dr.bottom - dr.top;
			if (dr.left < 0 || dr.top < 0 || dr.right > d.w || dr.bottom > d.h || dw <= 0 || dh <= 0) { throw std::runtime_error("mock: dest rect outside the surface"); }
			if (s.left < 0 || s.top < 0 || s.right > w || s.bottom > h) { throw std::runtime_error("mock: source rect outside the surface"); }
			if (!(sw == 1 && sh == 1) && (sw != dw || sh != dh)) { throw std::runtime_error("mock: stretch other than from 1x1"); }
			for (int y = 0; y < dh; ++y) {
				for (int x = 0; x < dw; ++x) {
					const std::uint32_t c = sw == 1 && sh == 1 ? px[(size_t)s.top * w + s.left] : px[(size_t)(s.top + y) * w + s.left + x];
					if (transparent && (c == 0 || c == ColorRGB(255, 0, 255))) { continue; }
					std::uint32_t& t = d.px[(size_t)(dr.top + y) * d.w + dr.left + x];
					if (op == BlitOperation::Blend) {
						std::uint32_t out = 0xFF000000u;
						for (int sh8 = 0; sh8 < 24; sh8 += 8) { out |= ((((t >> sh8) & 255) * coef + ((c >> sh8) & 255) * (128 - coef)) / 128) << sh8; }
						t = out;
					} else { t = c; }
				}
			}
			return true;
		}
		static Surface& CreateFromMainWindow(RunHeader*) { static Surface frame(nullptr, false, false, 320, 240, false); return frame; }
		static std::map<std::uint16_t, std::vector<std::uint32_t>>& Bank() { static std::map<std::uint16_t, std::vector<std::uint32_t>> b; return b; }   // id -> w, h, pixels...
		static std::unique_ptr<Surface> CreateFromImageBankID(RunHeader*, std::uint16_t id, bool needBitmap, bool needText) {
			const auto it = Bank().find(id);
			if (it == Bank().end()) { return nullptr; }
			auto s = std::make_unique<Surface>(nullptr, needBitmap, needText, it->second[0], it->second[1], true);
			std::copy(it->second.begin() + 2, it->second.end(), s->px.begin());
			return s;
		}
	};
	// Values as text; a property that is not set has the default of DarkExt.json (read by the test, see newObject()).
	struct Properties {
		std::map<std::string, std::string> values;
		std::string GetPropertyStr(std::string_view n) const { const auto it = values.find(std::string(n)); return it == values.end() ? std::string() : it->second; }
		// By JSON index (what the extension uses): the test sets `titles` to PropId::Titles
		static inline const char* const* titles = nullptr;
		std::string GetPropertyStr(int id) const { return GetPropertyStr(std::string_view(titles[id])); }
		float GetPropertyNum(int id) const { return GetPropertyNum(std::string_view(titles[id])); }
		bool IsPropChecked(int id) const { return IsPropChecked(std::string_view(titles[id])); }
		float GetPropertyNum(std::string_view n) const { const std::string v = GetPropertyStr(n); return v.empty() ? 0.0f : std::stof(v); }
		bool IsPropChecked(std::string_view n) const { const std::string v = GetPropertyStr(n); return v == "1" || v == "true"; }
	};
}

struct rCom { int image = 0; int get_image() const { return image; } };
struct RunSprite { std::uint32_t get_layer() const { return 0; } };
struct HeaderObject {
	int x = 0, y = 0, width = 0, height = 0, imgW = 0, imgH = 0, hotX = 0, hotY = 0;
	short oi = 0;                      // object type (the mock uses the same number as its OI list index)
	short get_Oi() const { return oi; }
	int get_X() const { return x; }
	int get_Y() const { return y; }
	void SetSize(int w, int h) { width = w; height = h; }
	int get_ImgWidth() const { return imgW; }
	int get_ImgHeight() const { return imgH; }
	int get_ImgXSpot() const { return hotX; }
	int get_ImgYSpot() const { return hotY; }
	RunHeader* get_AdRunHeader();
};
struct RunObject {
	HeaderObject ho;
	rCom com;
	bool hasCom = true;
	int fixed = 0;                     // Fusion: (creation ID << 16) | object number
	HeaderObject* get_rHo() { return &ho; }
	rCom* get_roc() { return hasCom ? &com : nullptr; }
	RunSprite* get_ros() { static RunSprite s; return &s; }
};
typedef RunObject* RunObjectMultiPlatPtr;
inline RunHeader& mockRunHeader() { static RunHeader r; return r; }
inline RunHeader* HeaderObject::get_AdRunHeader() { return &mockRunHeader(); }

// Object parameters of conditions: an OI list index. Single types use their OI as index here; a qualifier (index with bit
// 0x8000) lists its types. Real Fusion keeps a selection per type for the current event; here it stays until a test clears
// it (MockSelection::Selected().clear() = a new event).
struct MockSelection {
	static std::map<short, std::vector<RunObject*>>& Instances() { static std::map<short, std::vector<RunObject*>> m; return m; }   // by OI
	static std::map<short, std::vector<short>>& Qualifiers() { static std::map<short, std::vector<short>> m; return m; }
	static std::map<short, std::vector<RunObject*>>& Selected() { static std::map<short, std::vector<RunObject*>> m; return m; }    // by OI; none = all
	static std::vector<short> Types(short oiList) { return (oiList & 0x8000) ? Qualifiers()[oiList] : std::vector<short>{ oiList }; }
};
namespace DarkEdif {
	enum class Selection { All, Implicit, Explicit };
	// Mock: the instances of the type(s), as selected so far in the event (Implicit: all of a type that no condition selected)
	class ObjectIterator {
		std::vector<RunObject*> list;
	public:
		ObjectIterator(RunHeader*, short oiList, Selection select, bool = false) {
			for (short oi : MockSelection::Types(oiList)) {
				const auto sel = MockSelection::Selected().find(oi);
				const auto& from = select != Selection::All && sel != MockSelection::Selected().end() ? sel->second : MockSelection::Instances()[oi];
				list.insert(list.end(), from.begin(), from.end());
			}
		}
		std::vector<RunObject*>::iterator begin() { return list.begin(); }
		std::vector<RunObject*>::iterator end() { return list.end(); }
	};
	class ObjectSelection {
	public:
		void SelectNone(short oiList) const { for (short oi : MockSelection::Types(oiList)) { MockSelection::Selected()[oi].clear(); } }
		void SelectObjects(short oi, RunObject** objects, std::size_t count) const { MockSelection::Selected()[oi].assign(objects, objects + count); }
	};
}

// As extension/Common.hpp: the Markers window's list sits between the size and the properties
struct EDITDATA { DarkEdif::Size objSize; MarkerSlots markers; DarkEdif::Properties Props; };
struct CreateObjectInfo {};

namespace Edif {
	struct Runtime {
		Extension* ext;
		std::vector<int> events;
		std::deque<std::string> strings;   // a deque: earlier strings stay where they are, as in Fusion
		std::function<void(int)> onEvent;
		DarkEdif::ObjectSelection ObjectSelection;
		explicit Runtime(Extension* e) : ext(e) {}
		void GenerateEvent(int id) { events.push_back(id); if (onEvent) { onEvent(id); } }
		// Per application in Fusion; one map for the whole test run here (tests clear it to start a new "application")
		static std::map<std::string, void*>& Globals() { static std::map<std::string, void*> g; return g; }
		void WriteGlobal(const TCHAR* name, void* v) { Globals()[name] = v; }
		void* ReadGlobal(const TCHAR* name) { const auto it = Globals().find(name); return it == Globals().end() ? nullptr : it->second; }
		// The objects that exist, by fixed value (tests add and remove them)
		static std::map<int, RunObject*>& Objects() { static std::map<int, RunObject*> o; return o; }
		RunObject* RunObjPtrFromFixed(int fixed) { const auto it = Objects().find(fixed); return it == Objects().end() ? nullptr : it->second; }
		int FixedFromRunObjPtr(RunObject* o) { return o ? o->fixed : 0; }
		TCHAR* CopyString(const TCHAR* s) { strings.emplace_back(s); return &strings.back()[0]; }
	};
	struct ExpInfo { struct { ExpReturnType ef; } Flags; };
	struct SDKT { std::vector<ExpInfo*> ExpressionInfos; };
	inline SDKT* SDK = new SDKT();
}

// LinkAction / LinkCondition / LinkExpression record each function's signature; the test compares them with DarkExt.json.
struct Linked { char kind; int id; std::string sig; };
inline std::vector<Linked>& linkedList() { static std::vector<Linked> v; return v; }
template <class T> struct SigChar { static constexpr char c = '?'; };
template <> struct SigChar<int> { static constexpr char c = 'i'; };
template <> struct SigChar<float> { static constexpr char c = 'f'; };
template <> struct SigChar<const char*> { static constexpr char c = 's'; };
template <> struct SigChar<RunObject*> { static constexpr char c = 'o'; };
template <> struct SigChar<bool> { static constexpr char c = 'b'; };
template <> struct SigChar<void> { static constexpr char c = 'v'; };
template <class R, class... A> std::string sigOf(R (Extension::*)(A...)) { return std::string(1, SigChar<R>::c) + ":" + std::string{ SigChar<A>::c... }; }
#define LinkAction(ID, F) linkedList().push_back({ 'A', ID, sigOf(&Extension::F) });
#define LinkCondition(ID, F) linkedList().push_back({ 'C', ID, sigOf(&Extension::F) });
#define LinkExpression(ID, F) linkedList().push_back({ 'E', ID, sigOf(&Extension::F) });

#include "Extension.hpp"
