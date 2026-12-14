#pragma once
// DarkEdif's template Common.hpp, with the marker list added to EDITDATA (copied over the template by ci/assemble.ps1).

// Do not move XXXEXT after #include of DarkEdif.h!
// #define TGFEXT	// TGF2, Fusion 2.x Std, Fusion 2.x Dev
#define MMFEXT		// Fusion 2.x, Fusion 2.x Dev
// #define PROEXT	// Fusion 2.x Dev only

#include "DarkEdif.hpp"
#include <cstddef>
#include "MarkerSlots.hpp"

#pragma pack (push, 1)
// Binary block used in Fusion editor and saved in the MFA/CCN/EXE files
struct EDITDATA final
{
	NO_DEFAULT_CTORS_OR_DTORS(EDITDATA);
	// Header - required, must be first variable in EDITDATA
	extHeader eHeader;

#if DARKEDIF_DISPLAY_TYPE > DARKEDIF_DISPLAY_ANIMATIONS
	// Object size in Fusion editor
	DarkEdif::Size objSize;
#endif
#if TEXT_OEFLAG_EXTENSION
	// Font set in font tab, only for font property tab extensions
	DarkEdif::EditDataFont font;
#endif

	// The Markers window's list (MarkersDialog.cpp); its pictures are reported to Fusion by EnumElts (see Extension.cpp)
	MarkerSlots markers;

	// Keep Properties variable last; its size varies.
	DarkEdif::Properties Props;

	// Called by DarkEdif when an object of an older extension version is upgraded: copies the size, and the markers when the
	// old object already had this layout (older versions had no marker list here).
	static bool MigrateMiddle(mv* mV, const EDITDATA* const oldEdPtr, EDITDATA* const newEdPtr)
	{
		(void)mV;
		const std::size_t oldOffset = oldEdPtr->eHeader.extPrivateData;
#if DARKEDIF_DISPLAY_TYPE > DARKEDIF_DISPLAY_ANIMATIONS
		if (oldOffset >= sizeof(extHeader) + sizeof(DarkEdif::Size))
			newEdPtr->objSize = oldEdPtr->objSize;
		else
			newEdPtr->objSize = DarkEdif::Size { 200, 150 };
#endif
		newEdPtr->markers.Reset();
		if (oldOffset == offsetof(EDITDATA, Props) && oldEdPtr->markers.IsValid())
			std::memcpy(&newEdPtr->markers, &oldEdPtr->markers, sizeof(MarkerSlots));
		return true;
	}
};
#pragma pack (pop)

#include "Extension.hpp"
