#pragma once
#include "LinkIds.hpp"
#include "DarkEdif.hpp"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/overlay.h"
#include "core/render.h"
#include "core/reveal.h"
#include "core/save_state.h"
#include "core/world.h"

class Extension final
{
public:
	// ======================================
	// Required variables + functions (do not reorder)
	// ======================================
	RunHeader* rhPtr;
	RunObjectMultiPlatPtr rdPtr;
#ifdef __ANDROID__
	global<jobject> javaExtPtr;
#elif defined(__APPLE__)
	void* const objCExtPtr;
#endif

	Edif::Runtime Runtime;

	static const int MinimumBuild = 254;
	static const int Version = 1;

	// Manual display: Display() draws straight into Fusion's frame surface (a GPU surface in Direct3D display modes).
	static constexpr OEFLAGS OEFLAGS = OEFLAGS::MANUAL_DISPLAY_EXT | OEFLAGS::SPRITES | OEFLAGS::BACK_SAVE | OEFLAGS::NEVER_KILL | OEFLAGS::NEVER_SLEEP;
	static constexpr OEPREFS OEPREFS = OEPREFS::BACK_SAVE;

#ifdef _WIN32
	Extension(RunObject* const rdPtr, const EDITDATA* const edPtr, const CreateObjectInfo* const cobPtr);
#elif defined(__ANDROID__)
	Extension(const EDITDATA* const edPtr, const jobject javaExtPtr, const CreateObjectInfo* const cobPtr);
#else
	Extension(const EDITDATA* const edPtr, void* const objCExtPtr, const CreateObjectInfo* const cobPtr);
#endif
	~Extension();

	// ======================================
	// Map data (all of the logic lives in core/, see the README)
	// ======================================
	minimap::World world;           // rooms, what their maps say, and what was discovered
	minimap::Explorer explorer;     // reveal modes
	minimap::Style style;           // shape and colours
	minimap::View view;             // pan and zoom
	minimap::Overlay overlay;       // icons and tracked markers
	minimap::Renderer renderer;     // cached room shapes -> rectangles

	std::string worldPath;          // UTF-8
	std::string pendingLoad;        // world file from the properties, loaded on the first Handle()
	int coordMode = 0;              // 0 = Fusion coordinates are local to the current room, 1 = world coordinates
	int currentRoom = -1;           // room the player marker is in
	bool customArea = false;        // the visible area was set by an action instead of the Fusion window
	minimap::WorldRect customAreaRect;
	int cellSizeW = 0, cellSizeH = 0;   // 0 = Fusion window size
	std::string followMarker;       // lower case; blank = none

	// Errors: Error$ gives the last one; "On error" fires once for each, from Handle()
	std::string lastError;
	std::vector<std::string> pendingErrors;
	std::set<int> reportedRoomErrors;
	void SetError(const std::string& utf8);

	// ======================================
	// Drawing
	// ======================================
	int viewW = 200, viewH = 150;   // map area (the object's size)
	bool hasBackground = false;
	std::uint32_t background = 0;   // 0xRRGGBB
	int backgroundOpacity = 100;
	std::map<std::uint32_t, std::unique_ptr<DarkEdif::Surface>> colorSurfs;   // 1x1 surface per colour, stretched to fill rectangles
	struct IconImage { std::unique_ptr<DarkEdif::Surface> surf; int hotX = 0, hotY = 0; };
	std::map<std::string, IconImage> iconImages;                              // by lower-case icon type
	std::vector<minimap::DrawRect> rects;
	std::vector<minimap::IconToDraw> icons;
	long long handleCalls = 0, displayCalls = 0, blits = 0, failedBlits = 0;

	void FillRect(DarkEdif::Surface& frame, int x, int y, int w, int h, std::uint32_t rgb, int opacity);
	void DrawIcon(DarkEdif::Surface& frame, const minimap::IconToDraw& icon, int left, int top);
	bool GetLayerScroll(int& lx, int& ly);       // scroll of the Fusion layer this object is on
	void GetWindowSize(int& w, int& h);
	minimap::WorldRect VisibleArea();            // the area the player sees, in world pixels (sight reveal)
	void ApplyCellSize();
	bool ReadFile(const std::string& utf8Path, std::string& out);
	minimap::Marker& MarkerFor(const std::string& utf8Name);
	int RoomParam(const TCHAR* name);            // room index, or -1 (and an error)
	int MapOriginX();                            // frame position of the map area's top-left corner
	int MapOriginY();
	const TCHAR* Text(const std::string& utf8);  // copies a string for an expression result

