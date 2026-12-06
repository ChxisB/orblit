/**************************************************************************/
/*  test_tab_container.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tab_container)

#ifndef ADVANCED_GUI_DISABLED

#include "core/object/object.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/tab_container.h"
#include "tests/display_system_mock.h"
#include "tests/scene/tab_checks.h"
#include "tests/signal_watcher.h"

namespace TestTabContainer {

using ScopedContainer = ScopedTabs<TabContainer>;
using WatchedContainer = WatchedTabs<TabContainer>;

Control *make_page(const char *in_name) {
	Control *page = heap_new(Control);
	page->set_name(in_name);
	return page;
}

// A container with three pages named first, second and third. The pages are not tabs
// until a test adds them, so each test chooses its own order of events.
struct TabScene {
	WatchedContainer container;
	Control *first = make_page("first");
	Control *second = make_page("second");
	Control *third = make_page("third");
	const ObjectID page_ids[3] = { first->get_instance_id(), second->get_instance_id(), third->get_instance_id() };

	// A page that is not a tab has no owner. A page that a container deleted is gone already.
	// Copying is deleted through the container member.
	~TabScene() {
		for (const ObjectID id : page_ids) {
			Object *page = ObjectRegistry::get_instance(id);
			if (page != nullptr) {
				heap_delete(page);
			}
		}
	}

	void add_all() {
		container->add_child(first);
		container->add_child(second);
		container->add_child(third);
	}
};

void press_left(const Point2 &in_pos) {
	SEND_GUI_MOUSE_BUTTON_EVENT(in_pos, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
}

void release_left(const Point2 &in_pos) {
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(in_pos, MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
}

void move_with_left(const Point2 &in_pos) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_pos, MouseButtonMask::LEFT, Key::NONE);
}

Vector<Rect2> get_rects(const TabBar *in_bar) {
	Vector<Rect2> rects;
	for (int i = 0; i < in_bar->get_tab_count(); i++) {
		rects.push_back(in_bar->get_tab_rect(i));
	}
	return rects;
}

TEST_CASE("[Stage][TabContainer] Adding children adds tabs titled by their names") {
	TabScene scene;
	scene.container.attach();
	EXPECT_TABS(scene.container, 0, -1, -1);

	scene.container->add_child(scene.first);
	EXPECT_TABS(scene.container, 1, 0, -1);
	EXPECT_TAB_SWITCHED(0);

	scene.container->add_child(scene.second);
	EXPECT_TABS(scene.container, 2, 0, -1);
	EXPECT_NO_TAB_SWITCH();

	EXPECT_PLAIN_CONTROL_TAB(scene.container, 0, scene.first, "first", "");
	EXPECT_PLAIN_CONTROL_TAB(scene.container, 1, scene.second, "second", "");
}

TEST_CASE("[Stage][TabContainer] Removing the first child moves the other tabs down") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	scene.container->set_current_tab(1);
	EXPECT_TABS(scene.container, 3, 1, 0);
	DROP_TAB_SWITCH_SIGNALS();

	scene.container->remove_child(scene.first);
	EXPECT_TAB_COUNT(scene.container, 2);
	EXPECT_TAB_TITLE(scene.container, 0, "second");
	EXPECT_TAB_TITLE(scene.container, 1, "third");
	CHECK(scene.container->get_tab_idx_from_control(scene.second) == 0);
	CHECK(scene.container->get_tab_idx_from_control(scene.third) == 1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 0, 0);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabContainer] Removing the last child keeps the current tab") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	DROP_TAB_SWITCH_SIGNALS();

	scene.container->remove_child(scene.third);
	EXPECT_TAB_COUNT(scene.container, 2);
	EXPECT_TAB_TITLE(scene.container, 1, "second");
	CHECK(scene.container->get_tab_idx_from_control(scene.second) == 1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 0, -1);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabContainer] Removing the only child clears the current tab") {
	TabScene scene;
	scene.container.attach();
	scene.container->add_child(scene.first);
	DROP_TAB_SWITCH_SIGNALS();

	scene.container->remove_child(scene.first);
	EXPECT_TABS(scene.container, 0, -1, -1);
	EXPECT_TAB_CHANGED_ONLY(-1);
}

TEST_CASE("[Stage][TabContainer] Removing the current child selects the one before it") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	scene.container->set_current_tab(1);
	scene.container->set_current_tab(2);
	EXPECT_TABS(scene.container, 3, 2, 1);
	DROP_TAB_SWITCH_SIGNALS();

	scene.container->remove_child(scene.third);
	EXPECT_TABS(scene.container, 2, 1, 1);
	EXPECT_TAB_CHANGED_ONLY(1);
}

TEST_CASE("[Stage][TabContainer] Moving a child moves its tab and the current tab follows its page") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	scene.container->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 0);
	DROP_TAB_SWITCH_SIGNALS();

	// The first page goes to the end, so the second page is now first.
	scene.container->move_child(scene.first, 2);
	CHECK(scene.container->get_tab_idx_from_control(scene.first) == 2);
	CHECK(scene.container->get_tab_idx_from_control(scene.second) == 0);
	CHECK(scene.container->get_tab_idx_from_control(scene.third) == 1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 0, 2);
	EXPECT_NO_TAB_SWITCH();

	// The third page goes to the front.
	scene.container->move_child(scene.third, 0);
	CHECK(scene.container->get_tab_idx_from_control(scene.first) == 2);
	CHECK(scene.container->get_tab_idx_from_control(scene.second) == 1);
	CHECK(scene.container->get_tab_idx_from_control(scene.third) == 0);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 2);
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabContainer] The current tab decides which page is visible") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 0, -1);
	EXPECT_TAB_SWITCHED(0);
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, true }, { scene.second, false }, { scene.third, false } });

	scene.container->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 0);
	EXPECT_TAB_SWITCHED(1);
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true }, { scene.third, false } });

	// Choosing the current tab again selects it without a change.
	scene.container->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 1);
	SIGNAL_CHECK("tab_selected", { { 1 } });
	SIGNAL_CHECK_FALSE("tab_changed");
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true }, { scene.third, false } });
}

TEST_CASE("[Stage][TabContainer] A current tab out of range is refused") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	scene.container->set_current_tab(1);
	scene.container->set_current_tab(1);
	DROP_TAB_SWITCH_SIGNALS();

	MUTE_ERROR_PRINTING;
	for (int index : { -5, 5 }) {
		INFO("index " << index);
		scene.container->set_current_tab(index);
		EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 1);
		EXPECT_NO_TAB_SWITCH();
		deliver_messages();
		EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true }, { scene.third, false } });
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][TabContainer] Showing a child makes its tab current") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	DROP_TAB_SWITCH_SIGNALS();
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, true }, { scene.second, false }, { scene.third, false } });

	scene.second->show();
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 0);
	EXPECT_TAB_SWITCHED(1);
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true }, { scene.third, false } });
}

TEST_CASE("[Stage][TabContainer] Hiding the current child selects the next tab, or the previous one at the end") {
	TabScene scene;
	scene.container.attach();
	scene.add_all();
	scene.second->show();
	DROP_TAB_SWITCH_SIGNALS();
	deliver_messages();

	scene.second->hide();
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 2, 1);
	EXPECT_TAB_SWITCHED(2);
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, false }, { scene.third, true } });

	scene.third->hide();
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 2);
	EXPECT_TAB_SWITCHED(1);
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true }, { scene.third, false } });
}

TEST_CASE("[Stage][TabContainer] The only child stays visible while deselection is off") {
	TabScene scene;
	scene.container.attach();
	scene.container->add_child(scene.first);
	DROP_TAB_SWITCH_SIGNALS();
	deliver_messages();
	CHECK(scene.first->is_visible());

	scene.first->hide();
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 0, -1);
	EXPECT_NO_TAB_SWITCH();
	deliver_messages();
	CHECK(scene.first->is_visible());
}

TEST_CASE("[Stage][TabContainer] The only child can be hidden once deselection is on") {
	TabScene scene;
	scene.container.attach();
	scene.container->add_child(scene.first);
	scene.container->set_deselect_enabled(true);
	DROP_TAB_SWITCH_SIGNALS();
	deliver_messages();

	scene.first->hide();
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, -1, 0);
	EXPECT_TAB_SWITCHED(-1);
	deliver_messages();
	CHECK_FALSE(scene.first->is_visible());
}

TEST_CASE("[Stage][TabContainer] Children added before entering the tree keep the first one visible") {
	TabScene scene;
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, -1, -1);

	scene.container->add_child(scene.first);
	EXPECT_TABS(scene.container, 1, 0, -1);
	scene.container->add_child(scene.second);
	EXPECT_TABS(scene.container, 2, 0, -1);

	scene.container.attach();
	EXPECT_TABS(scene.container, 2, 0, -1);
	EXPECT_NO_TAB_SWITCH();
	EXPECT_VISIBILITY({ { scene.first, true }, { scene.second, false } });
}

TEST_CASE("[Stage][TabContainer] A current tab chosen before any child applies on entering the tree") {
	TabScene scene;
	// The choice is queued, so the container reports it while its bar has no tabs yet.
	scene.container->set_current_tab(1);
	CHECK(scene.container->get_tab_bar()->get_current_tab() == -1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, -1);
	EXPECT_NO_TAB_SWITCH();

	scene.container->add_child(scene.first);
	EXPECT_TAB_COUNT(scene.container, 1);
	CHECK(scene.container->get_tab_bar()->get_current_tab() == 0);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, -1);

	scene.container->add_child(scene.second);
	EXPECT_TABS(scene.container, 2, 1, -1);
	scene.container->add_child(scene.third);
	EXPECT_TABS(scene.container, 3, 1, -1);
	EXPECT_NO_TAB_SWITCH();

	scene.container.attach();
	EXPECT_TABS(scene.container, 3, 1, 0);
	EXPECT_TAB_SWITCHED(1);
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true }, { scene.third, false } });
}

TEST_CASE("[Stage][TabContainer] A queued current tab beyond the children is dropped on entering the tree") {
	TabScene scene;
	scene.container->set_current_tab(100);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 100, -1);
	EXPECT_NO_TAB_SWITCH();

	scene.container->add_child(scene.first);
	EXPECT_TABS(scene.container, 1, 100, -1);
	scene.container->add_child(scene.second);
	EXPECT_TABS(scene.container, 2, 100, -1);
	EXPECT_NO_TAB_SWITCH();

	// The error is printed on entering the tree, as if set_current_tab had been called then.
	MUTE_ERROR_PRINTING;
	scene.container.attach();
	EXPECT_TABS(scene.container, 2, 0, -1);
	EXPECT_NO_TAB_SWITCH();
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][TabContainer] Child visibility before entering the tree") {
	TabScene scene;

	// A hidden first child is shown, because it is the current tab.
	scene.first->hide();
	scene.container->add_child(scene.first);
	EXPECT_TABS(scene.container, 1, 0, -1);
	deliver_messages();
	CHECK(scene.first->is_visible());

	// A visible second child is hidden, because it is not the current tab.
	scene.container->add_child(scene.second);
	EXPECT_TABS(scene.container, 2, 0, -1);
	deliver_messages();
	EXPECT_VISIBILITY({ { scene.first, true }, { scene.second, false } });

	// Showing it afterwards queues it as the current tab until the tree is entered.
	scene.second->show();
	deliver_messages();
	EXPECT_TABS(scene.container, 2, 1, -1);
	EXPECT_NO_TAB_SWITCH();
	EXPECT_VISIBILITY({ { scene.first, true }, { scene.second, true } });

	scene.container.attach();
	EXPECT_TABS(scene.container, 2, 1, 0);
	EXPECT_TAB_SWITCHED(1);
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true } });
}

TEST_CASE("[Stage][TabContainer] Of a shown child and a chosen tab, the later one wins on entering the tree") {
	TabScene scene;
	scene.add_all();
	deliver_messages();
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 0, -1);

	scene.third->show();
	deliver_messages();
	EXPECT_TABS(scene.container, 3, 2, -1);
	EXPECT_NO_TAB_SWITCH();
	EXPECT_VISIBILITY({ { scene.first, true }, { scene.second, false }, { scene.third, true } });

	scene.container->set_current_tab(1);
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, -1);

	scene.container.attach();
	EXPECT_TABS(scene.container, 3, 1, 0);
	EXPECT_TAB_SWITCHED(1);
	EXPECT_VISIBILITY({ { scene.first, false }, { scene.second, true }, { scene.third, false } });
}

// Anchors and offsets in the order left, top, right, bottom.
struct Edges {
	float anchors[4];
	float offsets[4];
};

void expect_edges(const Control *in_control, const Edges &in_edges) {
	const Side sides[4] = { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM };
	for (int i = 0; i < 4; i++) {
		INFO("side " << i);
		CHECK(in_control->get_anchor(sides[i]) == in_edges.anchors[i]);
		CHECK(in_control->get_offset(sides[i]) == in_edges.offsets[i]);
	}
}

// Three tabs laid out in a container that is in the tree and has been sized.
struct LayoutScene : TabScene {
	float side_margin = 0;
	Size2 container_size;
	Vector<Rect2> tab_rects;
	TabBar *tab_bar = nullptr;
	HBoxContainer *bar_row = nullptr;

	LayoutScene() {
		container.attach();
		container->set_clip_tabs(false);
		add_all();
		deliver_messages();

		side_margin = container->get_theme_constant("side_margin");
		container_size = container->get_size();
		tab_bar = container->get_tab_bar();
		bar_row = container->get_internal_container();
		tab_rects = get_rects(tab_bar);
	}

	float tab_height() const { return tab_rects[0].size.y; }
};

TEST_CASE("[Stage][TabContainer] Tabs sit side by side and fill the width") {
	LayoutScene scene;
	const Vector<Rect2> &rects = scene.tab_rects;
	CHECK(rects.size() == 3);

	CHECK(rects[0].position.x == 0);
	CHECK(rects[1].position.x == rects[0].size.x);
	CHECK(rects[2].position.x == rects[1].position.x + rects[1].size.x);
	CHECK(rects[2].position.x + rects[2].size.x == scene.container_size.x - scene.side_margin);

	for (int i = 0; i < 3; i++) {
		INFO("tab " << i);
		CHECK(rects[i].size.x > 0);
		CHECK(rects[i].position.y == 0);
		CHECK(rects[i].size.y == rects[0].size.y);
	}
}

TEST_CASE("[Stage][TabContainer] Tabs at the top put the bar above the page") {
	LayoutScene scene;
	const float bar_height = scene.tab_height();

	CHECK(scene.container->get_tabs_position() == TabContainer::POSITION_TOP);
	expect_edges(scene.bar_row, { { 0, 0, 1, 0 }, { scene.side_margin, 0, 0, bar_height } });
	expect_edges(scene.first, { { 0, 0, 1, 1 }, { 0, bar_height, 0, 0 } });
}

TEST_CASE("[Stage][TabContainer] Tabs at the bottom put the bar below the page") {
	LayoutScene scene;
	const float bar_height = scene.tab_height();

	scene.container->set_tabs_position(TabContainer::POSITION_BOTTOM);
	CHECK(scene.container->get_tabs_position() == TabContainer::POSITION_BOTTOM);
	deliver_messages();

	expect_edges(scene.bar_row, { { 0, 1, 1, 1 }, { scene.side_margin, -bar_height, 0, 0 } });
	expect_edges(scene.first, { { 0, 0, 1, 1 }, { 0, 0, 0, -bar_height } });
}

TEST_CASE("[Stage][TabContainer] Moving the tabs back to the top restores the first layout") {
	LayoutScene scene;
	const float bar_height = scene.tab_height();

	scene.container->set_tabs_position(TabContainer::POSITION_BOTTOM);
	deliver_messages();
	scene.container->set_tabs_position(TabContainer::POSITION_TOP);
	CHECK(scene.container->get_tabs_position() == TabContainer::POSITION_TOP);
	deliver_messages();

	expect_edges(scene.bar_row, { { 0, 0, 1, 0 }, { scene.side_margin, 0, 0, bar_height } });
	expect_edges(scene.first, { { 0, 0, 1, 1 }, { 0, bar_height, 0, 0 } });
}

// Three tabs in a container that is in the tree, with the mouse positions of its tabs. The
// container's own signals are watched, so every test starts without any pending switch.
struct MouseScene : TabScene {
	float side_margin = 0;
	Vector<Rect2> rects;
	TabBar *tab_bar = nullptr;

	static constexpr const char *WATCHED[] = { "active_tab_rearranged", "tab_clicked" };

	MouseScene() {
		container.attach();
		container->set_clip_tabs(false);
		add_all();
		deliver_messages();

		side_margin = container->get_theme_constant("side_margin");
		tab_bar = container->get_tab_bar();
		rects = get_rects(tab_bar);
		DROP_TAB_SWITCH_SIGNALS();
		for (const char *name : WATCHED) {
			SIGNAL_WATCH(container.get(), name);
		}
	}

	// The watcher holds a pointer to the container, which TabScene cannot copy either.
	~MouseScene() {
		for (const char *name : WATCHED) {
			SIGNAL_UNWATCH(container.get(), name);
		}
	}

	// The tab bar starts after the side margin, so mouse positions are shifted by it.
	Point2 at(const Point2 &in_bar_pos) const { return Point2(side_margin, 0) + in_bar_pos; }

	Point2 over_tab(int in_tab) const { return at(rects[in_tab].position); }

	// A point on the right half of a tab, where a dropped tab goes after it.
	Point2 after_tab(int in_tab) const { return over_tab(in_tab) + Point2(rects[in_tab].size.x / 2 + 1, 0); }

	bool is_dragging() const { return container->get_viewport()->gui_is_dragging(); }

	// Presses a tab and moves over another one. The press selects the grabbed tab again.
	void drag_tab_over(int in_tab, int in_over) {
		press_left(over_tab(in_tab));
		move_with_left(over_tab(in_over));
	}

	// A rearranged tab is reported and selected at its new place. No `tab_changed` follows,
	// because grabbing the tab already made it current.
	void expect_rearranged_to(int in_tab) {
		SIGNAL_CHECK("tab_selected", { { in_tab } });
		SIGNAL_CHECK("active_tab_rearranged", { { in_tab } });
		SIGNAL_CHECK_FALSE("tab_changed");
	}

	void expect_order(const Vector<Control *> &in_pages) {
		EXPECT_TAB_COUNT(container, in_pages.size());
		CHECK(container->get_child_count(false) == in_pages.size());
		for (int i = 0; i < in_pages.size(); i++) {
			INFO("tab " << i);
			CHECK(container->get_tab_idx_from_control(in_pages[i]) == i);
		}
	}
};

TEST_CASE("[Stage][TabContainer] Clicking a tab makes it current") {
	MouseScene scene;
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 0, -1);

	press_left(scene.over_tab(1));
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 0);
	EXPECT_TAB_SWITCHED(1);
	SIGNAL_CHECK("tab_clicked", { { 1 } });
}

TEST_CASE("[Stage][TabContainer] Clicking the current tab selects it without a change") {
	MouseScene scene;
	press_left(scene.over_tab(1));
	DROP_TAB_SWITCH_SIGNALS();
	SIGNAL_DISCARD("tab_clicked");

	press_left(scene.over_tab(1));
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 1);
	SIGNAL_CHECK("tab_clicked", { { 1 } });
	SIGNAL_CHECK("tab_selected", { { 1 } });
	SIGNAL_CHECK_FALSE("tab_changed");
}

TEST_CASE("[Stage][TabContainer] Clicking beside the tabs does nothing") {
	MouseScene scene;
	press_left(scene.over_tab(1));
	DROP_TAB_SWITCH_SIGNALS();
	SIGNAL_DISCARD("tab_clicked");

	press_left(Point2(0, 0));
	EXPECT_CURRENT_AND_PREVIOUS(scene.container, 1, 0);
	EXPECT_NO_TAB_SWITCH();
	SIGNAL_CHECK_FALSE("tab_clicked");
}

TEST_CASE("[Stage][TabContainer] A tab cannot be dragged until rearranging is enabled") {
	MouseScene scene;
	CHECK_FALSE(scene.container->get_drag_to_rearrange_enabled());

	scene.drag_tab_over(0, 1);
	SIGNAL_CHECK("tab_selected", { { 0 } });
	SIGNAL_CHECK_FALSE("tab_changed");
	CHECK_FALSE(scene.is_dragging());

	release_left(scene.over_tab(1));
	CHECK_FALSE(scene.is_dragging());
	scene.expect_order({ scene.first, scene.second, scene.third });
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabContainer] A dragged tab dropped on its own place stays where it is") {
	MouseScene scene;
	scene.container->set_drag_to_rearrange_enabled(true);
	CHECK(scene.container->get_drag_to_rearrange_enabled());

	scene.drag_tab_over(0, 1);
	move_with_left(scene.over_tab(0));
	SIGNAL_CHECK("tab_selected", { { 0 } });
	SIGNAL_CHECK_FALSE("tab_changed");
	CHECK(scene.is_dragging());

	release_left(scene.over_tab(0));
	CHECK_FALSE(scene.is_dragging());
	scene.expect_order({ scene.first, scene.second, scene.third });
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	EXPECT_NO_TAB_SWITCH();
}

TEST_CASE("[Stage][TabContainer] A dragged tab dropped after another tab moves behind it") {
	MouseScene scene;
	scene.container->set_drag_to_rearrange_enabled(true);

	scene.drag_tab_over(0, 1);
	SIGNAL_CHECK("tab_selected", { { 0 } });
	SIGNAL_CHECK_FALSE("tab_changed");
	CHECK(scene.is_dragging());

	release_left(scene.after_tab(1));
	CHECK_FALSE(scene.is_dragging());
	scene.expect_order({ scene.second, scene.first, scene.third });
	scene.expect_rearranged_to(1);
}

TEST_CASE("[Stage][TabContainer] The last tab dragged to the front becomes the first and current tab") {
	MouseScene scene;
	scene.container->set_drag_to_rearrange_enabled(true);

	scene.drag_tab_over(2, 0);
	EXPECT_TAB_SWITCHED(2);
	CHECK(scene.is_dragging());

	release_left(scene.over_tab(0));
	CHECK_FALSE(scene.is_dragging());
	scene.expect_order({ scene.third, scene.first, scene.second });
	scene.expect_rearranged_to(0);
}

// A second container to the right of the first, holding one page. Only the first container's
// signals are watched, because the watcher is keyed by signal name.
struct TransferScene : MouseScene {
	ScopedContainer target;
	Control *other = make_page("other");

	TransferScene() {
		target->set_clip_tabs(false);
		target.attach();
		target->add_child(other);
		target->set_position(container->get_size());
		deliver_messages();
		container->set_drag_to_rearrange_enabled(true);
		container->set_tabs_rearrange_group(1);
	}

	// The target container is a second set of tabs to the right, so its bar starts after its position.
	Point2 target_after_tab() const {
		const Rect2 rect = target->get_tab_bar()->get_tab_rect(0);
		return at(target->get_position() + rect.position) + Point2(rect.size.x / 2 + 1, 0);
	}

	Point2 target_start() const { return at(target->get_position()); }

	// Grabs the first tab of the container, moves it a little and then over the drop point.
	void drag_first_tab_to(const Point2 &in_drop) {
		press_left(over_tab(0));
		move_with_left(over_tab(0) + Point2(20, 0));
		move_with_left(in_drop);
		SIGNAL_CHECK("tab_selected", { { 0 } });
		SIGNAL_CHECK_FALSE("tab_changed");
		CHECK(is_dragging());
	}

	void drop_at(const Point2 &in_drop) {
		release_left(in_drop);
		CHECK_FALSE(is_dragging());
	}

	void expect_nothing_moved() {
		EXPECT_TAB_COUNT(container, 3);
		EXPECT_TAB_COUNT(target, 1);
		SIGNAL_CHECK_FALSE("active_tab_rearranged");
		EXPECT_NO_TAB_SWITCH();
	}
};

TEST_CASE("[Stage][TabContainer] A tab is refused by a container that does not allow rearranging") {
	TransferScene scene;
	CHECK_FALSE(scene.target->get_drag_to_rearrange_enabled());

	scene.drag_first_tab_to(scene.target_after_tab());
	scene.drop_at(scene.target_after_tab());
	scene.expect_nothing_moved();
}

TEST_CASE("[Stage][TabContainer] A tab from a container with rearrange group -1 is refused") {
	TransferScene scene;
	scene.target->set_drag_to_rearrange_enabled(true);
	scene.target->set_tabs_rearrange_group(1);
	scene.container->set_tabs_rearrange_group(-1);

	scene.drag_first_tab_to(scene.target_after_tab());
	scene.drop_at(scene.target_after_tab());
	scene.expect_nothing_moved();
}

TEST_CASE("[Stage][TabContainer] A tab is refused by a container in another rearrange group") {
	TransferScene scene;
	scene.target->set_drag_to_rearrange_enabled(true);
	scene.target->set_tabs_rearrange_group(2);

	scene.drag_first_tab_to(scene.target_after_tab());
	scene.drop_at(scene.target_after_tab());
	scene.expect_nothing_moved();
}

TEST_CASE("[Stage][TabContainer] A tab dropped after a tab of another container in the same group moves there") {
	TransferScene scene;
	scene.target->set_drag_to_rearrange_enabled(true);
	scene.target->set_tabs_rearrange_group(1);

	scene.drag_first_tab_to(scene.target_after_tab());
	scene.drop_at(scene.target_after_tab());

	scene.expect_order({ scene.second, scene.third });
	CHECK(scene.target->get_tab_count() == 2);
	CHECK(scene.target->get_child_count(false) == 2);
	CHECK(scene.target->get_tab_idx_from_control(scene.other) == 0);
	CHECK(scene.target->get_tab_idx_from_control(scene.first) == 1);
	EXPECT_CURRENT_TAB(scene.container, 0);
	EXPECT_CURRENT_TAB(scene.target, 1);
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	// The tab left the container, so there is no selection to report.
	SIGNAL_CHECK_FALSE("tab_selected");
	SIGNAL_CHECK("tab_changed", { { 0 } });
}

TEST_CASE("[Stage][TabContainer] A tab dropped at the start of another container becomes its first tab") {
	TransferScene scene;
	scene.target->set_drag_to_rearrange_enabled(true);
	scene.target->set_tabs_rearrange_group(1);

	scene.drag_first_tab_to(scene.target_start());
	scene.drop_at(scene.target_start());

	scene.expect_order({ scene.second, scene.third });
	CHECK(scene.target->get_tab_count() == 2);
	CHECK(scene.target->get_tab_idx_from_control(scene.first) == 0);
	CHECK(scene.target->get_tab_idx_from_control(scene.other) == 1);
	EXPECT_CURRENT_TAB(scene.container, 0);
	EXPECT_CURRENT_TAB(scene.target, 0);
	SIGNAL_CHECK_FALSE("active_tab_rearranged");
	SIGNAL_CHECK_FALSE("tab_selected");
	SIGNAL_CHECK("tab_changed", { { 0 } });
}

TEST_CASE("[Stage][TabContainer] side tab") {
	TabContainer *tab_container = heap_new(TabContainer);
	tab_container->set_size(Size2(400, 300));
	Stage::get_singleton()->get_root()->add_child(tab_container);
	Control *left = heap_new(Control);
	Control *right = heap_new(Control);
	Control *other = heap_new(Control);
	for (Control *tab : { left, right, other }) {
		tab->set_custom_minimum_size(Size2(100, 50));
		tab_container->add_child(tab);
	}
	deliver_messages();
	tab_container->set_current_tab(1);

	SUBCASE("[TabContainer] the side tab sits left of the current tab") {
		tab_container->set_side_tab(0, 10);
		CHECK(tab_container->get_side_tab() == 0);
		EXPECT_VISIBILITY({ { left, true }, { right, true }, { other, false } });
		CHECK(left->get_rect().get_end().x < right->get_rect().position.x);
		CHECK(left->get_size().x == doctest::Approx(right->get_size().x));
		CHECK(tab_container->get_minimum_size().x >= 210);
	}

	SUBCASE("[TabContainer] choosing a tab ends the pairing") {
		tab_container->set_side_tab(0, 10);
		tab_container->set_current_tab(2);
		CHECK(tab_container->get_side_tab() == -1);
		EXPECT_VISIBILITY({ { left, false }, { right, false }, { other, true } });
	}

	SUBCASE("[TabContainer] the current tab cannot be its own side tab") {
		tab_container->set_side_tab(1, 10);
		CHECK(tab_container->get_side_tab() == -1);
		EXPECT_VISIBILITY({ { right, true }, { left, false } });
	}

	SUBCASE("[TabContainer] clearing the side tab hides it") {
		tab_container->set_side_tab(0, 10);
		tab_container->set_side_tab(-1);
		EXPECT_VISIBILITY({ { left, false }, { right, true } });
	}

	SUBCASE("[TabContainer] the ratio is the share of the width the side tab takes") {
		tab_container->set_side_tab(0, 10);
		CHECK(tab_container->get_side_ratio() == doctest::Approx(0.5));
		tab_container->set_side_ratio(0.3);
		CHECK(left->get_size().x == doctest::Approx(115));
		CHECK(right->get_size().x == doctest::Approx(275));
	}

	SUBCASE("[TabContainer] each side keeps its least width") {
		tab_container->set_side_tab(0, 10, 100);
		tab_container->set_side_ratio(0.05);
		CHECK(left->get_size().x == doctest::Approx(100));
		tab_container->set_side_ratio(0.99);
		CHECK(right->get_size().x == doctest::Approx(100));
	}

	SUBCASE("[TabContainer] a width too narrow for both least widths shares evenly") {
		tab_container->set_side_tab(0, 10, 100);
		tab_container->set_side_ratio(0.2);
		tab_container->set_size(Size2(150, 300));
		CHECK(left->get_size().x == doctest::Approx(right->get_size().x));
	}

	SUBCASE("[TabContainer] a drag on the gap moves the split") {
		tab_container->set_side_tab(0, 10, 100);
		const float y = left->get_global_position().y + 10;
		CHECK(tab_container->get_cursor_shape(Point2(200, y)) == Control::CURSOR_HSPLIT);
		CHECK(tab_container->get_cursor_shape(Point2(100, y)) != Control::CURSOR_HSPLIT);

		SEND_GUI_MOUSE_BUTTON_EVENT(Point2(200, y), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
		SEND_GUI_MOUSE_MOTION_EVENT(Point2(160, y), MouseButtonMask::LEFT, Key::NONE);
		SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(Point2(160, y), MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
		CHECK(tab_container->get_side_ratio() == doctest::Approx(0.4));
		CHECK(left->get_size().x == doctest::Approx(155));

		// The motion after the release is not a drag.
		SEND_GUI_MOUSE_MOTION_EVENT(Point2(300, y), MouseButtonMask::NONE, Key::NONE);
		CHECK(tab_container->get_side_ratio() == doctest::Approx(0.4));
	}

	SUBCASE("[TabContainer] a drag past the least width stops there") {
		tab_container->set_side_tab(0, 10, 100);
		const float y = left->get_global_position().y + 10;
		SEND_GUI_MOUSE_BUTTON_EVENT(Point2(200, y), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
		SEND_GUI_MOUSE_MOTION_EVENT(Point2(10, y), MouseButtonMask::LEFT, Key::NONE);
		SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(Point2(10, y), MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
		CHECK(left->get_size().x == doctest::Approx(100));
		CHECK(tab_container->get_side_ratio() == doctest::Approx(0.2625));
	}

	SUBCASE("[TabContainer] a press away from the gap does not drag") {
		tab_container->set_side_tab(0, 10, 100);
		const float y = left->get_global_position().y + 10;
		SEND_GUI_MOUSE_BUTTON_EVENT(Point2(100, y), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
		SEND_GUI_MOUSE_MOTION_EVENT(Point2(150, y), MouseButtonMask::LEFT, Key::NONE);
		SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(Point2(150, y), MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
		CHECK(tab_container->get_side_ratio() == doctest::Approx(0.5));
	}

	heap_delete(tab_container);
}

// Keyboard navigation and the remaining methods are not covered here.

} // namespace TestTabContainer

#endif // ADVANCED_GUI_DISABLED
