/**************************************************************************/
/*  test_contour_points.h                                                 */

#pragma once

#include "../contour_points.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestContourPoints {

static Ref<ContourPoints> make_points(int in_count) {
	Ref<ContourPoints> points;
	points.instantiate();
	for (int i = 0; i < in_count; i++) {
		points->add_point(Vector2(i * 10.0f, 0.0f));
	}
	return points;
}

// Point 0 leads and point 1 follows it. Point 2 follows nothing.
static Ref<ContourPoints> make_pair(ContourPoints::Constraint in_constraint) {
	Ref<ContourPoints> points = make_points(3);
	points->set_follow(1, 0, in_constraint);
	return points;
}

static Array emitted(int in_count) {
	Array entries;
	for (int i = 0; i < in_count; i++) {
		entries.push_back(Array());
	}
	return entries;
}

static bool is_same(const Ref<ContourPoints> &in_a_arg, const Ref<ContourPoints> &in_b_arg) {
	if (in_a_arg->get_point_count() != in_b_arg->get_point_count() || in_a_arg->is_closed() != in_b_arg->is_closed()) {
		return false;
	}
	for (int i = 0; i < in_a_arg->get_point_count(); i++) {
		const bool same = in_a_arg->get_position(i) == in_b_arg->get_position(i) &&
				in_a_arg->get_in_handle(i) == in_b_arg->get_in_handle(i) &&
				in_a_arg->get_out_handle(i) == in_b_arg->get_out_handle(i) &&
				in_a_arg->get_width(i) == in_b_arg->get_width(i) &&
				in_a_arg->get_texture_index(i) == in_b_arg->get_texture_index(i) &&
				in_a_arg->is_flipped(i) == in_b_arg->is_flipped(i) &&
				in_a_arg->get_constraint(i) == in_b_arg->get_constraint(i) &&
				in_a_arg->get_follows(i) == in_b_arg->get_follows(i);
		if (!same) {
			return false;
		}
	}
	return true;
}

static Ref<ContourPoints> make_styled() {
	Ref<ContourPoints> points = make_points(4);
	points->set_closed(true);
	points->set_in_handle(1, Vector2(-3, 2));
	points->set_out_handle(1, Vector2(3, -2));
	points->set_width(2, 2.5f);
	points->set_texture_index(2, 4);
	points->set_flip(3, true);
	points->set_follow(3, 2, ContourPoints::CONSTRAINT_AXIS_Y);
	return points;
}

TEST_CASE("[Contour][Points] A new list is empty and open") {
	Ref<ContourPoints> points;
	points.instantiate();
	CHECK(points->get_point_count() == 0);
	CHECK_FALSE(points->is_closed());
}

TEST_CASE("[Contour][Points] A new point has the default values") {
	const Ref<ContourPoints> points = make_points(1);
	CHECK(points->get_position(0) == Vector2());
	CHECK(points->get_in_handle(0) == Vector2());
	CHECK(points->get_out_handle(0) == Vector2());
	CHECK(points->get_width(0) == 1.0f);
	CHECK(points->get_texture_index(0) == 0);
	CHECK_FALSE(points->is_flipped(0));
	CHECK(points->get_constraint(0) == ContourPoints::CONSTRAINT_NONE);
	CHECK(points->get_follows(0) == -1);
}

TEST_CASE("[Contour][Points] An add or an insert reports the point and the points beside it") {
	Ref<ContourPoints> points = make_points(3);

	CHECK(points->insert_point(1, Vector2(5, 5)) == PackedInt32Array({ 0, 1, 2 }));
	CHECK(points->add_point(Vector2(30, 0)) == PackedInt32Array({ 3, 4 }));

	SUBCASE("A closed list wraps to the first point") {
		points->set_closed(true);
		CHECK(points->add_point(Vector2(40, 0)) == PackedInt32Array({ 0, 4, 5 }));
		CHECK(points->insert_point(0, Vector2(-10, 0)) == PackedInt32Array({ 0, 1, 6 }));
	}
}

