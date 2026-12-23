// Marker pictures as pixels, for the minimap (Extension.cpp) and the Markers window (MarkersDialog.cpp), and the map pin.
#pragma once
#include <cstdint>
#include <vector>

struct Picture
{
	int w = 0, h = 0, hotX = 0, hotY = 0;
	std::vector<std::uint32_t> px;   // w * h, 0xAARRGGBB with straight alpha
	bool ok() const { return w > 0 && h > 0 && px.size() == (std::size_t)w * h; }
};

// The map pin: the picture of new markers and of markers without a picture of their own
constexpr int MapPinSize = 16;
inline Picture MapPin()
{
	static const char* const rows[MapPinSize] = {
		".....aaaaaa.....",
		"....aabbbbaa....",
		"...aaaaaaaaaa...",
		"...aaaaaaaaaa...",
		"..aaaa....aaaa..",
		"..aaa......aaa..",
		"..aaa......aaa..",
		"..aaac....caaa..",
		"...aaac..caaa...",
		"...aaaaccaaaa...",
		"....aaaaaaaa....",
		".....aaaaaa.....",
		".....aaaaaa.....",
		"......aaaa......",
		"......aaaa......",
		".......aa.......",
	};
	Picture p;
	p.w = p.h = MapPinSize;
	p.hotX = 8;   // on the tip
	p.hotY = 15;
	for (const char* row : rows)
		for (const char* c = row; *c; ++c)
			p.px.push_back(*c == 'a' ? 0xFFAE2929 : *c == 'b' ? 0xFFCB3B3B : *c == 'c' ? 0xFF881919 : 0);
	return p;
}
