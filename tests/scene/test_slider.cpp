/**************************************************************************/
/*  test_slider.cpp                                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_slider)

#ifndef ADVANCED_GUI_DISABLED

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/math/math_funcs.h"
#include "scene/resources/style_box.h"
#include "scene/resources/texture.h"
#include "scene/stage/stage.h"
#include "scene/ui/slider.h"
#include "scene/ui/slider_layout.h"
#include "tests/scene/sound_probe.h"
#include "tests/signal_watcher.h"

namespace TestSlider {

// Every slider in these tests is 100 units long and 20 across. The track is
// 4 thick and the grabber is a 10 unit square, so the grabber travels 90
// units and the pointer positions below land on whole values. The range is
// 0 to 100 in steps of 1.
constexpr float LENGTH = 100;
constexpr float BREADTH = 20;

const Orientation ORIENTATIONS[] = { HORIZONTAL, VERTICAL };

// A point `in_along` units down the slider and `in_across` units from its edge.
Vector2 on_axis(Orientation in_orientation, double in_along, double in_across) {
	Vector2 point;
	point[in_orientation] = in_along;
	point[1 - in_orientation] = in_across;
	return point;
}

struct Painted {
	String name;
	Rect2 rect;
};

using PaintLog = LocalVector<Painted>;

// Icons and styles that record what the slider paints with them.
class SliderProbeIcon : public Texture2D {
	ORBLIT_CLASS(SliderProbeIcon, Texture2D);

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

class SliderProbeStyle : public StyleBox {
	ORBLIT_CLASS(SliderProbeStyle, StyleBox);

public:
	String name;
	PaintLog *log = nullptr;

	virtual float get_style_margin(Side) const override { return 0; }
	virtual void draw(RID, const Rect2 &in_rect) const override {
		log->push_back({ name, in_rect });
	}
};

const char *const GRABBER_NAMES[] = { "grabber", "grabber_highlight", "grabber_disabled" };
const char *const STYLE_NAMES[] = { "slider", "grabber_area", "grabber_area_highlight" };
const char *const CONSTANT_NAMES[] = { "center_grabber", "grabber_offset", "grabber_max_size", "tick_offset", "tick_max_size" };
const char *const SOUND_NAMES[] = { "drag_started_sound", "drag_ended_sound", "value_changed_sound", "value_change_rejected_sound" };

Slider *make_slider(Orientation in_orientation) {
	if (in_orientation == HORIZONTAL) {
		return heap_new(HSlider);
	}
	return heap_new(VSlider);
}

Ref<SliderProbeIcon> make_icon(PaintLog *in_log, const char *in_name, const Size2 &in_extent) {
	Ref<SliderProbeIcon> icon;
	icon.instantiate();
	icon->name = in_name;
	icon->extent = in_extent;
	icon->log = in_log;
	return icon;
}

void check_rects(const LocalVector<Rect2> &in_actual, std::initializer_list<Rect2> in_expected) {
	CHECK(in_actual.size() == in_expected.size());
	uint32_t index = 0;
	for (const Rect2 &expected : in_expected) {
		if (index < in_actual.size()) {
			CAPTURE(index);
			CHECK(in_actual[index].is_equal_approx(expected));
		}
		index++;
	}
}

// Puts one slider on the stage with a fixed theme and sends it events.
class SliderRig {
	Orientation orientation;

public:
	PaintLog painted;
	Slider *slider;

	explicit SliderRig(Orientation in_orientation = HORIZONTAL) :
			orientation(in_orientation),
			slider(make_slider(in_orientation)) {
		for (const char *name : GRABBER_NAMES) {
			slider->add_theme_icon_override(name, make_icon(&painted, name, Size2(10, 10)));
		}
		slider->add_theme_icon_override("tick", make_icon(&painted, "tick", Size2(4, 6)));
		for (const char *name : STYLE_NAMES) {
			Ref<SliderProbeStyle> style;
			style.instantiate();
			style->name = name;
			style->log = &painted;
			if (String(name) == "slider") {
				style->set_content_margin_all(2);
			}
			slider->add_theme_style_override(name, style);
		}
		for (const char *name : CONSTANT_NAMES) {
			slider->add_theme_constant_override(name, 0);
		}

		slider->set_size(on_axis(orientation, LENGTH, BREADTH));
		Stage::get_singleton()->get_root()->add_child(slider);
		settle();
	}

	~SliderRig() { heap_delete(slider); }

	SliderRig(const SliderRig &) = delete;
	SliderRig &operator=(const SliderRig &) = delete;

	Vector2 at(double in_along) const { return on_axis(orientation, in_along, BREADTH / 2); }

	void settle() { Stage::get_singleton()->process(0); }

	void frames(int in_count, double in_delta) {
		for (int i = 0; i < in_count; i++) {
			Stage::get_singleton()->process(in_delta);
		}
	}

	void send(const Ref<InputEvent> &in_event) {
		static_cast<Control *>(slider)->gui_input(in_event);
	}

	void send_button(MouseButton in_button, bool in_pressed, double in_along) {
		Ref<InputEventMouseButton> event;
		event.instantiate();
		event->set_button_index(in_button);
		event->set_pressed(in_pressed);
		event->set_position(at(in_along));
		send(event);
	}

	void press(double in_along) { send_button(MouseButton::LEFT, true, in_along); }
	void release(double in_along) { send_button(MouseButton::LEFT, false, in_along); }

	void wheel(MouseButton in_button) { send_button(in_button, true, LENGTH / 2); }

	void move_to(double in_along) {
		Ref<InputEventMouseMotion> event;
		event.instantiate();
		event->set_position(at(in_along));
		send(event);
	}

	void key(Key in_key, bool in_pressed = true, bool in_echo = false) {
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_keycode(in_key);
		event->set_physical_keycode(in_key);
		event->set_pressed(in_pressed);
		event->set_echo(in_echo);
		send(event);
	}

	// Presses at `in_along`, moves to `in_to` and lets go. Returns the value
	// the drag ended on.
	double drag(double in_along, double in_to) {
		press(in_along);
		move_to(in_to);
		release(in_to);
		return slider->get_value();
	}

	void redraw() {
		painted.clear();
		slider->notification(Control::NOTIFICATION_DRAW);
	}

	// Draws the slider and returns what was painted, in paint order.
	String paint() {
		redraw();
		String names;
		for (uint32_t i = 0; i < painted.size(); i++) {
			names += i > 0 ? ", " : "";
			names += painted[i].name;
		}
		return names;
	}

	// Every rectangle painted for a theme item in the last paint() call.
	LocalVector<Rect2> painted_rects(const char *in_name) const {
		LocalVector<Rect2> rects;
		for (const Painted &item : painted) {
			if (item.name == in_name) {
				rects.push_back(item.rect);
			}
		}
		return rects;
	}

	Rect2 painted_rect(const char *in_name) const {
		const LocalVector<Rect2> rects = painted_rects(in_name);
		return rects.is_empty() ? Rect2() : rects[0];
	}
};

TEST_CASE("[Stage][Slider] a new slider is editable and scrollable and has no ticks") {
	HSlider *slider = heap_new(HSlider);

	CHECK(slider->get_value() == 0);
	CHECK(slider->get_min() == 0);
	CHECK(slider->get_max() == 100);
	CHECK(slider->get_step() == 1);
	CHECK(slider->get_ticks() == 0);
	CHECK_FALSE(slider->get_ticks_on_borders());
	CHECK(slider->get_ticks_position() == Slider::TICK_POSITION_BOTTOM_RIGHT);
	CHECK(slider->get_custom_step() == -1);
	CHECK(slider->is_editable());
	CHECK(slider->is_scrollable());
	CHECK(slider->get_focus_mode() == Control::FOCUS_ALL);

	heap_delete(slider);
}

TEST_CASE("[Stage][Slider] the shortcut classes shrink across their axis") {
	HSlider *horizontal = heap_new(HSlider);
	VSlider *vertical = heap_new(VSlider);

	CHECK(horizontal->get_v_size_flags() == Control::SIZE_SHRINK_BEGIN);
	CHECK(vertical->get_h_size_flags() == Control::SIZE_SHRINK_BEGIN);

	heap_delete(horizontal);
	heap_delete(vertical);
}

TEST_CASE("[Stage][Slider] minimum size follows the track along and the wider of track and grabber across") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		SliderRig rig(orientation);

		// A track 4 thick, a grabber 10 across.
		CHECK(rig.slider->get_minimum_size().is_equal_approx(on_axis(orientation, 4, 10)));

		rig.slider->add_theme_icon_override("grabber", make_icon(&rig.painted, "grabber", on_axis(orientation, 12, 16)));
		CHECK_MESSAGE(rig.slider->get_minimum_size().is_equal_approx(on_axis(orientation, 4, 16)), "A wide grabber sets the width across the slider.");

		rig.slider->add_theme_icon_override("grabber", make_icon(&rig.painted, "grabber", on_axis(orientation, 12, 2)));
		CHECK_MESSAGE(rig.slider->get_minimum_size().is_equal_approx(on_axis(orientation, 4, 4)), "A thin grabber leaves the track thickness.");
	}
}

TEST_CASE("[Stage][Slider] paint order is track, fill, ticks, grabber") {
	SliderRig rig;

	CHECK(rig.paint() == "slider, grabber_area, grabber");

	rig.slider->set_ticks(3);
	CHECK(rig.paint() == "slider, grabber_area, tick, grabber");
}

TEST_CASE("[Stage][Slider] a horizontal slider fills from the left up to the grabber") {
	SliderRig rig(HORIZONTAL);

	rig.redraw();
	CHECK(rig.painted_rect("slider").is_equal_approx(Rect2(0, 8, 100, 4)));
	CHECK(rig.painted_rect("grabber_area").is_equal_approx(Rect2(0, 8, 5, 4)));
	CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(0, 5, 10, 10)));

	rig.slider->set_value(50);
	rig.redraw();
	CHECK(rig.painted_rect("grabber_area").is_equal_approx(Rect2(0, 8, 50, 4)));
	CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(45, 5, 10, 10)));

	rig.slider->set_value(100);
	rig.redraw();
	CHECK(rig.painted_rect("grabber_area").is_equal_approx(Rect2(0, 8, 95, 4)));
	CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(90, 5, 10, 10)));
}

TEST_CASE("[Stage][Slider] a vertical slider fills from the bottom up to the grabber") {
	SliderRig rig(VERTICAL);

	rig.redraw();
	CHECK(rig.painted_rect("slider").is_equal_approx(Rect2(8, 0, 4, 100)));
	CHECK(rig.painted_rect("grabber_area").is_equal_approx(Rect2(8, 95, 4, 5)));
	CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(5, 90, 10, 10)));

	rig.slider->set_value(50);
	rig.redraw();
	CHECK(rig.painted_rect("grabber_area").is_equal_approx(Rect2(8, 50, 4, 50)));
	CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(5, 45, 10, 10)));

	rig.slider->set_value(100);
	rig.redraw();
	CHECK(rig.painted_rect("grabber_area").is_equal_approx(Rect2(8, 5, 4, 95)));
	CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(5, 0, 10, 10)));
}

TEST_CASE("[Stage][Slider] a range with no span paints the grabber at the end and no value at the start") {
	SliderRig rig;

	rig.slider->set_max(0);
	rig.redraw();
	CHECK_MESSAGE(rig.painted_rect("grabber").is_equal_approx(Rect2(90, 5, 10, 10)), "An empty range reads as full.");

	rig.slider->set_max(100);
	rig.slider->set_value(Math::NaN);
	rig.redraw();
	CHECK_MESSAGE(rig.painted_rect("grabber").is_equal_approx(Rect2(0, 5, 10, 10)), "A value that is not a number rests at the start.");
}

TEST_CASE("[Stage][Slider] a centered grabber runs past both ends by half its length") {
	SliderRig horizontal(HORIZONTAL);
	horizontal.slider->add_theme_constant_override("center_grabber", 1);

	horizontal.redraw();
	CHECK(horizontal.painted_rect("grabber_area").is_equal_approx(Rect2(0, 8, 0, 4)));
	CHECK(horizontal.painted_rect("grabber").is_equal_approx(Rect2(-5, 5, 10, 10)));

	horizontal.slider->set_value(100);
	horizontal.redraw();
	CHECK(horizontal.painted_rect("grabber_area").is_equal_approx(Rect2(0, 8, 100, 4)));
	CHECK(horizontal.painted_rect("grabber").is_equal_approx(Rect2(95, 5, 10, 10)));

	SliderRig vertical(VERTICAL);
	vertical.slider->add_theme_constant_override("center_grabber", 1);

	vertical.redraw();
	CHECK(vertical.painted_rect("grabber_area").is_equal_approx(Rect2(8, 100, 4, 0)));
	CHECK(vertical.painted_rect("grabber").is_equal_approx(Rect2(5, 95, 10, 10)));

	vertical.slider->set_value(100);
	vertical.redraw();
	CHECK(vertical.painted_rect("grabber_area").is_equal_approx(Rect2(8, 0, 4, 100)));
	CHECK(vertical.painted_rect("grabber").is_equal_approx(Rect2(5, -5, 10, 10)));
}

TEST_CASE("[Stage][Slider] a right to left layout mirrors a horizontal slider only") {
	SliderRig horizontal(HORIZONTAL);
	horizontal.slider->set_value(25);
	horizontal.slider->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);

	horizontal.redraw();
	CHECK(horizontal.painted_rect("grabber_area").is_equal_approx(Rect2(72, 8, 28, 4)));
	CHECK(horizontal.painted_rect("grabber").is_equal_approx(Rect2(67, 5, 10, 10)));

	SliderRig vertical(VERTICAL);
	vertical.slider->set_value(50);
	vertical.redraw();
	const Rect2 fill = vertical.painted_rect("grabber_area");
	const Rect2 grabber = vertical.painted_rect("grabber");

	vertical.slider->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);
	vertical.redraw();
	CHECK(vertical.painted_rect("grabber_area").is_equal_approx(fill));
	CHECK(vertical.painted_rect("grabber").is_equal_approx(grabber));
}

TEST_CASE("[Stage][Slider] grabber offset moves the grabber across and max size shrinks it") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		SliderRig rig(orientation);
		rig.slider->set_value(50);

		rig.slider->add_theme_constant_override("grabber_offset", 3);
		rig.redraw();
		CHECK(rig.painted_rect("grabber").is_equal_approx(Rect2(on_axis(orientation, 45, 8), Size2(10, 10))));

		rig.slider->add_theme_constant_override("grabber_offset", 0);
		rig.slider->add_theme_constant_override("grabber_max_size", 5);
		rig.redraw();
		const Rect2 grabber = rig.painted_rect("grabber");
		CHECK_MESSAGE(grabber.size.is_equal_approx(Size2(5, 5)), "The 10 unit icon shrinks to the 5 unit limit.");
		CHECK_MESSAGE(Math::is_equal_approx(grabber.position[1 - orientation], 7), "It stays centered across the track, cut to whole units.");
	}
}

TEST_CASE("[Stage][Slider] ticks sit inside the borders unless asked for them") {
	SliderRig rig(HORIZONTAL);

	rig.slider->set_ticks(3);
	rig.redraw();
	check_rects(rig.painted_rects("tick"), { Rect2(48, 12, 4, 6) });

	rig.slider->set_ticks_on_borders(true);
	rig.redraw();
	check_rects(rig.painted_rects("tick"), { Rect2(3, 12, 4, 6), Rect2(48, 12, 4, 6), Rect2(93, 12, 4, 6) });

	rig.slider->set_ticks(2);
	rig.redraw();
	CHECK_MESSAGE(rig.painted_rects("tick").size() == 2, "Two ticks are both borders.");

	rig.slider->set_ticks_on_borders(false);
	rig.redraw();
	CHECK_MESSAGE(rig.painted_rects("tick").size() == 0, "Without borders, two ticks leave nothing to paint.");

	rig.slider->set_ticks_on_borders(true);
	rig.slider->set_ticks(1);
	rig.redraw();
	CHECK_MESSAGE(rig.painted_rects("tick").size() == 0, "One tick divides nothing.");
}

TEST_CASE("[Stage][Slider] tick positions pick the side of the track") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		SliderRig rig(orientation);
		rig.slider->set_ticks(3);

		// The tick icon is 4 wide and 6 high. The middle tick sits 48 along a
		// horizontal track. A vertical track is 2 units shorter at the middle
		// because the icon is longer along it. A negative size draws the icon
		// mirrored, away from the track.
		const bool horizontal = orientation == HORIZONTAL;
		const Rect2 after = horizontal ? Rect2(48, 12, 4, 6) : Rect2(12, 47, 4, 6);
		const Rect2 before = horizontal ? Rect2(48, 2, 4, -6) : Rect2(4, 47, -4, 6);
		const Rect2 on_track = horizontal ? Rect2(48, 7, 4, 6) : Rect2(8, 47, 4, 6);

		rig.slider->set_ticks_position(Slider::TICK_POSITION_BOTTOM_RIGHT);
		rig.redraw();
		check_rects(rig.painted_rects("tick"), { after });

		rig.slider->set_ticks_position(Slider::TICK_POSITION_TOP_LEFT);
		rig.redraw();
		check_rects(rig.painted_rects("tick"), { before });

		rig.slider->set_ticks_position(Slider::TICK_POSITION_BOTH);
		rig.redraw();
		check_rects(rig.painted_rects("tick"), { after, before });

		rig.slider->set_ticks_position(Slider::TICK_POSITION_CENTER);
		rig.redraw();
		check_rects(rig.painted_rects("tick"), { on_track });

		rig.slider->set_ticks_position((Slider::TickPosition)4);
		rig.redraw();
		CHECK_MESSAGE(rig.painted_rects("tick").size() == 0, "A position outside the list paints no ticks.");
	}
}

TEST_CASE("[Stage][Slider] tick offset pushes ticks away from the track") {
	SliderRig rig(HORIZONTAL);
	rig.slider->set_ticks(3);
	rig.slider->add_theme_constant_override("tick_offset", 3);

	rig.redraw();
	check_rects(rig.painted_rects("tick"), { Rect2(48, 15, 4, 6) });

	rig.slider->set_ticks_position(Slider::TICK_POSITION_TOP_LEFT);
	rig.redraw();
	check_rects(rig.painted_rects("tick"), { Rect2(48, -1, 4, -6) });
}

TEST_CASE("[Stage][Slider] hover and focus highlight the slider and disabling dims it") {
	SliderRig rig;

	CHECK(rig.paint() == "slider, grabber_area, grabber");

	rig.slider->notification(Control::NOTIFICATION_MOUSE_ENTER);
	CHECK(rig.paint() == "slider, grabber_area_highlight, grabber_highlight");
	rig.slider->notification(Control::NOTIFICATION_MOUSE_EXIT);
	CHECK(rig.paint() == "slider, grabber_area, grabber");

	rig.slider->grab_focus();
	CHECK(rig.paint() == "slider, grabber_area_highlight, grabber_highlight");
	rig.slider->release_focus();

	rig.slider->notification(Control::NOTIFICATION_MOUSE_ENTER);
	rig.slider->set_editable(false);
	CHECK_MESSAGE(rig.paint() == "slider, grabber_area, grabber_disabled", "A disabled slider never highlights.");
	rig.slider->set_editable(true);
	CHECK(rig.paint() == "slider, grabber_area_highlight, grabber_highlight");
}

TEST_CASE("[Stage][Slider] a press jumps the grabber to the pointer and a drag follows it") {
	SliderRig rig(HORIZONTAL);

	rig.press(50);
	CHECK_MESSAGE(rig.slider->get_value() == 50, "The grabber centers on the pointer.");
	rig.move_to(59);
	CHECK(rig.slider->get_value() == 60);
	rig.move_to(14);
	CHECK(rig.slider->get_value() == 10);
	rig.release(14);

	rig.move_to(50);
	CHECK_MESSAGE(rig.slider->get_value() == 10, "Moving after the release does nothing.");

	CHECK(rig.drag(5, 5) == 0);
	CHECK(rig.drag(95, 95) == 100);
}

TEST_CASE("[Stage][Slider] a vertical slider grows upward") {
	SliderRig rig(VERTICAL);

	rig.press(50);
	CHECK(rig.slider->get_value() == 50);
	rig.move_to(41);
	CHECK_MESSAGE(rig.slider->get_value() == 60, "Moving the pointer up raises the value.");
	rig.release(41);

	CHECK(rig.drag(5, 5) == 100);
	CHECK(rig.drag(95, 95) == 0);
}

TEST_CASE("[Stage][Slider] a right to left layout flips a horizontal drag") {
	SliderRig rig(HORIZONTAL);
	rig.slider->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);

	CHECK(rig.drag(5, 5) == 100);
	CHECK(rig.drag(95, 95) == 0);

	rig.press(50);
	rig.move_to(59);
	CHECK(rig.slider->get_value() == 40);
	rig.release(59);
}

TEST_CASE("[Stage][Slider] a centered grabber maps the pointer straight onto the track") {
	SliderRig rig(HORIZONTAL);
	rig.slider->add_theme_constant_override("center_grabber", 1);

	CHECK(rig.drag(25, 25) == 25);
	CHECK(rig.drag(0, 0) == 0);
	CHECK(rig.drag(100, 100) == 100);
}

TEST_CASE("[Stage][Slider] a drag cannot move a slider shorter than its grabber") {
	SliderRig rig(HORIZONTAL);
	rig.slider->set_size(Size2(8, BREADTH));

	rig.press(4);
	const double after_press = rig.slider->get_value();
	rig.move_to(6);
	CHECK(rig.slider->get_value() == after_press);
	rig.release(6);
}

TEST_CASE("[Stage][Slider] drag signals report whether the drag changed the value") {
	SliderRig rig(HORIZONTAL);
	SIGNAL_WATCH(rig.slider, "drag_started");
	SIGNAL_WATCH(rig.slider, "drag_ended");
	SIGNAL_WATCH(rig.slider, "value_changed");

	rig.press(5);
	SIGNAL_CHECK("drag_started", { {} });
	SIGNAL_DISCARD("value_changed");
	rig.release(5);
	SIGNAL_CHECK("drag_ended", { { false } });

	rig.press(50);
	SIGNAL_CHECK("drag_started", { {} });
	SIGNAL_CHECK("value_changed", { { 50.0 } });
	rig.release(50);
	SIGNAL_CHECK("drag_ended", { { true } });

	rig.release(50);
	SIGNAL_CHECK("drag_ended", { { true } });

	SIGNAL_UNWATCH(rig.slider, "drag_started");
	SIGNAL_UNWATCH(rig.slider, "drag_ended");
	SIGNAL_UNWATCH(rig.slider, "value_changed");
}

TEST_CASE("[Stage][Slider] a drag moves a slider that shares its range") {
	SliderRig rig(HORIZONTAL);
	SliderRig partner(HORIZONTAL);
	partner.slider->share(rig.slider);

	rig.press(50);
	CHECK(partner.slider->get_value() == 50);
	rig.move_to(59);
	CHECK(partner.slider->get_value() == 60);
	rig.release(59);
}

TEST_CASE("[Stage][Slider] the wheel steps the value and focuses the slider") {
	for (const Orientation orientation : ORIENTATIONS) {
		CAPTURE(orientation);
		SliderRig rig(orientation);
		rig.slider->set_value(50);

		rig.wheel(MouseButton::WHEEL_UP);
		CHECK(rig.slider->get_value() == 51);
		CHECK(rig.slider->has_focus());
		rig.wheel(MouseButton::WHEEL_DOWN);
		rig.wheel(MouseButton::WHEEL_DOWN);
		CHECK(rig.slider->get_value() == 49);

		rig.slider->set_value(0);
		rig.wheel(MouseButton::WHEEL_DOWN);
		CHECK_MESSAGE(rig.slider->get_value() == 0, "The wheel stops at the limits.");

		rig.send_button(MouseButton::WHEEL_UP, false, 50);
		CHECK_MESSAGE(rig.slider->get_value() == 0, "Only the press of a wheel notch counts.");
	}
}

TEST_CASE("[Stage][Slider] a slider that is not scrollable ignores the wheel") {
	SliderRig rig;
	rig.slider->set_scrollable(false);

	rig.wheel(MouseButton::WHEEL_UP);
	CHECK(rig.slider->get_value() == 0);
	CHECK_FALSE(rig.slider->has_focus());

	rig.slider->set_scrollable(true);
	rig.wheel(MouseButton::WHEEL_UP);
	CHECK(rig.slider->get_value() == 1);
}

TEST_CASE("[Stage][Slider] arrow keys follow the slider's own axis") {
	SliderRig horizontal(HORIZONTAL);
	horizontal.slider->set_value(50);
	horizontal.key(Key::RIGHT);
	CHECK(horizontal.slider->get_value() == 51);
	horizontal.key(Key::LEFT);
	horizontal.key(Key::LEFT);
	CHECK(horizontal.slider->get_value() == 49);
	horizontal.key(Key::UP);
	horizontal.key(Key::DOWN);
	CHECK_MESSAGE(horizontal.slider->get_value() == 49, "Up and Down mean nothing to a horizontal slider.");

	SliderRig vertical(VERTICAL);
	vertical.slider->set_value(50);
	vertical.key(Key::UP);
	CHECK(vertical.slider->get_value() == 51);
	vertical.key(Key::DOWN);
	vertical.key(Key::DOWN);
	CHECK(vertical.slider->get_value() == 49);
	vertical.key(Key::LEFT);
	vertical.key(Key::RIGHT);
	CHECK_MESSAGE(vertical.slider->get_value() == 49, "Left and Right mean nothing to a vertical slider.");
}

TEST_CASE("[Stage][Slider] a custom step replaces the range step for the keys only") {
	SliderRig rig(HORIZONTAL);
	rig.slider->set_value(50);
	rig.slider->set_custom_step(5);

	rig.key(Key::RIGHT);
	CHECK(rig.slider->get_value() == 55);
	rig.wheel(MouseButton::WHEEL_UP);
	CHECK_MESSAGE(rig.slider->get_value() == 56, "The wheel keeps the range step.");

	rig.slider->set_custom_step(-3);
	rig.key(Key::LEFT);
	CHECK_MESSAGE(rig.slider->get_value() == 55, "A negative custom step falls back to the range step.");
}

TEST_CASE("[Stage][Slider] a right to left layout swaps the horizontal arrows only") {
	SliderRig horizontal(HORIZONTAL);
	horizontal.slider->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);
	horizontal.slider->set_value(50);
	horizontal.key(Key::LEFT);
	CHECK(horizontal.slider->get_value() == 51);
	horizontal.key(Key::RIGHT);
	horizontal.key(Key::RIGHT);
	CHECK(horizontal.slider->get_value() == 49);

	SliderRig vertical(VERTICAL);
	vertical.slider->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);
	vertical.slider->set_value(50);
	vertical.key(Key::UP);
	CHECK(vertical.slider->get_value() == 51);
}

TEST_CASE("[Stage][Slider] Home and End jump to the limits and releases and other keys do nothing") {
	SliderRig rig;
	rig.slider->set_value(50);

	rig.key(Key::END);
	CHECK(rig.slider->get_value() == 100);
	rig.key(Key::HOME);
	CHECK(rig.slider->get_value() == 0);

	rig.slider->set_value(50);
	rig.key(Key::END, false);
	rig.key(Key::RIGHT, false);
	rig.key(Key::A);
	CHECK(rig.slider->get_value() == 50);

	rig.key(Key::RIGHT, true, true);
	CHECK_MESSAGE(rig.slider->get_value() == 51, "A held arrow key repeats.");
}

TEST_CASE("[Stage][Slider] a slider that is not editable ignores every input") {
	SliderRig rig;
	rig.slider->set_value(50);
	rig.slider->set_editable(false);
	SIGNAL_WATCH(rig.slider, "drag_started");

	rig.press(10);
	rig.release(10);
	rig.wheel(MouseButton::WHEEL_UP);
	rig.key(Key::RIGHT);
	rig.key(Key::END);
	CHECK(rig.slider->get_value() == 50);
	SIGNAL_CHECK_FALSE("drag_started");

	SIGNAL_UNWATCH(rig.slider, "drag_started");
}

TEST_CASE("[Stage][Slider] a drag ends when the slider stops being editable, hidden or removed") {
	SliderRig rig;

	rig.press(50);
	rig.slider->set_editable(false);
	rig.slider->set_editable(true);
	rig.move_to(70);
	CHECK_MESSAGE(rig.slider->get_value() == 50, "Losing the right to edit ends the drag.");

	rig.press(50);
	rig.slider->hide();
	rig.slider->show();
	rig.move_to(70);
	CHECK_MESSAGE(rig.slider->get_value() == 50, "Hiding ends the drag.");

	rig.press(50);
	Stage::get_singleton()->get_root()->remove_child(rig.slider);
	Stage::get_singleton()->get_root()->add_child(rig.slider);
	rig.move_to(70);
	CHECK_MESSAGE(rig.slider->get_value() == 50, "Leaving the stage ends the drag.");
}

TEST_CASE("[Stage][Slider] sounds follow what happened") {
	ThemeSoundProbe sounds(4);
	SliderRig rig;
	for (int i = 0; i < 4; i++) {
		rig.slider->add_theme_sound_override(SOUND_NAMES[i], sounds.stream(i));
	}
	constexpr int DRAG_STARTED = 0;
	constexpr int DRAG_ENDED = 1;
	constexpr int VALUE_CHANGED = 2;
	constexpr int VALUE_REJECTED = 3;

	rig.key(Key::RIGHT);
	CHECK(sounds.take() == VALUE_CHANGED);
	rig.key(Key::LEFT);
	CHECK(sounds.take() == VALUE_CHANGED);
	rig.key(Key::LEFT);
	CHECK_MESSAGE(sounds.take() == VALUE_REJECTED, "The slider is already at the start.");

	rig.slider->set_value(100);
	rig.key(Key::RIGHT);
	CHECK_MESSAGE(sounds.take() == VALUE_REJECTED, "The slider is already at the end.");

	rig.key(Key::HOME);
	CHECK(sounds.take() == VALUE_CHANGED);
	rig.key(Key::HOME);
	CHECK(sounds.take() == VALUE_REJECTED);
	rig.key(Key::END);
	CHECK(sounds.take() == VALUE_CHANGED);

	rig.slider->set_value(0);
	rig.wheel(MouseButton::WHEEL_UP);
	CHECK(sounds.take() == VALUE_CHANGED);
	rig.slider->set_value(0);
	rig.wheel(MouseButton::WHEEL_DOWN);
	CHECK(sounds.take() == VALUE_REJECTED);

	rig.press(50);
	CHECK_MESSAGE(sounds.take() == DRAG_STARTED, "A press that jumps the grabber is a drag start, not a value change.");
	rig.release(50);
	CHECK(sounds.take() == DRAG_ENDED);
}

// The runner never advances the process frame, so every pad action that has
// been touched reads as just released. Naming a private member through an
// explicit instantiation is allowed, and lets the test step the counter.
struct EngineFramesTag {
	typedef uint64_t Engine::*type;
	friend type engine_frames_member(EngineFramesTag);
};

template <typename Tag, typename Tag::type Member>
struct EngineFramesAccess {
	friend typename Tag::type engine_frames_member(Tag) { return Member; }
};

template struct EngineFramesAccess<EngineFramesTag, &Engine::_process_frames>;

uint64_t &process_frames() {
	return Engine::get_singleton()->*engine_frames_member(EngineFramesTag());
}

TEST_CASE("[Stage][Slider] a held gamepad direction repeats after a pause and stops on release") {
	InputMap *map = InputMap::get_singleton();
	const Ref<InputEventJoypadButton> binding = InputEventJoypadButton::create_reference(JoyButton::DPAD_RIGHT);
	map->action_add_event("ui_right", binding);
	const uint64_t first_frame = process_frames();

	SliderRig rig;
	Ref<InputEventJoypadButton> button;
	button.instantiate();
	button->set_button_index(JoyButton::DPAD_RIGHT);
	button->set_pressed(true);
	Input::get_singleton()->parse_input_event(button);
	rig.send(button);
	CHECK_MESSAGE(rig.slider->get_value() == 1, "The press itself moves the value once.");

	process_frames()++;
	rig.frames(1, 0.4);
	CHECK_MESSAGE(rig.slider->get_value() == 1, "Nothing repeats before the pause is over.");

	process_frames()++;
	rig.frames(1, 0.2);
	CHECK(rig.slider->get_value() == 2);

	Ref<InputEventJoypadButton> release;
	release.instantiate();
	release->set_button_index(JoyButton::DPAD_RIGHT);
	release->set_pressed(false);
	Input::get_singleton()->parse_input_event(release);
	rig.frames(1, 1.0);
	process_frames()++;
	rig.frames(1, 1.0);
	CHECK_MESSAGE(rig.slider->get_value() == 2, "Letting go stops the repeat.");

	map->action_erase_event("ui_right", binding);
	process_frames() = first_frame;
}

TEST_CASE("[SliderLayout] icons shrink to the size limit and keep their ratio") {
	CHECK(SliderLayout::fit_icon_size(Size2(40, 20), 20).is_equal_approx(Size2(20, 10)));
	CHECK(SliderLayout::fit_icon_size(Size2(20, 40), 20).is_equal_approx(Size2(10, 20)));
	CHECK(SliderLayout::fit_icon_size(Size2(10, 10), 20).is_equal_approx(Size2(10, 10)));
	CHECK_MESSAGE(SliderLayout::fit_icon_size(Size2(40, 20), 0).is_equal_approx(Size2(40, 20)), "No limit leaves the icon alone.");
	CHECK(SliderLayout::fit_icon_size(Size2(40, 20), -5).is_equal_approx(Size2(40, 20)));
}

} // namespace TestSlider

#endif // ADVANCED_GUI_DISABLED
