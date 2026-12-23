/**************************************************************************/
/*  test_editor_spin_slider.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_spin_slider)

#ifdef TOOLS_ENABLED

#include "core/input/input.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/rendering/renderer_canvas_cull.h"
#include "systems/rendering/rendering_system_globals.h"
#include "tests/display_system_mock.h"
#include "tests/signal_watcher.h"

namespace TestEditorSpinSlider {

static void flush() {
	MessageQueue::get_singleton()->flush();
}

// A slider on the stage, from 0 to 100 and holding 50.
struct Rig {
	EditorSpinSlider *slider = nullptr;
	Control *handle = nullptr;

	Rig() {
		EditorThemeManager::initialize();
		slider = heap_new(EditorSpinSlider);
		slider->set_theme(EditorThemeManager::generate_theme());
		slider->set_size(Vector2(200, 40));
		slider->set_max(100);
		slider->set_value(50);
		handle = Object::cast_to<Control>(slider->get_child(0));
		Stage::get_singleton()->get_root()->add_child(slider);
		flush();
	}

	~Rig() {
		heap_delete(slider);
		flush();
		EditorThemeManager::finalize();
	}

	Point2 handle_center() const {
		return handle->get_global_position() + handle->get_size() * 0.5;
	}

	// Tinted draws are the highlighted pair of arrows.
	bool draws_highlight() const {
		const RendererCanvasCull::Item *item = RSG::canvas->canvas_item_owner.get_or_null(slider->get_canvas_item());
		for (const RendererCanvasRender::Item::Command *command = item->commands; command; command = command->next) {
			if (command->type == RendererCanvasRender::Item::Command::TYPE_RECT && static_cast<const RendererCanvasRender::Item::CommandRect *>(command)->modulate.r > 1.1f) {
				return true;
			}
		}
		return false;
	}
};

static void move(const Point2 &in_to, BitField<MouseButtonMask> in_mask = MouseButtonMask::NONE) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_to, in_mask, Key::NONE);
	flush();
}

static void press(const Point2 &in_at, MouseButton in_button) {
	SEND_GUI_MOUSE_BUTTON_EVENT(in_at, in_button, MouseButtonMask::LEFT, Key::NONE);
	flush();
}

static void release(const Point2 &in_at, MouseButton in_button) {
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(in_at, in_button, MouseButtonMask::NONE, Key::NONE);
	flush();
}

static LineEdit *open_field(const Rig &in_rig, const String &in_typed) {
	in_rig.slider->setup_and_show();
	flush();
	LineEdit *field = in_rig.slider->get_line_edit();
	field->set_text(in_typed);
	return field;
}

TEST_CASE("[Editor][EditorSpinSlider] A wheel notch over the held handle steps once") {
	Rig rig;
	move(Point2(20, 10));
	REQUIRE(rig.handle->is_visible());

	const Point2 at = rig.handle_center();
	move(at);
	press(at, MouseButton::LEFT);
	press(at, MouseButton::WHEEL_UP);
	release(at, MouseButton::WHEEL_UP);

	CHECK(rig.slider->get_value() == 51);
	release(at, MouseButton::LEFT);
}

TEST_CASE("[Editor][EditorSpinSlider] Canceling a held handle ends the grab once") {
	Rig rig;
	move(Point2(20, 10));
	REQUIRE(rig.handle->is_visible());
	SIGNAL_WATCH(rig.slider, "ungrabbed");

	const Point2 at = rig.handle_center();
	move(at);
	press(at, MouseButton::LEFT);
	press(at, MouseButton::RIGHT);
	release(at, MouseButton::RIGHT);
	release(at, MouseButton::LEFT);

	SIGNAL_CHECK("ungrabbed", { {} });
	SIGNAL_UNWATCH(rig.slider, "ungrabbed");
}

TEST_CASE("[Editor][EditorSpinSlider] The arrows lose their highlight with the pointer") {
	Rig rig;
	rig.slider->set_editing_integer(true);
	flush();
	// The first motion enters, the second is over the arrows.
	move(Point2(150, 10));
	move(Point2(190, 10));
	REQUIRE(rig.draws_highlight());

	move(Point2(400, 400));
	CHECK_FALSE(rig.draws_highlight());
}

TEST_CASE("[Editor][EditorSpinSlider] Escape discards what was typed") {
	Rig rig;
	LineEdit *field = open_field(rig, "42");
	REQUIRE(field->has_focus());

	SEND_GUI_KEY_EVENT(Key::ESCAPE);
	flush();

	CHECK_FALSE(field->is_visible());
	CHECK(rig.slider->get_value() == 50);
}

TEST_CASE("[Editor][EditorSpinSlider] A slider made read only drops the text being typed") {
	Rig rig;
	LineEdit *field = open_field(rig, "42");

	rig.slider->set_read_only(true);
	flush();

	CHECK_FALSE(field->is_visible());
	CHECK(rig.slider->get_value() == 50);
}

TEST_CASE("[Editor][EditorSpinSlider] A slider made read only drops the drag") {
	Rig rig;
	press(Point2(20, 10), MouseButton::LEFT);
	SEND_GUI_MOUSE_MOTION_EVENT(Point2(120, 10), MouseButtonMask::LEFT, Key::NONE);
	flush();
	REQUIRE(rig.slider->is_grabbing());

	rig.slider->set_read_only(true);
	CHECK_FALSE(rig.slider->is_grabbing());
	CHECK(Input::get_singleton()->get_mouse_mode() == Input::MouseMode::MOUSE_MODE_VISIBLE);
	release(Point2(120, 10), MouseButton::LEFT);
}

TEST_CASE("[Editor][EditorSpinSlider] A hidden control state hides the handle") {
	Rig rig;
	move(Point2(20, 10));
	REQUIRE(rig.handle->is_visible());

	rig.slider->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	flush();

	CHECK_FALSE(rig.handle->is_visible());
}

TEST_CASE("[Editor][EditorSpinSlider] A slider outside the focus order still opens its text field") {
	Rig rig;
	rig.slider->set_focus_mode(Control::FOCUS_NONE);

	rig.slider->setup_and_show();
	flush();

	CHECK(rig.slider->get_line_edit()->get_text() == "50");
	// Closing the field at the end of the test hands focus back to the slider.
	rig.slider->set_focus_mode(Control::FOCUS_ALL);
}

} // namespace TestEditorSpinSlider

#endif // TOOLS_ENABLED
