// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include "modalMenu.h"
#include "screen.h"
#include <set>
#include <string>
#include <vector>

class Client;

namespace video
{
	class ITexture;
}

/*
 * Fullscreen view of a dynamic screen. Every key goes to the server as raw
 * input, like a keyboard plugged into the screen; Ctrl+Alt releases it.
 */
class GUIScreenFocus : public GUIModalMenu
{
public:
	GUIScreenFocus(gui::IGUIEnvironment *env, gui::IGUIElement *parent, s32 id,
			IMenuManager *menumgr, Client *client, u16 screen_id);

	u16 getScreenId() const { return m_screen_id; }
	bool isClosed() const { return m_closed; }

	/* Leave the view; tell the server unless it asked us to close */
	void close(bool notify_server);

	void regenerateGui(v2u32 screensize) override;
	void drawMenu() override;
	bool preprocessEvent(const SEvent &event) override;
	/*
	 * Swallow input, but let GUI events through: returning true for
	 * EGET_ELEMENT_FOCUS_LOST would make Irrlicht keep us focused after we
	 * quit, and the focus reference would later be dropped twice.
	 */
	bool OnEvent(const SEvent &event) override
	{
		return event.EventType != EET_GUI_EVENT;
	}

	/*
	 * Brings up the soft keyboard on Android. Off elsewhere: with text input
	 * active, desktops would send every key twice (as key and as text).
	 */
	bool acceptsIME() override
	{
#ifdef __ANDROID__
		return true;
#else
		return false;
#endif
	}

protected:
	std::wstring getLabelByID(s32 id) override { return L""; }
	std::string getNameByID(s32 id) override { return ""; }

private:
	/* Setting screen_release_keys */
	enum ReleaseMode {
		RELEASE_CTRL_ALT,
		RELEASE_CTRL_ALT_SHIFT,
		RELEASE_RIGHT_CTRL,
	};

	/* A button of the extra keys row (touch screens lack these keys) */
	struct ExtraKey {
		const wchar_t *label;
		u16 scancode;
		bool sticky; /* a modifier: applies to the next key */
		core::rect<s32> rect;
		bool active = false;
	};

	void queueKey(const SEvent::SKeyInput &key);
	void queueScancode(u16 scancode, bool pressed);
	void layoutExtraKeys(core::dimension2du window, s32 h);
	bool pressExtraKey(s32 x, s32 y);
	void releaseStickyKeys();
	bool isReleaseKey(u16 scancode) const;
	bool releaseComboHeld() const;
	void trackRelease(const SEvent::SKeyInput &key);
	bool screenPos(s32 x, s32 y, u16 &sx, u16 &sy) const;
	void queuePointer(u16 x, u16 y, u8 buttons);
	void handleMouse(const SEvent::SMouseInput &mouse);
	void flushInput();

	Client *m_client;
	u16 m_screen_id;
	video::ITexture *m_texture = nullptr;
	std::vector<ScreenInputEvent> m_events;
	std::set<u16> m_held;
	u64 m_open_time;
	bool m_closed = false;
	core::rect<s32> m_release_rect;
	bool m_show_extra_keys = false;
	std::vector<ExtraKey> m_extra_keys;

	/* Release combination, VM host key style */
	ReleaseMode m_release_mode = RELEASE_CTRL_ALT;
	bool m_combo_armed = false;
	bool m_combo_used = false;

	/* Where the screen is drawn, for mapping the mouse */
	core::rect<s32> m_screen_rect;
	core::dimension2du m_screen_size;
	u8 m_last_buttons = 0;
	bool m_pending_move = false;
	u16 m_move_x = 0;
	u16 m_move_y = 0;
};
