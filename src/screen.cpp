// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "screen.h"
#include "exceptions.h"
#include "serialization.h"
#include "util/serialize.h"
#include <sstream>

void ScreenUpdate::validate() const
{
	if (width == 0 || height == 0 ||
			width > SCREEN_MAX_DIMENSION || height > SCREEN_MAX_DIMENSION)
		throw SerializationError("ScreenUpdate: invalid dimensions");

	if (format != SCREEN_PIXFMT_RGB8 && format != SCREEN_PIXFMT_INDEXED8)
		throw SerializationError("ScreenUpdate: unknown pixel format");

	if (format == SCREEN_PIXFMT_INDEXED8 &&
			(palette.empty() || palette.size() > SCREEN_MAX_PALETTE))
		throw SerializationError("ScreenUpdate: invalid palette size");

	if (rects.size() > U16_MAX)
		throw SerializationError("ScreenUpdate: too many rects");

	const u32 bpp = bytesPerPixel(format);
	for (const ScreenRect &r : rects) {
		if (r.w == 0 || r.h == 0 ||
				(u32)r.x + r.w > width || (u32)r.y + r.h > height)
			throw SerializationError("ScreenUpdate: rect out of bounds");
		if (r.pixels.size() != (size_t)r.w * r.h * bpp)
			throw SerializationError("ScreenUpdate: rect has wrong data size");
	}
}

void ScreenUpdate::serialize(std::ostream &os) const
{
	validate();

	writeU16(os, id);
	writeU16(os, width);
	writeU16(os, height);
	writeU8(os, format);
	if (format == SCREEN_PIXFMT_INDEXED8) {
		writeU16(os, palette.size());
		for (u32 color : palette)
			writeU32(os, color);
	}

	std::ostringstream raw(std::ios::binary);
	writeU16(raw, rects.size());
	for (const ScreenRect &r : rects) {
		writeU16(raw, r.x);
		writeU16(raw, r.y);
		writeU16(raw, r.w);
		writeU16(raw, r.h);
		raw << r.pixels;
	}

	std::ostringstream compressed(std::ios::binary);
	// Level 1: screens are sent many times a second and compress well anyway
	compressZstd(raw.str(), compressed, 1);
	os << serializeString32(compressed.str());
}

void ScreenUpdate::deSerialize(std::istream &is)
{
	id = readU16(is);
	width = readU16(is);
	height = readU16(is);
	format = static_cast<ScreenPixelFormat>(readU8(is));

	palette.clear();
	if (format == SCREEN_PIXFMT_INDEXED8) {
		u16 count = readU16(is);
		if (count == 0 || count > SCREEN_MAX_PALETTE)
			throw SerializationError("ScreenUpdate: invalid palette size");
		palette.reserve(count);
		for (u16 i = 0; i < count; i++)
			palette.push_back(readU32(is));
	} else if (format != SCREEN_PIXFMT_RGB8) {
		throw SerializationError("ScreenUpdate: unknown pixel format");
	}

	std::stringstream raw(std::ios::binary | std::ios::in | std::ios::out);
	{
		std::istringstream compressed(deSerializeString32(is), std::ios::binary);
		decompressZstd(compressed, raw);
	}

	const u32 bpp = bytesPerPixel(format);
	u16 count = readU16(raw);
	rects.clear();
	rects.reserve(count);
	for (u16 i = 0; i < count; i++) {
		ScreenRect r;
		r.x = readU16(raw);
		r.y = readU16(raw);
		r.w = readU16(raw);
		r.h = readU16(raw);
		size_t size = (size_t)r.w * r.h * bpp;
		if (size > (size_t)SCREEN_MAX_DIMENSION * SCREEN_MAX_DIMENSION * 3)
			throw SerializationError("ScreenUpdate: rect too large");
		r.pixels.resize(size);
		raw.read(r.pixels.data(), size);
		if (raw.gcount() != (std::streamsize)size)
			throw SerializationError("ScreenUpdate: truncated rect data");
		rects.push_back(std::move(r));
	}

	validate();
}

void ScreenInputEvent::serialize(std::ostream &os) const
{
	writeU8(os, type);
	switch (type) {
	case SCREEN_INPUT_KEY:
		writeU8(os, pressed);
		writeU16(os, scancode);
		writeU32(os, character);
		break;
	case SCREEN_INPUT_TEXT:
		os << serializeString16(text.substr(0, SCREEN_MAX_INPUT_TEXT));
		break;
	case SCREEN_INPUT_POINTER:
		writeU16(os, x);
		writeU16(os, y);
		writeU8(os, buttons);
		break;
	case SCREEN_INPUT_CLOSED:
		break;
	}
}

void ScreenInputEvent::deSerialize(std::istream &is)
{
	type = static_cast<ScreenInputType>(readU8(is));
	switch (type) {
	case SCREEN_INPUT_KEY:
		pressed = readU8(is) != 0;
		scancode = readU16(is);
		character = readU32(is);
		break;
	case SCREEN_INPUT_TEXT:
		text = deSerializeString16(is);
		if (text.size() > SCREEN_MAX_INPUT_TEXT)
			throw SerializationError("ScreenInputEvent: text too long");
		break;
	case SCREEN_INPUT_POINTER:
		x = readU16(is);
		y = readU16(is);
		buttons = readU8(is);
		break;
	case SCREEN_INPUT_CLOSED:
		break;
	default:
		throw SerializationError("ScreenInputEvent: unknown type");
	}
}

std::optional<u16> ScreenIdAllocator::allocate()
{
	for (u32 i = 0; i < U16_MAX; i++) {
		u16 id = 1 + (m_next - 1 + i) % U16_MAX;

		if (m_used.test(id))
			continue;
		m_used.set(id);
		m_next = id % U16_MAX + 1;
		return id;
	}
	return std::nullopt;
}

bool ScreenIdAllocator::release(u16 id)
{
	if (!exists(id))
		return false;
	m_used.reset(id);
	return true;
}
