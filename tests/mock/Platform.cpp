// The tests' version of extension/Windows.cpp: the mock's image bank and frame (see DarkEdif.hpp).
#include "Common.hpp"
#include <algorithm>
#include <fstream>

using minimap::PixelBox;

bool Extension::ReadFile(const std::string& path, std::string& out)
{
	std::ifstream f(path, std::ios::binary | std::ios::ate);
	if (!f)
		return false;
	const std::streamoff size = f.tellg();
	if (size < 0)
		return false;
	out.resize((std::size_t)size);
	f.seekg(0);
	return size == 0 || (bool)f.read(&out[0], size);
}

std::string Extension::FrameName() { return rhPtr->get_App()->get_Frame()->get_name(); }

void Extension::GetWindowPosition(int& wx, int& wy)
{
	wx = rhPtr->get_WindowX();
	wy = rhPtr->get_WindowY();
}

void Extension::GetWindowSize(int& w, int& h)
{
	w = rhPtr->rh3.rh3WindowSx;
	h = rhPtr->rh3.rh3WindowSy;
}

// The mock's image bank: pixels as DarkEdif ColorRGB (0xFFBBGGRR); 0 and magenta are transparent. Hot spot in the middle.
bool Extension::ReadBankImage(std::uint16_t imageId, Picture& pic)
{
	const auto surf = DarkEdif::Surface::CreateFromImageBankID(rhPtr, imageId, true, false);
	if (!surf)
		return false;
	pic.w = (int)surf->GetWidth();
	pic.h = (int)surf->GetHeight();
	for (std::uint32_t c : surf->px)
	{
		const std::uint32_t rgb = ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
		pic.px.push_back(c == 0 || rgb == 0xFF00FF ? rgb : 0xFF000000u | rgb);
	}
	pic.hotX = pic.w / 2;
	pic.hotY = pic.h / 2;
	return pic.ok();
}

// The mock's frame: the canvas mixed by alpha straight into its pixels (DarkEdif ColorRGB, 0xFFBBGGRR)
void Extension::Present(DarkEdif::Surface& frame, int left, int top, const std::vector<PixelBox>&)
{
	const int x0 = std::max(left, 0), y0 = std::max(top, 0);
	const int x1 = std::min(left + viewW, (int)frame.GetWidth()), y1 = std::min(top + viewH, (int)frame.GetHeight());
	for (int y = y0; y < y1; ++y)
		for (int x = x0; x < x1; ++x)
		{
			const std::uint32_t c = canvas.pixels[(std::size_t)(y - top) * viewW + x - left];
			if ((c >> 24) == 0)
				continue;
			std::uint32_t& t = frame.px[(std::size_t)y * frame.w + x];
			const std::uint32_t under = ((t & 0xFF) << 16) | (t & 0xFF00) | ((t >> 16) & 0xFF);
			const std::uint32_t mixed = minimap::over(0xFF000000u | under, c);
			t = DarkEdif::ColorRGB((mixed >> 16) & 255, (mixed >> 8) & 255, mixed & 255);
		}
}
