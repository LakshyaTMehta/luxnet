// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "guiScreenFocus.h"
#include "client/client.h"
#include "client/screenmanager.h"
#include "client/renderingengine.h"
#include "gettext.h"
#include "porting.h"
#include "settings.h"
#include "util/string.h"
#ifdef __ANDROID__
#include "porting_android.h"
#endif
#include <IGUIEnvironment.h>
#include <IGUIFont.h>
#include <IGUISkin.h>
#include <ITexture.h>
#include <IVideoDriver.h>

/* USB HID usage IDs of the modifier keys */
#define HID_LCTRL 224
#define HID_LALT  226
#define HID_RCTRL 228
#define HID_RALT  230
#define HID_LSHIFT 225
#define HID_RSHIFT 229

/* USB HID usage IDs of the extra keys */
#define HID_ESC   41
#define HID_TAB   43
#define HID_RIGHT 79
#define HID_LEFT  80
#define HID_DOWN  81
#define HID_UP    82

/* How long the "press Ctrl+Alt to release" hint stays visible */
#define HINT_DURATION_MS 3000

GUIScreenFocus::GUIScreenFocus(gui::IGUIEnvironment *env,
		gui::IGUIElement *parent, s32 id, IMenuManager *menumgr,
		Client *client, u16 screen_id) :
	GUIModalMenu(env, parent, id, menumgr, false),
	m_client(client),
	m_screen_id(screen_id),
	m_open_time(porting::getTimeMs())
{
	const std::string keys = g_settings->get("screen_release_keys");
	if (keys == "right_ctrl")
		m_release_mode = RELEASE_RIGHT_CTRL;
	else if (keys == "ctrl+alt+shift")
		m_release_mode = RELEASE_CTRL_ALT_SHIFT;

#ifdef __ANDROID__
	m_show_extra_keys = true;
#else
	m_show_extra_keys = g_settings->getBool("screen_extra_keys");
#endif
	m_extra_keys = {
		{L"Esc", HID_ESC, false},
		{L"Tab", HID_TAB, false},
		{L"Ctrl", HID_LCTRL, true},
		{L"Alt", HID_LALT, true},
		{L"←", HID_LEFT, false},
		{L"↑", HID_UP, false},
		{L"↓", HID_DOWN, false},
		{L"→", HID_RIGHT, false},
	};

	/* Text input follows the focused element: see acceptsIME() */
	Environment->setFocus(this);
#ifdef __ANDROID__
	porting::setSoftKeyboard(true);
#endif
}

void GUIScreenFocus::regenerateGui(v2u32 screensize)
{
	DesiredRect = core::rect<s32>(0, 0, screensize.X, screensize.Y);
	recalculateAbsolutePosition(false);
}

/* Gap kept around the screen, in pixels */
#define SCREEN_MARGIN 4

/* Largest rect with the screen's aspect ratio that fits the area, minus
 * a thin margin. Fractional scaling: whole-number steps left most of a
 * large window empty (an 800x600 screen stayed 1x on a 1080p window).
 * With top set it hugs the top edge, above where a soft keyboard opens. */
static core::rect<s32> fit_rect(core::dimension2du src, core::rect<s32> area,
		bool top)
{
	s32 avail_w = std::max<s32>(area.getWidth() - 2 * SCREEN_MARGIN, 1);
	s32 avail_h = std::max<s32>(area.getHeight() - 2 * SCREEN_MARGIN, 1);
	f32 scale = std::min((f32)avail_w / src.Width, (f32)avail_h / src.Height);

	s32 w = src.Width * scale;
	s32 h = src.Height * scale;
	s32 x = area.UpperLeftCorner.X + (area.getWidth() - w) / 2;
	s32 y = area.UpperLeftCorner.Y + (top ? SCREEN_MARGIN :
			(area.getHeight() - h) / 2);
	return core::rect<s32>(x, y, x + w, y + h);
}

/* Lays the extra keys out in a row left of the Release button */
void GUIScreenFocus::layoutExtraKeys(core::dimension2du window, s32 h)
{
	const s32 gap = SCREEN_MARGIN;
	const s32 n = m_extra_keys.size();
	s32 avail = m_release_rect.UpperLeftCorner.X - 2 * gap;
	s32 w = std::min<s32>(h * 3 / 2, avail / n - gap);
	w = std::max<s32>(w, 1);

	s32 x = SCREEN_MARGIN;
	for (ExtraKey &key : m_extra_keys) {
		key.rect = core::rect<s32>(x, SCREEN_MARGIN, x + w, SCREEN_MARGIN + h);
		x += w + gap;
	}
}

