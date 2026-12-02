// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include "irrlichttypes.h"
#include "util/basic_macros.h"
#include <dimension2d.h>
#include <string>
#include <unordered_map>

namespace video
{
	class IImage;
	class ITexture;
}

class IWritableTextureSource;
struct ScreenUpdate;

/*
 * Client side of dynamic screens: keeps one framebuffer per screen id and
 * pushes it into every "[display:<id>:..." texture when the server updates it.
 * Main thread only.
 */
class ScreenManager
{
public:
	ScreenManager(IWritableTextureSource *tsrc);
	~ScreenManager();

	DISABLE_CLASS_COPY(ScreenManager);

	void applyUpdate(const ScreenUpdate &update);

	/* Forgets the framebuffer and turns the screen's textures black */
	void removeScreen(u16 id);

	/* Framebuffer size, or 0x0 if the screen has not been updated yet */
	core::dimension2du getSize(u16 id) const;

	/* Texture showing the screen at its native size, nullptr if unknown */
	video::ITexture *getTexture(u16 id);

private:
	IWritableTextureSource *m_tsrc;
	std::unordered_map<u16, video::IImage *> m_framebuffers;
};
