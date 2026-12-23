/**************************************************************************/
/*  game_view_playback_bar.cpp                                            */

#include "game_view_playback_bar.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/run/game_view_widgets.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/separator.h"

struct GameViewSpeed {
	float scale;
	const char *label;
};

static const GameViewSpeed GAME_VIEW_SPEEDS[] = {
	{ 0.0625f, "1/16" },
	{ 0.125f, "1/8" },
	{ 0.25f, "1/4" },
	{ 0.5f, "1/2" },
	{ 0.75f, "3/4" },
	{ 1.0f, "1.0" },
	{ 1.25f, "1.25" },
	{ 1.5f, "1.5" },
	{ 1.75f, "1.75" },
	{ 2.0f, "2.0" },
	{ 4.0f, "4.0" },
	{ 8.0f, "8.0" },
	{ 16.0f, "16.0" },
};
static constexpr int GAME_VIEW_SPEED_COUNT = sizeof(GAME_VIEW_SPEEDS) / sizeof(GAME_VIEW_SPEEDS[0]);
static constexpr int GAME_VIEW_NORMAL_SPEED = 5;

static String game_view_speed_text(int in_index) {
	return vformat(U"%s×", GAME_VIEW_SPEEDS[in_index].label);
}

void GameViewPlaybackBar::_build_step_buttons() {
	suspend_button = GameViewWidgets::add_flat_button(this, CACHED_NAME("Suspend"));
	suspend_button->set_toggle_mode(true);
	suspend_button->connect(SCENE_NAME(toggled), member_callable(this, &GameViewPlaybackBar::_suspend_toggled));
	suspend_button->set_accessibility_name(TTRC("Suspend"));
	suspend_button->set_shortcut(ED_GET_SHORTCUT("editor/suspend_resume_embedded_project"));
	suspend_button->set_tooltip_text(TTRC("Force pause at SceneTree level. Stops all processing, but you can still interact with the game."));

	next_frame_button = GameViewWidgets::add_flat_button(this, CACHED_NAME("NextFrame"));
	next_frame_button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::next_frame));
	next_frame_button->set_accessibility_name(TTRC("Next Frame"));
	next_frame_button->set_shortcut(ED_GET_SHORTCUT("editor/next_frame_embedded_project"));
}

void GameViewPlaybackBar::_build_speed_button() {
	speed_button = heap_new(MenuButton);
	add_child(speed_button);
	speed_button->set_text(U"1.0×");
	speed_button->set_flat(false);
	speed_button->set_theme_type_variation("FlatMenuButton");
	speed_button->set_tooltip_text(TTRC("Change the game speed."));
	speed_button->set_accessibility_name(TTRC("Speed State"));

	PopupMenu *menu = speed_button->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameViewPlaybackBar::_speed_picked));
	for (int i = 0; i < GAME_VIEW_SPEED_COUNT; i++) {
		menu->add_item(game_view_speed_text(i));
	}
}

void GameViewPlaybackBar::_suspend_toggled(bool in_pressed) {
	changed.call();
	debugger->set_suspend(in_pressed);
}

void GameViewPlaybackBar::_speed_picked(int in_index) {
	speed_index = in_index;
	debugger->set_time_scale(GAME_VIEW_SPEEDS[speed_index].scale);
	_show_speed_icons();
	_show_speed_text();
}

// The menu marks the chosen speed, and also the normal one while it is not chosen.
void GameViewPlaybackBar::_show_speed_icons() {
	PopupMenu *menu = speed_button->get_popup();
	for (int i = 0; i < menu->get_item_count(); i++) {
		if (i != GAME_VIEW_NORMAL_SPEED) {
			menu->set_item_icon(i, Ref<Texture2D>());
		}
	}

	menu->set_item_icon(speed_index, get_editor_theme_icon(CACHED_NAME("KeyValue")));
	if (speed_index == GAME_VIEW_NORMAL_SPEED) {
		menu->set_item_icon_modulate(speed_index, get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor)));
		return;
	}
	menu->set_item_icon(GAME_VIEW_NORMAL_SPEED, get_editor_theme_icon(CACHED_NAME("KeyBezierHandle")));
	const StringName tint = speed_index > GAME_VIEW_NORMAL_SPEED ? CACHED_NAME("success_color") : CACHED_NAME("warning_color");
	menu->set_item_icon_modulate(speed_index, get_theme_color(tint, EditorStringName(Editor)));
}

void GameViewPlaybackBar::_show_speed_text() {
	speed_button->set_text(game_view_speed_text(speed_index));

	StringName role = SCENE_NAME(font_color);
	if (speed_index != GAME_VIEW_NORMAL_SPEED) {
		role = speed_index > GAME_VIEW_NORMAL_SPEED ? CACHED_NAME("success_color") : CACHED_NAME("warning_color");
	}
	const Color color = get_theme_color(role, EditorStringName(Editor));
	speed_button->add_theme_color_override(SCENE_NAME(font_color), color);
	speed_button->add_theme_color_override(CACHED_NAME("font_hover_color"), color);
	speed_button->add_theme_color_override(CACHED_NAME("font_hover_pressed_color"), color);
	speed_button->add_theme_color_override(CACHED_NAME("font_pressed_color"), color);
}

// Wide enough for the longest speed, so the toolbar does not shift.
void GameViewPlaybackBar::_fit_speed_button() {
	float widest = 0;
	for (int i = 0; i < GAME_VIEW_SPEED_COUNT; i++) {
		widest = MAX(speed_button->get_minimum_size_for_text_and_icon(game_view_speed_text(i), Ref<Texture2D>()).x, widest);
	}
	speed_button->set_custom_minimum_size(Vector2(widest, 0));
}

void GameViewPlaybackBar::_notification(int in_what) {
	if (in_what == NOTIFICATION_POST_ENTER_STAGE) {
		_fit_speed_button();
	} else if (in_what == NOTIFICATION_THEME_CHANGED) {
		_show_speed_icons();
		_fit_speed_button();
		_show_speed_text();
	}
}

void GameViewPlaybackBar::show_sessions(bool in_empty, bool in_feature_enabled) {
	suspend_button->set_disabled(in_empty || !in_feature_enabled);
	speed_button->set_disabled(in_empty);
	if (in_empty) {
		release_suspend();
		reset_speed();
	}
	next_frame_button->set_disabled(!suspend_button->is_pressed());
}

void GameViewPlaybackBar::set_suspend_disabled(bool in_disabled) {
	suspend_button->set_disabled(in_disabled);
}

void GameViewPlaybackBar::release_suspend() {
	suspend_button->set_pressed(false);
}

void GameViewPlaybackBar::reset_speed() {
	speed_index = GAME_VIEW_NORMAL_SPEED;
	debugger->reset_time_scale();
	if (is_inside_stage()) {
		_show_speed_icons();
		_show_speed_text();
	}
}

GameViewPlaybackBar::GameViewPlaybackBar(const Ref<GameViewDebugger> &in_debugger, const Callable &in_changed) :
		debugger(in_debugger), changed(in_changed), speed_index(GAME_VIEW_NORMAL_SPEED) {
	_build_step_buttons();
	add_child(heap_new(VSeparator));
	_build_speed_button();
	add_child(heap_new(VSeparator));
}