/* Release button in the top-right corner, big enough for a finger:
 * touch keyboards have no Ctrl+Alt */
static core::rect<s32> release_rect(core::dimension2du window, f32 density)
{
	s32 h = std::max<s32>(40, 44 * density);
	s32 w = h * 3;
	return core::rect<s32>(window.Width - w - SCREEN_MARGIN, SCREEN_MARGIN,
			window.Width - SCREEN_MARGIN, SCREEN_MARGIN + h);
}

void GUIScreenFocus::drawMenu()
{
	video::IVideoDriver *driver = Environment->getVideoDriver();
	const core::dimension2du window = driver->getScreenSize();

	driver->draw2DRectangle(video::SColor(255, 0, 0, 0),
			core::rect<s32>(0, 0, window.Width, window.Height));

	gui::IGUIFont *font = Environment->getSkin()->getFont();
	m_release_rect = release_rect(window, RenderingEngine::getDisplayDensity());

	/* With the extra keys the screen goes below them, at the top */
	core::rect<s32> area(0, 0, window.Width, window.Height);
	if (m_show_extra_keys) {
		layoutExtraKeys(window, m_release_rect.getHeight());
		area.UpperLeftCorner.Y = m_release_rect.LowerRightCorner.Y;
	}

	if (!m_texture)
		m_texture = m_client->getScreenManager()->getTexture(m_screen_id);

	if (m_texture) {
		const core::dimension2du size = m_texture->getOriginalSize();
		m_screen_size = size;
		m_screen_rect = fit_rect(size, area, m_show_extra_keys);
		driver->draw2DImage(m_texture, m_screen_rect,
				core::rect<s32>(0, 0, size.Width, size.Height));
	}

	driver->draw2DRectangle(video::SColor(150, 40, 46, 56), m_release_rect);
	std::wstring release = wstrgettext("Release");
	font->draw(release.c_str(), m_release_rect,
			video::SColor(255, 230, 235, 240), true, true);

	if (m_show_extra_keys) {
		for (const ExtraKey &key : m_extra_keys) {
			video::SColor bg = key.active ?
				video::SColor(220, 70, 110, 170) :
				video::SColor(150, 40, 46, 56);
			driver->draw2DRectangle(bg, key.rect);
			font->draw(key.label, key.rect,
					video::SColor(255, 230, 235, 240), true, true);
		}
	}

	if (porting::getTimeMs() - m_open_time < HINT_DURATION_MS) {
		std::wstring hint = m_release_mode == RELEASE_RIGHT_CTRL ?
			wstrgettext("Press Right Ctrl to release") :
			m_release_mode == RELEASE_CTRL_ALT_SHIFT ?
			wstrgettext("Press Ctrl+Alt+Shift to release") :
			wstrgettext("Press Ctrl+Alt to release");
		core::dimension2du dim = font->getDimension(hint.c_str());
		s32 x = ((s32)window.Width - (s32)dim.Width) / 2;
		core::rect<s32> box(x - 8, 8, x + dim.Width + 8, 16 + dim.Height);

		driver->draw2DRectangle(video::SColor(160, 0, 0, 0), box);
		font->draw(hint.c_str(), box, video::SColor(255, 255, 255, 255),
				true, true);
	}

	flushInput();
}

/* Whether a key belongs to the release combination */
bool GUIScreenFocus::isReleaseKey(u16 scancode) const
{
	switch (m_release_mode) {
	case RELEASE_RIGHT_CTRL:
		return scancode == HID_RCTRL;
	case RELEASE_CTRL_ALT_SHIFT:
		if (scancode == HID_LSHIFT || scancode == HID_RSHIFT)
			return true;
		/* fall through */
	default:
		return scancode == HID_LCTRL || scancode == HID_RCTRL ||
			scancode == HID_LALT || scancode == HID_RALT;
	}
}

bool GUIScreenFocus::releaseComboHeld() const
{
	bool ctrl = m_held.count(HID_LCTRL) || m_held.count(HID_RCTRL);
	bool alt = m_held.count(HID_LALT) || m_held.count(HID_RALT);
	bool shift = m_held.count(HID_LSHIFT) || m_held.count(HID_RSHIFT);

	switch (m_release_mode) {
	case RELEASE_RIGHT_CTRL:
		return m_held.count(HID_RCTRL) > 0;
	case RELEASE_CTRL_ALT_SHIFT:
		return ctrl && alt && shift;
	default:
		return ctrl && alt;
	}
}

