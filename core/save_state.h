// Saving and loading the exploration, as one line of text (also what 'Save exploration' writes to a file).
//
// Format: "TMM3" followed by items separated by ';', fields separated by ','. Text is escaped (%25 %2C %3B).
//   R,<map name>,<cols>x<rows>,<flags>,<tiles>   flags: 1 = entered, 2 = revealed by an action
//                                               tiles: 2 bits a tile (4 a byte, first tile in the low bits), zlib, base64
//                                               (a fully discovered 1000 x 1000 tile map is about 1 KB)
//   S,<map name>,<Tiled object ID>,<1 or 0>      a Tiled object switched solid or open by the game
//   O,<map name>,<Tiled object ID>,<marker>      the marker the game gave a Tiled object (blank = none)
//   T,<0 = class, 1 = name>,<value>,<marker>     'Add marker on Tiled objects by class or name'
//   V,<marker>,<visibility>                      a marker's visibility (Markers window, or 'Set marker visibility')
//   H,<marker>,1                                 'Make marker invisible'
// Maps are found by name and objects by Tiled object ID, so the text still loads after maps are added or reordered.
// A map whose size changed loses its tiles (its flags are kept). Tiles of maps not read yet are kept aside and applied
// when the map is read, so loading reads no map files. "TMM2" text (run-length tiles, from older versions) still loads.
#pragma once
#include <string>

#include "markers.h"
#include "world.h"

namespace minimap {

std::string saveState(World& world, const Markers& markers);
// Replaces the exploration (discovered tiles), the solid objects switched on or off and the markers the game gave Tiled objects. Marker rules and visibilities in
// the text are added to the current ones. False (and nothing changed) if the text is not a saved state.
// `warning` lists maps that are no longer in the world or changed size.
bool loadState(World& world, Markers& markers, const std::string& text, std::string& warning);

}  // namespace minimap
