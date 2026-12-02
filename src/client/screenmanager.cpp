// Luanti
// SPDX-License-Identifier: LGPL-2.1-or-later

#include "screenmanager.h"
#include "renderingengine.h"
#include "screen.h"
#include "texturesource.h"
#include <IImage.h>
#include <IVideoDriver.h>

ScreenManager::ScreenManager(IWritableTextureSource *tsrc) :
	m_tsrc(tsrc)
{
}

ScreenManager::~ScreenManager()
{
	for (auto &it : m_framebuffers)
		it.second->drop();
}

static void blit_rect(video::IImage *fb, const ScreenUpdate &update,
		const ScreenRect &r)
{
	u8 *base = static_cast<u8 *>(fb->getData());
	const u32 pitch = fb->getPitch();
	const u8 *src = reinterpret_cast<const u8 *>(r.pixels.data());

	for (u32 y = 0; y < r.h; y++) {
		u32 *dst = reinterpret_cast<u32 *>(base + (r.y + y) * pitch) + r.x;

		if (update.format == SCREEN_PIXFMT_RGB8) {
			for (u32 x = 0; x < r.w; x++, src += 3)
				dst[x] = 0xFF000000 | (src[0] << 16) | (src[1] << 8) | src[2];
			continue;
		}

		for (u32 x = 0; x < r.w; x++, src++) {
			if (*src < update.palette.size())
				dst[x] = update.palette[*src];
			else
				dst[x] = 0xFF000000;
		}
	}
}

void ScreenManager::applyUpdate(const ScreenUpdate &update)
{
	const core::dimension2du size(update.width, update.height);
	video::IImage *&fb = m_framebuffers[update.id];

	if (fb && fb->getDimension() != size) {
		fb->drop();
		fb = nullptr;
	}
	if (!fb) {
		video::IVideoDriver *driver = RenderingEngine::get_video_driver();
		fb = driver->createImage(video::ECF_A8R8G8B8, size);
		fb->fill(video::SColor(255, 0, 0, 0));
	}

	for (const ScreenRect &r : update.rects)
		blit_rect(fb, update, r);

	m_tsrc->updateScreenTextures(update.id, fb);
}

core::dimension2du ScreenManager::getSize(u16 id) const
{
	auto it = m_framebuffers.find(id);
	if (it == m_framebuffers.end())
		return {0, 0};
	return it->second->getDimension();
}

video::ITexture *ScreenManager::getTexture(u16 id)
{
	auto it = m_framebuffers.find(id);
	if (it == m_framebuffers.end())
		return nullptr;

	const core::dimension2du size = it->second->getDimension();
	const std::string name = "[display:" + std::to_string(id) + ":" +
		std::to_string(size.Width) + "x" + std::to_string(size.Height);

	/* A newly created texture starts out black, so fill it right away */
	u32 texture_id;
	video::ITexture *tex = m_tsrc->getTexture(name, &texture_id);
	m_tsrc->updateScreenTextures(id, it->second);
	return tex;
}

void ScreenManager::removeScreen(u16 id)
{
	auto it = m_framebuffers.find(id);
	if (it != m_framebuffers.end()) {
		it->second->drop();
		m_framebuffers.erase(it);
	}

	video::IVideoDriver *driver = RenderingEngine::get_video_driver();
	video::IImage *black = driver->createImage(video::ECF_A8R8G8B8, {1, 1});
	black->fill(video::SColor(255, 0, 0, 0));
	m_tsrc->updateScreenTextures(id, black);
	black->drop();
}
