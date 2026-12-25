/**************************************************************************/
/*  editor_debugger_banner.cpp                                            */

#include "editor_debugger_banner.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

static String _debugger_line_text(const String &in_source, int in_line) {
	const bool is_graph = in_source.get_slice("#", 0).get_extension() == "ograph";
	return vformat(is_graph ? TTR("step %d") : TTR("line %d"), in_line);
}

String EditorDebuggerBanner::get_spot_text(const String &in_source, int in_line) {
	return vformat("%s, %s", in_source.get_slice("#", 0).get_file(), _debugger_line_text(in_source, in_line));
}

String EditorDebuggerBanner::get_place_text(const String &in_source, const String &in_function, int in_line) {
	const String file = in_source.get_slice("#", 0).get_file().get_basename();
	return vformat(U"%s › %s › %s", file.capitalize(), in_function.capitalize(), _debugger_line_text(in_source, in_line));
}

void EditorDebuggerBanner::add_control(Control *in_control) {
	in_control->set_v_size_flags(SIZE_SHRINK_CENTER);
	row->add_child(in_control);
}

void EditorDebuggerBanner::_show(State in_state, const String &in_title, const String &in_place) {
	state = in_state;
	title->set_text(in_title);
	title->set_tooltip_text(in_title);
	place->set_text(in_place);
	_update_look();
}

void EditorDebuggerBanner::show_not_running() {
	is_error = false;
	_show(STATE_NOT_RUNNING, TTR("Not running"), TTR("Press Play to start your game."));
}

void EditorDebuggerBanner::show_running() {
	is_error = false;
	_show(STATE_RUNNING, TTR("Running"), TTR("It pauses at a breakpoint or an error."));
}

void EditorDebuggerBanner::show_paused(const String &in_error, const String &in_place) {
	is_error = false;
	String text = TTR("Paused");
	if (in_error == "Breakpoint") {
		text = TTR("Paused at a breakpoint");
	} else if (in_error == "Step") {
		text = TTR("Paused after a step");
	} else if (!in_error.is_empty()) {
		is_error = true;
		text = vformat(TTR("Paused: %s"), in_error);
	}
	// Pausing by hand stops outside any script, so there is no place to name.
	_show(STATE_PAUSED, text, in_place.is_empty() ? TTR("Press Continue to carry on.") : in_place);
}

String EditorDebuggerBanner::get_title() const {
	return title->get_text();
}

String EditorDebuggerBanner::get_place() const {
	return place->get_text();
}

void EditorDebuggerBanner::_update_look() {
	if (!is_inside_stage()) {
		return;
	}
	static const char *icons[] = { "Stop", "MainPlay", "Pause" };
	static const char *colors[] = { "font_disabled_color", "success_color", "accent_color" };
	icon->set_texture(get_editor_theme_icon(icons[state]));
	icon->set_self_modulate(get_theme_color(colors[state], EditorStringName(Editor)));

	if (is_error) {
		title->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	} else {
		title->remove_theme_color_override(SCENE_NAME(font_color));
	}
}

void EditorDebuggerBanner::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_update_look();
	}
}

EditorDebuggerBanner::EditorDebuggerBanner() {
	set_theme_type_variation("DockBanner");

	row = heap_new(HFlowContainer);
	add_child(row);

	HBoxContainer *words = heap_new(HBoxContainer);
	words->set_h_size_flags(SIZE_EXPAND_FILL);
	words->set_custom_minimum_size(Size2(240, 0) * EDSCALE);
	row->add_child(words);

	icon = heap_new(TextureRect);
	icon->set_custom_minimum_size(Size2(24, 24) * EDSCALE);
	icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	icon->set_v_size_flags(SIZE_SHRINK_CENTER);
	words->add_child(icon);

	VBoxContainer *lines = heap_new(VBoxContainer);
	lines->set_h_size_flags(SIZE_EXPAND_FILL);
	words->add_child(lines);

	title = heap_new(Label);
	title->set_theme_type_variation("HeaderSmall");
	title->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	title->set_max_lines_visible(2);
	title->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	title->set_mouse_filter(MOUSE_FILTER_PASS);
	title->set_focus_mode(FOCUS_ACCESSIBILITY);
	lines->add_child(title);

	place = heap_new(Label);
	place->set_theme_type_variation("DockNote");
	place->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	lines->add_child(place);

	show_not_running();
}