TEST_CASE("[Contour][Points] An insert in the middle keeps every value with its point") {
	Ref<ContourPoints> points = make_points(3);
	points->set_width(1, 2.0f);
	points->set_texture_index(1, 2);
	points->set_flip(2, true);
	points->set_out_handle(2, Vector2(1, 1));
	points->set_follow(2, 1, ContourPoints::CONSTRAINT_AXIS_X);

	points->insert_point(1, Vector2(5, 5));

	CHECK(points->get_point_count() == 4);
	CHECK(points->get_position(1) == Vector2(5, 5));
	CHECK(points->get_width(1) == 1.0f);
	CHECK(points->get_follows(1) == -1);
	CHECK(points->get_width(2) == 2.0f);
	CHECK(points->get_texture_index(2) == 2);
	CHECK(points->is_flipped(3));
	CHECK(points->get_out_handle(3) == Vector2(1, 1));
	CHECK(points->get_follows(3) == 2);
	CHECK(points->get_constraint(3) == ContourPoints::CONSTRAINT_AXIS_X);
}

TEST_CASE("[Contour][Points] Axis x carries the x of a move and locks the x of the follower") {
	Ref<ContourPoints> points = make_pair(ContourPoints::CONSTRAINT_AXIS_X);

	CHECK(points->move_point(0, Vector2(5, 7)) == PackedInt32Array({ 0, 1 }));
	CHECK(points->get_position(0) == Vector2(5, 7));
	CHECK(points->get_position(1) == Vector2(15, 0));
	CHECK(points->get_position(2) == Vector2(20, 0));

	CHECK(points->move_point(1, Vector2(3, 4)) == PackedInt32Array({ 1 }));
	CHECK(points->get_position(1) == Vector2(15, 4));
	CHECK(points->get_position(0) == Vector2(5, 7));

	CHECK(points->move_point(1, Vector2(3, 0)).is_empty());
	CHECK(points->get_position(1) == Vector2(15, 4));
}

TEST_CASE("[Contour][Points] Axis y carries the y of a move and locks the y of the follower") {
	Ref<ContourPoints> points = make_pair(ContourPoints::CONSTRAINT_AXIS_Y);

	CHECK(points->move_point(0, Vector2(5, 7)) == PackedInt32Array({ 0, 1 }));
	CHECK(points->get_position(1) == Vector2(10, 7));

	CHECK(points->move_point(1, Vector2(3, 4)) == PackedInt32Array({ 1 }));
	CHECK(points->get_position(1) == Vector2(13, 7));

	CHECK(points->move_point(1, Vector2(0, 4)).is_empty());
}

TEST_CASE("[Contour][Points] Control points carry the handles and leave the position free") {
	Ref<ContourPoints> points = make_pair(ContourPoints::CONSTRAINT_CONTROL_POINTS);

	CHECK(points->set_out_handle(0, Vector2(4, 4)) == PackedInt32Array({ 0, 1 }));
	CHECK(points->get_out_handle(1) == Vector2(4, 4));
	CHECK(points->set_in_handle(0, Vector2(-2, 1)) == PackedInt32Array({ 0, 1 }));
	CHECK(points->get_in_handle(1) == Vector2(-2, 1));

	CHECK(points->set_out_handle(1, Vector2(9, 9)).is_empty());
	CHECK(points->set_in_handle(1, Vector2(9, 9)).is_empty());
	CHECK(points->get_out_handle(1) == Vector2(4, 4));

	CHECK(points->move_point(0, Vector2(1, 1)) == PackedInt32Array({ 0 }));
	CHECK(points->move_point(1, Vector2(3, 3)) == PackedInt32Array({ 1 }));
	CHECK(points->set_width(1, 2.0f) == PackedInt32Array({ 1 }));
}

TEST_CASE("[Contour][Points] Properties carry the width, the texture index and the flip") {
	Ref<ContourPoints> points = make_pair(ContourPoints::CONSTRAINT_PROPERTIES);

	CHECK(points->set_width(0, 3.0f) == PackedInt32Array({ 0, 1 }));
	CHECK(points->set_texture_index(0, 4) == PackedInt32Array({ 0, 1 }));
	CHECK(points->set_flip(0, true) == PackedInt32Array({ 0, 1 }));
	CHECK(points->get_width(1) == 3.0f);
	CHECK(points->get_texture_index(1) == 4);
	CHECK(points->is_flipped(1));

	CHECK(points->set_width(1, 9.0f).is_empty());
	CHECK(points->set_texture_index(1, 9).is_empty());
	CHECK(points->set_flip(1, false).is_empty());
	CHECK(points->get_width(1) == 3.0f);

	CHECK(points->set_in_handle(1, Vector2(1, 1)) == PackedInt32Array({ 1 }));
	CHECK(points->move_point(1, Vector2(2, 2)) == PackedInt32Array({ 1 }));
	CHECK(points->set_in_handle(0, Vector2(2, 2)) == PackedInt32Array({ 0 }));
	CHECK(points->get_in_handle(1) == Vector2(1, 1));
}

