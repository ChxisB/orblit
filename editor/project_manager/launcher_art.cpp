/**************************************************************************/
/*  launcher_art.cpp                                                      */

#include "launcher_art.h"

#include "editor/project_manager/lantern_cove.h"
#include "scene/stage/viewport.h"

namespace {

const Color DUSK_TONE = Color(0.17f, 0.1f, 0.06f);
const Color WASH_CLEAR = Color(0.03f, 0.03f, 0.04f, 0.0f);
const Color WASH_TOP = Color(0.03f, 0.03f, 0.04f, 0.5f);
const Color WASH_BOTTOM = Color(0.03f, 0.03f, 0.04f, 0.94f);

// The top wash keeps the wordmark clear of the sky. The bottom one carries the headline.
const float TOP_WASH_SHARE = 0.18f;
const float BOTTOM_WASH_SHARE = 0.4f;

} //namespace

void LauncherArt::_redraw_cove() {
	// A viewport cannot be empty, and the panel is empty while it is hidden.
	viewport->set_size(Size2i(MAX(1, int(get_size().x)), MAX(1, int(get_size().y))));
	// The cove holds still, so it is drawn once per size and not once per frame.
	viewport->set_update_mode(SubViewport::UPDATE_ONCE);
}

void LauncherArt::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_RESIZED: {
			_redraw_cove();
		} break;

		case NOTIFICATION_DRAW: {
			const Size2 size = get_size();
			draw_rect(Rect2(Vector2(), size), DUSK_TONE);
			draw_texture_rect(viewport->get_texture(), Rect2(Vector2(), size));

			const float top = size.y * TOP_WASH_SHARE;
			const float bottom = size.y * BOTTOM_WASH_SHARE;
			draw_polygon({ Vector2(0, 0), Vector2(size.x, 0), Vector2(size.x, top), Vector2(0, top) }, { WASH_TOP, WASH_TOP, WASH_CLEAR, WASH_CLEAR });
			draw_polygon({ Vector2(0, size.y - bottom), Vector2(size.x, size.y - bottom), Vector2(size.x, size.y), Vector2(0, size.y) }, { WASH_CLEAR, WASH_CLEAR, WASH_BOTTOM, WASH_BOTTOM });
		} break;
	}
}

LauncherArt::LauncherArt() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);

	viewport = heap_new(SubViewport);
	viewport->set_use_own_world_3d(true);
	viewport->set_msaa_3d(Viewport::MSAA_4X);
	viewport->set_disable_input(true);
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	add_child(viewport);
	viewport->add_child(LanternCove::build());
}
