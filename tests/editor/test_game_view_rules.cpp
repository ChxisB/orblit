/**************************************************************************/
/*  test_game_view_rules.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_game_view_rules)

#ifdef TOOLS_ENABLED

#include "editor/run/game_view_embed_rules.h"
#include "editor/run/game_view_launch_arguments.h"

namespace TestGameViewRules {

static List<String> command_line(const Vector<String> &in_arguments) {
	List<String> command;
	for (const String &argument : in_arguments) {
		command.push_back(argument);
	}
	return command;
}

static Vector<String> listed(const List<String> &in_command) {
	Vector<String> arguments;
	for (const String &argument : in_command) {
		arguments.push_back(argument);
	}
	return arguments;
}

static String idle_status(const GameViewEmbed::Choice &in_choice) {
	return GameViewEmbed::status_text(GameViewEmbed::Availability::AVAILABLE, in_choice, GameViewEmbed::Progress());
}

TEST_CASE("[Editor][GameViewRules] The editor setting can force where a run goes") {
	const GameViewEmbed::Choice stored = { false, true };
	const GameViewEmbed::Choice disabled = GameViewEmbed::choice_for_setting(-1, stored);
	CHECK_FALSE(disabled.embed);
	CHECK_FALSE(disabled.floating);
	const GameViewEmbed::Choice embedded = GameViewEmbed::choice_for_setting(1, stored);
	CHECK(embedded.embed);
	CHECK_FALSE(embedded.floating);
	const GameViewEmbed::Choice floating = GameViewEmbed::choice_for_setting(2, stored);
	CHECK(floating.embed);
	CHECK(floating.floating);
	const GameViewEmbed::Choice kept = GameViewEmbed::choice_for_setting(0, stored);
	CHECK_FALSE(kept.embed);
	CHECK(kept.floating);
}

TEST_CASE("[Editor][GameViewRules] The status says where the next run goes") {
	CHECK(idle_status({ true, false }) == "The game will run here within the Game workspace.");
	CHECK(idle_status({ true, true }) == "The game will run in a floating window with an attached toolbar.");
	CHECK(idle_status({ false, false }) == "The game will run in a floating window without the toolbar.");
}

TEST_CASE("[Editor][GameViewRules] The status follows a run") {
	using GameViewEmbed::Availability;
	const GameViewEmbed::Choice choice;
	GameViewEmbed::Progress progress;
	progress.playing = true;
	CHECK(GameViewEmbed::status_text(Availability::AVAILABLE, choice, progress) == "Game running not embedded.");
	progress.in_progress = true;
	CHECK(GameViewEmbed::status_text(Availability::AVAILABLE, choice, progress) == "Game starting...");
	progress.completed = true;
	CHECK(GameViewEmbed::status_text(Availability::AVAILABLE, choice, progress).is_empty());
	CHECK(GameViewEmbed::status_text(Availability::HEADLESS, choice, progress) == "Game embedding not available when the game starts in headless mode.");
}

TEST_CASE("[Editor][GameViewRules] The size label shows what the game reported") {
	GameViewEmbed::WindowReport report;
	CHECK(report.label().is_empty());
	report.size = Size2i(640, 360);
	CHECK(report.label() == "640x360");
	CHECK_FALSE(report.tooltip().contains("nits"));
	report.hdr = true;
	report.max_linear = 2.5f;
	report.max_luminance = 1000.0f;
	CHECK(report.label() == "640x360 HDR (2.50)");
	CHECK(report.tooltip().contains("Maximum luminance: 1000 nits"));
}

TEST_CASE("[Editor][GameViewRules] Window arguments give way to the editor") {
	List<String> command = command_line({ "--path", "game", "-f", "--position", "0,0", "--resolution", "800x600", "--", "-f", "--screen", "1" });
	GameViewLaunch::strip_window_arguments(command);
	CHECK(listed(command) == Vector<String>({ "--path", "game", "--", "-f", "--screen", "1" }));

	GameViewLaunch::insert_embed_arguments(command, 42, Rect2i(10, 20, 640, 360));
	Vector<String> expected = { "--path", "game", "--wid", "42" };
#ifdef MACOS_ENABLED
	expected.push_back("--embedded");
#endif
	expected.append_array({ "--position", "10,20", "--resolution", "640x360", "--", "-f", "--screen", "1" });
	CHECK(listed(command) == expected);
}

TEST_CASE("[Editor][GameViewRules] Without game arguments the window ones go last") {
	List<String> command = command_line({ "--maximized" });
	GameViewLaunch::strip_window_arguments(command);
	CHECK(command.is_empty());
	GameViewLaunch::insert_embed_arguments(command, 7, Rect2i(0, 0, 1, 1));
	CHECK(command.front()->get() == "--wid");
	CHECK(command.back()->get() == "1x1");
}

} // namespace TestGameViewRules

#endif // TOOLS_ENABLED
