/**************************************************************************/
/*  test_curve_editor.cpp                                                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_curve_editor)

#ifdef TOOLS_ENABLED

#include "core/input/input.h"
#include "editor/scene/curve_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/curve.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/display_system_mock.h"
#include "tests/test_tools.h"

namespace TestCurveEditor {

static void flush() {
	MessageQueue::get_singleton()->flush();
}

// An editor on the stage showing a curve over -10 to 10. Nothing here commits an
// undo step, because that needs a whole editor.
struct Rig {
	CurveEdit *edit = nullptr;
	Ref<Curve> curve;

	Rig() {
		EditorThemeManager::initialize();
		curve.instantiate();
		curve->set_max_domain(10);
		curve->set_min_domain(-10);
		curve->add_point(Vector2(-10, 0.5));
		curve->add_point(Vector2(0, 0.5));
		curve->add_point(Vector2(5, 0.5));
		edit = heap_new(CurveEdit);
		edit->set_theme(EditorThemeManager::generate_theme());
		edit->set_curve(curve);
		Stage::get_singleton()->get_root()->add_child(edit);
		edit->set_size(Vector2(520, 260));
		flush();
	}

	~Rig() {
		heap_delete(edit);
		flush();
		EditorThemeManager::finalize();
	}

	// Where a point of the curve is drawn, inside the margin for the axis labels.
	Vector2 view(const Vector2 &in_world) const {
		const real_t margin = edit->get_theme_font("font", "Label")->get_height(edit->get_theme_font_size("font_size", "Label")) + 2 * EDSCALE;
		const Vector2 scale = (edit->get_size() - Vector2(margin, margin) * 2) / Vector2(curve->get_domain_range(), curve->get_value_range());
		return Vector2(margin, margin) + Vector2(in_world.x - curve->get_min_domain(), curve->get_max_value() - in_world.y) * scale;
	}

	void press(const Vector2 &in_world, MouseButton in_button = MouseButton::LEFT) {
		SEND_GUI_MOUSE_BUTTON_EVENT(view(in_world), in_button, MouseButtonMask::LEFT, Key::NONE);
		flush();
	}

	void release(const Vector2 &in_world) {
		SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(view(in_world), MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
		flush();
	}
};

TEST_CASE("[Editor][CurveEditor] A shorter curve drops the old selection") {
	Rig rig;
	rig.press(Vector2(5, 0.5));
	rig.release(Vector2(5, 0.5));
	Ref<Curve> shorter;
	shorter.instantiate();
	shorter->add_point(Vector2(0.5, 0.5));

	ErrorDetector errors;
	rig.edit->set_curve(shorter);
	rig.edit->queue_redraw();
	flush();

	CHECK_FALSE(errors.has_error);
}

TEST_CASE("[Editor][CurveEditor] A point added beside another stays beside it") {
	Rig rig;
	rig.press(Vector2(5, 0.1));

	REQUIRE(rig.curve->get_point_count() == 4);
	CHECK(rig.curve->get_point_position(3).x == doctest::Approx(5).epsilon(0.001));

	SUBCASE("A right click takes it back") {
		rig.press(Vector2(5, 0.1), MouseButton::RIGHT);
		CHECK(rig.curve->get_point_count() == 3);
	}
	SUBCASE("Hiding the editor takes it back") {
		rig.edit->hide();
		flush();
		CHECK(rig.curve->get_point_count() == 3);
	}
}

} // namespace TestCurveEditor

#endif // TOOLS_ENABLED
