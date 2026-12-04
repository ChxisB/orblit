/**************************************************************************/
/*  test_scroll_bar.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scroll_bar)

#ifndef ADVANCED_GUI_DISABLED

#include "core/input/input_event.h"
#include "core/math/math_funcs.h"
#include "scene/resources/style_box.h"
#include "scene/resources/texture.h"
#include "scene/stage/stage.h"
#include "scene/ui/scroll_bar.h"
#include "tests/scene/mock_control.h"
#include "tests/scene/sound_probe.h"
#include "tests/signal_watcher.h"

namespace TestScrollBar {

// Every bar in these tests is 100 units long and 16 across. Its arrows are
// 10 units square and its grabber never gets shorter than 4. That leaves
// 76 units of track for the grabber to travel, which keeps the sums exact.
constexpr float BAR_LENGTH = 100;
constexpr float BAR_WIDTH = 16;
constexpr float ARROW_LENGTH = 10;
constexpr double TRAVEL = 76;

const Orientation ORIENTATIONS[] = { HORIZONTAL, VERTICAL };

// A point `in_along` units down the bar and `in_across` units from its edge.
Vector2 on_axis(Orientation in_orientation, double in_along, double in_across) {
	Vector2 point;
	point[in_orientation] = in_along;
	point[1 - in_orientation] = in_across;
	return point;
}

bool near_value(double in_value, double in_expected) {
	return Math::is_equal_approx(in_value, in_expected);
}

struct Painted {
	String name;
	Rect2 rect;
};

using PaintLog = LocalVector<Painted>;

// Icons and styles that record what the bar paints with them.
class ScrollBarProbeIcon : public Texture2D {
	ORBLIT_CLASS(ScrollBarProbeIcon, Texture2D);

public:
	String name;
	Size2 extent;
	PaintLog *log = nullptr;

	virtual int get_width() const override { return extent.width; }
	virtual int get_height() const override { return extent.height; }
	virtual Size2 get_size() const override { return extent; }
	virtual void draw_rect(RID, const Rect2 &in_rect, bool, const Color &, bool) const override {
		log->push_back({ name, in_rect });
	}
};

class ScrollBarProbeStyle : public StyleBox {
	ORBLIT_CLASS(ScrollBarProbeStyle, StyleBox);

public:
	String name;
	PaintLog *log = nullptr;

	virtual float get_style_margin(Side) const override { return 0; }
	virtual void draw(RID, const Rect2 &in_rect) const override {
		log->push_back({ name, in_rect });
	}
};

const char *const ICON_NAMES[] = { "decrement", "decrement_highlight", "decrement_pressed", "increment", "increment_highlight", "increment_pressed" };
const char *const STYLE_NAMES[] = { "scroll", "scroll_focus", "grabber", "grabber_highlight", "grabber_pressed" };
const char *const SOUND_NAMES[] = { "drag_started_sound", "drag_ended_sound", "value_changed_sound", "value_change_rejected_sound" };

ScrollBar *make_bar(Orientation in_orientation) {
	if (in_orientation == HORIZONTAL) {
		return heap_new(HScrollBar);
	}
	return heap_new(VScrollBar);
}

// Puts one bar on the stage with a fixed theme and sends it events. The
// range is 0 to 100 with a page of 25, so the value tops out at 75.
class BarRig {
	Orientation orientation;
	MockControl *touch_source = nullptr;

public:
	PaintLog painted;
	ScrollBar *bar;

	explicit BarRig(Orientation in_orientation = VERTICAL) :
			orientation(in_orientation),
			bar(make_bar(in_orientation)) {
		for (const char *name : ICON_NAMES) {
			Ref<ScrollBarProbeIcon> icon;
			icon.instantiate();
			icon->name = name;
			icon->extent = Size2(ARROW_LENGTH, ARROW_LENGTH);
			icon->log = &painted;
			bar->add_theme_icon_override(name, icon);
		}
		for (const char *name : STYLE_NAMES) {
			Ref<ScrollBarProbeStyle> style;
			style.instantiate();
			style->name = name;
			style->log = &painted;
			if (String(name).begins_with("grabber")) {
				style->set_content_margin_all(2);
			}
			bar->add_theme_style_override(name, style);
		}
		for (const char *name : { "padding_left", "padding_top", "padding_right", "padding_bottom", "icon_max_size" }) {
			bar->add_theme_constant_override(name, 0);
		}

		bar->set_max(100);
		bar->set_page(25);
		bar->set_size(on_axis(orientation, BAR_LENGTH, BAR_WIDTH));
		Stage::get_singleton()->get_root()->add_child(bar);
		settle();
	}

	// The bar goes first so that it lets go of the touch source before
	// the source disappears.
	~BarRig() {
		heap_delete(bar);
		if (touch_source) {
			heap_delete(touch_source);
		}
	}

	BarRig(const BarRig &) = delete;
	BarRig &operator=(const BarRig &) = delete;

	Vector2 at(double in_along) const { return on_axis(orientation, in_along, 4); }

	void settle() { Stage::get_singleton()->process(0); }

	void frames(int in_count, double in_delta) {
		for (int i = 0; i < in_count; i++) {
			Stage::get_singleton()->process(in_delta);
		}
	}

	void send(const Ref<InputEvent> &in_event) {
		static_cast<Control *>(bar)->gui_input(in_event);
	}

	void send_button(MouseButton in_button, bool in_pressed, double in_along, float in_factor = 1) {
		Ref<InputEventMouseButton> event;
		event.instantiate();
		event->set_button_index(in_button);
		event->set_pressed(in_pressed);
		event->set_position(at(in_along));
		event->set_factor(in_factor);
		send(event);
	}

	void press(double in_along) { send_button(MouseButton::LEFT, true, in_along); }
	void release(double in_along) { send_button(MouseButton::LEFT, false, in_along); }

	void click(double in_along) {
		press(in_along);
		release(in_along);
	}

	void wheel(MouseButton in_button, float in_factor = 1) { send_button(in_button, true, 50, in_factor); }

	void move_to(double in_along) {
		Ref<InputEventMouseMotion> event;
		event.instantiate();
		event->set_position(at(in_along));
		send(event);
	}

	void key(Key in_key, bool in_pressed = true) {
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_keycode(in_key);
		event->set_physical_keycode(in_key);
		event->set_pressed(in_pressed);
		send(event);
	}

	void pan(const Vector2 &in_delta) {
		Ref<InputEventPanGesture> event;
		event.instantiate();
		event->set_delta(in_delta);
		send(event);
	}

	void redraw() {
		painted.clear();
		bar->notification(Control::NOTIFICATION_DRAW);
	}

	// Draws the bar and returns what was painted, in paint order.
	String paint() {
		redraw();
		String names;
		for (uint32_t i = 0; i < painted.size(); i++) {
			names += i > 0 ? ", " : "";
			names += painted[i].name;
		}
		return names;
	}

	// The rectangle painted for a theme item in the last paint() call.
	Rect2 painted_rect(const char *in_name) const {
		for (const Painted &item : painted) {
			if (item.name == in_name) {
				return item.rect;
			}
		}
		return Rect2();
	}

	// A finger source in the stage that the bar can be told to follow.
	void add_touch_source() {
		touch_source = heap_new(MockControl);
		Stage::get_singleton()->get_root()->add_child(touch_source);
		bar->set_drag_node(touch_source->get_path());
	}

	void touch(bool in_pressed, int in_device = 0) {
		Ref<InputEventScreenTouch> event;
		event.instantiate();
		event->set_pressed(in_pressed);
		event->set_device(in_device);
		touch_source->emit_signal("gui_input", event);
	}

	// Moving the finger along the bar by `in_distance` drags the content
	// the same way, which scrolls the bar the other way.
	void drag_finger(double in_distance) {
		Ref<InputEventScreenDrag> event;
		event.instantiate();
		event->set_relative(on_axis(orientation, in_distance, 0));
		touch_source->emit_signal("gui_input", event);
	}
};

TEST_CASE("[Stage][ScrollBar] a new bar starts at the top with no extras") {
	BarRig rig;

	CHECK(rig.bar->get_value() == 0);
	CHECK(rig.bar->get_step() == 0);
	CHECK(rig.bar->get_custom_step() == -1);
	CHECK_FALSE(rig.bar->is_smooth_scroll_enabled());
	CHECK(rig.bar->get_drag_node().is_empty());
	CHECK(rig.bar->get_focus_mode() == Control::FOCUS_ACCESSIBILITY);
}

TEST_CASE("[Stage][ScrollBar] the shortcut classes shrink across their axis") {
	HScrollBar *horizontal = heap_new(HScrollBar);
	VScrollBar *vertical = heap_new(VScrollBar);

	CHECK(horizontal->get_v_size_flags() == Control::SIZE_SHRINK_BEGIN);
	CHECK(vertical->get_h_size_flags() == Control::SIZE_SHRINK_BEGIN);

	heap_delete(horizontal);
	heap_delete(vertical);
}

TEST_CASE("[Stage][ScrollBar] minimum size adds the arrows, track and grabber along the bar") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);

		// Two arrows of 10, no track margin and a grabber of at least 4.
		CHECK(rig.bar->get_minimum_size().is_equal_approx(on_axis(orientation, 24, ARROW_LENGTH)));

		Ref<ScrollBarProbeStyle> track;
		track.instantiate();
		track->log = &rig.painted;
		track->set_content_margin_all(3);
		rig.bar->add_theme_style_override("scroll", track);
		CHECK_MESSAGE(rig.bar->get_minimum_size().is_equal_approx(on_axis(orientation, 30, ARROW_LENGTH)), "The track margins add up on both ends.");
	}
}

TEST_CASE("[Stage][ScrollBar] padding widens the bar across its axis and ignores negative values") {
	const char *const PADDINGS[2][2] = { { "padding_top", "padding_bottom" }, { "padding_left", "padding_right" } };

	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);
		const char *const *own = PADDINGS[orientation];
		const char *const *other = PADDINGS[1 - orientation];

		rig.bar->add_theme_constant_override(own[0], 2);
		rig.bar->add_theme_constant_override(own[1], 3);
		rig.bar->add_theme_constant_override(other[0], 50);
		CHECK(rig.bar->get_minimum_size().is_equal_approx(on_axis(orientation, 24, ARROW_LENGTH + 5)));

		rig.bar->add_theme_constant_override(own[0], -4);
		CHECK_MESSAGE(rig.bar->get_minimum_size().is_equal_approx(on_axis(orientation, 24, ARROW_LENGTH + 3)), "A negative padding counts as none.");
	}
}

TEST_CASE("[Stage][ScrollBar] oversized arrows shrink to icon_max_size and keep their ratio") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);

		Ref<ScrollBarProbeIcon> tall;
		tall.instantiate();
		tall->name = "decrement";
		tall->extent = on_axis(orientation, 40, 20);
		tall->log = &rig.painted;
		rig.bar->add_theme_icon_override("decrement", tall);
		CHECK_MESSAGE(rig.bar->get_minimum_size().is_equal_approx(on_axis(orientation, 54, ARROW_LENGTH)), "Without a limit the icon keeps its size.");

		rig.bar->add_theme_constant_override("icon_max_size", 20);
		CHECK_MESSAGE(rig.bar->get_minimum_size().is_equal_approx(on_axis(orientation, 34, ARROW_LENGTH)), "The 40 by 20 icon becomes 20 by 10.");
	}
}

TEST_CASE("[Stage][ScrollBar] the bar paints both arrows, the track and the grabber") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);

		CHECK(rig.paint() == "decrement, scroll, increment, grabber");
		CHECK(rig.painted_rect("decrement").is_equal_approx(Rect2(on_axis(orientation, 0, 0), on_axis(orientation, 10, 10))));
		CHECK(rig.painted_rect("scroll").is_equal_approx(Rect2(on_axis(orientation, 10, 0), on_axis(orientation, 80, BAR_WIDTH))));
		CHECK(rig.painted_rect("increment").is_equal_approx(Rect2(on_axis(orientation, 90, 0), on_axis(orientation, 10, 10))));
		// A page of 25 in a range of 100 takes a quarter of the 76 units of
		// track, plus the 4 units every grabber has.
		CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(on_axis(orientation, 10, 0), on_axis(orientation, 23, BAR_WIDTH))));

		rig.bar->set_value(50);
		rig.redraw();
		CHECK_MESSAGE(rig.painted_rect("grabber").position[orientation] == doctest::Approx(10 + TRAVEL / 2), "Half way through the range puts the grabber half way along the travel.");
	}
}

TEST_CASE("[Stage][ScrollBar] the grabber is as long as its page share of the range") {
	BarRig rig;

	rig.bar->set_page(0);
	rig.redraw();
	CHECK_MESSAGE(rig.painted_rect("grabber").size.y == doctest::Approx(4), "Without a page only the minimum is left.");

	rig.bar->set_page(100);
	rig.redraw();
	CHECK_MESSAGE(rig.painted_rect("grabber").size.y == doctest::Approx(TRAVEL + 4), "A page as big as the range fills the track.");
}

TEST_CASE("[Stage][ScrollBar] hovering and pressing change the painted icons and styles") {
	BarRig rig;

	rig.move_to(3);
	CHECK(rig.paint() == "decrement_highlight, scroll, increment, grabber");
	rig.move_to(97);
	CHECK(rig.paint() == "decrement, scroll, increment_highlight, grabber");
	rig.move_to(60);
	CHECK(rig.paint() == "decrement, scroll, increment, grabber_highlight");

	rig.bar->notification(Control::NOTIFICATION_MOUSE_EXIT);
	CHECK(rig.paint() == "decrement, scroll, increment, grabber");

	rig.press(3);
	CHECK(rig.paint() == "decrement_pressed, scroll, increment, grabber");
	rig.release(3);
	rig.press(97);
	CHECK(rig.paint() == "decrement, scroll, increment_pressed, grabber");
	rig.release(97);

	rig.press(15);
	CHECK(rig.paint() == "decrement, scroll, increment, grabber_pressed");
	rig.release(15);
	CHECK(rig.paint() == "decrement, scroll, increment, grabber");
}

TEST_CASE("[Stage][ScrollBar] a focused bar paints its focus track") {
	BarRig rig;
	rig.bar->set_focus_mode(Control::FOCUS_ALL);
	rig.bar->grab_focus();

	CHECK(rig.paint() == "decrement, scroll_focus, increment, grabber");
}

TEST_CASE("[Stage][ScrollBar] hiding the bar drops a held arrow and a grabber drag") {
	BarRig rig;

	rig.press(97);
	CHECK(rig.paint() == "decrement, scroll, increment_pressed, grabber");
	rig.bar->hide();
	rig.bar->show();
	CHECK_MESSAGE(rig.paint() == "decrement, scroll, increment, grabber", "A hidden bar gets no release, so the arrow lets go on its own.");

	rig.press(15);
	rig.bar->hide();
	rig.bar->show();
	rig.move_to(60);
	CHECK(rig.bar->get_value() == 0);
}

TEST_CASE("[Stage][ScrollBar] a wheel notch is an eighth of a page") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);
		rig.bar->set_page(40);

		rig.wheel(MouseButton::WHEEL_DOWN);
		CHECK(rig.bar->get_value() == 5);
		rig.wheel(MouseButton::WHEEL_UP);
		CHECK(rig.bar->get_value() == 0);
		rig.wheel(MouseButton::WHEEL_UP);
		CHECK_MESSAGE(rig.bar->get_value() == 0, "The wheel stops at the start.");

		rig.wheel(MouseButton::WHEEL_DOWN, 2);
		CHECK_MESSAGE(rig.bar->get_value() == 10, "The event's factor scales the notch.");
	}
}

TEST_CASE("[Stage][ScrollBar] a wheel notch without a page is a sixteenth of the range") {
	BarRig rig;
	rig.bar->set_page(0);

	rig.wheel(MouseButton::WHEEL_DOWN);
	CHECK(rig.bar->get_value() == 6.25);
}

TEST_CASE("[Stage][ScrollBar] a wheel notch is never smaller than the step") {
	BarRig rig;
	rig.bar->set_step(20);

	rig.wheel(MouseButton::WHEEL_DOWN);
	CHECK(rig.bar->get_value() == 20);
}

TEST_CASE("[Stage][ScrollBar] only the vertical wheel scrolls and only on press") {
	BarRig rig;
	rig.bar->set_page(40);

	rig.wheel(MouseButton::WHEEL_LEFT);
	rig.wheel(MouseButton::WHEEL_RIGHT);
	rig.send_button(MouseButton::RIGHT, true, 50);
	rig.send_button(MouseButton::WHEEL_DOWN, false, 50);
	CHECK(rig.bar->get_value() == 0);
}

TEST_CASE("[Stage][ScrollBar] pan gestures scroll along the axis") {
	BarRig vertical(VERTICAL);
	vertical.bar->set_value(20);
	vertical.pan(Vector2(5, 3));
	CHECK_MESSAGE(vertical.bar->get_value() == 23, "A vertical bar reads the vertical part of the pan.");
	vertical.pan(Vector2(0, -2));
	CHECK(vertical.bar->get_value() == 21);
	vertical.pan(Vector2());
	CHECK(vertical.bar->get_value() == 21);

	BarRig horizontal(HORIZONTAL);
	horizontal.bar->set_value(20);
	horizontal.pan(Vector2(2, 4));
	CHECK_MESSAGE(horizontal.bar->get_value() == 22, "A horizontal bar reads the horizontal part of the pan.");
	horizontal.pan(Vector2(0, 4));
	CHECK_MESSAGE(horizontal.bar->get_value() == 26, "A purely vertical pan still moves a horizontal bar.");
}

TEST_CASE("[Stage][ScrollBar] a small pan still moves by the step") {
	BarRig rig;
	rig.bar->set_step(1);

	rig.pan(Vector2(0, 0.4));
	CHECK(rig.bar->get_value() == 1);
	rig.pan(Vector2(0, -0.4));
	CHECK(rig.bar->get_value() == 0);
}

TEST_CASE("[Stage][ScrollBar] arrow clicks move by the step, or by the custom step") {
	BarRig rig;
	rig.bar->set_value(40);

	rig.click(97);
	CHECK_MESSAGE(rig.bar->get_value() == 40, "A bar with no step has nothing to move by.");

	rig.bar->set_step(4);
	rig.click(97);
	CHECK(rig.bar->get_value() == 44);
	rig.click(3);
	CHECK(rig.bar->get_value() == 40);

	rig.bar->set_custom_step(7);
	rig.bar->set_step(0);
	rig.click(97);
	CHECK(rig.bar->get_value() == 47);
	rig.click(3);
	CHECK(rig.bar->get_value() == 40);
}

TEST_CASE("[Stage][ScrollBar] arrow keys follow the bar's axis and home and end go to the limits") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);
		rig.bar->set_custom_step(5);
		rig.bar->set_value(20);

		const Key forward = orientation == VERTICAL ? Key::DOWN : Key::RIGHT;
		const Key backward = orientation == VERTICAL ? Key::UP : Key::LEFT;
		const Key across_forward = orientation == VERTICAL ? Key::RIGHT : Key::DOWN;
		const Key across_backward = orientation == VERTICAL ? Key::LEFT : Key::UP;

		rig.key(forward);
		CHECK(rig.bar->get_value() == 25);
		rig.key(backward);
		CHECK(rig.bar->get_value() == 20);

		rig.key(across_forward);
		rig.key(across_backward);
		rig.key(Key::A);
		rig.key(forward, false);
		CHECK_MESSAGE(rig.bar->get_value() == 20, "Other axes, other keys and releases do nothing.");

		rig.key(Key::END);
		CHECK_MESSAGE(rig.bar->get_value() == 75, "The page keeps the value below the maximum.");
		rig.key(Key::HOME);
		CHECK(rig.bar->get_value() == 0);
	}
}

TEST_CASE("[Stage][ScrollBar] clicking the track pages towards the click") {
	BarRig rig;

	rig.click(60);
	CHECK_MESSAGE(rig.bar->get_value() == 25, "Below the grabber pages forward by one page.");
	rig.click(15);
	CHECK_MESSAGE(rig.bar->get_value() == 0, "Above the grabber pages back by one page.");

	rig.bar->set_value(70);
	rig.click(88);
	CHECK_MESSAGE(rig.bar->get_value() == 75, "Paging stops at the largest value.");
}

TEST_CASE("[Stage][ScrollBar] paging without a page moves a sixteenth of the range") {
	BarRig rig;
	rig.bar->set_page(0);

	rig.click(60);
	CHECK(rig.bar->get_value() == 6.25);
}

TEST_CASE("[Stage][ScrollBar] smooth scrolling glides to the page target at 500 units a second") {
	BarRig rig;
	rig.bar->set_smooth_scroll_enabled(true);

	rig.click(60);
	CHECK_MESSAGE(rig.bar->get_value() == 0, "The click only sets the target.");

	rig.frames(1, 0.02);
	CHECK(near_value(rig.bar->get_value(), 10));
	rig.frames(1, 0.02);
	CHECK(near_value(rig.bar->get_value(), 20));
	rig.frames(1, 0.02);
	CHECK_MESSAGE(rig.bar->get_value() == 25, "The last frame lands on the target instead of passing it.");
	rig.frames(3, 0.02);
	CHECK(rig.bar->get_value() == 25);
}

TEST_CASE("[Stage][ScrollBar] clicks during a smooth scroll stack on its target") {
	BarRig rig;
	rig.bar->set_smooth_scroll_enabled(true);

	rig.click(60);
	rig.click(60);
	rig.frames(2, 0.05);
	CHECK(rig.bar->get_value() == 50);
}

TEST_CASE("[Stage][ScrollBar] dragging the grabber moves the value by the share of the track travelled") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);
		SIGNAL_WATCH(rig.bar, "scrolling");

		// The grabber covers 10 to 33, so 15 grips it 5 units in. A quarter
		// of the 76 units of travel is 19.
		rig.press(15);
		rig.move_to(34);
		CHECK(rig.bar->get_value() == 25);
		SIGNAL_CHECK("scrolling", { {} });

		rig.move_to(34);
		SIGNAL_CHECK_FALSE("scrolling");

		rig.move_to(300);
		CHECK_MESSAGE(rig.bar->get_value() == 75, "The grabber stops at the end of the track.");
		SIGNAL_CHECK("scrolling", { {} });
		rig.move_to(-40);
		CHECK_MESSAGE(rig.bar->get_value() == 0, "And at the start.");
		SIGNAL_CHECK("scrolling", { {} });

		rig.release(-40);
		rig.move_to(60);
		CHECK_MESSAGE(rig.bar->get_value() == 0, "After the release the pointer only hovers.");

		SIGNAL_UNWATCH(rig.bar, "scrolling");
	}
}

TEST_CASE("[Stage][ScrollBar] scrolling is emitted for moves and not for a bar already at its end") {
	BarRig rig;
	SIGNAL_WATCH(rig.bar, "scrolling");

	rig.bar->scroll(10);
	SIGNAL_CHECK("scrolling", { {} });
	rig.bar->scroll_to(10);
	SIGNAL_CHECK_FALSE("scrolling");
	rig.bar->scroll_to(500);
	CHECK(rig.bar->get_value() == 75);
	SIGNAL_CHECK("scrolling", { {} });
	rig.bar->scroll(10);
	SIGNAL_CHECK_FALSE("scrolling");

	SIGNAL_UNWATCH(rig.bar, "scrolling");
}

TEST_CASE("[Stage][ScrollBar] dragging a touch source scrolls the other way") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		BarRig rig(orientation);
		rig.add_touch_source();
		CHECK_FALSE(rig.bar->get_drag_node().is_empty());
		rig.bar->set_value(10);

		rig.touch(true);
		rig.drag_finger(-20);
		CHECK(rig.bar->get_value() == 30);
		rig.drag_finger(-5);
		CHECK(rig.bar->get_value() == 35);
		rig.drag_finger(10);
		CHECK_MESSAGE(rig.bar->get_value() == 25, "Dragging back scrolls back.");

		rig.touch(false);
		rig.drag_finger(-10);
		CHECK_MESSAGE(rig.bar->get_value() == 25, "A lifted finger no longer drags.");
	}
}

TEST_CASE("[Stage][ScrollBar] a flick keeps scrolling and slows down until the end") {
	BarRig rig;
	rig.add_touch_source();
	rig.bar->set_value(10);

	rig.touch(true);
	rig.drag_finger(-30);
	CHECK(rig.bar->get_value() == 40);

	// The frame after the drag measures the finger's speed: 30 units in 0.1 s.
	rig.frames(1, 0.1);
	CHECK(rig.bar->get_value() == 40);
	rig.touch(false);

	rig.frames(1, 0.1);
	CHECK_MESSAGE(near_value(rig.bar->get_value(), 70), "The first coasting frame moves at the measured 300 units a second.");
	rig.frames(1, 0.1);
	CHECK_MESSAGE(rig.bar->get_value() == 75, "The second frame is slower but still runs into the end.");
	rig.frames(3, 0.1);
	CHECK(rig.bar->get_value() == 75);
}

TEST_CASE("[Stage][ScrollBar] a finger held still does not coast") {
	BarRig rig;
	rig.add_touch_source();
	rig.bar->set_value(10);

	rig.touch(true);
	rig.frames(2, 0.1);
	rig.touch(false);
	rig.frames(2, 0.1);
	CHECK(rig.bar->get_value() == 10);
}

TEST_CASE("[Stage][ScrollBar] touches that the bar should not follow are ignored") {
	BarRig rig;
	rig.add_touch_source();
	rig.bar->set_value(10);

	rig.touch(true, InputEvent::DEVICE_ID_EMULATION);
	rig.drag_finger(-20);
	CHECK_MESSAGE(rig.bar->get_value() == 10, "Touches emulated from the mouse are left to the mouse handling.");
	rig.touch(false, InputEvent::DEVICE_ID_EMULATION);

	rig.bar->set_drag_node_enabled(false);
	rig.touch(true);
	rig.drag_finger(-20);
	CHECK_MESSAGE(rig.bar->get_value() == 10, "A disabled drag node is ignored.");
	rig.touch(false);

	rig.bar->set_drag_node_enabled(true);
	rig.bar->set_drag_node(EntityPath());
	rig.touch(true);
	rig.drag_finger(-20);
	CHECK_MESSAGE(rig.bar->get_value() == 10, "Clearing the drag node disconnects it.");
}

TEST_CASE("[Stage][ScrollBar] sounds follow what happened") {
	ThemeSoundProbe sounds(4);
	BarRig rig;
	for (int i = 0; i < 4; i++) {
		rig.bar->add_theme_sound_override(SOUND_NAMES[i], sounds.stream(i));
	}
	constexpr int DRAG_STARTED = 0;
	constexpr int DRAG_ENDED = 1;
	constexpr int VALUE_CHANGED = 2;
	constexpr int VALUE_REJECTED = 3;

	rig.wheel(MouseButton::WHEEL_DOWN);
	CHECK(sounds.take() == VALUE_CHANGED);
	rig.bar->set_value(0);
	rig.wheel(MouseButton::WHEEL_UP);
	CHECK_MESSAGE(sounds.take() == VALUE_REJECTED, "The bar is already at the start.");

	rig.key(Key::END);
	CHECK(sounds.take() == VALUE_CHANGED);

	rig.click(60);
	CHECK(sounds.take() == VALUE_CHANGED);

	rig.bar->set_value(0);
	rig.press(15);
	CHECK(sounds.take() == DRAG_STARTED);
	rig.release(15);
	CHECK(sounds.take() == DRAG_ENDED);

	rig.release(15);
	CHECK_MESSAGE(sounds.take() == -1, "A release with no drag is silent.");
}

} // namespace TestScrollBar

#endif // ADVANCED_GUI_DISABLED
