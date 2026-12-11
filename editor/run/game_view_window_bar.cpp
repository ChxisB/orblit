/**************************************************************************/
/*  game_view_window_bar.cpp                                              */

#include "game_view_window_bar.h"

#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/run/game_view_widgets.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"

void GameViewWindowBar::_build_size_label() {
	size_label = heap_new(Label);
	add_child(size_label);
	size_label->hide();
	// Without a minimum width the workspace keeps growing when the game stretches
	// into its smallest size, because the label wobbles by a few pixels.
	size_label->set_custom_minimum_size(Size2(80 * EDSCALE, 0));
	size_label->set_h_size_flags(SIZE_EXPAND_FILL);
	size_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	size_label->set_mouse_filter(MOUSE_FILTER_PASS);
}

void GameViewWindowBar::_build_embed_buttons(Control *in_parent) {
	Ref<ButtonGroup> group;
	group.instantiate();

	const auto add = [&](const StringName &in_icon, const GameViewEmbed::Choice &in_choice, const String &in_tooltip) {
		Button *button = GameViewWidgets::add_tool_button(in_parent, in_icon, group);
		button->set_theme_type_variation("FlatMenuButtonNoIconTint");
		button->connect(SCENE_NAME(pressed), callbacks.choice_picked.bind(in_choice.embed, in_choice.floating));
		button->set_tooltip_text(in_tooltip);
		return button;
	};
	editor_button = add(CACHED_NAME("EmbedFused"), { true, false }, TTRC("Run the game embedded in the Game workspace on the next run."));
	floating_button = add(CACHED_NAME("EmbedFloating"), { true, true }, TTRC("Run the game in a floating window with the toolbar on the next run."));
	disabled_button = add(CACHED_NAME("EmbedDisabled"), { false, false }, TTRC("Run the game in a floating window without the toolbar on the next run."));
}

void GameViewWindowBar::_build_options(Control *in_parent) {
	options = GameViewWidgets::add_dropdown(in_parent, TTRC("Game window options."));
	PopupMenu *menu = options->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameViewWindowBar::_option_picked));
	menu->add_separator(TTRC("Embedded Window Sizing"));

	const auto add = [menu](Option in_option, const String &in_text, const String &in_tooltip) {
		menu->add_radio_check_item(in_text, in_option);
		menu->set_item_tooltip(menu->get_item_index(in_option), in_tooltip);
	};
	add(OPTION_SIZE_FIXED, TTRC("Fixed Size"), TTRC("Embedded game size is based on project settings.\nThe 'Keep Aspect' mode is used when the Game workspace is smaller than the desired size."));
	add(OPTION_SIZE_KEEP_ASPECT, TTRC("Keep Aspect Ratio"), TTRC("Keep the aspect ratio of the embedded game."));
	add(OPTION_SIZE_STRETCH, TTRC("Stretch to Fit"), TTRC("Embedded game size stretches to fit the Game workspace."));
}

void GameViewWindowBar::_option_picked(int in_option) {
	if (in_option >= OPTION_SIZE_FIXED && in_option <= OPTION_SIZE_STRETCH) {
		size_mode = SizeMode(in_option - OPTION_SIZE_FIXED);
		EditorSettings::get_singleton()->set_project_metadata("game_view", "embed_size_mode", size_mode);
		callbacks.size_mode_changed.call();
	} else if (in_option == OPTION_REQUEST_HDR) {
		debugger->toggle_hdr_output_requested();
	}
	_show_size_mode();
}

void GameViewWindowBar::_show_size_mode() {
	PopupMenu *menu = options->get_popup();
	for (int option = OPTION_SIZE_FIXED; option <= OPTION_SIZE_STRETCH; option++) {
		menu->set_item_checked(menu->get_item_index(option), size_mode == option - OPTION_SIZE_FIXED);
	}
}

void GameViewWindowBar::load_size_mode() {
	size_mode = (SizeMode)(int)EditorSettings::get_singleton()->get_project_metadata("game_view", "embed_size_mode", SIZE_MODE_FIXED);
	_show_size_mode();
}

void GameViewWindowBar::show_choice(const GameViewEmbed::Choice &in_choice, bool in_floating_available) {
	editor_button->set_pressed(in_choice.embed && !in_choice.floating);
	floating_button->set_pressed(in_choice.floating && in_floating_available);
	disabled_button->set_pressed(!in_choice.embed && !in_choice.floating);
}

void GameViewWindowBar::_show_report() {
	size_label->set_text(report.label());
	size_label->set_tooltip_text(report.tooltip());
}

void GameViewWindowBar::_remove_option(int in_option) {
	PopupMenu *menu = options->get_popup();
	const int index = menu->get_item_index(in_option);
	if (index >= 0) {
		menu->remove_item(index);
	}
}

