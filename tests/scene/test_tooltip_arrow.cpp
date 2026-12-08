/**************************************************************************/
/*  test_tooltip_arrow.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tooltip_arrow)

#include "scene/resources/style_box_flat.h"
#include "scene/resources/theme.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "scene/ui/tooltip_arrow.h"

namespace TestTooltipArrow {

static TooltipPlacement::Request make_request(const Rect2 &in_target) {
	TooltipPlacement::Request request;
	request.target = in_target;
	request.cursor = in_target.get_center();
	request.card = Size2(100, 30);
	request.visible = Rect2(0, 0, 800, 600);
	request.arrow = 6;
	request.inset = 16;
	return request;
}

// The arrow tip sits on the card edge the placement names, at the distance it reports along it.
static Point2 tip_point(const TooltipPlacement &in_placement) {
	const Rect2 &card = in_placement.card;
	switch (in_placement.side) {
		case SIDE_TOP:
			return card.position + Vector2(in_placement.tip, 0);
		case SIDE_BOTTOM:
			return card.position + Vector2(in_placement.tip, card.size.y);
		case SIDE_LEFT:
			return card.position + Vector2(0, in_placement.tip);
		default:
			return card.position + Vector2(card.size.x, in_placement.tip);
	}
}

TEST_CASE("[Scene][TooltipArrow] The card goes below its target when there is room") {
	const Rect2 target(300, 100, 28, 28);
	const TooltipPlacement placement = TooltipPlacement::place(make_request(target));

	CHECK(placement.side == SIDE_TOP);
	const float gap = placement.card.position.y - target.get_end().y;
	CHECK(gap >= 6);
	CHECK(gap <= 10);
	CHECK(placement.card.get_center().x == doctest::Approx(target.get_center().x));
	CHECK(tip_point(placement).x == doctest::Approx(target.get_center().x));
}

TEST_CASE("[Scene][TooltipArrow] The card goes above its target at the bottom edge") {
	const Rect2 target(300, 560, 28, 28);
	const TooltipPlacement placement = TooltipPlacement::place(make_request(target));

	CHECK(placement.side == SIDE_BOTTOM);
	CHECK(placement.card.get_end().y < target.position.y);
	CHECK(tip_point(placement).x == doctest::Approx(target.get_center().x));
}

TEST_CASE("[Scene][TooltipArrow] A target that fills the height is pointed at near the cursor") {
	TooltipPlacement::Request request = make_request(Rect2(10, 0, 28, 600));
	request.cursor = Point2(20, 300);
	const TooltipPlacement placement = TooltipPlacement::place(request);

	CHECK(placement.side == SIDE_TOP);
	CHECK(placement.card.position.y > 300);
}

TEST_CASE("[Scene][TooltipArrow] The card goes beside a target when there is no room above or below") {
	TooltipPlacement::Request request = make_request(Rect2(300, 0, 28, 40));
	request.visible = Rect2(0, 0, 800, 50);
	request.cursor = Point2(310, 20);
	const TooltipPlacement placement = TooltipPlacement::place(request);

	CHECK(placement.side == SIDE_LEFT);
	CHECK(placement.card.position.x > 328);
	CHECK(tip_point(placement).y == doctest::Approx(20));
}

TEST_CASE("[Scene][TooltipArrow] A card kept on screen still points at its target") {
	const Rect2 target(780, 100, 20, 20);
	const TooltipPlacement placement = TooltipPlacement::place(make_request(target));

	CHECK(placement.card.get_end().x <= 800);
	CHECK(tip_point(placement).x >= target.position.x);
	CHECK(tip_point(placement).x <= target.get_end().x);
}

TEST_CASE("[Scene][TooltipArrow] The tip keeps clear of the card corners") {
	const Rect2 target(0, 100, 10, 10);
	const TooltipPlacement placement = TooltipPlacement::place(make_request(target));

	CHECK(placement.tip >= 16);
	CHECK(placement.tip <= 84);
}

TEST_CASE("[Scene][TooltipArrow] A wide target is pointed at near the cursor") {
	TooltipPlacement::Request request = make_request(Rect2(100, 100, 600, 24));
	request.cursor = Point2(250, 110);
	const TooltipPlacement placement = TooltipPlacement::place(request);

	CHECK(tip_point(placement).x == doctest::Approx(250));
}

TEST_CASE("[Scene][TooltipArrow] A huge target is pointed at beside the cursor") {
	TooltipPlacement::Request request = make_request(Rect2(0, 0, 800, 400));
	request.cursor = Point2(400, 200);
	const TooltipPlacement placement = TooltipPlacement::place(request);

	CHECK(placement.card.position.y - 200 < 100);
	CHECK_FALSE(placement.card.has_point(request.cursor));
}

TEST_CASE("[Scene][TooltipArrow] The card never covers the target") {
	const Rect2 targets[] = { Rect2(0, 0, 28, 28), Rect2(772, 0, 28, 28), Rect2(0, 572, 28, 28), Rect2(772, 572, 28, 28), Rect2(380, 280, 40, 40) };
	for (const Rect2 &target : targets) {
		const TooltipPlacement placement = TooltipPlacement::place(make_request(target));
		CHECK_FALSE(placement.card.intersects(target));
		CHECK(Rect2(0, 0, 800, 600).encloses(placement.card));
	}
}

TEST_CASE("[Scene][TooltipArrow] The card keeps its margin from the screen edge") {
	// Below the target the card would end at 596 of 600. With a 12 margin it goes above instead.
	TooltipPlacement::Request request = make_request(Rect2(300, 530, 28, 28));
	request.margin = 12;
	const TooltipPlacement placement = TooltipPlacement::place(request);

	CHECK(placement.side == SIDE_BOTTOM);
	CHECK(request.visible.grow(-12).encloses(placement.card));

	request.target = Rect2(790, 100, 10, 10);
	const TooltipPlacement right = TooltipPlacement::place(request);
	CHECK(right.card.get_end().x <= 788);
}

TEST_CASE("[Scene][TooltipArrow] A card too big for the margin still stays on screen") {
	TooltipPlacement::Request request = make_request(Rect2(40, 5, 20, 20));
	request.visible = Rect2(0, 0, 110, 40);
	request.margin = 12;
	const TooltipPlacement placement = TooltipPlacement::place(request);

	CHECK(request.visible.encloses(placement.card));
}

// A window placed over the cursor makes the platform report the mouse as gone, which hides the tooltip at once.
TEST_CASE("[Stage][TooltipArrow] A tooltip window clears the control it describes") {
	Window *root = Stage::get_singleton()->get_root();
	const bool was_embedding = root->is_embedding_subwindows();
	root->set_embedding_subwindows(true);

	Ref<StyleBoxFlat> card;
	card.instantiate();
	card->set_shadow_size(6);
	Ref<Theme> theme;
	theme.instantiate();
	theme->set_type_variation("TooltipPanel", "PopupPanel");
	theme->set_stylebox("panel", "TooltipPanel", card);

	Control *owner = heap_new(Control);
	owner->set_theme(theme);
	owner->set_position(Point2(200, 100));
	owner->set_size(Size2(40, 24));
	owner->set_tooltip_text("Run the scene");
	root->add_child(owner);

	root->show_tooltip(owner);
	Window *popup = Object::cast_to<Window>(owner->get_child(owner->get_child_count() - 1));
	REQUIRE(popup != nullptr);

	const Rect2 window(popup->get_position(), popup->get_size());
	CHECK_FALSE(window.intersects(owner->get_screen_transform().xform(Rect2(Point2(), owner->get_size()))));
	// The arrow is the last child of the popup.
	CHECK(Object::cast_to<TooltipArrow>(popup->get_child(popup->get_child_count() - 1)) != nullptr);

	heap_delete(owner);
	root->set_embedding_subwindows(was_embedding);
}

} // namespace TestTooltipArrow
