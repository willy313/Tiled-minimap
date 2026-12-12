// Saving and loading what the player discovered, as one line of text.
//
// Format: "TMM1" followed by items separated by ';', fields separated by ','. Names are escaped (%25 %2C %3B).
//   R,<room name>,<cols>x<rows>,<flags>,<tiles>   flags: 1 = entered, 2 = revealed by an action
//                                                tiles: run-length bytes (state | (run length - 1) << 2), base64
//   B,<room name>,<Tiled object ID>,<1 = open>    a blocker that is open
// Rooms are found by name and blockers by Tiled object ID, so the string still loads after rooms are added or reordered.
// A room whose map changed size loses its tiles (its flags are kept).
#pragma once
#include <string>

#include "world.h"

namespace minimap {

std::string saveState(World& world);
// Replaces the current state. False (and the state left unchanged) if the text is not a saved state.
// `warning` lists rooms that are no longer in the world or changed size.
bool loadState(World& world, const std::string& text, std::string& warning);

}  // namespace minimap