/*
 * Releasing works like a VM host key: the combination releases when it is
 * let go without any other key pressed meanwhile. Ctrl+Alt+Del, Ctrl+Alt+F2
 * and friends therefore still reach the machine.
 */
void GUIScreenFocus::trackRelease(const SEvent::SKeyInput &key)
{
	u16 code = key.SystemKeyCode;

	if (key.PressedDown) {
		if (!isReleaseKey(code)) {
			/* Ctrl+Alt+<key>: a combination for the machine */
			if (m_combo_armed)
				m_combo_used = true;
		} else if (releaseComboHeld()) {
			m_combo_armed = true;
		}
		return;
	}

	if (m_combo_armed && isReleaseKey(code) && !m_combo_used) {
		close(true);
		return;
	}
	for (u16 held : m_held) {
		if (isReleaseKey(held))
			return;
	}
	m_combo_armed = false;
	m_combo_used = false;
}

/* Mouse position in screen pixels, or false if outside the screen */
bool GUIScreenFocus::screenPos(s32 x, s32 y, u16 &sx, u16 &sy) const
{
	if (!m_screen_rect.isPointInside({x, y}) || m_screen_size.Width == 0)
		return false;
	sx = (u32)(x - m_screen_rect.UpperLeftCorner.X) * m_screen_size.Width /
		std::max(m_screen_rect.getWidth(), 1);
	sy = (u32)(y - m_screen_rect.UpperLeftCorner.Y) * m_screen_size.Height /
		std::max(m_screen_rect.getHeight(), 1);
	return true;
}

void GUIScreenFocus::queuePointer(u16 x, u16 y, u8 buttons)
{
	ScreenInputEvent ev;
	ev.type = SCREEN_INPUT_POINTER;
	ev.x = x;
	ev.y = y;
	ev.buttons = buttons;
	m_events.push_back(ev);
}

/* Pressed buttons as RFB bits (left 1, middle 2, right 4) */
static u8 rfb_buttons(const SEvent::SMouseInput &mouse)
{
	return (mouse.isLeftPressed() ? 1 : 0) |
		(mouse.isMiddlePressed() ? 2 : 0) |
		(mouse.isRightPressed() ? 4 : 0);
}

/* Handles a tap on the extra keys row; false if it missed */
bool GUIScreenFocus::pressExtraKey(s32 x, s32 y)
{
	if (!m_show_extra_keys)
		return false;

	for (ExtraKey &key : m_extra_keys) {
		if (!key.rect.isPointInside({x, y}))
			continue;
		if (key.sticky) {
			/* Held down until the next key, or tapped again */
			key.active = !key.active;
			queueScancode(key.scancode, key.active);
		} else {
			queueScancode(key.scancode, true);
			queueScancode(key.scancode, false);
			releaseStickyKeys();
		}
		return true;
	}
	return false;
}

void GUIScreenFocus::releaseStickyKeys()
{
	for (ExtraKey &key : m_extra_keys) {
		if (key.sticky && key.active) {
			key.active = false;
			queueScancode(key.scancode, false);
		}
	}
}

/* Whether a point is on one of the buttons drawn over the screen */
static bool on_button(const core::rect<s32> &release,
		const std::vector<core::rect<s32>> &keys, s32 x, s32 y)
{
	if (release.isPointInside({x, y}))
		return true;
	for (const core::rect<s32> &r : keys) {
		if (r.isPointInside({x, y}))
			return true;
	}
	return false;
}