	// ======================================
	// Actions
	// ======================================
	void LoadWorld(const TCHAR* path);
	void ResetMap();
	void UnloadWorld();
	void SetPropertyName(int role, const TCHAR* name);
	void SetCollisionLayers(const TCHAR* names);
	void SetRevealMode(int mode);
	void SetCellSize(int w, int h);
	void RevealRoom(const TCHAR* room);
	void RevealSection(const TCHAR* section);
	void RevealAll();
	void SetBlockerOpen(const TCHAR* room, int objectId, int open);
	void SetCoordinateMode(int mode);
	void SetVisibleArea(int x, int y, int w, int h);
	void UseFusionCamera();
	void SetMarkerRoomPosition(const TCHAR* name, const TCHAR* room, int x, int y);
	void SetMarkerWorldPosition(const TCHAR* name, int x, int y);
	void SetMarkerIcon(const TCHAR* name, const TCHAR* type);
	void SetMarkerVisibility(const TCHAR* name, int mode);
	void RemoveMarker(const TCHAR* name);
	void SetIconImage(const TCHAR* type, RunObject* object);
	void AddIconWorld(const TCHAR* id, const TCHAR* type, int x, int y, int always);
	void AddIconRoom(const TCHAR* id, const TCHAR* type, const TCHAR* room, int x, int y, int always);
	void RemoveIcon(const TCHAR* id);
	void SetObjectIconType(const TCHAR* room, int objectId, const TCHAR* type);
	void SetMapShape(int shape);
	void SetShapeResolution(int tilesPerDot);
	void SetFillMode(int filled);
	void SetOutlineWidth(int width);
	void SetColors(int shape, int state, int fill, int outline);
	void SetSectionColors(const TCHAR* section, int state, int fill, int outline);
	void SetBackground(int color, int opacity);
	void SetZoom(float zoom);
	void ZoomBy(float factor);
	void PanBy(int dx, int dy);
	void CenterOnWorld(int x, int y);
	void CenterOnMarker(const TCHAR* name);
	void FollowMarker(const TCHAR* name);
	void FitWorld();
	void SetMapSize(int w, int h);
	void LoadState(const TCHAR* text);

	// ======================================
	// Conditions
	// ======================================
	bool IsWorldLoaded();
	bool OnError();
	bool IsRoomVisited(const TCHAR* room);
	bool IsRoomKnown(const TCHAR* room);
	bool IsCellVisited(const TCHAR* room, int cx, int cy);
	bool IsSectionRevealed(const TCHAR* section);

	// ======================================
	// Expressions
	// ======================================
	int RoomCount();
	const TCHAR* RoomName(int index);
	const TCHAR* CurrentRoom();
	const TCHAR* RoomAtWorld(int x, int y);
	int VisitedTiles();
	int TotalTiles();
	float ExploredPercent();
	float Zoom();
	int ViewCenterX();
	int ViewCenterY();
	const TCHAR* State();
	int MapXFromRoom(const TCHAR* room, int x);
	int MapYFromRoom(const TCHAR* room, int y);
	int MapXFromWorld(int x);
	int MapYFromWorld(int y);
	int WorldXFromMap(int x);
	int WorldYFromMap(int y);
	const TCHAR* RoomAtMap(int x, int y);
	int RoomX(const TCHAR* room);
	int RoomY(const TCHAR* room);
	int RoomWidth(const TCHAR* room);
	int RoomHeight(const TCHAR* room);
	const TCHAR* RoomSection(const TCHAR* room);
	int MarkerX(const TCHAR* name);
	int MarkerY(const TCHAR* name);
	const TCHAR* Error();
	const TCHAR* DebugInfo();

	// ======================================
	// Runtime
	// ======================================
	REFLAG Handle();
#if DARKEDIF_DISPLAY_TYPE == DARKEDIF_DISPLAY_MANUAL
	void Display();
	void GetZoneInfos();
	DarkEdif::Surface* GetDisplaySurface();
	DarkEdif::CollisionMask* GetCollisionMask(std::uint32_t flags);
#endif

	// These are called if there's no function linked to an ID
	void UnlinkedAction(int ID);
	long UnlinkedCondition(int ID);
	long UnlinkedExpression(int ID);
};