TEST_CASE("[Contour][Points] All carries every aspect and locks every aspect") {
	Ref<ContourPoints> points = make_pair(ContourPoints::CONSTRAINT_ALL);

	CHECK(points->move_point(0, Vector2(5, 7)) == PackedInt32Array({ 0, 1 }));
	CHECK(points->get_position(1) == Vector2(15, 7));
	CHECK(points->set_out_handle(0, Vector2(4, 4)) == PackedInt32Array({ 0, 1 }));
	CHECK(points->set_width(0, 2.0f) == PackedInt32Array({ 0, 1 }));

	CHECK(points->move_point(1, Vector2(1, 0)).is_empty());
	CHECK(points->move_point(1, Vector2(0, 1)).is_empty());
	CHECK(points->set_out_handle(1, Vector2(1, 1)).is_empty());
	CHECK(points->set_flip(1, true).is_empty());
}

TEST_CASE("[Contour][Points] A move drags a chain of followers") {
	Ref<ContourPoints> points = make_points(4);
	points->set_follow(1, 0, ContourPoints::CONSTRAINT_AXIS_X);
	points->set_follow(2, 1, ContourPoints::CONSTRAINT_ALL);

	CHECK(points->move_point(0, Vector2(5, 7)) == PackedInt32Array({ 0, 1, 2 }));
	CHECK(points->get_position(1) == Vector2(15, 0));
	CHECK(points->get_position(2) == Vector2(25, 0));
	CHECK(points->get_position(3) == Vector2(30, 0));
}

TEST_CASE("[Contour][Points] A blocked change leaves the list and the signal alone") {
	Ref<ContourPoints> points = make_pair(ContourPoints::CONSTRAINT_ALL);
	SIGNAL_WATCH(points.ptr(), "changed");

	CHECK(points->move_point(1, Vector2(1, 1)).is_empty());
	CHECK(points->get_position(1) == Vector2(10, 0));
	SIGNAL_CHECK_FALSE("changed");

	CHECK(points->move_point(0, Vector2(1, 1)) == PackedInt32Array({ 0, 1 }));
	SIGNAL_CHECK("changed", emitted(1));
	SIGNAL_UNWATCH(points.ptr(), "changed");
}

TEST_CASE("[Contour][Points] A bad index or a bad value is refused") {
	Ref<ContourPoints> points = make_points(3);

	MUTE_ERROR_PRINTING;
	CHECK(points->move_point(3, Vector2(1, 1)).is_empty());
	CHECK(points->move_point(-1, Vector2(1, 1)).is_empty());
	CHECK(points->move_point(0, Vector2(Math::NaN, 0)).is_empty());
	CHECK(points->set_width(0, -1.0f).is_empty());
	CHECK(points->set_width(0, Math::INF).is_empty());
	CHECK(points->set_texture_index(0, -1).is_empty());
	CHECK(points->set_out_handle(0, Vector2(Math::INF, 0)).is_empty());
	CHECK(points->insert_point(4, Vector2()).is_empty());
	CHECK(points->remove_point(3).is_empty());
	UNMUTE_ERROR_PRINTING;

	CHECK(points->get_point_count() == 3);
	CHECK(points->get_position(0) == Vector2());
	CHECK(points->get_width(0) == 1.0f);
}

