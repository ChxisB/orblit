/**************************************************************************/
/*  test_spin_box.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_spin_box)

#ifndef ADVANCED_GUI_DISABLED

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/object/message_queue.h"
#include "scene/resources/style_box.h"
#include "scene/resources/texture.h"
#include "scene/resources/theme.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/ui/spin_box.h"
#include "tests/scene/sound_probe.h"
#include "tests/signal_watcher.h"

namespace TestSpinBox {

// Every SpinBox in these tests is 100 wide and 40 tall. The theme gives the
// arrows 16 pixels, puts 4 pixels between them and the field, and leaves 2
// pixels between the two arrows. So the field ends at x 80, the up arrow
// fills x 84 to 100 and y 0 to 19, and the down arrow fills y 21 to 40.
constexpr float WIDTH = 100;
constexpr float HEIGHT = 40;

// Both arrows are enabled at this value, because it is neither end of the range.
constexpr double START_VALUE = 50;

const Rect2 UP_BUTTON(84, 0, 16, 19);
const Rect2 DOWN_BUTTON(84, 21, 16, 19);
const Point2 ON_UP(92, 9);
const Point2 ON_DOWN(92, 30);
const Point2 ON_FIELD(40, 20);

// The icons are 8 by 6, so they sit centered in the buttons.
const Rect2 UP_ICON(88, 6, 8, 6);
const Rect2 DOWN_ICON(88, 27, 8, 6);

const char *const ICON_NAMES[] = { "up", "up_hover", "up_pressed", "up_disabled", "down", "down_hover", "down_pressed", "down_disabled" };
const char *const STYLE_NAMES[] = {
	"up_background", "up_background_hovered", "up_background_pressed", "up_background_disabled",
	"down_background", "down_background_hovered", "down_background_pressed", "down_background_disabled",
	"field_and_buttons_separator", "up_down_buttons_separator"
};

struct Painted {
	String name;
	Rect2 rect;
};

using PaintLog = LocalVector<Painted>;

// Icons and styles that record what the SpinBox paints with them.
class SpinBoxProbeIcon : public Texture2D {
	ORBLIT_CLASS(SpinBoxProbeIcon, Texture2D);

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

class SpinBoxProbeStyle : public StyleBox {
	ORBLIT_CLASS(SpinBoxProbeStyle, StyleBox);

public:
	String name;
	PaintLog *log = nullptr;

	virtual float get_style_margin(Side) const override { return 0; }
	virtual void draw(RID, const Rect2 &in_rect) const override {
		log->push_back({ name, in_rect });
	}
};

// Reaches the accessibility actions that a screen reader would call.
class SpinBoxFieldProbe : public SpinBoxLineEdit {
	ORBLIT_CLASS(SpinBoxFieldProbe, SpinBoxLineEdit);

public:
	void increment() { _accessibility_action_inc(Variant()); }
	void decrement() { _accessibility_action_dec(Variant()); }
	String accessibility_name() const { return _get_accessibility_name(); }
};

Ref<SpinBoxProbeIcon> make_icon(PaintLog *in_log, const char *in_name, const Size2 &in_extent) {
	Ref<SpinBoxProbeIcon> icon;
	icon.instantiate();
	icon->name = in_name;
	icon->extent = in_extent;
	icon->log = in_log;
	return icon;
}

void flush_messages() {
	Stage::get_singleton()->process(0);
	MessageQueue::get_singleton()->flush();
}

Timer *find_repeat_timer(SpinBox *in_spin) {
	for (int i = 0; i < in_spin->get_child_count(); i++) {
		Timer *timer = Object::cast_to<Timer>(in_spin->get_child(i));
		if (timer != nullptr) {
			return timer;
		}
	}
	return nullptr;
}

bool has_warning(SpinBox *in_spin, const String &in_text) {
	for (const String &warning : static_cast<Entity *>(in_spin)->get_configuration_warnings()) {
		if (warning.contains(in_text)) {
			return true;
		}
	}
	return false;
}

// Puts one SpinBox on the stage with a fixed theme and sends it events.
class SpinBoxRig {
public:
	PaintLog painted;
	SpinBox *spin;

	SpinBoxRig() :
			spin(heap_new(SpinBox)) {
		for (const char *name : ICON_NAMES) {
			spin->add_theme_icon_override(name, make_icon(&painted, name, Size2(8, 6)));
		}
		for (const char *name : STYLE_NAMES) {
			Ref<SpinBoxProbeStyle> style;
			style.instantiate();
			style->name = name;
			style->log = &painted;
			spin->add_theme_style_override(name, style);
		}
		spin->add_theme_constant_override("buttons_vertical_separation", 2);
		spin->add_theme_constant_override("field_and_buttons_separation", 4);
		spin->add_theme_constant_override("buttons_width", 16);
		spin->add_theme_constant_override("icon_max_width", 0);

		spin->set_value(START_VALUE);
		spin->set_size(Size2(WIDTH, HEIGHT));
		Stage::get_singleton()->get_root()->add_child(spin);
		flush_messages();
	}

	~SpinBoxRig() {
		Input::get_singleton()->release_pressed_events();
		heap_delete(spin);
	}

	SpinBoxRig(const SpinBoxRig &) = delete;
	SpinBoxRig &operator=(const SpinBoxRig &) = delete;

	LineEdit *field() const { return spin->get_line_edit(); }
	String text() const { return field()->get_text(); }

	// The text follows the value when the SpinBox draws.
	String drawn_text() {
		redraw();
		return text();
	}

	// Pushing an unrelated event clears the flag that accept_event() sets.
	void reset_handled() {
		Ref<InputEventAction> idle;
		idle.instantiate();
		idle->set_action("spin_box_test_idle");
		spin->get_viewport()->push_input(idle);
	}

	bool was_handled() const { return spin->get_viewport()->is_input_handled(); }

	void send(const Ref<InputEvent> &in_event) {
		reset_handled();
		static_cast<Control *>(spin)->gui_input(in_event);
	}

	void send_button(MouseButton in_button, bool in_pressed, const Point2 &in_point, float in_factor = 1) {
		Ref<InputEventMouseButton> event;
		event.instantiate();
		event->set_button_index(in_button);
		event->set_pressed(in_pressed);
		event->set_position(in_point);
		event->set_factor(in_factor);
		send(event);
	}

	void press(const Point2 &in_point) { send_button(MouseButton::LEFT, true, in_point); }
	void release(const Point2 &in_point) { send_button(MouseButton::LEFT, false, in_point); }

	void click(const Point2 &in_point) {
		press(in_point);
		release(in_point);
	}

	void move_to(const Point2 &in_point, bool in_left_down = false, const Vector2 &in_relative = Vector2()) {
		Ref<InputEventMouseMotion> event;
		event.instantiate();
		event.ptr()->set_position(in_point);
		event->set_relative(in_relative);
		if (in_left_down) {
			event->set_button_mask(MouseButtonMask::LEFT);
		}
		send(event);
	}

	// Presses or releases the left button through the Input singleton, whose
	// state the repeat timer checks each time it fires.
	void set_left_held(bool in_held, const Point2 &in_point) {
		Ref<InputEventMouseButton> event;
		event.instantiate();
		event->set_button_index(MouseButton::LEFT);
		event->set_pressed(in_held);
		event->set_position(in_point);
		event->set_global_position(in_point);
		Input::get_singleton()->parse_input_event(event);
	}

	// CanvasItem refuses draw calls outside its own redraw, so this asks for
	// a redraw and lets the message queue run it.
	void redraw() {
		painted.clear();
		spin->queue_redraw();
		MessageQueue::get_singleton()->flush();
	}

	// Draws the SpinBox and returns what was painted, in paint order.
	String paint() {
		redraw();
		String names;
		for (uint32_t i = 0; i < painted.size(); i++) {
			names += i > 0 ? ", " : "";
			names += painted[i].name;
		}
		return names;
	}

	Rect2 painted_rect(const char *in_name) const {
		for (const Painted &item : painted) {
			if (item.name == in_name) {
				return item.rect;
			}
		}
		return Rect2();
	}

	// Focus is what starts and ends an edit, and the SpinBox hears about both
	// one message later.
	void start_editing() {
		field()->grab_focus();
		flush_messages();
	}

	// Leaving the field commits what was typed.
	void stop_editing() {
		field()->release_focus();
		flush_messages();
	}
};

TEST_CASE("[Stage][SpinBox] a new SpinBox has a field, the default range and no format") {
	SpinBox *spin = heap_new(SpinBox);

	CHECK(spin->get_line_edit() != nullptr);
	CHECK(spin->get_line_edit()->get_parent() == spin);
	CHECK(spin->get_value() == doctest::Approx(0.0));
	CHECK(spin->get_min() == doctest::Approx(0.0));
	CHECK(spin->get_max() == doctest::Approx(100.0));
	CHECK(spin->get_step() == doctest::Approx(1.0));
	CHECK_FALSE(spin->is_greater_allowed());
	CHECK_FALSE(spin->is_lesser_allowed());
	CHECK(spin->is_editable());
	CHECK(spin->get_format() == "");
	CHECK(spin->get_plural_format() == "");
	CHECK(spin->get_format_auto_translate_mode() == Entity::AUTO_TRANSLATE_MODE_DISABLED);
	CHECK_FALSE(spin->get_update_on_text_changed());
	CHECK(spin->get_custom_arrow_step() == 0.0);
	CHECK_FALSE(spin->is_custom_arrow_rounding());

	heap_delete(spin);
}

TEST_CASE("[Stage][SpinBox] the value stays inside the range unless a side is open") {
	SpinBox *spin = heap_new(SpinBox);
	spin->set_max(10.0);
	spin->set_value(20.0);
	CHECK(spin->get_value() == doctest::Approx(10.0));

	spin->set_allow_greater(true);
	spin->set_value(20.0);
	CHECK(spin->get_value() == doctest::Approx(20.0));

	spin->set_min(0.0);
	spin->set_value(-5.0);
	CHECK(spin->get_value() == doctest::Approx(0.0));

	spin->set_allow_lesser(true);
	spin->set_value(-3.0);
	CHECK(spin->get_value() == doctest::Approx(-3.0));

	heap_delete(spin);
}

TEST_CASE("[Stage][SpinBox] settings that belong to the field are handed to it") {
	SpinBox *spin = heap_new(SpinBox);

	spin->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	CHECK(spin->get_horizontal_alignment() == HORIZONTAL_ALIGNMENT_RIGHT);
	CHECK(spin->get_line_edit()->get_horizontal_alignment() == HORIZONTAL_ALIGNMENT_RIGHT);

	spin->set_editable(false);
	CHECK_FALSE(spin->is_editable());
	CHECK_FALSE(spin->get_line_edit()->is_editable());
	spin->set_editable(true);
	CHECK(spin->is_editable());

	spin->set_select_all_on_focus(true);
	CHECK(spin->is_select_all_on_focus());
	CHECK(spin->get_line_edit()->is_select_all_on_focus());

	heap_delete(spin);
}

TEST_CASE("[Stage][SpinBox] the field shows the value with the decimals of the step") {
	struct Row {
		double step;
		double value;
		const char *expected;
	};
	const Row rows[] = {
		{ 1, 3, "3" },
		{ 0.25, 0.25, "0.25" },
		{ 0.001, 0.5, "0.5" },
		{ 0.1, 12, "12.0" },
		{ 10, 30, "30" },
		{ 0.01, 0.126, "0.13" },
	};

	for (const Row &row : rows) {
		CAPTURE(row.step);
		SpinBoxRig rig;
		rig.spin->set_step(row.step);
		rig.spin->set_value(row.value);
		CHECK(rig.drawn_text() == row.expected);
	}
}

TEST_CASE("[Stage][SpinBox] a format wraps the number when the field is not being edited") {
	struct Row {
		const char *format;
		const char *plural;
		double value;
		const char *expected;
	};
	const Row rows[] = {
		{ "px %s deg", "", 42, "px 42 deg" },
		{ "%s px", "%s px", 3, "3 px" },
		{ "%s%%", "", 7, "7%" },
		{ "%d", "", 42, "42" },
		{ "%5.2f", "", 3, " 3.00" },
		{ "%03d", "", 5, "005" },
	};

	for (const Row &row : rows) {
		CAPTURE(row.format);
		SpinBoxRig rig;
		rig.spin->set_format_with_plural(row.format, row.plural);
		rig.spin->set_value(row.value);
		CHECK(rig.drawn_text() == row.expected);
	}
}

TEST_CASE("[Stage][SpinBox] a format that cannot be applied shows a placeholder") {
	SpinBoxRig rig;
	rig.spin->set_value(5);

	for (const char *format : { "bad%", "%s %s", "%d %d" }) {
		CAPTURE(format);
		rig.spin->set_format(format);
		CHECK(rig.drawn_text() == "<Invalid>");
	}

	rig.spin->set_format("%s");
	CHECK(rig.drawn_text() == "5");
}

TEST_CASE("[Stage][SpinBox] editing shows the plain number and finishing brings the format back") {
	SpinBoxRig rig;
	rig.spin->set_format("px %s");
	rig.spin->set_value(5);
	CHECK(rig.drawn_text() == "px 5");

	rig.start_editing();
	CHECK(rig.text() == "5");

	rig.field()->set_text("8");
	rig.stop_editing();
	CHECK(rig.spin->get_value() == doctest::Approx(8));
	CHECK(rig.text() == "px 8");
}

TEST_CASE("[Stage][SpinBox] a format without a string placeholder also gives way to the plain number while editing") {
	SpinBoxRig rig;
	rig.spin->set_format("%03d");
	rig.spin->set_value(7);
	CHECK(rig.drawn_text() == "007");

	rig.start_editing();
	CHECK(rig.text() == "7");
}

TEST_CASE("[Stage][SpinBox] formats that disagree on the string placeholder are flagged") {
	SpinBoxRig rig;
	rig.spin->set_format_with_plural("%s px", "%d px");
	rig.spin->set_value(2);

	CHECK(rig.drawn_text() == "<Invalid>");
	CHECK(has_warning(rig.spin, "must either both contain %s"));

	rig.spin->set_format_with_plural("%s px", "%s px");
	CHECK(rig.text() == "2 px");
	CHECK_FALSE(has_warning(rig.spin, "must either both contain %s"));
}

TEST_CASE("[Stage][SpinBox] configuration warnings name what is wrong with the formats") {
	struct Row {
		const char *format;
		const char *plural;
		const char *warning;
	};
	const Row rows[] = {
		{ "bad%", "", "The format property is not valid" },
		{ "%s", "bad%", "The plural_format property is not valid" },
		{ "", "%s", "The format property is empty" },
		{ "%s px", "%d px", "must either both contain %s" },
	};

	for (const Row &row : rows) {
		CAPTURE(row.warning);
		SpinBox *spin = heap_new(SpinBox);
		spin->set_format_with_plural(row.format, row.plural);
		CHECK(has_warning(spin, row.warning));
		heap_delete(spin);
	}

	SpinBox *clean = heap_new(SpinBox);
	clean->set_format_with_plural("%s px", "%s px");
	CHECK(static_cast<Entity *>(clean)->get_configuration_warnings().is_empty());
	heap_delete(clean);
}

TEST_CASE("[Stage][SpinBox] the plural format is chosen by the value when translation is on") {
	SpinBoxRig rig;
	rig.spin->set_format_with_plural("%s item", "%s items");

	rig.spin->set_value(2);
	CHECK_MESSAGE(rig.drawn_text() == "2 item", "Without translation the singular format is always used.");

	rig.spin->set_format_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_ALWAYS);
	rig.spin->set_value(1);
	CHECK(rig.drawn_text() == "1 item");
	rig.spin->set_value(2);
	CHECK(rig.drawn_text() == "2 items");
}

TEST_CASE("[Stage][SpinBox] the plural format is only an editor property while translation is on") {
	SpinBox *spin = heap_new(SpinBox);
	const auto shows = [&](const char *in_name) {
		List<PropertyInfo> properties;
		spin->get_property_list(&properties);
		for (const PropertyInfo &info : properties) {
			if (info.name == in_name) {
				return info.usage != PROPERTY_USAGE_NONE;
			}
		}
		return false;
	};

	CHECK_FALSE(shows("plural_format"));
	CHECK(shows("format"));
	spin->set_format_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_ALWAYS);
	CHECK(shows("plural_format"));

	heap_delete(spin);
}

TEST_CASE("[Stage][SpinBox] apply runs the typed text as an expression") {
	struct Row {
		const char *typed;
		double expected;
	};
	const Row rows[] = {
		{ "10+5", 15 },
		{ "(2+3)*2", 10 },
		{ "sqrt(16)", 4 },
		{ "pow(2,5)", 32 },
		{ "-4", -4 },
		{ "7;8", 7 },
	};

	SpinBox *spin = heap_new(SpinBox);
	spin->set_min(-100);
	spin->set_max(1000);
	for (const Row &row : rows) {
		CAPTURE(row.typed);
		spin->set_value(0);
		spin->get_line_edit()->set_text(row.typed);
		spin->apply();
		CHECK(spin->get_value() == doctest::Approx(row.expected));
	}

	heap_delete(spin);
}

TEST_CASE("[Stage][SpinBox] apply keeps the value when the text is not a number") {
	SpinBox *spin = heap_new(SpinBox);
	spin->set_value(12);

	for (const char *typed : { "___not_an_expression___", "abc", "2*", "" }) {
		CAPTURE(String(typed));
		MUTE_ERROR_PRINTING;
		spin->get_line_edit()->set_text(typed);
		spin->apply();
		UNMUTE_ERROR_PRINTING;
		CHECK(spin->get_value() == doctest::Approx(12));
	}

	heap_delete(spin);
}

TEST_CASE("[Stage][SpinBox] apply puts the number back into the field") {
	SpinBoxRig rig;
	rig.spin->set_step(0.5);

	rig.field()->set_text("1+1");
	rig.spin->apply();
	CHECK(rig.spin->get_value() == doctest::Approx(2));
	CHECK(rig.text() == "2.0");
}

TEST_CASE("[Stage][SpinBox] the value is applied while typing when update_on_text_changed is on") {
	SpinBoxRig rig;
	rig.spin->set_update_on_text_changed(true);
	SIGNAL_WATCH(rig.spin, "value_changed");

	rig.field()->set_text("12");
	rig.field()->emit_signal("text_changed", "12");
	flush_messages();
	CHECK(rig.spin->get_value() == doctest::Approx(12));

	rig.field()->set_text("1,5");
	rig.field()->emit_signal("text_changed", "1,5");
	flush_messages();
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(2), "A comma counts as a decimal point, and the step rounds 1.5 to 2.");

	SIGNAL_UNWATCH(rig.spin, "value_changed");
}

TEST_CASE("[Stage][SpinBox] text that ends in a decimal point waits for more digits") {
	SpinBoxRig rig;
	rig.spin->set_step(0.1);
	rig.spin->set_update_on_text_changed(true);
	rig.spin->set_value(3);
	rig.redraw();

	rig.field()->set_text("5.");
	rig.field()->emit_signal("text_changed", "5.");
	flush_messages();
	CHECK(rig.spin->get_value() == doctest::Approx(3));
	CHECK(rig.text() == "5.");
}

TEST_CASE("[Stage][SpinBox] text that starts with a decimal point gets a zero in front") {
	SpinBoxRig rig;
	rig.spin->set_update_on_text_changed(true);

	rig.field()->set_text(".");
	rig.field()->emit_signal("text_changed", ".");
	flush_messages();
	CHECK(rig.text() == "0.");
	CHECK(rig.field()->get_caret_column() == 2);

	rig.field()->set_text(",");
	rig.field()->emit_signal("text_changed", ",");
	flush_messages();
	CHECK(rig.text() == "0.");
}

TEST_CASE("[Stage][SpinBox] turning update_on_text_changed off stops the live updates") {
	SpinBoxRig rig;
	rig.spin->set_update_on_text_changed(true);
	rig.spin->set_update_on_text_changed(false);
	CHECK_FALSE(rig.spin->get_update_on_text_changed());

	rig.field()->set_text("40");
	rig.field()->emit_signal("text_changed", "40");
	flush_messages();
	CHECK(rig.spin->get_value() == doctest::Approx(START_VALUE));
}

TEST_CASE("[Stage][SpinBox] canceling an edit restores the text of the value") {
	SpinBoxRig rig;
	rig.spin->set_value(5);
	rig.start_editing();

	rig.field()->set_text("77");
	Input::get_singleton()->action_press("ui_cancel");
	rig.stop_editing();
	Input::get_singleton()->action_release("ui_cancel");

	CHECK(rig.spin->get_value() == doctest::Approx(5));
	CHECK(rig.text() == "5");
}

TEST_CASE("[Stage][SpinBox] finishing an edit with an empty field restores the text of the value") {
	SpinBoxRig rig;
	rig.spin->set_value(5);
	rig.start_editing();

	rig.field()->set_text("");
	rig.stop_editing();
	CHECK(rig.spin->get_value() == doctest::Approx(5));
	CHECK(rig.text() == "5");
}

TEST_CASE("[Stage][SpinBox] starting an edit selects everything when asked to") {
	SpinBoxRig rig;
	rig.spin->set_value(25);

	rig.start_editing();
	CHECK_FALSE(rig.field()->has_selection());
	rig.stop_editing();

	rig.spin->set_select_all_on_focus(true);
	rig.start_editing();
	CHECK(rig.field()->has_selection());
	CHECK(rig.field()->get_selected_text() == "25");
}

TEST_CASE("[Stage][SpinBox] the arrows and the field share the width") {
	SpinBoxRig rig;

	CHECK(rig.field()->get_offset(SIDE_LEFT) == 0);
	CHECK_MESSAGE(rig.field()->get_offset(SIDE_RIGHT) == -20, "The block is the button width plus the gap to the field.");

	rig.spin->add_theme_constant_override("buttons_width", 30);
	rig.redraw();
	CHECK(rig.field()->get_offset(SIDE_RIGHT) == -34);
	CHECK(rig.painted_rect("up_background").is_equal_approx(Rect2(70, 0, 30, 19)));
}

TEST_CASE("[Stage][SpinBox] the minimum size makes room for the arrows") {
	SpinBoxRig rig;
	rig.redraw();

	const Size2 field_minimum = rig.field()->get_bound_minimum_size();
	CHECK(rig.spin->get_minimum_size().is_equal_approx(Size2(field_minimum.width + 20, field_minimum.height)));
	CHECK(rig.spin->get_combined_minimum_size().width > 0);
	CHECK(rig.spin->get_combined_minimum_size().height > 0);
}

TEST_CASE("[Stage][SpinBox] a negative button width takes the widest icon") {
	SpinBoxRig rig;
	rig.spin->add_theme_constant_override("buttons_width", -1);

	rig.redraw();
	CHECK_MESSAGE(rig.field()->get_offset(SIDE_RIGHT) == -12, "Eight pixels of icon and four of gap.");
	CHECK(rig.painted_rect("up_background").is_equal_approx(Rect2(92, 0, 8, 19)));

	rig.spin->add_theme_constant_override("icon_max_width", 6);
	rig.redraw();
	CHECK_MESSAGE(rig.field()->get_offset(SIDE_RIGHT) == -10, "The icon width limit applies to the widest icon too.");
}

TEST_CASE("[Stage][SpinBox] icons shrink to the icon width limit and keep their proportions") {
	SpinBoxRig rig;
	rig.spin->add_theme_constant_override("icon_max_width", 4);

	rig.redraw();
	const Rect2 icon = rig.painted_rect("up");
	CHECK(icon.size.is_equal_approx(Size2(4, 3)));
	CHECK(icon.position.is_equal_approx(Point2(90, 8)));
}

TEST_CASE("[Stage][SpinBox] the arrows follow the layout direction") {
	SpinBoxRig rig;
	rig.spin->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);

	rig.redraw();
	CHECK(rig.painted_rect("up_background").is_equal_approx(Rect2(0, 0, 16, 19)));
	CHECK(rig.painted_rect("down_background").is_equal_approx(Rect2(0, 21, 16, 19)));
	CHECK(rig.painted_rect("field_and_buttons_separator").is_equal_approx(Rect2(16, 0, 4, 40)));
}

TEST_CASE("[Stage][SpinBox] the painted layout is separators, buttons, then icons") {
	SpinBoxRig rig;

	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background, up, down");

	CHECK(rig.painted_rect("up_down_buttons_separator").is_equal_approx(Rect2(84, 19, 16, 2)));
	CHECK(rig.painted_rect("field_and_buttons_separator").is_equal_approx(Rect2(80, 0, 4, 40)));
	CHECK(rig.painted_rect("up_background").is_equal_approx(UP_BUTTON));
	CHECK(rig.painted_rect("down_background").is_equal_approx(DOWN_BUTTON));
	CHECK(rig.painted_rect("up").is_equal_approx(UP_ICON));
	CHECK(rig.painted_rect("down").is_equal_approx(DOWN_ICON));
}

TEST_CASE("[Stage][SpinBox] the buttons split an odd height with the extra pixel going down") {
	SpinBoxRig rig;
	rig.spin->set_size(Size2(WIDTH, 41));

	rig.redraw();
	CHECK(rig.painted_rect("up_background").size.height == 19);
	CHECK(rig.painted_rect("down_background").is_equal_approx(Rect2(84, 21, 16, 20)));
}

TEST_CASE("[Stage][SpinBox] the gap between the arrows cannot be taller than the box") {
	SpinBoxRig rig;
	rig.spin->add_theme_constant_override("buttons_vertical_separation", 500);

	rig.redraw();
	CHECK(rig.painted_rect("up_down_buttons_separator").size.height == 40);
	CHECK(rig.painted_rect("up_background").size.height == 0);
	CHECK(rig.painted_rect("down_background").size.height == 0);
}

TEST_CASE("[Stage][SpinBox] an arrow looks hovered while the pointer is over it") {
	SpinBoxRig rig;

	rig.move_to(ON_UP);
	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background_hovered, down_background, up_hover, down");

	rig.move_to(ON_DOWN);
	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background_hovered, up, down_hover");

	rig.move_to(ON_FIELD);
	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background, up, down");
}

TEST_CASE("[Stage][SpinBox] leaving the box clears the hover") {
	SpinBoxRig rig;
	rig.move_to(ON_UP);
	rig.spin->notification(Control::NOTIFICATION_MOUSE_EXIT);

	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background, up, down");
}

TEST_CASE("[Stage][SpinBox] an arrow looks pressed from the press until the release") {
	SpinBoxRig rig;

	rig.press(ON_DOWN);
	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background_pressed, up, down_pressed");

	rig.release(ON_DOWN);
	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background, up, down");
}

TEST_CASE("[Stage][SpinBox] an arrow at its limit looks disabled") {
	SpinBoxRig rig;

	rig.spin->set_value(0);
	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background_disabled, up, down_disabled");

	rig.spin->set_value(100);
	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background_disabled, down_background, up_disabled, down");

	// The disabled state is worked out when the value changes, so the flag comes first.
	rig.spin->set_value(START_VALUE);
	rig.spin->set_allow_greater(true);
	rig.spin->set_value(100);
	CHECK_MESSAGE(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background, down_background, up, down", "An open side never disables its arrow.");
}

TEST_CASE("[Stage][SpinBox] both arrows look disabled while the box is not editable") {
	SpinBoxRig rig;
	rig.spin->set_value(50);
	rig.spin->set_editable(false);

	CHECK(rig.paint() == "up_down_buttons_separator, field_and_buttons_separator, up_background_disabled, down_background_disabled, up_disabled, down_disabled");
}

TEST_CASE("[Stage][SpinBox] a left click on an arrow steps the value") {
	SpinBoxRig rig;
	rig.spin->set_value(50);
	SIGNAL_WATCH(rig.spin, "value_changed");

	rig.click(ON_UP);
	CHECK(rig.spin->get_value() == doctest::Approx(51));
	rig.click(ON_DOWN);
	rig.click(ON_DOWN);
	CHECK(rig.spin->get_value() == doctest::Approx(49));

	rig.click(ON_FIELD);
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(49), "A click on the field leaves the value alone.");

	SIGNAL_UNWATCH(rig.spin, "value_changed");
}

TEST_CASE("[Stage][SpinBox] the arrows step by the range step unless a custom step is set") {
	SpinBoxRig rig;
	rig.spin->set_step(0.5);
	rig.spin->set_value(10);

	rig.click(ON_UP);
	CHECK(rig.spin->get_value() == doctest::Approx(10.5));

	rig.spin->set_custom_arrow_step(5);
	rig.click(ON_UP);
	CHECK(rig.spin->get_value() == doctest::Approx(15.5));
	rig.click(ON_DOWN);
	CHECK(rig.spin->get_value() == doctest::Approx(10.5));
}

TEST_CASE("[Stage][SpinBox] a rounding custom step lands on multiples of the step") {
	struct Row {
		double start;
		bool up;
		double expected;
	};
	const Row rows[] = {
		{ 3, true, 5 },
		{ 5, true, 10 },
		{ 5, false, 0 },
		{ 3, false, 0 },
		{ 12, true, 15 },
		{ 12, false, 10 },
	};

	for (const Row &row : rows) {
		CAPTURE(row.start);
		CAPTURE(row.up);
		SpinBoxRig rig;
		rig.spin->set_custom_arrow_step(5);
		rig.spin->set_custom_arrow_round(true);
		rig.spin->set_value(row.start);
		rig.click(row.up ? ON_UP : ON_DOWN);
		CHECK(rig.spin->get_value() == doctest::Approx(row.expected));
	}
}

TEST_CASE("[Stage][SpinBox] the custom step is snapped to the range step when rounding") {
	SpinBoxRig rig;
	rig.spin->set_step(2);
	rig.spin->set_custom_arrow_step(5);
	rig.spin->set_custom_arrow_round(true);
	rig.spin->set_value(0);

	rig.click(ON_UP);
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(6), "Five snaps to six, the nearest multiple of the step.");
}

TEST_CASE("[Stage][SpinBox] a right click on an arrow jumps to the end of the range") {
	SpinBoxRig rig;
	rig.spin->set_value(40);

	rig.send_button(MouseButton::RIGHT, true, ON_UP);
	CHECK(rig.spin->get_value() == doctest::Approx(100));
	rig.send_button(MouseButton::RIGHT, true, ON_DOWN);
	CHECK(rig.spin->get_value() == doctest::Approx(0));

	rig.spin->set_value(40);
	rig.send_button(MouseButton::RIGHT, true, ON_FIELD);
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(40), "A right click on the field does nothing.");
}

TEST_CASE("[Stage][SpinBox] the wheel steps the value only while the field is being edited") {
	SpinBoxRig rig;
	rig.spin->set_value(50);

	rig.send_button(MouseButton::WHEEL_UP, true, ON_FIELD);
	CHECK(rig.spin->get_value() == doctest::Approx(50));
	CHECK_FALSE(rig.was_handled());

	rig.start_editing();
	rig.send_button(MouseButton::WHEEL_UP, true, ON_FIELD);
	CHECK(rig.spin->get_value() == doctest::Approx(51));
	CHECK(rig.was_handled());

	rig.send_button(MouseButton::WHEEL_DOWN, true, ON_FIELD);
	rig.send_button(MouseButton::WHEEL_DOWN, true, ON_FIELD);
	CHECK(rig.spin->get_value() == doctest::Approx(49));

	rig.send_button(MouseButton::WHEEL_UP, true, ON_FIELD, 3);
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(52), "The wheel factor scales the step.");
}

TEST_CASE("[Stage][SpinBox] a box that is not editable ignores the mouse") {
	SpinBoxRig rig;
	rig.spin->set_value(50);
	rig.spin->set_editable(false);

	rig.click(ON_UP);
	rig.send_button(MouseButton::RIGHT, true, ON_DOWN);
	CHECK(rig.spin->get_value() == doctest::Approx(50));
	CHECK(find_repeat_timer(rig.spin)->is_stopped());
}

TEST_CASE("[Stage][SpinBox] a press on the field takes focus and a press on an arrow does too") {
	SpinBoxRig rig;

	rig.press(ON_FIELD);
	CHECK(rig.field()->has_focus());
	rig.field()->release_focus();
	rig.release(ON_FIELD);

	rig.press(ON_UP);
	CHECK(rig.field()->has_focus());
}

TEST_CASE("[Stage][SpinBox] holding an arrow waits, then repeats quickly until the button is let go") {
	SpinBoxRig rig;
	Timer *timer = find_repeat_timer(rig.spin);
	REQUIRE(timer != nullptr);
	CHECK(timer->is_stopped());

	rig.set_left_held(true, ON_UP);
	CHECK(rig.spin->get_value() == doctest::Approx(START_VALUE + 1));
	CHECK_FALSE(timer->is_stopped());
	CHECK(timer->is_one_shot());
	CHECK(timer->get_wait_time() == doctest::Approx(0.6));

	timer->emit_signal("timeout");
	CHECK_FALSE(timer->is_one_shot());
	CHECK(timer->get_wait_time() == doctest::Approx(0.075));
	CHECK_FALSE(timer->is_stopped());

	rig.set_left_held(false, ON_UP);
	CHECK(timer->is_stopped());
}

TEST_CASE("[Stage][SpinBox] letting go of the left button stops the repeat") {
	SpinBoxRig rig;
	Timer *timer = find_repeat_timer(rig.spin);

	rig.press(ON_UP);
	CHECK_FALSE(timer->is_stopped());
	rig.release(ON_UP);
	CHECK(timer->is_stopped());
}

TEST_CASE("[Stage][SpinBox] a timeout without the button held stops the timer and steps nothing") {
	SpinBoxRig rig;
	Timer *timer = find_repeat_timer(rig.spin);

	rig.press(ON_UP);
	rig.spin->set_value(10);
	Input::get_singleton()->release_pressed_events();
	timer->emit_signal("timeout");
	CHECK(timer->is_stopped());
	CHECK(rig.spin->get_value() == doctest::Approx(10));
}

TEST_CASE("[Stage][SpinBox] dragging over the field scrubs the value") {
	SpinBoxRig rig;
	rig.spin->set_value(50);
	rig.press(ON_FIELD);

	rig.move_to(ON_FIELD + Vector2(0, -1), true, Vector2(0, -1));
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(50), "A move of one pixel is still a click.");

	rig.move_to(ON_FIELD + Vector2(0, -5), true, Vector2(0, -4));
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(50), "The move that crosses the threshold only starts the drag.");

	rig.move_to(ON_FIELD + Vector2(0, -105), true, Vector2(0, -100));
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(90), "A travel of 100 pixels is worth 100^1.8 hundredths of a step.");
}

TEST_CASE("[Stage][SpinBox] dragging down lowers the value and the range clamps it") {
	SpinBoxRig rig;
	rig.spin->set_value(50);
	rig.press(ON_FIELD);
	rig.move_to(ON_FIELD + Vector2(0, 10), true, Vector2(0, 10));
	rig.move_to(ON_FIELD + Vector2(0, 20), true, Vector2(0, 10));
	CHECK(rig.spin->get_value() < 50);

	rig.move_to(ON_FIELD + Vector2(0, 2000), true, Vector2(0, 2000));
	CHECK(rig.spin->get_value() == doctest::Approx(0));

	rig.move_to(ON_FIELD + Vector2(0, -4000), true, Vector2(0, -4000));
	CHECK(rig.spin->get_value() == doctest::Approx(100));
}

TEST_CASE("[Stage][SpinBox] the value stays put when the pointer moves without the left button") {
	SpinBoxRig rig;
	rig.spin->set_value(50);
	rig.press(ON_FIELD);

	rig.move_to(ON_FIELD + Vector2(0, -30), false, Vector2(0, -30));
	rig.move_to(ON_FIELD + Vector2(0, -60), false, Vector2(0, -30));
	CHECK(rig.spin->get_value() == doctest::Approx(50));
}

TEST_CASE("[Stage][SpinBox] a drag that was never pressed does nothing") {
	SpinBoxRig rig;
	rig.spin->set_value(50);

	rig.move_to(ON_FIELD + Vector2(0, -30), true, Vector2(0, -30));
	rig.move_to(ON_FIELD + Vector2(0, -60), true, Vector2(0, -30));
	CHECK(rig.spin->get_value() == doctest::Approx(50));
}

TEST_CASE("[Stage][SpinBox] a drag ends on release and the next press starts from the new value") {
	SpinBoxRig rig;
	rig.spin->set_value(50);

	rig.press(ON_FIELD);
	rig.move_to(ON_FIELD + Vector2(0, -10), true, Vector2(0, -10));
	rig.move_to(ON_FIELD + Vector2(0, -40), true, Vector2(0, -30));
	const double after_first = rig.spin->get_value();
	CHECK(after_first > 50);
	rig.release(ON_FIELD);

	rig.move_to(ON_FIELD + Vector2(0, -80), true, Vector2(0, -40));
	CHECK_MESSAGE(rig.spin->get_value() == doctest::Approx(after_first), "Without a press the move does not drag.");

	rig.press(ON_FIELD);
	rig.move_to(ON_FIELD + Vector2(0, 10), true, Vector2(0, 10));
	rig.move_to(ON_FIELD + Vector2(0, 20), true, Vector2(0, 10));
	CHECK(rig.spin->get_value() < after_first);
}

TEST_CASE("[Stage][SpinBox] a drag ends when the box is hidden") {
	SpinBoxRig rig;
	rig.spin->set_value(50);

	rig.press(ON_FIELD);
	rig.move_to(ON_FIELD + Vector2(0, -10), true, Vector2(0, -10));
	rig.spin->hide();
	rig.spin->show();
	rig.move_to(ON_FIELD + Vector2(0, -60), true, Vector2(0, -50));
	CHECK(rig.spin->get_value() == doctest::Approx(50));
}

TEST_CASE("[Stage][SpinBox] a drag ends when the box leaves the stage") {
	SpinBoxRig rig;
	rig.spin->set_value(50);

	rig.press(ON_FIELD);
	rig.move_to(ON_FIELD + Vector2(0, -10), true, Vector2(0, -10));
	Stage::get_singleton()->get_root()->remove_child(rig.spin);
	Stage::get_singleton()->get_root()->add_child(rig.spin);
	rig.move_to(ON_FIELD + Vector2(0, -60), true, Vector2(0, -50));
	CHECK(rig.spin->get_value() == doctest::Approx(50));
}

TEST_CASE("[Stage][SpinBox] the field ignores its own input events while a drag is going on") {
	SpinBoxRig rig;
	rig.spin->set_value(50);
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	motion->set_position(ON_FIELD);

	rig.reset_handled();
	rig.field()->emit_signal("gui_input", motion);
	CHECK_FALSE(rig.was_handled());

	rig.press(ON_FIELD);
	rig.move_to(ON_FIELD + Vector2(0, -10), true, Vector2(0, -10));
	rig.reset_handled();
	rig.field()->emit_signal("gui_input", motion);
	CHECK(rig.was_handled());
}

TEST_CASE("[Stage][SpinBox] a screen reader can step the value from the field") {
	SpinBox *spin = heap_new(SpinBox);
	spin->set_value(10);
	spin->set_step(2);

	SpinBoxFieldProbe *probe = heap_new(SpinBoxFieldProbe);
	spin->add_child(probe);

	probe->increment();
	CHECK(spin->get_value() == doctest::Approx(12));
	probe->decrement();
	probe->decrement();
	CHECK(spin->get_value() == doctest::Approx(8));

	spin->set_step(0);
	probe->increment();
	CHECK_MESSAGE(spin->get_value() == doctest::Approx(9), "A continuous range steps by one.");

	spin->set_accessibility_name("Count");
	CHECK(probe->accessibility_name() == "Count");

	spin->remove_child(probe);
	heap_delete(probe);
	heap_delete(spin);
}

TEST_CASE("[Stage][SpinBox] sounds follow what happened") {
	ThemeSoundProbe sounds(4);
	SpinBoxRig rig;
	constexpr int PRESSED = 0;
	constexpr int PRESSED_DISABLED = 1;
	constexpr int DRAG_STARTED = 2;
	constexpr int DRAG_ENDED = 3;
	const char *const names[] = { "pressed_sound", "pressed_disabled_sound", "drag_started_sound", "drag_ended_sound" };

	Ref<Theme> slider_theme;
	slider_theme.instantiate();
	for (int i = 0; i < 4; i++) {
		if (i < DRAG_STARTED) {
			rig.spin->add_theme_sound_override(names[i], sounds.stream(i));
		} else {
			// The drag sounds are looked up under the Slider theme type, which overrides do not reach.
			slider_theme->set_theme_item(Theme::DATA_TYPE_SOUND, names[i], "Slider", sounds.stream(i));
		}
	}
	rig.spin->set_theme(slider_theme);

	rig.spin->set_value(50);
	rig.click(ON_UP);
	CHECK(sounds.take() == PRESSED);

	rig.spin->set_value(99);
	rig.click(ON_UP);
	CHECK(rig.spin->get_value() == doctest::Approx(100));
	CHECK_MESSAGE(sounds.take() == PRESSED, "The press that reaches the limit still counts as a normal press.");

	rig.click(ON_UP);
	CHECK_MESSAGE(sounds.take() == PRESSED_DISABLED, "The arrow is at its limit now.");
	rig.click(ON_DOWN);
	CHECK(sounds.take() == PRESSED);

	rig.spin->set_value(0);
	rig.send_button(MouseButton::RIGHT, true, ON_UP);
	CHECK(sounds.take() == PRESSED);
	rig.send_button(MouseButton::RIGHT, true, ON_UP);
	CHECK(sounds.take() == PRESSED_DISABLED);
	rig.send_button(MouseButton::RIGHT, true, ON_FIELD);
	CHECK(sounds.take() == -1);

	rig.stop_editing();
	sounds.take();
	rig.spin->set_value(50);
	rig.send_button(MouseButton::WHEEL_UP, true, ON_FIELD);
	CHECK_MESSAGE(sounds.take() == -1, "The wheel does nothing outside an edit.");
	rig.start_editing();
	rig.send_button(MouseButton::WHEEL_UP, true, ON_FIELD);
	CHECK(sounds.take() == PRESSED);
	rig.spin->set_value(0);
	rig.send_button(MouseButton::WHEEL_DOWN, true, ON_FIELD);
	CHECK(sounds.take() == PRESSED_DISABLED);
	rig.stop_editing();
	sounds.take();

	rig.spin->set_value(50);
	rig.press(ON_FIELD);
	CHECK(sounds.take() == -1);
	rig.move_to(ON_FIELD + Vector2(0, -10), true, Vector2(0, -10));
	CHECK(sounds.take() == DRAG_STARTED);
	rig.move_to(ON_FIELD + Vector2(0, -20), true, Vector2(0, -10));
	CHECK_MESSAGE(sounds.take() == -1, "Only the start of the drag makes a sound.");
	rig.release(ON_FIELD);
	CHECK(sounds.take() == DRAG_ENDED);

	rig.click(ON_FIELD);
	CHECK_MESSAGE(sounds.take() == -1, "A click that never became a drag has no drag sounds.");

	rig.spin->set_editable(false);
	rig.click(ON_UP);
	CHECK(sounds.take() == -1);
}

} // namespace TestSpinBox

#endif // ADVANCED_GUI_DISABLED
