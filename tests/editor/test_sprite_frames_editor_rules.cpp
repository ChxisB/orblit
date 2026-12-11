/**************************************************************************/
/*  test_sprite_frames_editor_rules.cpp                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_sprite_frames_editor_rules)

#ifdef TOOLS_ENABLED

#include "core/io/image.h"
#include "editor/scene/sprite_frames_editor_rules.h"
#include "editor/scene/sprite_frames_editor_sheet_rules.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/image_texture.h"

namespace TestSpriteFramesEditorRules {

using namespace SpriteSheetRules;

Grid make_grid() {
	return { Size2i(3, 2), Size2i(16, 16), Size2i(4, 4), Size2i(2, 2) };
}

Vector<int> picked_in_order(FrameSelection &r_selection, FrameOrder order, const Size2i &count) {
	return r_selection.ordered(order, count);
}

TEST_CASE("[SpriteFramesEditor] A sheet grid finds the frame under a point") {
	const Grid grid = make_grid();
	CHECK(grid.cell_at(Point2(5, 5)) == 0);
	CHECK(grid.cell_at(Point2(4 + 18, 4)) == 1);
	CHECK(grid.cell_at(Point2(4 + 36 + 15, 4 + 18 + 15)) == 5);
	CHECK_MESSAGE(grid.cell_at(Point2(3, 5)) == -1, "Left of the offset.");
	CHECK_MESSAGE(grid.cell_at(Point2(3.5, 5)) == -1, "Less than a pixel left of the offset.");
	CHECK_MESSAGE(grid.cell_at(Point2(4 + 16, 5)) == -1, "In the gap after the first column.");
	CHECK_MESSAGE(grid.cell_at(Point2(4 + 18 * 3, 5)) == -1, "Past the last column.");
	CHECK_MESSAGE(grid.cell_at(Point2(5, 4 + 18 * 2)) == -1, "Below the last row.");
}

TEST_CASE("[SpriteFramesEditor] A sheet grid gives the region of a frame") {
	const Grid grid = make_grid();
	CHECK(grid.region_of(0) == Rect2(4, 4, 16, 16));
	CHECK(grid.region_of(4) == Rect2(4 + 18, 4 + 18, 16, 16));
}

TEST_CASE("[SpriteFramesEditor] Sort keys follow the chosen order") {
	const Size2i count(3, 2);
	// Frame 3 is the first one of the second row.
	CHECK(sort_key(FrameOrder::AS_SELECTED, 3, 7, count) == 7);
	CHECK(sort_key(FrameOrder::ROW_LEFT_RIGHT_TOP_BOTTOM, 3, 7, count) == 3);
	CHECK(sort_key(FrameOrder::ROW_LEFT_RIGHT_BOTTOM_TOP, 3, 7, count) == 0);
	CHECK(sort_key(FrameOrder::ROW_RIGHT_LEFT_TOP_BOTTOM, 3, 7, count) == 5);
	CHECK(sort_key(FrameOrder::ROW_RIGHT_LEFT_BOTTOM_TOP, 3, 7, count) == 2);
	CHECK(sort_key(FrameOrder::COLUMN_TOP_BOTTOM_LEFT_RIGHT, 3, 7, count) == 1);
	CHECK(sort_key(FrameOrder::COLUMN_TOP_BOTTOM_RIGHT_LEFT, 3, 7, count) == 5);
	CHECK(sort_key(FrameOrder::COLUMN_BOTTOM_TOP_LEFT_RIGHT, 3, 7, count) == 0);
	CHECK(sort_key(FrameOrder::COLUMN_BOTTOM_TOP_RIGHT_LEFT, 3, 7, count) == 4);
	CHECK_MESSAGE(sort_key(FrameOrder(99), 3, 7, count) == 7, "An unknown order falls back to the selection order.");
}

TEST_CASE("[SpriteFramesEditor] Frames are picked and unpicked by toggling") {
	FrameSelection selection;
	selection.pick(4);
	selection.pick(1);
	CHECK(selection.size() == 2);
	CHECK(selection.has(4));
	selection.pick(4);
	CHECK_FALSE(selection.has(4));
	CHECK(selection.has(1));
}

TEST_CASE("[SpriteFramesEditor] Picked frames come out in selection order or grid order") {
	FrameSelection selection;
	const Size2i count(3, 2);
	selection.pick(4);
	selection.pick(0);
	selection.pick(2);

	CHECK(picked_in_order(selection, FrameOrder::AS_SELECTED, count) == Vector<int>({ 4, 0, 2 }));
	CHECK_MESSAGE(picked_in_order(selection, FrameOrder::AS_SELECTED, count) == Vector<int>({ 4, 0, 2 }), "A second call returns the same list.");
	selection.invalidate_order();
	CHECK(picked_in_order(selection, FrameOrder::ROW_LEFT_RIGHT_TOP_BOTTOM, count) == Vector<int>({ 0, 2, 4 }));
	selection.invalidate_order();
	CHECK(picked_in_order(selection, FrameOrder::ROW_RIGHT_LEFT_TOP_BOTTOM, count) == Vector<int>({ 2, 0, 4 }));
}

TEST_CASE("[SpriteFramesEditor] A range is picked from the last frame to the clicked one") {
	FrameSelection selection;
	selection.remember(2);
	selection.pick_range(5, false);
	CHECK(selection.size() == 4);
	for (int index = 2; index <= 5; index++) {
		CHECK(selection.has(index));
	}

	selection.remember(5);
	selection.pick_range(3, true);
	CHECK(selection.size() == 1);
	CHECK(selection.has(2));
}

TEST_CASE("[SpriteFramesEditor] A frame is toggled once per mouse hold") {
	FrameSelection selection;
	CHECK(selection.pick_unheld(3));
	CHECK_FALSE(selection.pick_unheld(3));
	CHECK(selection.has(3));

	selection.release_hold();
	CHECK(selection.pick_unheld(3));
	CHECK_FALSE(selection.has(3));
}

TEST_CASE("[SpriteFramesEditor] Picking all frames keeps the earlier order") {
	FrameSelection selection;
	selection.pick(2);
	selection.pick_all(4);
	CHECK(selection.size() == 4);
	CHECK(picked_in_order(selection, FrameOrder::AS_SELECTED, Size2i(2, 2)) == Vector<int>({ 2, 0, 1, 3 }));
}

TEST_CASE("[SpriteFramesEditor] Reset forgets the last frame, clear keeps it") {
	FrameSelection selection;
	selection.pick(2);
	selection.remember(2);
	selection.clear();
	CHECK(selection.is_empty());
	CHECK(selection.last_index() == 2);

	selection.pick(1);
	selection.reset();
	CHECK(selection.is_empty());
	CHECK(selection.last_index() == -1);
	selection.pick(1);
	CHECK(picked_in_order(selection, FrameOrder::AS_SELECTED, Size2i(2, 2)) == Vector<int>({ 1 }));
}

TEST_CASE("[SpriteFramesEditor] Sheet limits follow the other settings") {
	CHECK(offset_limit(Size2i(64, 32), Size2i(16, 8)) == Size2i(48, 24));
	CHECK(separation_limit_for_size(Size2i(60, 30), Size2i(16, 8)) == Size2i(28, 14));
	CHECK(separation_limit_for_count(Size2i(60, 30), Size2i(4, 1)) == Size2i(18, 30));
	CHECK(count_for_size(Size2i(70, 35), Size2i(16, 8), Size2i(2, 1)) == Size2i(4, 4));
	CHECK(size_for_count(Size2i(70, 35), Size2i(4, 4), Size2i(2, 1)) == Size2i(16, 8));
}

TEST_CASE("[SpriteFramesEditor] Background colors match within a tolerance") {
	const Color clear(0, 0, 0, 0);
	CHECK(matches_background(clear, Color(1, 1, 1, 0)));
	CHECK(matches_background(Color(0.5, 0.5, 0.5, 1), Color(0.55, 0.5, 0.5, 1)));
	CHECK_FALSE(matches_background(Color(0.5, 0.5, 0.5, 1), Color(0.9, 0.5, 0.5, 1)));
}

TEST_CASE("[SpriteFramesEditor] Frame counts are estimated from bands of content") {
	Ref<Image> image = Image::create_empty(20, 10, false, Image::FORMAT_RGBA8);
	image->fill(Color(0, 0, 0, 0));
	image->fill_rect(Rect2i(1, 1, 4, 4), Color(1, 0, 0, 1));
	image->fill_rect(Rect2i(8, 1, 4, 4), Color(1, 0, 0, 1));
	image->fill_rect(Rect2i(15, 1, 4, 8), Color(1, 0, 0, 1));
	CHECK(estimate_frame_counts(image) == Size2i(3, 1));

	Ref<Image> blank = Image::create_empty(8, 8, false, Image::FORMAT_RGBA8);
	blank->fill(Color(0, 0, 0, 0));
	CHECK_MESSAGE(estimate_frame_counts(blank) == Size2i(4, 4), "An empty image falls back to a 4 by 4 grid.");
}

TEST_CASE("[SpriteFramesEditor] Fit zoom snaps to whole factors") {
	CHECK(fit_zoom(Size2(1000, 1000), Size2(100, 100)) == doctest::Approx(9.0f));
	CHECK(fit_zoom(Size2(100, 100), Size2(400, 200)) == doctest::Approx(0.2f));
	CHECK(fit_zoom(Size2(64, 64), Size2(64, 64)) == doctest::Approx(0.5f));
}

TEST_CASE("[SpriteFramesEditor] The shown zoom is relative to the editor scale") {
	CHECK(displayed_percent(2.0f, 1.0f) == doctest::Approx(200.0));
	CHECK(displayed_percent(2.0f, 2.0f) == doctest::Approx(100.0));
	CHECK(displayed_percent(12.0f, 1.0f) == doctest::Approx(1200.0));
	CHECK(displayed_percent(0.05f, 1.0f) == doctest::Approx(5.0));
}

} // namespace TestSpriteFramesEditorRules

namespace TestSpriteFramesRules {

using namespace SpriteFramesRules;

Ref<SpriteFrames> make_frames(const Vector<String> &names) {
	Ref<SpriteFrames> frames;
	frames.instantiate();
	frames->remove_animation("default");
	for (const String &name : names) {
		frames->add_animation(name);
	}
	return frames;
}

TEST_CASE("[SpriteFramesEditor] Animation names stay unique") {
	const Ref<SpriteFrames> frames = make_frames({ "idle", "idle_2", "walk_3", "new_animation" });
	CHECK(fresh_animation_name(*frames.ptr()) == "new_animation_1");
	CHECK(unique_animation_name(*frames.ptr(), "run") == "run");
	CHECK(unique_animation_name(*frames.ptr(), "idle") == "idle_3");
	CHECK(unique_animation_name(*frames.ptr(), "idle_2") == "idle_3");
	CHECK(unique_animation_name(*frames.ptr(), "walk_3") == "walk_4");
}

TEST_CASE("[SpriteFramesEditor] Requested animation names are cleaned") {
	CHECK(sanitize_animation_name("") == "new_animation");
	CHECK(sanitize_animation_name("a/b,c") == "a_b c");
}

TEST_CASE("[SpriteFramesEditor] A rename takes the next free name") {
	const Ref<SpriteFrames> frames = make_frames({ "idle", "walk", "walk_1" });
	const Rename taken = resolve_rename(*frames.ptr(), "walk", "idle");
	CHECK(taken.name == "walk_2");
	CHECK_FALSE(taken.is_current);

	const Rename free = resolve_rename(*frames.ptr(), "jump", "idle");
	CHECK(free.name == "jump");
	CHECK_FALSE(free.is_current);

	const Rename back = resolve_rename(*frames.ptr(), "walk_1", "walk_1");
	CHECK(back.name == "walk_1");
	CHECK(back.is_current);

	const Rename suffix_leads_back = resolve_rename(*frames.ptr(), "walk", "walk_1");
	CHECK(suffix_leads_back.name == "walk_1");
	CHECK(suffix_leads_back.is_current);
}

TEST_CASE("[SpriteFramesEditor] The next animation is the first one that stays") {
	const Ref<SpriteFrames> frames = make_frames({ "b", "a", "c" });
	CHECK(first_animation(*frames.ptr()) == StringName("a"));
	CHECK(neighbor_animation(*frames.ptr(), "a") == StringName("b"));
	CHECK(neighbor_animation(*frames.ptr(), "c") == StringName("a"));

	const Ref<SpriteFrames> single = make_frames({ "only" });
	CHECK(neighbor_animation(*single.ptr(), "only") == StringName());
	CHECK(first_animation(*make_frames({}).ptr()) == StringName());
}

TEST_CASE("[SpriteFramesEditor] The loop button cycles through the loop modes") {
	CHECK(next_loop_mode(SpriteFrames::LOOP_NONE) == SpriteFrames::LOOP_LINEAR);
	CHECK(next_loop_mode(SpriteFrames::LOOP_LINEAR) == SpriteFrames::LOOP_PINGPONG);
	CHECK(next_loop_mode(SpriteFrames::LOOP_PINGPONG) == SpriteFrames::LOOP_NONE);
}

TEST_CASE("[SpriteFramesEditor] A selection is clamped to the frames that exist") {
	CHECK(clamp_selection(Vector<int>({ 0, 2 }), 5) == Vector<int>({ 0, 2 }));
	CHECK(clamp_selection(Vector<int>({ 1, 4, 9 }), 5) == Vector<int>({ 1, 4, 4 }));
	CHECK(clamp_selection(Vector<int>({ -1, 2 }), 5) == Vector<int>({ 2 }));
	CHECK(clamp_selection(Vector<int>({ 1, 6, 7 }), 3) == Vector<int>({ 1, 2 }));
	CHECK(clamp_selection(Vector<int>({ 1 }), 0).is_empty());
}

TEST_CASE("[SpriteFramesEditor] Frames can only move while they stay inside the list") {
	CHECK_FALSE(can_move(Vector<int>(), 5, -1));
	CHECK_FALSE(can_move(Vector<int>({ 0, 1 }), 5, -1));
	CHECK(can_move(Vector<int>({ 1, 2 }), 5, -1));
	CHECK_FALSE(can_move(Vector<int>({ 3, 4 }), 5, 1));
	CHECK(can_move(Vector<int>({ 2, 3 }), 5, 1));
}

TEST_CASE("[SpriteFramesEditor] Moving a frame swaps it with its neighbor") {
	const FrameMove up = plan_move(Vector<int>({ 2 }), -1);
	REQUIRE(up.steps.size() == 2);
	CHECK(up.steps[0].slot == 1);
	CHECK(up.steps[0].from == 2);
	CHECK(up.steps[1].slot == 2);
	CHECK(up.steps[1].from == 1);
	CHECK(up.selection == Vector<int>({ 1 }));

	const FrameMove down = plan_move(Vector<int>({ 2 }), 1);
	REQUIRE(down.steps.size() == 2);
	CHECK(down.steps[0].slot == 3);
	CHECK(down.steps[0].from == 2);
	CHECK(down.steps[1].slot == 2);
	CHECK(down.steps[1].from == 3);
	CHECK(down.selection == Vector<int>({ 3 }));
}

TEST_CASE("[SpriteFramesEditor] A run of frames moves as one block") {
	const FrameMove up = plan_move(Vector<int>({ 2, 3 }), -1);
	REQUIRE(up.steps.size() == 3);
	CHECK(up.steps[2].slot == 3);
	CHECK(up.steps[2].from == 1);
	CHECK(up.selection == Vector<int>({ 1, 2 }));

	const FrameMove down = plan_move(Vector<int>({ 2, 3 }), 1);
	REQUIRE(down.steps.size() == 3);
	CHECK(down.steps[2].slot == 2);
	CHECK(down.steps[2].from == 4);
	CHECK(down.selection == Vector<int>({ 3, 4 }));
}

TEST_CASE("[SpriteFramesEditor] Separate runs wrap on their own") {
	const FrameMove down = plan_move(Vector<int>({ 0, 3 }), 1);
	REQUIRE(down.steps.size() == 4);
	CHECK(down.steps[1].slot == 0);
	CHECK(down.steps[1].from == 1);
	CHECK(down.steps[3].slot == 3);
	CHECK(down.steps[3].from == 4);
}

TEST_CASE("[SpriteFramesEditor] Frame captions show index, name and duration") {
	Ref<ImageTexture> texture;
	texture.instantiate();
	CHECK(frame_caption(3, texture, 1.0f) == "3");
	texture->set_name("hero");
	CHECK(frame_caption(3, texture, 1.0f) == "3: hero");
	CHECK(frame_caption(3, texture, 2.5f) == String("3: hero") + String::utf8(" [× 2.5]"));
	CHECK(frame_caption(0, Ref<Texture2D>(), 1.0f).begins_with("0: "));
}

TEST_CASE("[SpriteFramesEditor] Atlas frames lead back to their source image") {
	Ref<ImageTexture> image;
	image.instantiate();
	image->set_path_cache("res://sheet.png");
	Ref<AtlasTexture> inner;
	inner.instantiate();
	inner->set_atlas(image);
	inner->set_path_cache("res://inner.tres");
	Ref<AtlasTexture> outer;
	outer.instantiate();
	outer->set_atlas(inner);
	outer->set_path_cache("res://outer.tres");

	const Vector<String> chain = atlas_chain(outer);
	REQUIRE(chain.size() == 3);
	CHECK(chain[0] == "res://outer.tres");
	CHECK(chain[2] == "res://sheet.png");
	CHECK(source_path(outer) == "res://sheet.png");
	CHECK(frame_tooltip(image) == "res://sheet.png");
	CHECK(frame_tooltip(inner).begins_with("res://inner.tres\n"));
	CHECK(source_path(image) == "res://sheet.png");
}

} // namespace TestSpriteFramesRules

#endif // TOOLS_ENABLED