TEST_CASE("[Contour][Points] A follow is refused when it would loop or has no leader") {
	Ref<ContourPoints> points = make_points(3);
	CHECK(points->set_follow(1, 0, ContourPoints::CONSTRAINT_ALL) == PackedInt32Array({ 1 }));
	CHECK(points->get_follows(1) == 0);

	MUTE_ERROR_PRINTING;
	CHECK(points->set_follow(0, 1, ContourPoints::CONSTRAINT_ALL).is_empty());
	CHECK(points->set_follow(2, 2, ContourPoints::CONSTRAINT_ALL).is_empty());
	CHECK(points->set_follow(2, 7, ContourPoints::CONSTRAINT_ALL).is_empty());
	CHECK(points->set_follow(2, 0, ContourPoints::CONSTRAINT_NONE).is_empty());
	CHECK(points->set_follow(2, -1, ContourPoints::CONSTRAINT_ALL).is_empty());
	UNMUTE_ERROR_PRINTING;
	CHECK(points->get_follows(0) == -1);
	CHECK(points->get_follows(2) == -1);

	CHECK(points->set_follow(1, -1, ContourPoints::CONSTRAINT_NONE) == PackedInt32Array({ 1 }));
	CHECK(points->get_follows(1) == -1);
	CHECK(points->get_constraint(1) == ContourPoints::CONSTRAINT_NONE);
}

TEST_CASE("[Contour][Points] Removing a point detaches its followers and shifts the rest") {
	Ref<ContourPoints> points = make_points(4);
	points->set_follow(1, 0, ContourPoints::CONSTRAINT_AXIS_X);
	points->set_follow(3, 2, ContourPoints::CONSTRAINT_ALL);

	SUBCASE("A leader") {
		CHECK(points->remove_point(2) == PackedInt32Array({ 1, 2 }));
		CHECK(points->get_point_count() == 3);
		CHECK(points->get_position(2) == Vector2(30, 0));
		CHECK(points->get_follows(2) == -1);
		CHECK(points->get_constraint(2) == ContourPoints::CONSTRAINT_NONE);
		CHECK(points->get_follows(1) == 0);
	}

	SUBCASE("A point before a leader shifts the leader index") {
		CHECK(points->remove_point(0) == PackedInt32Array({ 0 }));
		CHECK(points->get_follows(0) == -1);
		CHECK(points->get_follows(2) == 1);
	}
}

TEST_CASE("[Contour][Points] Removing the last point of a closed loop leaves a valid list") {
	SUBCASE("A loop of three opens") {
		Ref<ContourPoints> points = make_points(3);
		points->set_closed(true);
		// The closing segment is gone, so both ends of it are reported.
		CHECK(points->remove_point(2) == PackedInt32Array({ 0, 1 }));
		CHECK_FALSE(points->is_closed());
		CHECK(points->get_point_count() == 2);

		Ref<ContourPoints> copy;
		copy.instantiate();
		copy->set_data(points->get_data());
		CHECK(is_same(points, copy));
	}

	SUBCASE("A loop of four stays closed and joins the ends") {
		Ref<ContourPoints> points = make_points(4);
		points->set_closed(true);
		CHECK(points->remove_point(3) == PackedInt32Array({ 0, 2 }));
		CHECK(points->is_closed());
		CHECK(points->get_point_count() == 3);
	}
}

TEST_CASE("[Contour][Points] Fewer than three points cannot close") {
	Ref<ContourPoints> points = make_points(2);
	MUTE_ERROR_PRINTING;
	CHECK(points->set_closed(true).is_empty());
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(points->is_closed());

	points = make_points(3);
	CHECK(points->set_closed(true) == PackedInt32Array({ 0, 2 }));
	CHECK(points->set_closed(true).is_empty());
	CHECK(points->set_closed(false) == PackedInt32Array({ 0, 2 }));
}

TEST_CASE("[Contour][Points] A save and a load give an equal list") {
	const Ref<ContourPoints> points = make_styled();

	SUBCASE("In memory") {
		Ref<ContourPoints> copy;
		copy.instantiate();
		copy->set_data(points->get_data());
		CHECK(is_same(points, copy));
	}

	SUBCASE("In the text format") {
		const String path = TestUtils::get_temp_path("contour_points.ores");
		CHECK(ResourceSaver::save(points, path) == OK);
		const Ref<ContourPoints> loaded = ResourceLoader::load(path);
		REQUIRE(loaded.is_valid());
		CHECK(is_same(points, loaded));
	}

	SUBCASE("In the binary format") {
		const String path = TestUtils::get_temp_path("contour_points.oresb");
		CHECK(ResourceSaver::save(points, path) == OK);
		const Ref<ContourPoints> loaded = ResourceLoader::load(path);
		REQUIRE(loaded.is_valid());
		CHECK(is_same(points, loaded));
	}
}

