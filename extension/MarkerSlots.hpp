// The object's marker list, stored in its EDITDATA (saved in the MFA and the built game) and edited in the Markers window
// (MarkersDialog.cpp). Plain data and portable helpers, so the tests can use them on Linux.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

#pragma pack (push, 1)
struct MarkerSlot
{
	char name[48];          // UTF-8, null-terminated; blank = unused
	char tiledValue[64];    // Tiled class or object name to match, UTF-8
	std::uint16_t imageId;  // Fusion image bank ID; 0 = the map pin
	std::uint8_t visibility;   // minimap::MarkerVisibility
	std::uint8_t showBy;    // 0 = no Tiled objects, 1 = by class, 2 = by name
	std::uint8_t reserved[4];
};

struct MarkerSlots
{
	static constexpr std::uint32_t Magic = 0x314B4D54;   // "TMK1"
	static constexpr int Max = 64;
	enum ShowBy : std::uint8_t { ShowNone = 0, ShowByClass = 1, ShowByName = 2 };

	std::uint32_t magic;
	std::uint16_t count;
	std::uint16_t reserved;
	MarkerSlot slots[Max];

	void Reset() { std::memset(this, 0, sizeof(*this)); magic = Magic; }
	bool IsValid() const { return magic == Magic && count <= Max; }
	int Count() const { return IsValid() ? count : 0; }

	// UTF-8 text into a fixed field, cut at a character boundary
	template <std::size_t N>
	static void SetText(char (&field)[N], const std::string& text)
	{
		std::size_t n = text.size() < N - 1 ? text.size() : N - 1;
		while (n > 0 && n < text.size() && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80)
			--n;   // do not split a multi-byte character
		std::memset(field, 0, N);
		std::memcpy(field, text.data(), n);
	}
	template <std::size_t N>
	static std::string GetText(const char (&field)[N]) { return std::string(field, strnlen(field, N)); }

	static std::string Lower(std::string s)
	{
		for (char& c : s)
			if (c >= 'A' && c <= 'Z')
				c = static_cast<char>(c - 'A' + 'a');
		return s;
	}
	// Index of the first marker with that name (letter case ignored), or -1
	int Find(const std::string& name, int except = -1) const
	{
		const std::string key = Lower(name);
		for (int i = 0; i < Count(); ++i)
			if (i != except && Lower(GetText(slots[i].name)) == key)
				return i;
		return -1;
	}
	// "marker", "marker 2", ...: a name no marker has
	std::string UniqueName(const std::string& base) const
	{
		if (Find(base) < 0)
			return base;
		for (int n = 2;; ++n)
		{
			const std::string name = base + " " + std::to_string(n);
			if (Find(name) < 0)
				return name;
		}
	}

	// List edits. Each returns the index of the marker to select, or -1 if nothing changed.
	int Add(const std::string& baseName, std::uint16_t imageId)
	{
		if (!IsValid() || count >= Max)
			return -1;
		MarkerSlot& s = slots[count];
		std::memset(&s, 0, sizeof(s));
		SetText(s.name, UniqueName(baseName));
		s.imageId = imageId;
		s.visibility = 2;   // when its position is discovered
		return count++;
	}
	int Duplicate(int i)
	{
		if (!IsValid() || i < 0 || i >= count || count >= Max)
			return -1;
		const MarkerSlot copy = slots[i];
		std::memmove(&slots[i + 2], &slots[i + 1], sizeof(MarkerSlot) * (count - i - 1));
		slots[i + 1] = copy;
		++count;
		SetText(slots[i + 1].name, UniqueName(GetText(copy.name) + " copy"));
		return i + 1;
	}
	int Remove(int i)
	{
		if (!IsValid() || i < 0 || i >= count)
			return -1;
		std::memmove(&slots[i], &slots[i + 1], sizeof(MarkerSlot) * (count - i - 1));
		--count;
		std::memset(&slots[count], 0, sizeof(MarkerSlot));
		return count == 0 ? -1 : (i < count ? i : count - 1);
	}
	int Move(int i, int by)
	{
		const int j = i + by;
		if (!IsValid() || i < 0 || i >= count || j < 0 || j >= count)
			return -1;
		const MarkerSlot t = slots[i];
		slots[i] = slots[j];
		slots[j] = t;
		return j;
	}

	// The first problem that stops the list from being saved: a blank or repeated name. Empty if none; `index` gets the marker.
	std::string Problem(int& index) const
	{
		for (int i = 0; i < Count(); ++i)
		{
			const std::string name = GetText(slots[i].name);
			index = i;
			if (name.find_first_not_of(' ') == std::string::npos)
				return "Marker " + std::to_string(i + 1) + " has no name. Give it the name you will use in events.";
			if (Find(name) != i)
				return "Two markers are called \"" + name + "\". Give each marker its own name.";
		}
		index = -1;
		return std::string();
	}
};
#pragma pack (pop)

// The map pin: the picture of new markers and of markers without a picture. 0xRRGGBB; 0xFF00FF = transparent.
namespace MapPin
{
	constexpr int Size = 16, HotX = 8, HotY = 15;   // hot spot on the tip
	inline std::uint32_t Pixel(int x, int y)
	{
		static const char* const rows[Size] = {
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
		const char c = rows[y][x];
		return c == 'a' ? 0xAE2929 : c == 'b' ? 0xCB3B3B : c == 'c' ? 0x881919 : 0xFF00FF;
	}
	constexpr std::uint32_t Transparent = 0xFF00FF;
}
