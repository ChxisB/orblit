/**************************************************************************/
/*  test_accept_dialog.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_accept_dialog)

#include "scene/resources/style_box_flat.h"
#include "scene/resources/theme.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"

namespace TestAcceptDialog {

static const int dialog_width = 480;
static const int dialog_height = 220;

static Ref<StyleBoxFlat> margins(int p_sides, int p_top, int p_bottom) {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_content_margin_individual(p_sides, p_top, p_sides, p_bottom);
	return box;
}

static Ref<Theme> make_theme(bool p_with_footer) {
	Ref<Theme> theme;
	theme.instantiate();
	theme->set_stylebox("panel", "AcceptDialog", margins(18, 16, 16));
	theme->set_constant("buttons_min_height", "AcceptDialog", 32);
	if (p_with_footer) {
		theme->set_stylebox("footer", "AcceptDialog", margins(18, 13, 12));
	}
	return theme;
}

static ConfirmationDialog *open_dialog(const Ref<Theme> &p_theme) {
	ConfirmationDialog *dialog = memnew(ConfirmationDialog);
	dialog->set_theme(p_theme);
	Stage::get_singleton()->get_root()->add_child(dialog);
	dialog->popup(Rect2i(0, 0, dialog_width, dialog_height));
	Stage::get_singleton()->process(0);
	return dialog;
}

TEST_CASE("[Stage][AcceptDialog] A footer packs the buttons to its right end") {
	ConfirmationDialog *dialog = open_dialog(make_theme(true));
	Button *ok = dialog->get_ok_button();
	Button *cancel = dialog->get_cancel_button();
	const HBoxContainer *row = Object::cast_to<HBoxContainer>(ok->get_parent());
	REQUIRE(row != nullptr);
	const Size2 size = dialog->get_size();

	CHECK(ok->get_global_rect().get_end().x == doctest::Approx(size.x - 18));
	CHECK(ok->get_global_rect().get_end().y == doctest::Approx(size.y - 12));
	// One spacer sits between two buttons, so the gap is two separations.
	const float gap = ok->get_global_position().x - cancel->get_global_rect().get_end().x;
	CHECK(gap == doctest::Approx(2 * row->get_theme_constant(SNAME("separation"))));

	memdelete(dialog);
}

TEST_CASE("[Stage][AcceptDialog] A footer adds its own height to the dialog") {
	// The footer pads the row by 13 above and 12 below. Without one the row sits below a separation.
	float heights[2];
	float separation = 0;
	for (int i = 0; i < 2; i++) {
		ConfirmationDialog *dialog = open_dialog(make_theme(i == 1));
		heights[i] = dialog->get_contents_minimum_size().y;
		separation = dialog->get_theme_constant(SNAME("buttons_separation"));
		memdelete(dialog);
	}
	CHECK(heights[1] - heights[0] == doctest::Approx(13 + 12 - separation));
}

TEST_CASE("[Stage][AcceptDialog] Without a footer the buttons stay between the panel margins") {
	ConfirmationDialog *dialog = open_dialog(make_theme(false));
	Button *ok = dialog->get_ok_button();

	// The spacers still share the free width, so the row is not pushed to the end.
	CHECK(ok->get_global_rect().get_end().x < dialog->get_size().x - 18 - 20);
	CHECK(ok->get_global_rect().get_end().y == doctest::Approx(dialog->get_size().y - 16));

	memdelete(dialog);
}

} // namespace TestAcceptDialog
