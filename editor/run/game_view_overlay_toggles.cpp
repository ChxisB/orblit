/**************************************************************************/
/*  game_view_overlay_toggles.cpp                                         */

#include "game_view_overlay_toggles.h"

#include "core/object/callable_mp.h"
#include "editor/run/game_view_widgets.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_icon_manager.h"

void GameViewOverlayToggles::_show_selection_state() {
	selection_button->set_button_icon(EditorIconManager::get_icon(hide_selection ? CACHED_NAME("GuiVisibilityHidden") : CACHED_NAME("GuiVisibilityVisible")));
	selection_button->set_tooltip_text(hide_selection ? TTRC("Show selection indicators.") : TTRC("Hide selection indicators."));
}

void GameViewOverlayToggles::_show_audio_state() {
	audio_button->set_button_icon(EditorIconManager::get_icon(muted ? CACHED_NAME("AudioMute") : CACHED_NAME("AudioStreamPlayer")));
	audio_button->set_tooltip_text(muted ? TTRC("Unmute game audio.") : TTRC("Mute game audio."));
}

void GameViewOverlayToggles::_selection_pressed() {
	hide_selection = !hide_selection;
	_show_selection_state();
	debugger->set_selection_visible(!hide_selection);
	EditorSettings::get_singleton()->set_project_metadata("game_view", "show_selection", !hide_selection);
}

void GameViewOverlayToggles::_audio_pressed() {
	muted = !muted;
	_show_audio_state();
	debugger->set_debug_mute_audio(muted);
}

void GameViewOverlayToggles::unmute() {
	if (muted) {
		_audio_pressed();
	}
}

GameViewOverlayToggles::GameViewOverlayToggles(const Ref<GameViewDebugger> &in_debugger) :
		debugger(in_debugger) {
	hide_selection = !EditorSettings::get_singleton()->get_project_metadata("game_view", "show_selection", true);

	selection_button = GameViewWidgets::add_flat_button(this, CACHED_NAME("GuiVisibilityVisible"));
	selection_button->connect(SCENE_NAME(pressed), member_callable(this, &GameViewOverlayToggles::_selection_pressed));
	_show_selection_state();
	debugger->set_selection_visible(!hide_selection);

	audio_button = GameViewWidgets::add_flat_button(this, CACHED_NAME("AudioStreamPlayer"));
	audio_button->connect(SCENE_NAME(pressed), member_callable(this, &GameViewOverlayToggles::_audio_pressed));
	_show_audio_state();
}
