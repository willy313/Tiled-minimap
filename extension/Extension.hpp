#pragma once
#include "LinkIds.hpp"
#include "DarkEdif.hpp"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/markers.h"
#include "core/render.h"
#include "core/reveal.h"
#include "core/save_state.h"
#include "core/scroll_canvas.h"
#include "core/world.h"
#include "Picture.hpp"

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
	static const int Version = 2;   // 2: the Markers window (markers kept in EDITDATA)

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
	// Shared by every minimap object of the application and kept between frames: the world, what was discovered, the
	// marker rules and pictures. Stored with Runtime.WriteGlobal, freed when the application ends (EndApp, Windows.cpp).
	struct Session
	{
		std::string worldPath;          // UTF-8
		minimap::World world;           // maps, what they say, and the runtime state (discovered, doors, Tiled object markers)
		minimap::Markers markers;       // which Tiled objects show which marker, marker visibilities
		std::map<std::string, Picture> pictures;   // by lower-case marker name
		unsigned pictureVersion = 0;               // changes whenever a picture changes (the minimap is then drawn again)
		const Picture mapPin = MapPin();           // for markers without a picture of their own
		std::set<std::string> knownMarkers;        // set up from an object's Markers list already (lower case)
		std::set<int> reportedMapErrors, reportedPictureErrors;
		// The map discovered last and its section (LastDiscoveredMapName$, LastDiscoveredSectionName$); kept between frames
		std::string lastDiscoveredMap, lastDiscoveredSection;
		// The section entered last (lower case, blank = none): a frame that starts in the same section does not enter it again
		std::string enteredSection;
		unsigned replaced = 0;                     // changes when another world is loaded, or the exploration reset or loaded
		// Every minimap object alive: they all show the same world, so a change to it is passed on to each (see ForEachMinimap)
		std::vector<Extension*> minimaps;
	};
	Session* session = nullptr;
	minimap::World& world() { return session->world; }
	template <class F> void ForEachMinimap(F&& f) { for (Extension* e : session->minimaps) f(*e); }
	void WorldReplaced(bool loaded);              // another world was loaded (or failed to load): forget the old one
	void ReplaceExploration();                   // what was discovered was reset or loaded: tells every minimap
	void ExplorationReplaced();                  // no events for what is discovered now

	// This object's own settings (from its properties, changed by actions)
	minimap::Explorer explorer;     // reveal mode
	minimap::Style style;           // shape and colours
	minimap::View view;             // pan and zoom
	// View limits: zoom range (0 = no limit) and the area the view stays inside (0 nothing, 1 the world, 2 the explored area)
	float minZoom = 0, maxZoom = 0;
	// Hard limits, whatever the events ask: the view's sums stay far from overflow, the canvas (4 bytes a pixel) below 64 MB
	static constexpr double kMinZoom = 0.0001, kMaxZoom = 1000;
	static constexpr int kMaxMinimapSize = 4096;
	int keepInside = 1;
	minimap::Renderer renderer;     // cached map shapes -> rectangles
	// The Tiled layer and property names from the properties, changed by actions; used when this object loads a world
	minimap::PropertyNames tiledNames;
	bool compressBackground = true;      // Tiled background in 256 colours (World::compressPictures), also used when loading a world

	// Current map: positions of this frame are inside it. -1 = whole world (world positions), -2 = none yet.
	int currentMap = -2;
	bool currentMapByAction = false;   // set by 'Set current map'; else it is the map with the frame's name
	std::string currentMapName;     // kept so the index can be found again after loading a world; blank = the whole world

	// The player and the Fusion objects that show markers, found again each frame by their fixed value
	int playerFixed = 0;            // 0 = none
	std::string playerMarker;       // as given, blank = no marker
	bool hasPlayerPos = false;
	double playerX = 0, playerY = 0;   // world pixels
	bool followPlayer = false;
	struct ObjectMarker { int fixed; std::string marker; double x, y; };
	std::vector<ObjectMarker> objectMarkers;

	// "On map/section entered" fire each time the player comes into a map or section (leaving every map counts as leaving);
	// "On map/section discovered" once, until the exploration is reset. All of them from Handle().
	int enteredMap = -1;                         // the map the player is in, -1 = none (yet)
	std::string enteredSection;                  // lower case, blank = none
	std::vector<char> knownDiscovered;           // a map each: it was discovered before this frame
	void FireExplorationEvents();
	bool IsSectionKnown(const std::string& section);   // a map of `knownDiscovered` has it
	void SyncDiscovered();                       // takes what is discovered now as known, without firing

	// Errors: Error$ gives the last one; "On error" fires once for each, from Handle()
	std::string lastError;
	std::vector<std::string> pendingErrors;
	void SetError(const std::string& utf8);
	void ReportMapProblems();                    // of maps read or drawn since the last frame
	void FireErrors();

	// ======================================
	// Drawing
	// ======================================
	int viewW = 200, viewH = 150;   // minimap size (the object's size)
	std::uint32_t background = 0;   // 0xRRGGBB
	int backgroundOpacity = 0;
	// The minimap's pixels, kept between frames: Display() only paints the areas that changed (see minimap::ScrollCanvas)
	minimap::ScrollCanvas canvas;
	std::unique_ptr<DarkEdif::Surface> canvasSurf;    // its software surface (Windows.cpp), put on the frame in one blit
	bool canvasSurfBehind = true;                   // canvasSurf must be copied from the canvas in full
	std::vector<minimap::DrawRect> rects;           // the minimap's rectangles, for the canvas's view (kept while it is still)
	std::vector<minimap::MarkerToDraw> markersToDraw;   // as drawn by the last Display(), bottom first
	std::vector<minimap::PixelBox> markerBoxes;     // where they are in the canvas, as drawn
	unsigned markerPictures = ~0u;                  // Session::pictureVersion when they were drawn
	long long handleCalls = 0;
	long long lastDisplayHandle = -1;               // handleCalls at the last Display(): markers are only "drawn" if it was recent
	// The marker the last true 'Object overlaps marker on minimap' found (the top one of the first object it found);
	// the Overlapped marker expressions read it only in the frame it was found in (overlapHandle == handleCalls)
	minimap::MarkerToDraw overlapped;
	long long overlapHandle = -1;
	const minimap::MarkerToDraw* Overlapped() const { return overlapHandle == handleCalls ? &overlapped : nullptr; }
	int OverlappedMap();                            // the map the overlapped marker is in, -1 if none
	long long redraws = 0;                          // frames in which the canvas was painted (the tests check it is not every frame)
	// What the whole picture depends on, besides the view and the world: a change paints all of it again
	struct Look {
		minimap::Style style;
		std::uint32_t background = 0;
		int backgroundOpacity = -1;
		bool operator==(const Look& o) const { return style == o.style && background == o.background && backgroundOpacity == o.backgroundOpacity; }
	} drawnLook;
	void DrawMarker(const minimap::MarkerToDraw& marker);
	const Picture& PictureOf(const minimap::MarkerToDraw& marker);
	// Where a marker's picture is drawn, in minimap pixels, cut to the minimap. False if none of it is inside.
	bool MarkerBox(const minimap::MarkerToDraw& marker, int& x0, int& y0, int& x1, int& y1);
	bool MarkersShown();                         // markersToDraw is what the minimap shows now (drawn in the last frame)
	const minimap::MarkerToDraw* MarkerAt(int frameX, int frameY, bool tiledObjectsOnly);   // the top one drawn there

	// ======================================
	// Platform: Windows.cpp (Fusion's Windows runtime), tests/mock/Platform.cpp (the tests)
	// ======================================
	// Reads a whole file, also one that is embedded in the built game (Fusion's Binary Data). Static: a world keeps this
	// function to read its maps later, when the object that loaded it may be gone.
	static bool ReadFile(const std::string& utf8Path, std::string& out);
	std::string FrameName();
	void GetWindowPosition(int& wx, int& wy);    // top-left of the window in the frame
	void GetWindowSize(int& w, int& h);
	// Puts the canvas on the frame; `changed`: the areas of the canvas that changed since the last time
	void Present(DarkEdif::Surface& frame, int left, int top, const std::vector<minimap::PixelBox>& changed);
	bool CopyCanvas(const minimap::PixelBox& area);   // an area of the canvas into canvasSurf
	// An image of Fusion's image bank as a picture: its pixels and hot spot. False if it cannot be read.
	bool ReadBankImage(std::uint16_t imageId, Picture& pic);

	void ClampView();                            // applies the view limits
	minimap::WorldRect VisibleArea();            // the Fusion window, in world pixels
	void UpdateObjects();                        // player and object marker positions
	void Explore();                              // discovers what the player sees
	void LoadExplorationText(const std::string& utf8);
	void AttachWorld(bool fit);                  // after a world was loaded or found: current map, view
	void SetCurrentMapIndex(int index);
	bool MapOrigin(double& x, double& y);        // world position of the current map's corner; false if there is no current map
	bool ToWorld(double x, double y, double& wx, double& wy);   // game position -> world
	int MapParam(const TCHAR* name, const char* what);         // map index (blank = the current map), or -1 (and an error)
	int FindMap(const TCHAR* name);                           // the same without an error, for conditions and expressions
	std::string SectionParam(const TCHAR* section);          // a section name; blank = the current map's section
	bool CheckObject(int map, int id, const char* what);       // the map has that Tiled object (else an error)
	std::string SectionOf(int map);              // reads the map if needed; blank if it has none or cannot be read
	void AssignTiledName(std::string minimap::PropertyNames::* name, const TCHAR* value);
	void SetObjectSolid(int id, const TCHAR* map, bool solid, const char* what);
	void ReadMarkerProperties(const EDITDATA* edPtr);   // the Markers window (EDITDATA::markers)
	bool SetPicture(const std::string& marker, std::uint16_t imageId, int hotX, int hotY);   // hotX < 0: the image's own hot spot
	int MinimapLeft();                           // frame position of the minimap's top-left corner
	int MinimapTop();
	const TCHAR* Text(const std::string& utf8);  // copies a string for an expression result

	// ======================================
	// Actions
	// ======================================
	// World
	void LoadWorldFile(const TCHAR* path);
	void SetCurrentMap(const TCHAR* name);
	// Markers
	void MakeMarkerInvisible(const TCHAR* name);
	void MakeMarkerReappear(const TCHAR* name);
	void AddMarkerOnTiledObjects(const TCHAR* matchBy, const TCHAR* value, const TCHAR* marker);
	void ChangeTiledObjectMarker(int id, const TCHAR* marker, const TCHAR* map);
	void AddMarkerOnFusionObject(const TCHAR* marker, RunObject* object);
	void RemoveMarkerFromFusionObject(RunObject* object);
	// Exploration
	void SetPlayerObject(RunObject* object, const TCHAR* marker);
	void RevealMap(const TCHAR* map);
	void RevealSection(const TCHAR* section);
	void RevealWholeWorld();
	void ResetExploration();
	void SetRevealMode(const TCHAR* mode);
	// Style
	void SetMinimapDetail(const TCHAR* detail);
	void ShowTiledLayersAsRoomBackground(const TCHAR* layers);
	void ShowFillColourOnly();
	void SetColoursEverywhere(int fill, int outline);
	void SetSectionColours(const TCHAR* section, int fill, int outline);
	void SetMapColours(const TCHAR* map, int fill, int outline);
	void SetOpacity(int fill, int outline);
	void SetOutlineWidth(int width);
	void SetUnexploredOpacity(int opacity);
	void SetMinimapBackground(int color, int opacity);
	// Collisions
	void TurnOnTiledObjectCollision(int id, const TCHAR* map);
	void TurnOffTiledObjectCollision(int id, const TCHAR* map);
	// Assign Tiled properties
	void AssignTiledCollisionLayers(const TCHAR* names);
	void AssignTiledCollisionObjectProperty(const TCHAR* name);
	void AssignSectionProperty(const TCHAR* name);
	void AssignFillColourProperty(const TCHAR* name);
	void AssignOutlineColourProperty(const TCHAR* name);
	// View
	void SetZoom(float zoom);
	void ZoomBy(float factor);
	void PanBy(int dx, int dy);
	void CentreViewOn(int x, int y);
	void KeepViewCentredOnPlayer();
	void StopCentringViewOnPlayer();
	void FitWholeWorldInView();
	void SetViewLimits(float minimum, float maximum, const TCHAR* keepInside);
	void SetMinimapSize(int w, int h);
	// Save and load
	void SaveExploration(const TCHAR* path);
	void LoadExploration(const TCHAR* path);
	void LoadExplorationFromText(const TCHAR* text);

	// ======================================
	// Conditions
	// ======================================
	// Markers
	bool ObjectOverlapsMarker(int oiList, const TCHAR* marker);   // conditions get the object as an OI list index
	// Exploration
	bool OnSectionDiscovered();
	bool OnMapDiscovered();
	bool OnSectionEntered();
	bool OnMapEntered();
	bool IsSectionDiscovered(const TCHAR* section);
	bool IsMapDiscovered(const TCHAR* map);
	bool AreAllMapsInWorldDiscovered();
	bool AreAllMapsInSectionDiscovered(const TCHAR* section);
	bool IsPositionDiscovered(int x, int y);
	// Debug minimap
	bool OnError();

	// ======================================
	// Expressions
	// ======================================
	// World
	const TCHAR* CurrentWorld();
	const TCHAR* CurrentSection();
	const TCHAR* CurrentMap();
	const TCHAR* SectionNameAtMinimapPos(int x, int y);
	const TCHAR* MapNameAtMinimapPos(int x, int y);
	int MapXPosFromMinimapXPos(int x);
	int MapYPosFromMinimapYPos(int y);
	int MinimapXPosFromMapXPos(int x);
	int MinimapYPosFromMapYPos(int y);
	// Markers
	const TCHAR* OverlappedMarkerName();
	int OverlappedMarkerTiledObjectID();
	const TCHAR* OverlappedMarkerSectionName();
	const TCHAR* OverlappedMarkerMapName();
	int OverlappedMarkerXPosInItsMap();
	int OverlappedMarkerYPosInItsMap();
	const TCHAR* MarkerNameAtMinimapPos(int x, int y);
	// Tiled objects
	int TiledObjectIDAtMinimapPos(int x, int y);
	int TiledObjectIDAtMapPos(int x, int y);
	int TiledObjectXPosInItsMap(int id, const TCHAR* map);
	int TiledObjectYPosInItsMap(int id, const TCHAR* map);
	const TCHAR* MarkerNameOfTiledObject(int id, const TCHAR* map);
	// Exploration
	float TotalExploredPercent();
	float SectionExploredPercent(const TCHAR* section);
	float MapExploredPercent(const TCHAR* map);
	const TCHAR* LastDiscoveredSectionName();
	const TCHAR* LastDiscoveredMapName();
	// View
	float CurrentZoom();
	int CurrentViewCentreXPos();
	int CurrentViewCentreYPos();
	// Save
	const TCHAR* ExplorationAsText();
	// Debug minimap
	const TCHAR* LastError();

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

#if EditorBuild
// Draws the object in the frame editor (Windows.cpp); ci/assemble.ps1 makes the template's EditorDisplay call it
void DrawEditorArea(DarkEdif::Surface& frame, const DarkEdif::Surface& icon, const DarkEdif::Rect& area);
#endif