void GUIScreenFocus::handleMouse(const SEvent::SMouseInput &mouse)
{
	if (mouse.Event == EMIE_LMOUSE_LEFT_UP) {
		if (m_release_rect.isPointInside({mouse.X, mouse.Y})) {
			close(true);
			return;
		}
		if (pressExtraKey(mouse.X, mouse.Y))
			return;
	}
	std::vector<core::rect<s32>> keys;
	if (m_show_extra_keys) {
		for (const ExtraKey &key : m_extra_keys)
			keys.push_back(key.rect);
	}
	if (on_button(m_release_rect, keys, mouse.X, mouse.Y))
		return;

	u16 x, y;
	if (!screenPos(mouse.X, mouse.Y, x, y))
		return;
	u8 buttons = rfb_buttons(mouse);

	if (mouse.Event == EMIE_MOUSE_WHEEL) {
		/* A wheel step is a press and release of button 4 or 5 */
		u8 wheel = mouse.Wheel > 0 ? 8 : 16;
		queuePointer(x, y, buttons | wheel);
		queuePointer(x, y, buttons);
		return;
	}
	if (mouse.Event == EMIE_MOUSE_MOVED && buttons == m_last_buttons) {
		/* Moves are merged: only the last one per frame is sent */
		m_pending_move = true;
		m_move_x = x;
		m_move_y = y;
		return;
	}
	m_pending_move = false;
	m_last_buttons = buttons;
	queuePointer(x, y, buttons);
}

void GUIScreenFocus::queueScancode(u16 scancode, bool pressed)
{
	ScreenInputEvent ev;
	ev.type = SCREEN_INPUT_KEY;
	ev.pressed = pressed;
	ev.scancode = scancode;
	m_events.push_back(ev);

	if (pressed)
		m_held.insert(scancode);
	else
		m_held.erase(scancode);
}

void GUIScreenFocus::queueKey(const SEvent::SKeyInput &key)
{
	if (key.SystemKeyCode == 0 || key.SystemKeyCode > U16_MAX)
		return;

	queueScancode(key.SystemKeyCode, key.PressedDown);
	if (key.PressedDown && key.Char >= 0x20)
		m_events.back().character = key.Char;

	/* A key let go ends a sticky Ctrl or Alt from the extra keys */
	if (!key.PressedDown && !isReleaseKey(key.SystemKeyCode))
		releaseStickyKeys();
}

bool GUIScreenFocus::preprocessEvent(const SEvent &event)
{
	if (m_closed)
		return true;

	switch (event.EventType) {
	case EET_KEY_INPUT_EVENT:
		queueKey(event.KeyInput);
		trackRelease(event.KeyInput);
		return true;
	case EET_STRING_INPUT_EVENT: {
		if (!event.StringInput.Str)
			return true;
		ScreenInputEvent ev;
		ev.type = SCREEN_INPUT_TEXT;
		ev.text = wide_to_utf8(event.StringInput.Str->c_str());
		m_events.push_back(ev);
		releaseStickyKeys();
		return true;
	}
	case EET_MOUSE_INPUT_EVENT:
		/* To the screen, never to the game */
		handleMouse(event.MouseInput);
		return true;
	case EET_TOUCH_INPUT_EVENT: {
		if (event.TouchInput.Event != ETIE_LEFT_UP)
			return true;
		s32 x = event.TouchInput.X;
		s32 y = event.TouchInput.Y;
		if (m_release_rect.isPointInside({x, y})) {
			close(true);
		} else if (!pressExtraKey(x, y)) {
#ifdef __ANDROID__
			/* Back again, if it was put away (e.g. with the back key) */
			porting::setSoftKeyboard(true);
#endif
		}
		return true;
	}
	default:
		return GUIModalMenu::preprocessEvent(event);
	}
}

void GUIScreenFocus::flushInput()
{
	if (m_pending_move) {
		m_pending_move = false;
		queuePointer(m_move_x, m_move_y, m_last_buttons);
	}
	if (m_events.empty())
		return;
	m_client->sendScreenInput(m_screen_id, m_events);
	m_events.clear();
}

void GUIScreenFocus::close(bool notify_server)
{
	if (m_closed)
		return;
	m_closed = true;

	if (notify_server) {
		/* Don't leave keys stuck down on the other side */
		for (u16 scancode : m_held) {
			ScreenInputEvent ev;
			ev.type = SCREEN_INPUT_KEY;
			ev.pressed = false;
			ev.scancode = scancode;
			m_events.push_back(ev);
		}
		if (m_last_buttons)
			queuePointer(m_move_x, m_move_y, 0);
		ScreenInputEvent ev;
		ev.type = SCREEN_INPUT_CLOSED;
		m_events.push_back(ev);
		flushInput();
	}

	m_held.clear();
	m_events.clear();
	/* Give the focus back first, so it does not keep us alive */
	Environment->removeFocus(this);
#ifdef __ANDROID__
	porting::setSoftKeyboard(false);
#endif
	quitMenu();
}
