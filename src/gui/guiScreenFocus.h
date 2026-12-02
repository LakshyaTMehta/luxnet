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
	void queueKey(const SEvent::SKeyInput &key);
	bool releaseComboHeld() const;
	void flushInput();

	Client *m_client;
	u16 m_screen_id;
	video::ITexture *m_texture = nullptr;
	std::vector<ScreenInputEvent> m_events;
	std::set<u16> m_held;
	u64 m_open_time;
	bool m_closed = false;
	core::rect<s32> m_release_rect;
};
