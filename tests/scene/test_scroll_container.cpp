/**************************************************************************/
/*  test_scroll_container.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scroll_container)

#include "core/input/input_event.h"
#include "core/math/math_funcs.h"
#include "scene/resources/image_texture.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/texture_rect.h"
#include "tests/scene/container_rig.h"
#include "tests/signal_watcher.h"

namespace TestScrollContainer {

using ScrollRig = ContainerRig<ScrollContainer>;

TEST_CASE("[Stage][ScrollContainer] defaults") {
	ScrollRig rig(heap_new(ScrollContainer), Size2(100, 100));
	rig.add(Size2(20, 20));
	rig.settle();

	CHECK(rig->get_horizontal_scroll_mode() == ScrollContainer::SCROLL_MODE_AUTO);
	CHECK(rig->get_vertical_scroll_mode() == ScrollContainer::SCROLL_MODE_AUTO);
	CHECK(rig->get_scroll_hint_mode() == ScrollContainer::SCROLL_HINT_MODE_DISABLED);
	CHECK_FALSE(rig->is_scroll_hint_tiled());
	CHECK_FALSE(rig->is_following_focus());
	CHECK_FALSE(rig->is_scroll_horizontal_by_default());
	CHECK_FALSE(rig->get_draw_focus_border());
	CHECK(rig->is_clipping_contents());
	CHECK(rig->get_h_scroll() == 0);
	CHECK(rig->get_v_scroll() == 0);
	CHECK(rig->get_h_scroll_bar() != nullptr);
	CHECK(rig->get_v_scroll_bar() != nullptr);
	CHECK_MESSAGE(!rig->get_h_scroll_bar()->is_visible(), "Content that fits needs no bar in auto mode.");
	CHECK_MESSAGE(!rig->get_v_scroll_bar()->is_visible(), "Content that fits needs no bar in auto mode.");
}

// What a scroll mode does with a page that is 100 units across. The
// container is 50 across when the page overflows and 150 when it fits.
struct ModeSpec {
	const char *name;
	ScrollContainer::ScrollMode mode;
	bool bar_when_overflowing;
	bool bar_when_fitting;
	bool reveal_scrolls;
};

const ModeSpec MODES[] = {
	{ "auto", ScrollContainer::SCROLL_MODE_AUTO, true, false, true },
	{ "disabled", ScrollContainer::SCROLL_MODE_DISABLED, false, false, false },
	{ "show always", ScrollContainer::SCROLL_MODE_SHOW_ALWAYS, true, true, true },
	{ "show never", ScrollContainer::SCROLL_MODE_SHOW_NEVER, false, false, true },
	{ "reserve", ScrollContainer::SCROLL_MODE_RESERVE, true, false, true },
};

void check_bars(const ScrollRig &p_rig, bool p_shown) {
	CHECK(p_rig->get_h_scroll_bar()->is_visible() == p_shown);
	CHECK(p_rig->get_v_scroll_bar()->is_visible() == p_shown);
}

TEST_CASE("[Stage][ScrollContainer] each scroll mode shows its own bars") {
	ScrollRig rig(heap_new(ScrollContainer), Size2(150, 150));
	Control *page = rig.add(Size2(100, 100));
	Control *corner = heap_new(Control);
	corner->set_position(Point2(80, 80));
	corner->set_size(Size2(20, 20));
	page->add_child(corner);
	rig.settle();

	for (const ModeSpec &spec : MODES) {
		CAPTURE(spec.name);
		rig->set_horizontal_scroll_mode(spec.mode);
		rig->set_vertical_scroll_mode(spec.mode);

		rig->set_size(Size2(50, 50));
		rig.settle();
		check_bars(rig, spec.bar_when_overflowing);

		// Hiding a bar does not stop the code from scrolling, only the mode
		// that turns the axis off does.
		rig->set_h_scroll(0);
		rig->set_v_scroll(0);
		rig->ensure_control_visible(corner);
		rig.settle();
		CHECK((rig->get_h_scroll() > 0) == spec.reveal_scrolls);
		CHECK((rig->get_v_scroll() > 0) == spec.reveal_scrolls);

		rig->set_h_scroll(0);
		rig->set_v_scroll(0);
		rig->set_size(Size2(150, 150));
		rig.settle();
		check_bars(rig, spec.bar_when_fitting);
	}
}

TEST_CASE("[Stage][ScrollContainer] setters and getters agree") {
	ScrollRig rig(heap_new(ScrollContainer), Size2(100, 100));
	rig.add(Size2(300, 300));
	rig.settle();

	rig->set_h_scroll(25);
	rig->set_v_scroll(35);
	CHECK(rig->get_h_scroll() == 25);
	CHECK(rig->get_v_scroll() == 35);

	rig->set_horizontal_custom_step(7);
	rig->set_vertical_custom_step(9);
	CHECK(Math::is_equal_approx(rig->get_horizontal_custom_step(), 7));
	CHECK(Math::is_equal_approx(rig->get_vertical_custom_step(), 9));

	rig->set_deadzone(13);
	CHECK(rig->get_deadzone() == 13);

	rig->set_scroll_horizontal_by_default(true);
	CHECK(rig->is_scroll_horizontal_by_default());
	rig->set_follow_focus(true);
	CHECK(rig->is_following_focus());
	rig->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	CHECK(rig->get_scroll_hint_mode() == ScrollContainer::SCROLL_HINT_MODE_ALL);
	rig->set_tile_scroll_hint(true);
	CHECK(rig->is_scroll_hint_tiled());
	rig->set_draw_focus_border(true);
	CHECK(rig->get_draw_focus_border());
}

TEST_CASE("[Stage][ScrollContainer] scroll values stop at the end of the page") {
	ScrollRig rig(heap_new(ScrollContainer), Size2(100, 100));
	rig.add(Size2(300, 300));
	rig.settle();

	rig->set_h_scroll(10000);
	rig->set_v_scroll(10000);
	const ScrollBar *h_bar = rig->get_h_scroll_bar();
	const ScrollBar *v_bar = rig->get_v_scroll_bar();
	CHECK(Math::is_equal_approx(h_bar->get_value(), h_bar->get_max() - h_bar->get_page()));
	CHECK(Math::is_equal_approx(v_bar->get_value(), v_bar->get_max() - v_bar->get_page()));

	rig->set_h_scroll(-50);
	rig->set_v_scroll(-50);
	CHECK(rig->get_h_scroll() == 0);
	CHECK(rig->get_v_scroll() == 0);
}

// The view is 100 across, the page is 1000 and the view starts out centered
// on it. One focusable target sits wherever a test puts it.
struct FocusScene {
	static constexpr int VIEW = 100;
	static constexpr int START = 450;

	ScrollRig rig;
	Control *target;

	FocusScene() :
			rig(heap_new(ScrollContainer), Size2(VIEW, VIEW)),
			target(heap_new(Control)) {
		Control *page = rig.add(Size2(1000, 1000));
		target->set_focus_mode(Control::FOCUS_ALL);
		page->add_child(target);
		rig.settle();
		rig->set_h_scroll(START);
		rig->set_v_scroll(START);
		rig.settle();
	}
};

TEST_CASE("[Stage][ScrollContainer] focus scrolls only while follow_focus is on") {
	FocusScene scene;
	CHECK(scene.rig->get_h_scroll_bar()->is_visible_in_stage());
	CHECK(scene.rig->get_v_scroll_bar()->is_visible_in_stage());
	CHECK_FALSE(scene.rig->is_following_focus());

	scene.target->grab_focus();
	CHECK(scene.target->has_focus());
	CHECK(scene.rig->get_h_scroll() == FocusScene::START);
	CHECK(scene.rig->get_v_scroll() == FocusScene::START);

	// Asking for the control directly always scrolls. The target sits at the
	// page origin here.
	scene.rig->ensure_control_visible(scene.target);
	CHECK(scene.rig->get_h_scroll() == 0);
	CHECK(scene.rig->get_v_scroll() == 0);
}

// Where the target lies along one axis, in relation to the view.
enum class Spot {
	BEFORE,
	INSIDE,
	AFTER,
};

const char *const SPOT_NAMES[] = { "before the view", "inside the view", "after the view" };

enum class Trigger {
	GRAB_FOCUS,
	ENSURE_VISIBLE,
};

const char *const TRIGGER_NAMES[] = { "grab focus", "ensure visible" };

struct RevealSpec {
	int extent;
	Spot spot_x;
	Spot spot_y;
};

// Spots are three views apart, and the target is centered on the view when
// it is inside.
int get_start(Spot p_spot, int p_extent) {
	const int centered = FocusScene::START + (FocusScene::VIEW - p_extent) / 2;
	return centered + (int(p_spot) - 1) * 3 * FocusScene::VIEW;
}

// A target that fits is pulled in by the edge on its own side. One that is
// larger than the view is pulled in by the edge facing the view, so that the
// part nearest the view shows.
int get_expected_scroll(Spot p_spot, int p_extent, real_t p_bar_space) {
	if (p_spot == Spot::INSIDE) {
		return FocusScene::START;
	}
	const int start = get_start(p_spot, p_extent);
	const bool fits = p_extent <= FocusScene::VIEW;
	const bool start_flush = (p_spot == Spot::BEFORE) == fits;
	return start_flush ? start : int(start + p_extent - FocusScene::VIEW + p_bar_space);
}

void check_reveal(const RevealSpec &p_spec, Trigger p_trigger) {
	CAPTURE(p_spec.extent);
	CAPTURE(SPOT_NAMES[int(p_spec.spot_x)]);
	CAPTURE(SPOT_NAMES[int(p_spec.spot_y)]);
	CAPTURE(TRIGGER_NAMES[int(p_trigger)]);

	FocusScene scene;
	scene.rig->set_follow_focus(true);
	const Size2 bar_space(scene.rig->get_v_scroll_bar()->get_size().x, scene.rig->get_h_scroll_bar()->get_size().y);

	const Size2 extent(p_spec.extent, p_spec.extent);
	const Point2 start(get_start(p_spec.spot_x, p_spec.extent), get_start(p_spec.spot_y, p_spec.extent));
	scene.target->set_size(extent);
	scene.target->set_position(start);
	CHECK(scene.target->get_size() == extent);
	CHECK(scene.target->get_position() == start);

	if (p_trigger == Trigger::GRAB_FOCUS) {
		scene.target->grab_focus();
		CHECK(scene.target->has_focus());
	} else {
		scene.rig->ensure_control_visible(scene.target);
	}
	CHECK(scene.rig->get_h_scroll() == get_expected_scroll(p_spec.spot_x, p_spec.extent, bar_space.x));
	CHECK(scene.rig->get_v_scroll() == get_expected_scroll(p_spec.spot_y, p_spec.extent, bar_space.y));
}

TEST_CASE("[Stage][ScrollContainer] a target is scrolled into view from every direction") {
	const int extents[] = { 50, 150 };
	const Spot spots[] = { Spot::BEFORE, Spot::INSIDE, Spot::AFTER };

	for (int extent : extents) {
		for (Spot spot_y : spots) {
			for (Spot spot_x : spots) {
				const RevealSpec spec = { extent, spot_x, spot_y };
				check_reveal(spec, Trigger::GRAB_FOCUS);
				check_reveal(spec, Trigger::ENSURE_VISIBLE);
			}
		}
	}
}

TEST_CASE("[Stage][ScrollContainer] configuration warnings count the content children") {
	ScrollRig rig(heap_new(ScrollContainer), Size2(100, 100));
	CHECK_MESSAGE(rig->get_configuration_warnings().size() == 1, "No content child is a warning.");

	rig.add();
	CHECK_MESSAGE(rig->get_configuration_warnings().is_empty(), "One content child is correct.");

	rig.add();
	CHECK_MESSAGE(rig->get_configuration_warnings().size() == 1, "A second content child is a warning.");
}

Ref<InputEventMouseButton> make_wheel_event(MouseButton p_button, float p_factor = 1, bool p_shift = false) {
	Ref<InputEventMouseButton> event;
	event.instantiate();
	event->set_button_index(p_button);
	event->set_pressed(true);
	event->set_factor(p_factor);
	event->set_shift_pressed(p_shift);
	return event;
}

TEST_CASE("[Stage][ScrollContainer] the wheel moves an eighth of a page a notch") {
	ScrollRig rig(heap_new(ScrollContainer), Size2(100, 100));
	rig.add(Size2(300, 300));
	rig.settle();
	const ScrollBar *h_bar = rig->get_h_scroll_bar();
	const ScrollBar *v_bar = rig->get_v_scroll_bar();
	const double h_notch = h_bar->get_page() / ScrollBar::PAGE_DIVISOR;
	const double v_notch = v_bar->get_page() / ScrollBar::PAGE_DIVISOR;

	rig->gui_input(make_wheel_event(MouseButton::WHEEL_DOWN));
	CHECK(Math::is_equal_approx(v_bar->get_value(), v_notch));
	CHECK(h_bar->get_value() == 0);

	rig->gui_input(make_wheel_event(MouseButton::WHEEL_DOWN, 2));
	CHECK_MESSAGE(Math::is_equal_approx(v_bar->get_value(), 3 * v_notch), "The factor scales the notch.");

	rig->gui_input(make_wheel_event(MouseButton::WHEEL_UP, 3));
	CHECK(Math::is_equal_approx(v_bar->get_value(), 0));

	rig->gui_input(make_wheel_event(MouseButton::WHEEL_UP));
	CHECK_MESSAGE(v_bar->get_value() == 0, "The wheel stops at the start.");

	rig->gui_input(make_wheel_event(MouseButton::WHEEL_RIGHT));
	CHECK(Math::is_equal_approx(h_bar->get_value(), h_notch));

	rig->gui_input(make_wheel_event(MouseButton::WHEEL_DOWN, 1, true));
	CHECK_MESSAGE(Math::is_equal_approx(h_bar->get_value(), 2 * h_notch), "Shift sends the wheel along the other axis.");
	CHECK(Math::is_equal_approx(v_bar->get_value(), 0));

	rig->set_scroll_horizontal_by_default(true);
	rig->gui_input(make_wheel_event(MouseButton::WHEEL_DOWN));
	CHECK_MESSAGE(Math::is_equal_approx(h_bar->get_value(), 3 * h_notch), "Horizontal by default swaps the axes.");
}

TEST_CASE("[Stage][ScrollContainer] the wheel moves to the other axis when the bar is hidden") {
	ScrollRig rig(heap_new(ScrollContainer), Size2(100, 100));
	rig.add(Size2(300, 50));
	rig.settle();
	const ScrollBar *h_bar = rig->get_h_scroll_bar();
	REQUIRE(!rig->get_v_scroll_bar()->is_visible());

	rig->gui_input(make_wheel_event(MouseButton::WHEEL_DOWN));
	CHECK(Math::is_equal_approx(h_bar->get_value(), h_bar->get_page() / ScrollBar::PAGE_DIVISOR));
}

Ref<InputEvent> make_touch(bool p_pressed, bool p_canceled = false) {
	Ref<InputEventScreenTouch> touch;
	touch.instantiate();
	touch->set_pressed(p_pressed);
	touch->set_canceled(p_canceled);
	return touch;
}

Ref<InputEvent> make_drag(const Vector2 &p_motion) {
	Ref<InputEventScreenDrag> drag;
	drag.instantiate();
	drag->set_relative(p_motion);
	return drag;
}

TEST_CASE("[Stage][ScrollContainer] a touch drag scrolls against the finger") {
	ScrollContainer *scroll = heap_new(ScrollContainer);
	ScrollRig rig(scroll, Size2(100, 100));
	rig.add(Size2(300, 300));
	rig.settle();
	SIGNAL_WATCH(scroll, "scroll_started");
	SIGNAL_WATCH(scroll, "scroll_ended");

	scroll->gui_input(make_touch(true));
	scroll->gui_input(make_drag(Vector2(0, -30)));
	CHECK_MESSAGE(scroll->get_v_scroll() == 30, "The finger moved up, so the page moves up with it.");
	CHECK(scroll->get_h_scroll() == 0);
	SIGNAL_CHECK("scroll_started", { {} });
	SIGNAL_CHECK_FALSE("scroll_ended");

	scroll->gui_input(make_touch(false));
	SIGNAL_CHECK("scroll_ended", { {} });

	SIGNAL_UNWATCH(scroll, "scroll_started");
	SIGNAL_UNWATCH(scroll, "scroll_ended");
}

TEST_CASE("[Stage][ScrollContainer] a touch drag waits for the deadzone") {
	ScrollContainer *scroll = heap_new(ScrollContainer);
	ScrollRig rig(scroll, Size2(100, 100));
	rig.add(Size2(300, 300));
	scroll->set_deadzone(20);
	rig.settle();
	SIGNAL_WATCH(scroll, "scroll_started");
	SIGNAL_WATCH(scroll, "scroll_ended");

	scroll->gui_input(make_touch(true));
	scroll->gui_input(make_drag(Vector2(0, -10)));
	CHECK(scroll->get_v_scroll() == 0);
	SIGNAL_CHECK_FALSE("scroll_started");

	scroll->gui_input(make_drag(Vector2(0, -15)));
	SIGNAL_CHECK("scroll_started", { {} });
	CHECK_MESSAGE(scroll->get_v_scroll() == 15, "The deadzone distance does not count as scrolling.");

	scroll->gui_input(make_touch(false, true));
	SIGNAL_CHECK("scroll_ended", { {} });

	SIGNAL_UNWATCH(scroll, "scroll_started");
	SIGNAL_UNWATCH(scroll, "scroll_ended");
}

TEST_CASE("[Stage][ScrollContainer] a touch that never leaves the deadzone ends silently") {
	ScrollContainer *scroll = heap_new(ScrollContainer);
	ScrollRig rig(scroll, Size2(100, 100));
	rig.add(Size2(300, 300));
	scroll->set_deadzone(20);
	rig.settle();
	SIGNAL_WATCH(scroll, "scroll_ended");

	scroll->gui_input(make_touch(true));
	scroll->gui_input(make_drag(Vector2(0, -5)));
	scroll->gui_input(make_touch(false));
	SIGNAL_CHECK_FALSE("scroll_ended");

	SIGNAL_UNWATCH(scroll, "scroll_ended");
}

Ref<ImageTexture> make_icon() {
	return ImageTexture::create_from_image(Image::create_empty(8, 8, false, Image::FORMAT_RGBA8));
}

// The hint arrows are internal children, so this finds the ones now showing.
LocalVector<const TextureRect *> get_shown_hints(const ScrollContainer *p_scroll) {
	LocalVector<const TextureRect *> shown;
	for (int i = 0; i < p_scroll->get_child_count(true); i++) {
		const TextureRect *hint = Object::cast_to<TextureRect>(p_scroll->get_child(i, true));
		if (hint && hint->is_visible()) {
			shown.push_back(hint);
		}
	}
	return shown;
}

bool is_in_upper_half(const TextureRect *p_hint, const ScrollContainer *p_scroll) {
	return p_hint->get_position().y < p_scroll->get_size().y / 2;
}

TEST_CASE("[Stage][ScrollContainer] hints show on the side that has more content") {
	ScrollContainer *scroll = heap_new(ScrollContainer);
	ScrollRig rig(scroll, Size2(100, 100));
	rig.add(Size2(50, 300));
	rig->add_theme_icon_override("scroll_hint_vertical", make_icon());
	rig->add_theme_icon_override("scroll_hint_horizontal", make_icon());
	rig->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_TOP_AND_BOTTOM);
	rig.settle();

	LocalVector<const TextureRect *> shown = get_shown_hints(scroll);
	REQUIRE(shown.size() == 1);
	CHECK_MESSAGE(!is_in_upper_half(shown[0], scroll), "At the top, only the bottom hint shows.");

	rig->set_v_scroll(100);
	rig.settle();
	CHECK_MESSAGE(get_shown_hints(scroll).size() == 2, "In the middle, both hints show.");

	rig->set_v_scroll(10000);
	rig.settle();
	shown = get_shown_hints(scroll);
	REQUIRE(shown.size() == 1);
	CHECK_MESSAGE(is_in_upper_half(shown[0], scroll), "At the end, only the top hint shows.");

	rig->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_DISABLED);
	rig.settle();
	CHECK(get_shown_hints(scroll).is_empty());
}

TEST_CASE("[Stage][ScrollContainer] the all mode hides hints next to a scroll bar") {
	ScrollContainer *scroll = heap_new(ScrollContainer);
	ScrollRig rig(scroll, Size2(100, 100));
	Control *page = rig.add(Size2(300, 300));
	rig->add_theme_icon_override("scroll_hint_vertical", make_icon());
	rig->add_theme_icon_override("scroll_hint_horizontal", make_icon());
	rig->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	rig.settle();
	rig->set_v_scroll(100);
	rig.settle();
	REQUIRE(rig->get_v_scroll() == 100);
	CHECK_MESSAGE(get_shown_hints(scroll).is_empty(), "Both bars show, so no hint is added.");

	page->set_custom_minimum_size(Size2(50, 300));
	rig.settle();
	CHECK_MESSAGE(get_shown_hints(scroll).size() == 2, "Only the vertical bar shows, so the vertical hints do.");
}

} // namespace TestScrollContainer
