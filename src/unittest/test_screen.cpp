// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "test.h"

#include <sstream>

#include "exceptions.h"
#include "screen.h"

class TestScreen : public TestBase {
public:
	TestScreen() { TestManager::registerTestModule(this); }
	const char *getName() { return "TestScreen"; }

	void runTests(IGameDef *gamedef);

	void testUpdateRoundTrip();
	void testUpdateValidation();
	void testInputRoundTrip();
	void testIdAllocator();
};

static TestScreen g_test_instance;

void TestScreen::runTests(IGameDef *gamedef)
{
	TEST(testUpdateRoundTrip);
	TEST(testUpdateValidation);
	TEST(testInputRoundTrip);
	TEST(testIdAllocator);
}

static ScreenUpdate make_update()
{
	ScreenUpdate u;
	u.id = 7;
	u.width = 16;
	u.height = 8;
	u.format = SCREEN_PIXFMT_INDEXED8;
	u.palette = {0xFF000000, 0xFFFFFFFF};

	ScreenRect r;
	r.x = 2;
	r.y = 3;
	r.w = 4;
	r.h = 2;
	r.pixels = std::string("\x00\x01\x00\x01\x01\x00\x01\x00", 8);
	u.rects.push_back(r);
	return u;
}

void TestScreen::testUpdateRoundTrip()
{
	ScreenUpdate in = make_update();
	std::stringstream ss(std::ios::binary | std::ios::in | std::ios::out);
	in.serialize(ss);

	ScreenUpdate out;
	out.deSerialize(ss);

	UASSERTEQ(u16, out.id, 7);
	UASSERTEQ(u16, out.width, 16);
	UASSERTEQ(u16, out.height, 8);
	UASSERT(out.format == SCREEN_PIXFMT_INDEXED8);
	UASSERT(out.palette == in.palette);
	UASSERTEQ(size_t, out.rects.size(), 1);
	UASSERTEQ(u16, out.rects[0].x, 2);
	UASSERTEQ(u16, out.rects[0].h, 2);
	UASSERT(out.rects[0].pixels == in.rects[0].pixels);
}

void TestScreen::testUpdateValidation()
{
	ScreenUpdate u = make_update();
	u.rects[0].x = 14; /* 14 + 4 > 16 */
	EXCEPTION_CHECK(SerializationError, u.validate());

	u = make_update();
	u.rects[0].pixels.pop_back();
	EXCEPTION_CHECK(SerializationError, u.validate());

	u = make_update();
	u.palette.clear();
	EXCEPTION_CHECK(SerializationError, u.validate());

	u = make_update();
	u.width = 0;
	EXCEPTION_CHECK(SerializationError, u.validate());

	u = make_update();
	u.format = SCREEN_PIXFMT_RGB8; /* data is 1 byte per pixel */
	EXCEPTION_CHECK(SerializationError, u.validate());
}

void TestScreen::testInputRoundTrip()
{
	std::stringstream ss(std::ios::binary | std::ios::in | std::ios::out);

	ScreenInputEvent key;
	key.type = SCREEN_INPUT_KEY;
	key.pressed = true;
	key.scancode = 4; /* HID 'a' */
	key.character = 'a';
	key.serialize(ss);

	ScreenInputEvent text;
	text.type = SCREEN_INPUT_TEXT;
	text.text = "héllo";
	text.serialize(ss);

	ScreenInputEvent out;
	out.deSerialize(ss);
	UASSERT(out.type == SCREEN_INPUT_KEY);
	UASSERT(out.pressed);
	UASSERTEQ(u16, out.scancode, 4);
	UASSERTEQ(u32, out.character, (u32)'a');

	out.deSerialize(ss);
	UASSERT(out.type == SCREEN_INPUT_TEXT);
	UASSERT(out.text == "héllo");

	ScreenInputEvent ptr;
	ptr.type = SCREEN_INPUT_POINTER;
	ptr.x = 640;
	ptr.y = 17;
	ptr.buttons = 5;
	std::stringstream ps(std::ios::binary | std::ios::in | std::ios::out);
	ptr.serialize(ps);
	out.deSerialize(ps);
	UASSERT(out.type == SCREEN_INPUT_POINTER);
	UASSERTEQ(u16, out.x, 640);
	UASSERTEQ(u16, out.y, 17);
	UASSERTEQ(u8, out.buttons, 5);

	std::istringstream bad(std::string("\x09", 1), std::ios::binary);
	EXCEPTION_CHECK(SerializationError, out.deSerialize(bad));
}

void TestScreen::testIdAllocator()
{
	ScreenIdAllocator ids;

	UASSERT(!ids.exists(0));
	UASSERT(!ids.exists(1));

	UASSERTEQ(u16, *ids.allocate(), 1);
	UASSERTEQ(u16, *ids.allocate(), 2);
	UASSERT(ids.exists(1));

	/* Freed ids are not handed out again right away */
	UASSERT(ids.release(1));
	UASSERT(!ids.release(1));
	UASSERT(!ids.exists(1));
	UASSERTEQ(u16, *ids.allocate(), 3);

	/* Fill everything, then the freed id comes back */
	/* 2 and 3 are taken, 1 and 4..65535 are free */
	u32 count = 0;
	while (ids.allocate())
		count++;
	UASSERTEQ(u32, count, U16_MAX - 2);
	UASSERT(ids.release(2));
	UASSERTEQ(u16, *ids.allocate(), 2);
	UASSERT(!ids.release(0));
}