void GameViewWindowBar::_clear_report() {
	report = GameViewEmbed::WindowReport();
	size_label->set_text("");
	size_label->set_tooltip_text("");
	_remove_option(OPTION_RANGE_SEPARATOR);
	_remove_option(OPTION_REQUEST_HDR);
	_remove_option(OPTION_HDR_NOTICE);
}

// Until the game reports its HDR state there is only a placeholder.
void GameViewWindowBar::_add_range_options() {
	PopupMenu *menu = options->get_popup();
	if (menu->get_item_index(OPTION_RANGE_SEPARATOR) < 0) {
		menu->add_separator(TTRC("Window Dynamic Range"), OPTION_RANGE_SEPARATOR);
	}
	if (menu->get_item_index(OPTION_REQUEST_HDR) < 0 && menu->get_item_index(OPTION_HDR_NOTICE) < 0) {
		_add_notice(TTRC("Loading..."), "");
	}
}

void GameViewWindowBar::show_sessions(bool in_empty) {
	size_label->set_visible(!in_empty);
	if (in_empty) {
		_clear_report();
	} else {
		_add_range_options();
	}
}

void GameViewWindowBar::_add_notice(const String &in_text, const String &in_tooltip) {
	PopupMenu *menu = options->get_popup();
	menu->add_item(in_text, OPTION_HDR_NOTICE);
	const int index = menu->get_item_index(OPTION_HDR_NOTICE);
	menu->set_item_disabled(index, true);
	menu->set_item_tooltip(index, in_tooltip);
}

void GameViewWindowBar::_offer_hdr_request(bool in_requested) {
	PopupMenu *menu = options->get_popup();
	_remove_option(OPTION_HDR_NOTICE);
	if (menu->get_item_index(OPTION_REQUEST_HDR) < 0) {
		menu->add_check_item(TTRC("Request HDR Output"), OPTION_REQUEST_HDR);
	}
	menu->set_item_checked(menu->get_item_index(OPTION_REQUEST_HDR), in_requested);

	if (in_requested && !report.hdr) {
		_add_notice(TTRC("Window does not support HDR output."), TTRC("Move the game window to a screen\nthat is operating in HDR mode."));
	}
}

void GameViewWindowBar::_explain_missing_hdr(bool in_display_supports_hdr) {
	_remove_option(OPTION_REQUEST_HDR);
	const String text = in_display_supports_hdr ? TTRC("Renderer does not support HDR output.") : TTRC("Display server does not support HDR output.");
	const String tooltip = in_display_supports_hdr
			? TTRC("Change the rendering/renderer/rendering_method\nproject setting to a renderer that supports HDR output and\nthe rendering/rendering_device/driver advanced project\nsetting to a driver that supports HDR output.")
			: TTRC("Change the display/display_system/driver\nadvanced project setting to a driver\nthat supports HDR output.");

	PopupMenu *menu = options->get_popup();
	const int index = menu->get_item_index(OPTION_HDR_NOTICE);
	if (index < 0) {
		_add_notice(text, tooltip);
		return;
	}
	menu->set_item_text(index, text);
	menu->set_item_tooltip(index, tooltip);
}

void GameViewWindowBar::_window_size_received(const Array &in_state) {
	RETURN_IF_MSG(in_state.size() != 1, "_game_window_size_received: invalid number of arguments");
	report.size = in_state[0];
	_show_report();
}

// The order matches SceneDebugger::_msg_hdr_output_request_state.
void GameViewWindowBar::_hdr_state_received(const Array &in_state) {
	RETURN_IF_MSG(in_state.size() != 7, "_hdr_state_received: invalid number of arguments");

	const bool requested = in_state[0];
	report.hdr = in_state[1];
	report.reference_luminance = in_state[2];
	report.max_luminance = in_state[3];
	report.max_linear = in_state[4];
	const bool display_supports_hdr = in_state[5];
	const bool renderer_supports_hdr = in_state[6];

	if (display_supports_hdr && renderer_supports_hdr) {
		_offer_hdr_request(requested);
	} else {
		_explain_missing_hdr(display_supports_hdr);
	}
	_show_report();
}

GameViewWindowBar::GameViewWindowBar(const Ref<GameViewDebugger> &in_debugger, const Callbacks &in_callbacks) :
		debugger(in_debugger), callbacks(in_callbacks) {
	set_h_size_flags(SIZE_EXPAND_FILL);
	set_alignment(ALIGNMENT_END);

	_build_size_label();
	BoxContainer *group = EditorToolbarGroup::create(this);
	_build_embed_buttons(group);
	_build_options(group);

	debugger->connect("game_window_size_received", member_callable(this, &GameViewWindowBar::_window_size_received));
	debugger->connect("hdr_state_received", member_callable(this, &GameViewWindowBar::_hdr_state_received));
}