// A load that breaks a rule leaves the list as it was.
static void check_refused(const Dictionary &in_data_arg) {
	Ref<ContourPoints> target = make_points(2);
	const Ref<ContourPoints> before = make_points(2);
	MUTE_ERROR_PRINTING;
	target->set_data(in_data_arg);
	UNMUTE_ERROR_PRINTING;
	CHECK(is_same(target, before));
}

TEST_CASE("[Contour][Points] A load that breaks a rule is refused") {
	Dictionary data = make_styled()->get_data();

	SUBCASE("Arrays of unequal length") {
		PackedFloat32Array widths = data["widths"];
		widths.resize(2);
		data["widths"] = widths;
		check_refused(data);
	}

	SUBCASE("A constraint that is not one of the six") {
		PackedByteArray constraints = data["constraints"];
		constraints.write[0] = 3;
		data["constraints"] = constraints;
		check_refused(data);
	}

	SUBCASE("A leader out of range") {
		PackedInt32Array follows = data["follows"];
		follows.write[3] = 9;
		data["follows"] = follows;
		check_refused(data);
	}

	SUBCASE("A leader that loops") {
		PackedInt32Array follows = data["follows"];
		PackedByteArray constraints = data["constraints"];
		follows.write[2] = 3;
		constraints.write[2] = ContourPoints::CONSTRAINT_ALL;
		data["follows"] = follows;
		data["constraints"] = constraints;
		check_refused(data);
	}

	SUBCASE("A constraint with no leader") {
		PackedByteArray constraints = data["constraints"];
		constraints.write[0] = ContourPoints::CONSTRAINT_ALL;
		data["constraints"] = constraints;
		check_refused(data);
	}

	SUBCASE("A negative width") {
		PackedFloat32Array widths = data["widths"];
		widths.write[0] = -1.0f;
		data["widths"] = widths;
		check_refused(data);
	}

	SUBCASE("A position that is not a number") {
		PackedVector2Array positions = data["positions"];
		positions.write[0] = Vector2(Math::NaN, 0);
		data["positions"] = positions;
		check_refused(data);
	}

	SUBCASE("A closed list of two points") {
		data["positions"] = PackedVector2Array({ Vector2(), Vector2(1, 0) });
		data["in_handles"] = PackedVector2Array({ Vector2(), Vector2() });
		data["out_handles"] = PackedVector2Array({ Vector2(), Vector2() });
		data["widths"] = PackedFloat32Array({ 1.0f, 1.0f });
		data["texture_indices"] = PackedInt32Array({ 0, 0 });
		data["flips"] = PackedByteArray({ 0, 0 });
		data["constraints"] = PackedByteArray({ 0, 0 });
		data["follows"] = PackedInt32Array({ -1, -1 });
		check_refused(data);
	}

	SUBCASE("A missing array") {
		data.erase("flips");
		check_refused(data);
	}
}

TEST_CASE("[Contour][Points] The outline is the tessellated curve") {
	Ref<ContourPoints> points = make_points(3);

	SUBCASE("A straight open list keeps its points") {
		const PackedVector2Array outline = points->get_outline();
		CHECK(outline.size() == 3);
		CHECK(outline[0] == Vector2(0, 0));
		CHECK(outline[2] == Vector2(20, 0));
	}

	SUBCASE("A handle bends the line") {
		points->set_out_handle(0, Vector2(0, 20));
		const PackedVector2Array outline = points->get_outline();
		CHECK(outline.size() > 3);
		CHECK(outline[0] == Vector2(0, 0));
		CHECK(outline[outline.size() - 1] == Vector2(20, 0));
	}

	SUBCASE("A closed list returns to the first point") {
		points->set_closed(true);
		const PackedVector2Array outline = points->get_outline();
		CHECK(outline.size() == 4);
		CHECK(outline[3] == outline[0]);
	}

	SUBCASE("An empty list has no outline") {
		Ref<ContourPoints> empty;
		empty.instantiate();
		CHECK(empty->get_outline().is_empty());
	}
}

} // namespace TestContourPoints
