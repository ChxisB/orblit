/**************************************************************************/
/*  game_view_embed_rules.cpp                                             */

#include "game_view_embed_rules.h"

#include "core/config/project_settings.h"
#include "core/string/translation_system.h"
#include "editor/run/editor_run_bar.h"
#include "editor/run/run_instances_dialog.h"
#include "scene/stage/stage.h"
#include "systems/display/display_system.h"

using GameViewEmbed::Availability;

static bool game_view_first_instance_is_headless() {
	if (!RunInstancesDialog::get_singleton()) {
		return false;
	}
	List<String> arguments;
	RunInstancesDialog::get_singleton()->get_argument_list_for_instance(0, arguments);
	return arguments.find("--headless") != nullptr;
}

// An embedded game is a plain window, so it cannot start in any other mode.
static Availability game_view_window_mode_availability() {
	const EditorRun::WindowPlacement placement = EditorRun::get_window_placement();
	if (placement.force_fullscreen) {
		return Availability::FULLSCREEN;
	}
	if (placement.force_maximized) {
		return Availability::MAXIMIZED;
	}

	switch (GET_PROJECT_SETTING("display/window/size/mode").operator int()) {
		case DisplaySystemEnums::WINDOW_MODE_MINIMIZED:
			return Availability::MINIMIZED;
		case DisplaySystemEnums::WINDOW_MODE_MAXIMIZED:
			return Availability::MAXIMIZED;
		case DisplaySystemEnums::WINDOW_MODE_FULLSCREEN:
		case DisplaySystemEnums::WINDOW_MODE_EXCLUSIVE_FULLSCREEN:
			return Availability::FULLSCREEN;
		default:
			return Availability::AVAILABLE;
	}
}

Availability GameViewEmbed::query_availability(const Entity *in_view) {
	if (!DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_WINDOW_EMBEDDING)) {
		return Availability::FEATURE_NOT_SUPPORTED;
	}
	if (in_view->get_stage()->get_root()->is_embedding_subwindows()) {
		return Availability::SINGLE_WINDOW_MODE;
	}
	if (String(GET_PROJECT_SETTING("display/display_system/driver")) == "headless") {
		return Availability::PROJECT_DISPLAY_DRIVER;
	}
	if (game_view_first_instance_is_headless()) {
		return Availability::HEADLESS;
	}
	return game_view_window_mode_availability();
}

GameViewEmbed::Choice GameViewEmbed::choice_for_setting(int in_setting, const Choice &in_stored) {
	switch (in_setting) {
		case -1:
			return { false, false };
		case 1:
			return { true, false };
		case 2:
			return { true, true };
		default:
			return in_stored;
	}
}

static String game_view_available_text(const GameViewEmbed::Choice &in_choice, const GameViewEmbed::Progress &in_progress) {
	if (in_progress.completed) {
		return "";
	}
	if (in_progress.in_progress) {
		return TTRC("Game starting...");
	}
	if (in_progress.playing) {
		return TTRC("Game running not embedded.");
	}
	if (!in_choice.embed) {
		return TTRC("The game will run in a floating window without the toolbar.");
	}
	if (in_choice.floating) {
		return TTRC("The game will run in a floating window with an attached toolbar.");
	}
	return TTRC("The game will run here within the Game workspace.");
}

static String game_view_with_windowed_hint(const String &in_problem) {
	return in_problem + "\n" + TTR("Consider overriding the window mode project setting with the editor feature tag to Windowed to use game embedding while leaving the exported project intact.");
}

String GameViewEmbed::status_text(Availability in_availability, const Choice &in_choice, const Progress &in_progress) {
	switch (in_availability) {
		case Availability::AVAILABLE:
			return game_view_available_text(in_choice, in_progress);
		case Availability::FEATURE_NOT_SUPPORTED:
			return TTRC("Game embedding not available on your OS.");
		case Availability::PROJECT_DISPLAY_DRIVER:
			return vformat(TTR("Game embedding not available for the Display Server: '%s'.\nDisplay Server can be modified in the Project Settings (Display > Display Server > Driver)."), GET_PROJECT_SETTING("display/display_system/driver"));
		case Availability::MINIMIZED:
			return game_view_with_windowed_hint(TTR("Game embedding not available when the game starts minimized."));
		case Availability::MAXIMIZED:
			return game_view_with_windowed_hint(TTR("Game embedding not available when the game starts maximized."));
		case Availability::FULLSCREEN:
			return game_view_with_windowed_hint(TTR("Game embedding not available when the game starts in fullscreen."));
		case Availability::SINGLE_WINDOW_MODE:
			return TTRC("Game embedding not available in single-window mode.");
		case Availability::HEADLESS:
			return TTRC("Game embedding not available when the game starts in headless mode.");
	}
	return String();
}

String GameViewEmbed::WindowReport::size_text() const {
	return size.x < 0 ? String() : vformat("%dx%d", size.x, size.y);
}

String GameViewEmbed::WindowReport::label() const {
	return hdr ? vformat("%s %s (%.2f)", size_text(), TTRC("HDR"), max_linear) : size_text();
}

String GameViewEmbed::WindowReport::tooltip() const {
	const String luminance = hdr ? vformat(TTR("\nReference luminance: %.0f nits\nMaximum luminance: %.0f nits"), reference_luminance, max_luminance) : String();
	return vformat(TTR("Window size: %s\nMode: %s\nMaximum linear value: %.2f%s"), size_text(), hdr ? TTRC("HDR") : TTRC("SDR"), max_linear, luminance);
}
