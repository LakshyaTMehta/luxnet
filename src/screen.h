// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include "irrlichttypes.h"
#include <bitset>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

/*
	Dynamic screens: framebuffers that the server updates at runtime and that
	the client shows through "[display:<id>:<w>x<h>" textures. While a player
	has a screen focused, the client forwards raw keyboard input for it.
*/

// First network protocol version that supports screens
constexpr u16 SCREEN_MIN_PROTOCOL_VERSION = 55;

constexpr u16 SCREEN_MAX_DIMENSION = 4096;
constexpr u16 SCREEN_MAX_PALETTE = 256;
constexpr u16 SCREEN_MAX_INPUT_EVENTS = 1024;
constexpr size_t SCREEN_MAX_INPUT_TEXT = 1024;

enum ScreenPixelFormat : u8
{
	SCREEN_PIXFMT_RGB8 = 0,
	SCREEN_PIXFMT_INDEXED8 = 1,
};

struct ScreenRect
{
	u16 x = 0;
	u16 y = 0;
	u16 w = 0;
	u16 h = 0;
	// Row-major pixels, w * h * bytesPerPixel() bytes
	std::string pixels;
};

struct ScreenUpdate
{
	u16 id = 0;
	u16 width = 0;
	u16 height = 0;
	ScreenPixelFormat format = SCREEN_PIXFMT_RGB8;
	// ARGB colors, only used by SCREEN_PIXFMT_INDEXED8
	std::vector<u32> palette;
	std::vector<ScreenRect> rects;

	static u32 bytesPerPixel(ScreenPixelFormat format)
	{
		return format == SCREEN_PIXFMT_INDEXED8 ? 1 : 3;
	}

	/// @throws SerializationError if the update is malformed
	void validate() const;

	/// Writes the TOCLIENT_SCREEN_UPDATE body (compresses the pixel data)
	void serialize(std::ostream &os) const;

	/// Reads a TOCLIENT_SCREEN_UPDATE body and validates it
	/// @throws SerializationError if the data is malformed
	void deSerialize(std::istream &is);
};

enum ScreenInputType : u8
{
	SCREEN_INPUT_KEY = 0,
	SCREEN_INPUT_TEXT = 1,
	SCREEN_INPUT_CLOSED = 2,
	SCREEN_INPUT_POINTER = 3,
};

struct ScreenInputEvent
{
	ScreenInputType type = SCREEN_INPUT_KEY;
	// SCREEN_INPUT_KEY
	bool pressed = false;
	u16 scancode = 0; // USB HID usage ID (= SDL scancode)
	u32 character = 0; // Unicode code point, 0 if none
	// SCREEN_INPUT_TEXT
	std::string text;
	// SCREEN_INPUT_POINTER: position in screen pixels, button bits
	// (1 left, 2 middle, 4 right, 8 wheel up, 16 wheel down)
	u16 x = 0;
	u16 y = 0;
	u8 buttons = 0;

	void serialize(std::ostream &os) const;
	/// @throws SerializationError if the data is malformed
	void deSerialize(std::istream &is);
};

/*
 * Hands out screen ids (1..65535). Ids are reused round-robin, so a freed
 * id is not handed out again right away. Ids only live as long as the
 * server; mods map their own persistent numbers onto them.
 */
class ScreenIdAllocator
{
public:
	/* Returns a free id, or nothing if all ids are taken */
	std::optional<u16> allocate();
	/* Returns false if the id was not allocated */
	bool release(u16 id);
	bool exists(u16 id) const { return id != 0 && m_used.test(id); }

private:
	std::bitset<65536> m_used;
	u16 m_next = 1;
};
