/**************************************************************************/
/*  ai_status_dot.cpp                                                     */

#include "ai_status_dot.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"

namespace {

constexpr int DOT_SIZE = 8;

// The editor theme color for each state, in the order of AiLinkState. A list of cases, so it is data.
const char *const STATE_COLORS[] = { "font_placeholder_color", "success_color", "accent_color", "warning_color" };

} // namespace

void AiStatusDot::set_state(AiLinkState in_state_arg) {
	if (state != in_state_arg) {
		state = in_state_arg;
		queue_redraw();
	}
}

void AiStatusDot::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			for (int i = 0; i < STATE_COUNT; i++) {
				colors[i] = get_theme_color(StringName(STATE_COLORS[i]), EditorStringName(Editor));
			}
			set_custom_minimum_size(Size2(DOT_SIZE, DOT_SIZE) * EDSCALE);
			queue_redraw();
		} break;

		case NOTIFICATION_DRAW: {
			const Size2 size = get_size();
			draw_circle(size / 2, MIN(size.x, size.y) / 2, colors[(int)state], true, -1.0, true);
		} break;
	}
}
