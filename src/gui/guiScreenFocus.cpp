// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "guiScreenFocus.h"
#include "client/client.h"
#include "client/screenmanager.h"
#include "client/renderingengine.h"
#include "gettext.h"
#include "porting.h"
#include "util/string.h"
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
}

void GUIScreenFocus::regenerateGui(v2u32 screensize)
{
	DesiredRect = core::rect<s32>(0, 0, screensize.X, screensize.Y);
	recalculateAbsolutePosition(false);
}

/* Gap kept around the screen, in pixels */
#define SCREEN_MARGIN 4

/* Largest rect with the screen's aspect ratio that fits the window, minus
 * a thin margin. Fractional scaling: whole-number steps left most of a
 * large window empty (an 800x600 screen stayed 1x on a 1080p window). */
static core::rect<s32> fit_rect(core::dimension2du src, core::dimension2du dst)
{
	s32 avail_w = std::max<s32>((s32)dst.Width - 2 * SCREEN_MARGIN, 1);
	s32 avail_h = std::max<s32>((s32)dst.Height - 2 * SCREEN_MARGIN, 1);
	f32 scale = std::min((f32)avail_w / src.Width, (f32)avail_h / src.Height);

	s32 w = src.Width * scale;
	s32 h = src.Height * scale;
	s32 x = ((s32)dst.Width - w) / 2;
	s32 y = ((s32)dst.Height - h) / 2;
	return core::rect<s32>(x, y, x + w, y + h);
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

	if (!m_texture)
		m_texture = m_client->getScreenManager()->getTexture(m_screen_id);

	if (m_texture) {
		const core::dimension2du size = m_texture->getOriginalSize();
		driver->draw2DImage(m_texture, fit_rect(size, window),
				core::rect<s32>(0, 0, size.Width, size.Height));
	}

	gui::IGUIFont *font = Environment->getSkin()->getFont();
	m_release_rect = release_rect(window, RenderingEngine::getDisplayDensity());
	driver->draw2DRectangle(video::SColor(150, 40, 46, 56), m_release_rect);
	std::wstring release = wstrgettext("Release");
	font->draw(release.c_str(), m_release_rect,
			video::SColor(255, 230, 235, 240), true, true);

	if (porting::getTimeMs() - m_open_time < HINT_DURATION_MS) {
		std::wstring hint = wstrgettext("Press Ctrl+Alt to release");
		core::dimension2du dim = font->getDimension(hint.c_str());
		s32 x = ((s32)window.Width - (s32)dim.Width) / 2;
		core::rect<s32> box(x - 8, 8, x + dim.Width + 8, 16 + dim.Height);

		driver->draw2DRectangle(video::SColor(160, 0, 0, 0), box);
		font->draw(hint.c_str(), box, video::SColor(255, 255, 255, 255),
				true, true);
	}

	flushInput();
}

bool GUIScreenFocus::releaseComboHeld() const
{
	bool ctrl = m_held.count(HID_LCTRL) || m_held.count(HID_RCTRL);
	bool alt = m_held.count(HID_LALT) || m_held.count(HID_RALT);
	return ctrl && alt;
}

void GUIScreenFocus::queueKey(const SEvent::SKeyInput &key)
{
	if (key.SystemKeyCode == 0 || key.SystemKeyCode > U16_MAX)
		return;

	ScreenInputEvent ev;
	ev.type = SCREEN_INPUT_KEY;
	ev.pressed = key.PressedDown;
	ev.scancode = key.SystemKeyCode;
	if (key.PressedDown && key.Char >= 0x20)
		ev.character = key.Char;
	m_events.push_back(ev);

	if (key.PressedDown)
		m_held.insert(ev.scancode);
	else
		m_held.erase(ev.scancode);
}

bool GUIScreenFocus::preprocessEvent(const SEvent &event)
{
	if (m_closed)
		return true;

	switch (event.EventType) {
	case EET_KEY_INPUT_EVENT:
		queueKey(event.KeyInput);
		if (event.KeyInput.PressedDown && releaseComboHeld())
			close(true);
		return true;
	case EET_STRING_INPUT_EVENT: {
		if (!event.StringInput.Str)
			return true;
		ScreenInputEvent ev;
		ev.type = SCREEN_INPUT_TEXT;
		ev.text = wide_to_utf8(event.StringInput.Str->c_str());
		m_events.push_back(ev);
		return true;
	}
	case EET_MOUSE_INPUT_EVENT:
		if (event.MouseInput.Event == EMIE_LMOUSE_LEFT_UP &&
				m_release_rect.isPointInside({event.MouseInput.X,
				event.MouseInput.Y}))
			close(true);
		/* Not forwarded to the screen yet, but never to the game either */
		return true;
	case EET_TOUCH_INPUT_EVENT:
		if (event.TouchInput.Event == ETIE_LEFT_UP &&
				m_release_rect.isPointInside({event.TouchInput.X,
				event.TouchInput.Y}))
			close(true);
		return true;
	default:
		return GUIModalMenu::preprocessEvent(event);
	}
}

void GUIScreenFocus::flushInput()
{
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
		ScreenInputEvent ev;
		ev.type = SCREEN_INPUT_CLOSED;
		m_events.push_back(ev);
		flushInput();
	}

	m_held.clear();
	m_events.clear();
	quitMenu();
}
