/**************************************************************************/
/*  test_tab_bar.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tab_bar)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/stage/stage.h"
#include "scene/ui/tab_bar.h"
#include "tests/display_system_mock.h"
#include "tests/scene/tab_checks.h"
#include "tests/signal_watcher.h"
#include "tests/test_tools.h"

namespace TestTabBar {

using ScopedBar = ScopedTabs<TabBar>;
using WatchedBar = WatchedTabs<TabBar>;

void add_tabs(TabBar *in_bar, std::initializer_list<const char *> in_titles) {
	for (const char *title : in_titles) {
		in_bar->add_tab(title);
	}
}

Vector<Rect2> get_rects(const TabBar *in_bar) {
	Vector<Rect2> rects;
	for (int i = 0; i < in_bar->get_tab_count(); i++) {
		rects.push_back(in_bar->get_tab_rect(i));
	}
	return rects;
}

void press_left(const Point2 &in_pos) {
	SEND_GUI_MOUSE_BUTTON_EVENT(in_pos, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
}

void release_left(const Point2 &in_pos) {
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(in_pos, MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
}

void move_with_left(const Point2 &in_pos) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_pos, MouseButtonMask::LEFT, Key::NONE);
}

void hover_at(const Point2 &in_pos) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_pos, MouseButtonMask::NONE, Key::NONE);
}

using SelectStep = bool (TabBar::*)();
const SelectStep BOTH_SCANS[] = { &TabBar::select_next_available, &TabBar::select_previous_available };

// Five tabs where tab 1 is disabled and tab 3 is hidden. Only tabs 0, 2 and 4 can be reached by a scan.
struct ScanScene {
	WatchedBar bar;

	ScanScene() {
		bar.attach();
		add_tabs(bar.get(), { "p", "q", "r", "s", "t" });
		bar->set_tab_disabled(1, true);
		bar->set_tab_hidden(3, true);
	}
};

// Walks the scan from the start tab through every stop. A further step must fail and change nothing.
void expect_walk(ScopedBar &in_bar, SelectStep in_scan, int in_start, std::initializer_list<int> in_stops) {
	in_bar->set_current_tab(in_start);
	DROP_TAB_SWITCH_SIGNALS();

	int previous = in_start;
	int current = in_start;
	for (int stop : in_stops) {
		INFO("stop at tab " << stop);
		CHECK((in_bar.get()->*in_scan)());
		EXPECT_CURRENT_AND_PREVIOUS(in_bar, stop, current);
		EXPECT_TAB_SWITCHED(stop);
		previous = current;
		current = stop;
	}

	CHECK_FALSE((in_bar.get()->*in_scan)());
	EXPECT_CURRENT_AND_PREVIOUS(in_bar, current, previous);
	EXPECT_NO_TAB_SWITCH();
}

void expect_scans_fail(ScopedBar &in_bar, int in_current, int in_previous) {
	DROP_TAB_SWITCH_SIGNALS();
	for (const SelectStep scan : BOTH_SCANS) {
		CHECK_FALSE((in_bar.get()->*scan)());
		EXPECT_CURRENT_AND_PREVIOUS(in_bar, in_current, in_previous);
		EXPECT_NO_TAB_SWITCH();
	}
}

TEST_CASE("[Stage][TabBar] A new bar has no tabs") {
	WatchedBar bar;
	bar.attach();

	EXPECT_TABS(bar, 0, -1, -1);
}

TEST_CASE("[Stage][TabBar] The first tab is selected when deselection is off") {
	WatchedBar bar;
	bar.attach();
	bar->set_deselect_enabled(false);

	bar->add_tab("alpha");
	EXPECT_TABS(bar, 1, 0, -1);
	EXPECT_TAB_SWITCHED(0);

	bar->add_tab("beta");
	EXPECT_TABS(bar, 2, 0, -1);
	EXPECT_NO_TAB_SWITCH();

	bar->add_tab("gamma");
	EXPECT_TABS(bar, 3, 0, -1);
	EXPECT_NO_TAB_SWITCH();

	EXPECT_PLAIN_TAB(bar, 0, "alpha", "");
	EXPECT_PLAIN_TAB(bar, 1, "beta", "");
	EXPECT_PLAIN_TAB(bar, 2, "gamma", "");
}

TEST_CASE("[Stage][TabBar] No tab is selected by adding tabs when deselection is on") {
	WatchedBar bar;
	bar.attach();
	bar->set_deselect_enabled(true);

	bar->add_tab("alpha");
	EXPECT_TABS(bar, 1, -1, -1);
	EXPECT_NO_TAB_SWITCH();

	bar->add_tab("beta");
	EXPECT_TABS(bar, 2, -1, -1);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabBar] set_tab_count adds blank tabs and trims from the end") {
	WatchedBar bar;
	bar.attach();

	bar->set_tab_count(3);
	EXPECT_TABS(bar, 3, 0, -1);
	EXPECT_NO_TAB_SWITCH();
	for (int i = 0; i < 3; i++) {
		INFO("tab " << i);
		EXPECT_PLAIN_TAB(bar, i, "", "");
	}

	const char *titles[] = { "north", "east", "south" };
	for (int i = 0; i < 3; i++) {
		bar->set_tab_title(i, titles[i]);
	}

	bar->set_tab_count(2);
	EXPECT_TABS(bar, 2, 0, -1);
	EXPECT_TAB_TITLE(bar, 0, "north");
	EXPECT_TAB_TITLE(bar, 1, "east");

	bar->set_tab_count(0);
	EXPECT_TABS(bar, 0, -1, -1);
}

TEST_CASE("[Stage][TabBar] clear_tabs leaves nothing selected and reports nothing") {
	WatchedBar bar;
	bar.attach();
	bar->set_tab_count(2);
	EXPECT_TABS(bar, 2, 0, -1);
	DROP_TAB_SWITCH_SIGNALS();

	bar->clear_tabs();
	EXPECT_TABS(bar, 0, -1, -1);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabBar] Removing tabs before and after the current one keeps it selected") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "one", "two", "three" });
	bar->set_current_tab(1);
	EXPECT_TABS(bar, 3, 1, 0);
	DROP_TAB_SWITCH_SIGNALS();

	bar->remove_tab(0);
	EXPECT_TAB_COUNT(bar, 2);
	EXPECT_TAB_TITLE(bar, 0, "two");
	EXPECT_TAB_TITLE(bar, 1, "three");
	EXPECT_CURRENT_AND_PREVIOUS(bar, 0, 0);
	EXPECT_NO_TAB_SWITCH();

	bar->remove_tab(1);
	EXPECT_TAB_COUNT(bar, 1);
	EXPECT_TAB_TITLE(bar, 0, "two");
	EXPECT_CURRENT_AND_PREVIOUS(bar, 0, 0);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabBar] Removing the only tab reports a change to no tab") {
	WatchedBar bar;
	bar.attach();
	bar->add_tab("solo");
	DROP_TAB_SWITCH_SIGNALS();

	bar->remove_tab(0);
	EXPECT_TABS(bar, 0, -1, -1);
	EXPECT_TAB_CHANGED_ONLY(-1);
}

TEST_CASE("[Stage][TabBar] Removing the current tab selects its neighbor") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "one", "two", "three" });
	bar->set_current_tab(1);
	bar->set_current_tab(2);
	EXPECT_TABS(bar, 3, 2, 1);
	DROP_TAB_SWITCH_SIGNALS();

	bar->remove_tab(2);
	EXPECT_TABS(bar, 2, 1, 1);
	EXPECT_TAB_CHANGED_ONLY(1);
}

TEST_CASE("[Stage][TabBar] move_tab reorders the titles and the current tab follows") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "red", "green", "blue" });
	bar->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
	DROP_TAB_SWITCH_SIGNALS();

	struct Move {
		int from;
		int to;
		const char *order[3];
		int current;
		int previous;
	};
	const Move moves[] = {
		// Moving a tab onto its own place changes nothing.
		{ 0, 0, { "red", "green", "blue" }, 1, 0 },
		{ 0, 2, { "green", "blue", "red" }, 0, 2 },
		{ 1, 0, { "blue", "green", "red" }, 1, 2 },
	};
	for (const Move &move : moves) {
		INFO("move " << move.from << " to " << move.to);
		bar->move_tab(move.from, move.to);
		for (int i = 0; i < 3; i++) {
			EXPECT_TAB_TITLE(bar, i, move.order[i]);
		}
		EXPECT_CURRENT_AND_PREVIOUS(bar, move.current, move.previous);
		EXPECT_NO_TAB_SWITCH();
	}
}

TEST_CASE("[Stage][TabBar] set_current_tab reports a switch only when the tab changes") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "one", "two", "three" });
	EXPECT_CURRENT_AND_PREVIOUS(bar, 0, -1);
	EXPECT_TAB_SWITCHED(0);

	bar->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
	EXPECT_TAB_SWITCHED(1);

	// Selecting the current tab again still counts as a selection.
	bar->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 1);
	SIGNAL_CHECK("tab_selected", { { 1 } });
	SIGNAL_CHECK_FALSE("tab_changed");
}

TEST_CASE("[Stage][TabBar] set_current_tab rejects an index outside the tabs") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "one", "two", "three" });
	bar->set_current_tab(1);
	DROP_TAB_SWITCH_SIGNALS();

	MUTE_ERROR_PRINTING;
	for (int bad_index : { -5, 5 }) {
		INFO("index " << bad_index);
		bar->set_current_tab(bad_index);
		EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
		EXPECT_NO_TAB_SWITCH();
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][TabBar] Turning deselection on keeps the tab and -1 then clears it") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "one", "two", "three" });
	DROP_TAB_SWITCH_SIGNALS();

	bar->set_deselect_enabled(true);
	CHECK(bar->get_deselect_enabled());
	EXPECT_CURRENT_AND_PREVIOUS(bar, 0, -1);
	EXPECT_NO_TAB_SWITCH();

	bar->set_current_tab(-1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, -1, 0);
	EXPECT_TAB_SWITCHED(-1);
}

TEST_CASE("[Stage][TabBar] Tabs added after a deselect stay deselected") {
	WatchedBar bar;
	bar.attach();
	bar->set_deselect_enabled(true);
	bar->add_tab("old");
	bar->set_current_tab(0);
	bar->set_current_tab(-1);

	bar->clear_tabs();
	EXPECT_CURRENT_AND_PREVIOUS(bar, -1, -1);
	DROP_TAB_SWITCH_SIGNALS();

	add_tabs(bar.get(), { "one", "two", "three" });
	EXPECT_TABS(bar, 3, -1, -1);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabBar] Turning deselection off selects the first tab") {
	WatchedBar bar;
	bar.attach();
	bar->set_deselect_enabled(true);
	add_tabs(bar.get(), { "one", "two", "three" });
	bar->set_current_tab(0);
	bar->set_current_tab(-1);
	DROP_TAB_SWITCH_SIGNALS();

	bar->set_deselect_enabled(false);
	CHECK_FALSE(bar->get_deselect_enabled());
	EXPECT_CURRENT_AND_PREVIOUS(bar, 0, -1);
	EXPECT_TAB_SWITCHED(0);

	// With deselection off the current tab cannot be cleared.
	MUTE_ERROR_PRINTING;
	bar->set_current_tab(-1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, 0, -1);
	EXPECT_NO_TAB_SWITCH();
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][TabBar] Turning deselection off skips disabled and hidden tabs") {
	WatchedBar bar;
	bar.attach();
	bar->set_deselect_enabled(true);
	add_tabs(bar.get(), { "one", "two", "three" });
	bar->set_tab_disabled(0, true);
	bar->set_tab_hidden(1, true);
	bar->set_current_tab(-1);
	DROP_TAB_SWITCH_SIGNALS();

	bar->set_deselect_enabled(false);
	EXPECT_CURRENT_AND_PREVIOUS(bar, 2, -1);
	EXPECT_TAB_SWITCHED(2);
}

TEST_CASE("[Stage][TabBar] Hiding a tab closes its gap and keeps the selection") {
	WatchedBar bar;
	bar.attach();
	bar->set_clip_tabs(false);
	add_tabs(bar.get(), { "first", "second", "third" });
	bar->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
	CHECK_FALSE(bar->is_tab_hidden(1));
	DROP_TAB_SWITCH_SIGNALS();
	deliver_messages();
	const Vector<Rect2> shown = get_rects(bar.get());

	bar->set_tab_hidden(1, true);
	CHECK(bar->is_tab_hidden(1));
	EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
	EXPECT_NO_TAB_SWITCH();

	// The third tab moves into the hidden tab's place.
	deliver_messages();
	CHECK(bar->get_tab_rect(0).position == shown[0].position);
	CHECK(bar->get_tab_rect(2).position == shown[1].position);

	bar->set_tab_hidden(1, false);
	CHECK_FALSE(bar->is_tab_hidden(1));
	EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
	EXPECT_NO_TAB_SWITCH();

	deliver_messages();
	for (int i = 0; i < 3; i++) {
		INFO("tab " << i);
		CHECK(bar->get_tab_rect(i).position == shown[i].position);
	}
}

TEST_CASE("[Stage][TabBar] Disabling a tab keeps the selection") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "one", "two", "three" });
	CHECK_FALSE(bar->is_tab_disabled(1));
	bar->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
	DROP_TAB_SWITCH_SIGNALS();

	for (bool disabled : { true, false }) {
		bar->set_tab_disabled(1, disabled);
		CHECK(bar->is_tab_disabled(1) == disabled);
		EXPECT_CURRENT_AND_PREVIOUS(bar, 1, 0);
		EXPECT_NO_TAB_SWITCH();
	}
}

TEST_CASE("[Stage][TabBar] select_next_available skips tabs that cannot be selected") {
	ScanScene scene;

	expect_walk(scene.bar, &TabBar::select_next_available, 0, { 2, 4 });
}

TEST_CASE("[Stage][TabBar] select_previous_available skips tabs that cannot be selected") {
	ScanScene scene;

	expect_walk(scene.bar, &TabBar::select_previous_available, 4, { 2, 0 });
}

TEST_CASE("[Stage][TabBar] A scan fails when the current tab is the only one that can be selected") {
	WatchedBar bar;
	bar.attach();
	add_tabs(bar.get(), { "only", "off", "gone" });
	bar->set_tab_disabled(1, true);
	bar->set_tab_hidden(2, true);
	bar->set_current_tab(0);

	expect_scans_fail(bar, 0, 0);
}

TEST_CASE("[Stage][TabBar] A scan fails when no tab can be selected") {
	WatchedBar bar;
	bar.attach();
	bar->set_deselect_enabled(true);
	add_tabs(bar.get(), { "off", "gone" });
	bar->set_tab_disabled(0, true);
	bar->set_tab_hidden(1, true);
	bar->set_current_tab(0);
	bar->set_current_tab(-1);

	expect_scans_fail(bar, -1, 0);
}

TEST_CASE("[Stage][TabBar] A scan fails on a bar without tabs") {
	WatchedBar bar;
	bar.attach();

	expect_scans_fail(bar, -1, -1);
}

TEST_CASE("[Stage][TabBar] A current tab chosen before the tabs exist applies once") {
	WatchedBar bar;
	bar->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, -1, -1);
	EXPECT_NO_TAB_SWITCH();

	bar->set_tab_count(2);
	EXPECT_TABS(bar, 2, 1, 0);
	EXPECT_TAB_SWITCHED(1);

	// The early choice is used up, so a later out of range request is an error.
	MUTE_ERROR_PRINTING;
	bar->set_current_tab(2);
	EXPECT_TABS(bar, 2, 1, 0);
	EXPECT_NO_TAB_SWITCH();

	bar->set_tab_count(3);
	EXPECT_TABS(bar, 3, 1, 0);
	EXPECT_NO_TAB_SWITCH();
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][TabBar] Tabs select the first one when no early choice was made") {
	WatchedBar bar;
	EXPECT_CURRENT_AND_PREVIOUS(bar, -1, -1);

	bar->set_tab_count(2);
	EXPECT_TABS(bar, 2, 0, -1);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabBar] An early choice outside the coming tabs is dropped with an error") {
	WatchedBar bar;
	bar->set_current_tab(100);
	EXPECT_CURRENT_AND_PREVIOUS(bar, -1, -1);
	EXPECT_NO_TAB_SWITCH();

	// The error is printed when the tabs arrive, as if set_current_tab had been called then.
	MUTE_ERROR_PRINTING;
	bar->set_tab_count(2);
	EXPECT_TABS(bar, 2, 0, -1);
	EXPECT_NO_TAB_SWITCH();
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][TabBar] An early choice is lost when the bar enters the tree first") {
	WatchedBar bar;
	bar->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(bar, -1, -1);
	EXPECT_NO_TAB_SWITCH();

	bar.attach();
	EXPECT_TABS(bar, 0, -1, -1);
	EXPECT_NO_TAB_SWITCH();

	bar->set_tab_count(2);
	EXPECT_TABS(bar, 2, 0, -1);
	EXPECT_NO_TAB_SWITCH();
}

// Three tabs of different widths, laid out at their natural size.
struct LayoutScene {
	WatchedBar bar;
	Size2 natural_size;
	Vector<Rect2> natural_rects;

	LayoutScene() {
		bar.attach();
		bar->set_clip_tabs(false);
		add_tabs(bar.get(), { "one", "two ", "three   " });
		deliver_messages();
		natural_size = bar->get_size();
		natural_rects = get_rects(bar.get());
	}

	// Room that the scroll buttons take from a clipped bar.
	float get_scroll_buttons_width() const {
		return bar->get_theme_icon("decrement_icon")->get_width() + bar->get_theme_icon("increment_icon")->get_width();
	}
};

TEST_CASE("[Stage][TabBar] Tabs sit side by side and fill the bar") {
	LayoutScene scene;
	const Vector<Rect2> &rects = scene.natural_rects;

	float next_x = 0;
	for (int i = 0; i < 3; i++) {
		INFO("tab " << i);
		CHECK(rects[i].position.x == next_x);
		CHECK(rects[i].position.y == 0);
		CHECK(rects[i].size.x > 0);
		CHECK(rects[i].size.y == rects[0].size.y);
		next_x += rects[i].size.x;
	}
	CHECK(next_x == scene.natural_size.x);
}

TEST_CASE("[Stage][TabBar] Alignment places the run of tabs in the free space") {
	LayoutScene scene;
	const float run_width = scene.natural_size.x;
	scene.bar->set_size(Size2(run_width + 100, scene.natural_size.y));
	const float bar_width = scene.bar->get_size().x;

	struct Row {
		TabBar::AlignmentMode mode;
		float first_x;
	};
	const Row rows[] = {
		{ TabBar::ALIGNMENT_LEFT, 0 },
		{ TabBar::ALIGNMENT_RIGHT, bar_width - run_width },
		{ TabBar::ALIGNMENT_CENTER, bar_width / 2 - run_width / 2 },
	};
	for (const Row &row : rows) {
		INFO("alignment " << int(row.mode));
		scene.bar->set_tab_alignment(row.mode);
		deliver_messages();
		CHECK(scene.bar->get_tab_alignment() == row.mode);

		float next_x = row.first_x;
		for (int i = 0; i < 3; i++) {
			const Rect2 rect = scene.bar->get_tab_rect(i);
			CHECK(rect.position.x == next_x);
			next_x += rect.size.x;
		}
	}
}

TEST_CASE("[Stage][TabBar] Without clipping the bar is as wide as all of its tabs") {
	LayoutScene scene;
	const Vector<Rect2> &rects = scene.natural_rects;

	CHECK_FALSE(scene.bar->get_clip_tabs());
	CHECK(scene.bar->get_tab_offset() == 0);
	CHECK(scene.bar->get_minimum_size() == scene.bar->get_size());
	CHECK(scene.bar->get_size().x == rects[0].size.x + rects[1].size.x + rects[2].size.x);
	CHECK(scene.bar->get_size().y == MAX(rects[0].size.y, MAX(rects[1].size.y, rects[2].size.y)));
}

TEST_CASE("[Stage][TabBar] With clipping the bar needs room for its widest tab and the scroll buttons") {
	LayoutScene scene;
	const Vector<Rect2> &rects = scene.natural_rects;

	scene.bar->set_clip_tabs(true);
	CHECK(scene.bar->get_clip_tabs());
	deliver_messages();
	CHECK(scene.bar->get_tab_offset() == 0);

	const float widest = MAX(rects[0].size.x, MAX(rects[1].size.x, rects[2].size.x));
	const float needed_width = scene.get_scroll_buttons_width() + widest;
	CHECK(scene.bar->get_minimum_size().x == needed_width);
	CHECK(scene.bar->get_minimum_size().y == scene.natural_size.y);
	CHECK(scene.bar->get_size().x == needed_width);
	CHECK(scene.bar->get_size().y == scene.natural_size.y);
}

TEST_CASE("[Stage][TabBar] ensure_tab_visible scrolls only as far as needed") {
	LayoutScene scene;
	TabBar *bar = scene.bar.get();
	const Vector<Rect2> &rects = scene.natural_rects;
	bar->set_scroll_to_selected(false);
	bar->set_clip_tabs(true);

	// Room for the last two tabs and the scroll buttons, so the first tab is clipped once scrolled.
	bar->set_size(Size2(rects[2].size.x + rects[1].size.x + scene.get_scroll_buttons_width(), scene.natural_size.y));
	deliver_messages();
	CHECK(bar->get_tab_offset() == 0);
	CHECK(bar->get_offset_buttons_visible());

	const auto expect_second_tab_leads = [&]() {
		CHECK(bar->get_tab_offset() == 1);
		CHECK(bar->get_tab_rect(1).position.x == 0);
		CHECK(bar->get_tab_rect(2).position.x == rects[1].size.x);
	};

	bar->ensure_tab_visible(2);
	expect_second_tab_leads();

	bar->set_tab_offset(2);
	CHECK(bar->get_tab_offset() == 2);
	CHECK(bar->get_tab_rect(2).position.x == 0);

	bar->ensure_tab_visible(1);
	expect_second_tab_leads();

	// A tab that is already in view does not scroll the bar.
	bar->ensure_tab_visible(2);
	expect_second_tab_leads();
}

TEST_CASE("[Stage][TabBar] tab_separation pushes each later tab one gap further right") {
	LayoutScene scene;
	TabBar *bar = scene.bar.get();
	bar->set_tab_alignment(TabBar::ALIGNMENT_LEFT);

	bar->add_theme_constant_override("tab_separation", 0);
	deliver_messages();
	const Vector<Rect2> tight = get_rects(bar);
	CHECK(tight[1].position.x == tight[0].position.x + tight[0].size.x);
	CHECK(tight[2].position.x == tight[1].position.x + tight[1].size.x);

	const int gap = 20;
	bar->add_theme_constant_override("tab_separation", gap);
	deliver_messages();
	const Vector<Rect2> spaced = get_rects(bar);
	for (int i = 0; i < 3; i++) {
		INFO("tab " << i);
		CHECK(spaced[i].position.x == tight[i].position.x + gap * i);
	}

	// The bar has one gap between each pair of tabs.
	const float tabs_width = tight[0].size.x + tight[1].size.x + tight[2].size.x;
	CHECK(bar->get_minimum_size().x == tabs_width + gap * 2);
}

TEST_CASE("[Stage][TabBar] A hidden tab takes its separation with it") {
	WatchedBar bar;
	bar.attach();
	bar->set_tab_alignment(TabBar::ALIGNMENT_LEFT);
	bar->set_clip_tabs(false);
	const int gap = 20;
	bar->add_theme_constant_override("tab_separation", gap);
	add_tabs(bar.get(), { "x", "y", "z" });
	deliver_messages();

	Vector<Rect2> rects = get_rects(bar.get());
	CHECK(rects[1].position.x == rects[0].position.x + rects[0].size.x + gap);
	CHECK(rects[2].position.x == rects[1].position.x + rects[1].size.x + gap);

	bar->set_tab_hidden(1, true);
	deliver_messages();

	// Only one gap is left between the two tabs that are shown.
	rects = get_rects(bar.get());
	CHECK(rects[2].position.x == rects[0].position.x + rects[0].size.x + gap);
}

// A wide bar with three tabs whose texts are short, medium and long.
struct SizingScene {
	WatchedBar bar;
	float small_width = 0;
	float medium_width = 0;
	float large_width = 0;

	SizingScene() {
		bar.attach();
		bar->set_tab_alignment(TabBar::ALIGNMENT_LEFT);
		bar->set_clip_tabs(false);
		bar->set_size(Size2(1000, 100));
		add_tabs(bar.get(), { "S", "Medium", "Large Text" });
		deliver_messages();
		small_width = bar->get_tab_rect(0).size.x;
		medium_width = bar->get_tab_rect(1).size.x;
		large_width = bar->get_tab_rect(2).size.x;
	}

	void use_sizing(TabBar::SizingMode in_mode) {
		bar->set_tab_sizing(in_mode);
		deliver_messages();
	}

	float get_width(int in_tab) const { return bar->get_tab_rect(in_tab).size.x; }
};

TEST_CASE("[Stage][TabBar] Fit content sizes each tab by its text") {
	SizingScene scene;

	CHECK(scene.bar->get_tab_sizing() == TabBar::TAB_SIZING_FIT_CONTENT);
	CHECK(scene.small_width < scene.medium_width);
	CHECK(scene.medium_width < scene.large_width);
}

TEST_CASE("[Stage][TabBar] Uniform sizing gives every tab the widest width") {
	SizingScene scene;

	scene.use_sizing(TabBar::TAB_SIZING_UNIFORM);
	for (int i = 0; i < 3; i++) {
		INFO("tab " << i);
		CHECK(scene.get_width(i) == scene.large_width);
	}
}

TEST_CASE("[Stage][TabBar] Justify sizing fills the bar and keeps the order of widths") {
	SizingScene scene;

	scene.use_sizing(TabBar::TAB_SIZING_JUSTIFY);
	CHECK(scene.get_width(0) < scene.get_width(1));
	CHECK(scene.get_width(1) < scene.get_width(2));
	// The bar is 1000 pixels wide, so even the shortest tab grows.
	CHECK(scene.get_width(0) > scene.small_width);
}

TEST_CASE("[Stage][TabBar] Expand sizing shares the free width equally") {
	SizingScene scene;

	scene.use_sizing(TabBar::TAB_SIZING_EXPAND);
	// A pixel of slack covers rounding in the split.
	CHECK(Math::abs(scene.get_width(0) - scene.get_width(1)) <= 1.0f);
	CHECK(Math::abs(scene.get_width(1) - scene.get_width(2)) <= 1.0f);
	CHECK(scene.get_width(0) > scene.large_width);
	CHECK(scene.get_width(0) + scene.get_width(1) + scene.get_width(2) > 900.0f);
}

TEST_CASE("[Stage][TabBar] Separation is taken out of the width that expand sizing shares") {
	WatchedBar bar;
	bar.attach();
	bar->set_size(Size2(200, 50));
	bar->set_tab_sizing(TabBar::TAB_SIZING_EXPAND);
	add_tabs(bar.get(), { "1", "2" });
	deliver_messages();

	struct Row {
		int gap;
		float tab_width;
	};
	// Two tabs and one gap share 200 pixels.
	const Row rows[] = { { 0, 100.0f }, { 50, 75.0f } };
	for (const Row &row : rows) {
		INFO("gap " << row.gap);
		bar->add_theme_constant_override("tab_separation", row.gap);
		deliver_messages();

		const Rect2 first = bar->get_tab_rect(0);
		CHECK(Math::is_equal_approx(first.size.x, real_t(row.tab_width)));
		CHECK(bar->get_tab_rect(1).position.x == first.size.x + row.gap);
	}
}

TEST_CASE("[Stage][TabBar] A maximum tab width caps every sizing mode") {
	WatchedBar bar;
	bar.attach();
	bar->set_size(Size2(1000, 50));
	bar->add_tab("This is a very long tab title that should exceed 200px");
	deliver_messages();
	const float natural_width = bar->get_tab_rect(0).size.x;

	const int cap = 200;
	bar->set_max_tab_width(cap);
	deliver_messages();
	CHECK(natural_width > cap);

	for (TabBar::SizingMode mode : { TabBar::TAB_SIZING_FIT_CONTENT, TabBar::TAB_SIZING_UNIFORM, TabBar::TAB_SIZING_JUSTIFY, TabBar::TAB_SIZING_EXPAND }) {
		INFO("sizing mode " << int(mode));
		bar->set_tab_sizing(mode);
		deliver_messages();
		CHECK(bar->get_tab_rect(0).size.x == cap);
	}
}

// A bar with a custom width range. The bar sizes itself between the two limits.
void fill_limited_bar(TabBar *in_bar, int in_tab_count, real_t in_max_width) {
	in_bar->set_clip_tabs(true);
	in_bar->set_custom_maximum_size(Size2(in_max_width, -1));
	in_bar->set_custom_minimum_size(Size2(25, 0));
	for (int i = 0; i < in_tab_count; i++) {
		in_bar->add_tab("Tab title that fits in the bar");
	}
}

struct LimitedBars {
	ScopedBar one_tab;
	ScopedBar three_tabs;

	explicit LimitedBars(real_t in_max_width) {
		one_tab.attach();
		three_tabs.attach();
		fill_limited_bar(one_tab.get(), 1, in_max_width);
		fill_limited_bar(three_tabs.get(), 3, in_max_width);
		Stage::get_singleton()->process(0);
	}

	void limit_width(real_t in_max_width) {
		one_tab->set_custom_maximum_size(Size2(in_max_width, -1));
		three_tabs->set_custom_maximum_size(Size2(in_max_width, -1));
		Stage::get_singleton()->process(0);
	}
};

TEST_CASE("[Stage][TabBar] A bar grows with its tabs up to the maximum width") {
	const real_t max_width = 1000;
	LimitedBars bars(max_width);

	CHECK(bars.three_tabs->get_size().width > bars.one_tab->get_size().width);
	CHECK(bars.three_tabs->get_size().width <= max_width);
	CHECK_FALSE(bars.three_tabs->get_offset_buttons_visible());
}

TEST_CASE("[Stage][TabBar] A bar that cannot show every tab clips the rest and shows scroll buttons") {
	LimitedBars bars(1000);
	TabBar *three = bars.three_tabs.get();

	// One pixel more than the first two tabs, one gap and the scroll buttons.
	const real_t gap = three->get_theme_constant("tab_separation");
	const real_t buttons_width = three->get_theme_icon("decrement_icon")->get_width() + three->get_theme_icon("increment_icon")->get_width();
	const real_t two_tabs_width = three->get_tab_rect(0).size.width + three->get_tab_rect(1).size.width;
	const real_t limit = two_tabs_width + gap + buttons_width + 1;
	bars.limit_width(limit);

	CHECK(three->get_size().width > bars.one_tab->get_size().width);
	CHECK(three->get_size().width <= limit);
	CHECK(three->get_offset_buttons_visible());
	// The second tab is in view and the third is clipped away at the origin.
	CHECK(three->get_tab_rect(1).position.x > 0);
	CHECK(three->get_tab_rect(2).position.x == 0);
}

const char *const MOUSE_SIGNALS[] = {
	"active_tab_rearranged",
	"tab_button_pressed",
	"tab_clicked",
	"tab_close_pressed",
	"tab_hovered",
};

// Three tabs at their natural size. The switch signals and the mouse signals are watched.
struct MouseScene {
	WatchedBar bar;
	Vector<Rect2> rects;

	MouseScene() {
		bar.attach();
		bar->set_clip_tabs(false);
		add_tabs(bar.get(), { "left", "middle", "right" });
		deliver_messages();
		rects = get_rects(bar.get());
		// Adding the first tab selected it, which is not part of what the mouse does.
		DROP_TAB_SWITCH_SIGNALS();
		for (const char *name : MOUSE_SIGNALS) {
			SIGNAL_WATCH(bar.get(), name);
		}
	}

	// WatchedBar cannot be copied, so neither can the scene.
	~MouseScene() {
		for (const char *name : MOUSE_SIGNALS) {
			SIGNAL_UNWATCH(bar.get(), name);
		}
	}

	// Presses the tab and moves over the drop point. Dragging starts on the first motion.
	void drag_tab_over(int in_tab, const Point2 &in_over) {
		press_left(rects[in_tab].position);
		move_with_left(in_over);
	}

	void expect_dragging(bool in_dragging) const {
		CHECK(bar->get_viewport()->gui_is_dragging() == in_dragging);
	}
};

void expect_titles(const TabBar *in_bar, std::initializer_list<const char *> in_titles) {
	CHECK(in_bar->get_tab_count() == int(in_titles.size()));
	int index = 0;
	for (const char *title : in_titles) {
		if (index < in_bar->get_tab_count()) {
			EXPECT_TAB_TITLE(in_bar, index, title);
		}
		index++;
	}
}

// A rearranged tab is reported and selected at its new place. No `tab_changed` follows,
// because grabbing the tab already made it current.
void expect_rearranged_to(int in_index) {
	SIGNAL_CHECK("active_tab_rearranged", { { in_index } });
	SIGNAL_CHECK("tab_selected", { { in_index } });
	SIGNAL_CHECK_FALSE("tab_changed");
}

TEST_CASE("[Stage][TabBar] Hovering reports the tab under the mouse once") {
	MouseScene scene;
	CHECK(scene.bar->get_hovered_tab() == -1);

	struct Step {
		Point2 at;
		int hovered;
		bool reports;
	};
	const Step steps[] = {
		{ scene.rects[0].position, 0, true },
		{ scene.rects[0].position + Point2(2, 2), 0, false },
		{ scene.rects[1].position, 1, true },
		{ Point2(-1, -1), -1, false },
	};
	for (const Step &step : steps) {
		INFO("hover at " << step.at);
		hover_at(step.at);
		if (step.reports) {
			SIGNAL_CHECK("tab_hovered", { { step.hovered } });
		} else {
			SIGNAL_CHECK_FALSE("tab_hovered");
		}
		CHECK(scene.bar->get_hovered_tab() == step.hovered);
	}
}

TEST_CASE("[Stage][TabBar] Clicking a tab makes it current") {
	MouseScene scene;
	EXPECT_CURRENT_AND_PREVIOUS(scene.bar, 0, -1);

	press_left(scene.rects[1].position);
	EXPECT_CURRENT_AND_PREVIOUS(scene.bar, 1, 0);
	EXPECT_TAB_SWITCHED(1);
	SIGNAL_CHECK("tab_clicked", { { 1 } });

	// A second click on the current tab selects it again without changing it.
	press_left(scene.rects[1].position);
	EXPECT_CURRENT_AND_PREVIOUS(scene.bar, 1, 1);
	SIGNAL_CHECK("tab_clicked", { { 1 } });
	SIGNAL_CHECK("tab_selected", { { 1 } });
	SIGNAL_CHECK_FALSE("tab_changed");
}

TEST_CASE("[Stage][TabBar] Clicking a close button reports it and leaves the tab in place") {
	MouseScene scene;
	TabBar *bar = scene.bar.get();
	bar->set_tab_close_display_policy(TabBar::CLOSE_BUTTON_SHOW_ALWAYS);
	deliver_messages();

	// One pixel inside the button from its top left corner.
	const Size2 close_size = bar->get_theme_icon("close_icon")->get_size();
	const int h_separation = bar->get_theme_constant("h_separation");
	const float margin = bar->get_theme_stylebox("tab_hovered_style")->get_margin(SIDE_RIGHT);
	const Rect2 first = bar->get_tab_rect(0);
	const Point2 button(first.get_end().x - close_size.x - h_separation - margin + 1, first.position.y + (first.size.y - close_size.y) / 2 + 1);

	move_with_left(button);
	press_left(button);
	release_left(button);

	SIGNAL_CHECK("tab_close_pressed", { { 0 } });
	SIGNAL_CHECK_FALSE("tab_clicked");
	SIGNAL_CHECK_FALSE("tab_button_pressed");
	EXPECT_NO_TAB_SWITCH();
	// Closing is left to the owner of the bar.
	EXPECT_TAB_COUNT(bar, 3);
}

TEST_CASE("[Stage][TabBar] A tab does not drag unless rearranging is enabled") {
	MouseScene scene;
	CHECK_FALSE(scene.bar->get_drag_to_rearrange_enabled());

	scene.drag_tab_over(0, scene.rects[1].position);
	SIGNAL_CHECK("tab_selected", { { 0 } });
	SIGNAL_CHECK_FALSE("tab_changed");
	scene.expect_dragging(false);

	release_left(scene.rects[1].position);
	scene.expect_dragging(false);
	expect_titles(scene.bar.get(), { "left", "middle", "right" });
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabBar] Releasing a dragged tab over its own place keeps the order") {
	MouseScene scene;
	scene.bar->set_drag_to_rearrange_enabled(true);
	CHECK(scene.bar->get_drag_to_rearrange_enabled());

	scene.drag_tab_over(0, scene.rects[1].position);
	move_with_left(scene.rects[0].position);
	SIGNAL_CHECK("tab_selected", { { 0 } });
	SIGNAL_CHECK_FALSE("tab_changed");
	scene.expect_dragging(true);

	release_left(scene.rects[0].position);
	scene.expect_dragging(false);
	expect_titles(scene.bar.get(), { "left", "middle", "right" });
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabBar] Dropping on the right half of a tab puts the dragged tab after it") {
	MouseScene scene;
	scene.bar->set_drag_to_rearrange_enabled(true);

	scene.drag_tab_over(0, scene.rects[1].position);
	SIGNAL_CHECK("tab_selected", { { 0 } });
	SIGNAL_CHECK_FALSE("tab_changed");
	scene.expect_dragging(true);

	const Rect2 &over = scene.rects[1];
	release_left(over.position + Point2(over.size.x / 2 + 1, 0));
	scene.expect_dragging(false);
	expect_titles(scene.bar.get(), { "middle", "left", "right" });
	EXPECT_CURRENT_TAB(scene.bar, 1);
	expect_rearranged_to(1);
}

TEST_CASE("[Stage][TabBar] Dragging the last tab to the front selects it and moves it first") {
	MouseScene scene;
	scene.bar->set_drag_to_rearrange_enabled(true);

	// Grabbing the last tab makes it current.
	scene.drag_tab_over(2, scene.rects[0].position);
	EXPECT_TAB_SWITCHED(2);
	scene.expect_dragging(true);

	release_left(scene.rects[0].position);
	scene.expect_dragging(false);
	expect_titles(scene.bar.get(), { "right", "left", "middle" });
	EXPECT_CURRENT_TAB(scene.bar, 0);
	expect_rearranged_to(0);
}

// The scene's bar is the source of a drag and `target` sits beside it. Only the source reports signals.
struct TransferScene : MouseScene {
	ScopedBar target;
	Point2 after_target_tab;

	TransferScene() {
		target.attach();
		target->set_clip_tabs(false);
		target->add_tab("other");
		deliver_messages();
		target->set_position(bar->get_size());
		deliver_messages();

		const Rect2 other = target->get_tab_rect(0);
		after_target_tab = target->get_position() + other.position + Point2(other.size.x / 2 + 1, 0);
		bar->set_drag_to_rearrange_enabled(true);
		bar->set_tabs_rearrange_group(1);
	}

	void allow_transfer() {
		target->set_drag_to_rearrange_enabled(true);
		target->set_tabs_rearrange_group(1);
	}

	// Grabs the first tab and releases it over the point.
	void drop_first_tab_at(const Point2 &in_pos) {
		press_left(rects[0].position);
		move_with_left(rects[0].position + Point2(20, 0));
		move_with_left(in_pos);
		SIGNAL_CHECK("tab_selected", { { 0 } });
		SIGNAL_CHECK_FALSE("tab_changed");
		expect_dragging(true);
		release_left(in_pos);
		expect_dragging(false);
	}

	void expect_refused() const {
		EXPECT_TAB_COUNT(bar, 3);
		EXPECT_TAB_COUNT(target, 1);
		SIGNAL_CHECK_FALSE("active_tab_rearranged");
		EXPECT_NO_TAB_SWITCH();
	}
};

TEST_CASE("[Stage][TabBar] A tab is not dropped on a bar that does not allow dragging") {
	TransferScene scene;
	CHECK_FALSE(scene.target->get_drag_to_rearrange_enabled());

	scene.drop_first_tab_at(scene.after_target_tab);
	scene.expect_refused();
}

TEST_CASE("[Stage][TabBar] A tab from a bar without a rearrange group is not dropped elsewhere") {
	TransferScene scene;
	scene.allow_transfer();
	scene.bar->set_tabs_rearrange_group(-1);

	scene.drop_first_tab_at(scene.after_target_tab);
	scene.expect_refused();
}

TEST_CASE("[Stage][TabBar] A tab is not dropped on a bar in another rearrange group") {
	TransferScene scene;
	scene.allow_transfer();
	scene.target->set_tabs_rearrange_group(2);

	scene.drop_first_tab_at(scene.after_target_tab);
	scene.expect_refused();
}

TEST_CASE("[Stage][TabBar] A tab dropped after the first tab of a matching bar moves over") {
	TransferScene scene;
	scene.allow_transfer();

	scene.drop_first_tab_at(scene.after_target_tab);
	expect_titles(scene.bar.get(), { "middle", "right" });
	expect_titles(scene.target.get(), { "other", "left" });
	EXPECT_CURRENT_TAB(scene.bar, 0);
	EXPECT_CURRENT_TAB(scene.target, 1);
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	// The dragged tab left the source, so only its current tab changes there.
	EXPECT_TAB_CHANGED_ONLY(0);
}

TEST_CASE("[Stage][TabBar] A tab dropped on the start of a matching bar becomes its first tab") {
	TransferScene scene;
	scene.allow_transfer();

	scene.drop_first_tab_at(scene.target->get_position());
	expect_titles(scene.bar.get(), { "middle", "right" });
	expect_titles(scene.target.get(), { "left", "other" });
	EXPECT_CURRENT_TAB(scene.bar, 0);
	EXPECT_CURRENT_TAB(scene.target, 0);
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	EXPECT_TAB_CHANGED_ONLY(0);
}

TEST_CASE("[Stage][TabBar] Drawing the drop mark on an empty bar is harmless") {
	ScopedBar bar;
	bar.attach();

	// A dock hint draws the mark with no tabs to anchor it.
	ErrorDetector errors;
	bar->_draw_tab_drop(bar->get_canvas_item());
	CHECK_FALSE(errors.has_error);
}

// Keyboard navigation and the remaining methods are not covered here.

} // namespace TestTabBar

#endif // ADVANCED_GUI_DISABLED
