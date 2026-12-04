/**************************************************************************/
/*  test_primitives.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_primitives)

#ifndef SPATIAL_DISABLED

#include "scene/resources/spatial/primitive_meshes.h"

#include <initializer_list>

namespace TestPrimitives {

static Array make_mesh_arrays() {
	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	return arrays;
}

static Vector<Vector3> vertices_of(const Array &in_arrays) {
	return in_arrays[RenderingSystemEnums::ARRAY_VERTEX];
}

static Vector<Vector3> normals_of(const Array &in_arrays) {
	return in_arrays[RenderingSystemEnums::ARRAY_NORMAL];
}

template <class Test>
static bool holds_for_every_index(int in_count, Test in_test) {
	for (int index = 0; index < in_count; index++) {
		if (!in_test(index)) {
			return false;
		}
	}
	return true;
}

template <class T>
static bool is_one_of(T in_value, std::initializer_list<T> in_allowed) {
	for (const T &allowed : in_allowed) {
		if (in_value == allowed) {
			return true;
		}
	}
	return false;
}

// The properties below are read and written by name. That goes through the
// same registered setters and getters as the editor and scripts do.
struct PropertyValue {
	const char *name;
	Variant value;
};

static void check_property_round_trip(Object *in_object, std::initializer_list<PropertyValue> in_values) {
	for (const PropertyValue &entry : in_values) {
		in_object->set(entry.name, entry.value);
	}
	for (const PropertyValue &entry : in_values) {
		CAPTURE(entry.name);
		CHECK(in_object->get(entry.name) == entry.value);
	}
}

static void check_default_numbers(Object *in_object, std::initializer_list<const char *> in_above_zero, std::initializer_list<const char *> in_not_below_zero) {
	for (const char *name : in_above_zero) {
		CAPTURE(name);
		CHECK(double(in_object->get(name)) > 0);
	}
	for (const char *name : in_not_below_zero) {
		CAPTURE(name);
		CHECK(double(in_object->get(name)) >= 0);
	}
}

// A count of segments, rings or subdivisions cannot be negative, so the
// setter refuses the value and the old one stays.
static void check_counts_refuse_negative(Object *in_object, std::initializer_list<const char *> in_names) {
	MUTE_ERROR_PRINTING;
	for (const char *name : in_names) {
		in_object->set(name, -7);
	}
	UNMUTE_ERROR_PRINTING;
	for (const char *name : in_names) {
		CAPTURE(name);
		CHECK(int(in_object->get(name)) >= 0);
	}
}

static bool has_volume(const Vector3 &in_size) {
	return in_size.x > 0 && in_size.y > 0 && in_size.z > 0;
}

static real_t squared_distance_from_axis(const Vector3 &in_point) {
	return in_point.x * in_point.x + in_point.z * in_point.z;
}

// A cap normal points straight along the vertical axis.
static bool is_vertical_normal(const Vector3 &in_normal) {
	return Math::is_equal_approx(in_normal.x, 0) && Math::is_equal_approx(in_normal.z, 0);
}

static bool has_cap_facing_up(const Vector<Vector3> &in_normals) {
	return !holds_for_every_index(in_normals.size(), [&](int index) { return !(is_vertical_normal(in_normals[index]) && in_normals[index].y > 0); });
}

static bool has_cap_facing_down(const Vector<Vector3> &in_normals) {
	return !holds_for_every_index(in_normals.size(), [&](int index) { return !(is_vertical_normal(in_normals[index]) && in_normals[index].y < 0); });
}

static void check_all_finite(const Array &in_arrays) {
	const Vector<Vector3> vertices = vertices_of(in_arrays);
	const Vector<Vector3> normals = normals_of(in_arrays);
	CHECK_FALSE(normals.is_empty());
	CHECK(holds_for_every_index(vertices.size(), [&](int index) { return vertices[index].is_finite(); }));
	CHECK(holds_for_every_index(normals.size(), [&](int index) { return normals[index].is_finite(); }));
}

// Trail meshes keep their curve by reference. Setting the curve already in
// place changes nothing, setting another one replaces it, and two meshes can
// share one curve.
template <class TrailMesh>
static void check_curve_slot() {
	Ref<TrailMesh> mesh = heap_new(TrailMesh);
	Ref<Curve> first = heap_new(Curve);
	Ref<Curve> second = heap_new(Curve);
	CHECK(mesh->get_curve().is_null());

	mesh->set_curve(first);
	mesh->set_curve(first);
	CHECK(mesh->get_curve() == first);

	mesh->set_curve(second);
	CHECK(mesh->get_curve() == second);

	Ref<TrailMesh> other = heap_new(TrailMesh);
	other->set_curve(second);
	CHECK(other->get_curve() == second);
	CHECK(mesh->get_curve() == second);
}

TEST_CASE("[Stage][Primitive][Capsule] a new capsule has usable defaults") {
	Ref<CapsuleMesh> capsule = heap_new(CapsuleMesh);
	check_default_numbers(capsule.ptr(), { "radius", "height" }, { "radial_segments", "rings" });
}

TEST_CASE("[Stage][Primitive][Capsule] properties read back what was set") {
	Ref<CapsuleMesh> capsule = heap_new(CapsuleMesh);
	check_property_round_trip(capsule.ptr(), { { "height", 7.1f }, { "radius", 1.3f }, { "radial_segments", 16 }, { "rings", 32 } });
}

TEST_CASE("[Stage][Primitive][Capsule] negative segment counts are not stored") {
	Ref<CapsuleMesh> capsule = heap_new(CapsuleMesh);
	check_counts_refuse_negative(capsule.ptr(), { "radial_segments", "rings" });
}

TEST_CASE("[Stage][Primitive][Capsule] a height under the diameter grows the radius to half of it") {
	Ref<CapsuleMesh> capsule = heap_new(CapsuleMesh);
	capsule->set_radius(1.f);
	capsule->set_height(0.5f);

	CHECK(capsule->get_radius() >= capsule->get_height() * 0.5);
}

TEST_CASE("[Primitive][Capsule] every vertex lies inside the capsule") {
	const float radius = 0.5f;
	const float height = 4.f;
	Array arrays = make_mesh_arrays();
	CapsuleMesh::create_mesh_array(arrays, radius, height, 4, 8);
	const Vector<Vector3> points = vertices_of(arrays);

	real_t farthest_from_axis = 0;
	real_t lowest = points[0].y;
	real_t highest = points[0].y;
	for (const Vector3 &point : points) {
		farthest_from_axis = MAX(farthest_from_axis, squared_distance_from_axis(point));
		lowest = MIN(lowest, point.y);
		highest = MAX(highest, point.y);
	}

	CHECK(farthest_from_axis <= radius * radius);
	CHECK(highest - lowest <= height);
}

TEST_CASE("[Primitive][Capsule] the straight middle section is a cylinder") {
	const float radius = 0.5f;
	Array arrays = make_mesh_arrays();
	CapsuleMesh::create_mesh_array(arrays, radius, 4.f, 4, 8);
	const Vector<Vector3> points = vertices_of(arrays);
	const Vector<Vector3> normals = normals_of(arrays);

	// A horizontal normal marks a vertex of the middle section. Such a vertex
	// sits one radius from the axis, and its normal points away from the axis.
	for (int index = 0; index < points.size(); index++) {
		if (normals[index].y != 0.f) {
			continue;
		}
		const real_t distance = Math::sqrt(squared_distance_from_axis(points[index]));
		const Vector3 outward(points[index].x / distance, 0.f, points[index].z / distance);
		const Vector3 horizontal_normal = normals[index] / Math::sqrt(squared_distance_from_axis(normals[index]));
		CHECK_MESSAGE(distance == doctest::Approx(radius), "The vertex is one radius from the axis.");
		CHECK_MESSAGE(horizontal_normal.is_equal_approx(outward), "The normal points away from the axis.");
	}
}

TEST_CASE("[Stage][Primitive][Box] a new box has usable defaults") {
	Ref<BoxMesh> box = heap_new(BoxMesh);
	check_default_numbers(box.ptr(), {}, { "subdivide_width", "subdivide_height", "subdivide_depth" });
	CHECK(has_volume(box->get_size()));
}

TEST_CASE("[Stage][Primitive][Box] properties read back what was set") {
	Ref<BoxMesh> box = heap_new(BoxMesh);
	check_property_round_trip(box.ptr(), { { "size", Vector3(2.1, 3.3, 1.7) }, { "subdivide_width", 3 }, { "subdivide_height", 2 }, { "subdivide_depth", 4 } });
}

TEST_CASE("[Stage][Primitive][Box] negative subdivisions are not stored") {
	Ref<BoxMesh> box = heap_new(BoxMesh);
	check_counts_refuse_negative(box.ptr(), { "subdivide_width", "subdivide_height", "subdivide_depth" });
}

TEST_CASE("[Primitive][Box] the mesh has six face directions at right angles") {
	Array arrays = make_mesh_arrays();
	BoxMesh::create_mesh_array(arrays, Vector3(0.5f, 1.2f, 0.9f), 3, 2, 8);
	const Vector<Vector3> normals = normals_of(arrays);

	Vector<Vector3> directions;
	for (const Vector3 &normal : normals) {
		const bool seen = !holds_for_every_index(directions.size(), [&](int index) { return !directions[index].is_equal_approx(normal); });
		if (!seen) {
			directions.push_back(normal);
		}
	}
	CHECK_MESSAGE(directions.size() == 6, "A box has exactly six distinct normals.");

	// Two faces of a box are either neighbors at a right angle or opposite.
	const auto is_right_angle_or_opposite = [&](int first, int second) {
		const real_t alignment = directions[first].normalized().dot(directions[second].normalized());
		return Math::is_equal_approx(alignment, 0) || Math::is_equal_approx(alignment, 1) || Math::is_equal_approx(alignment, -1);
	};
	bool all_pairs_fit = true;
	for (int first = 0; first < directions.size(); first++) {
		for (int second = first + 1; second < directions.size(); second++) {
			all_pairs_fit = all_pairs_fit && is_right_angle_or_opposite(first, second);
		}
	}
	CHECK_MESSAGE(all_pairs_fit, "Every pair of normals is at a right angle or opposite.");
}

TEST_CASE("[Stage][Primitive][Cylinder] a new cylinder has usable defaults") {
	Ref<CylinderMesh> cylinder = heap_new(CylinderMesh);
	check_default_numbers(cylinder.ptr(), { "top_radius", "bottom_radius", "height", "radial_segments" }, { "rings" });
}

TEST_CASE("[Stage][Primitive][Cylinder] properties read back what was set") {
	Ref<CylinderMesh> cylinder = heap_new(CylinderMesh);
	check_property_round_trip(cylinder.ptr(), { { "top_radius", 4.3f }, { "bottom_radius", 1.2f }, { "height", 9.77f }, { "radial_segments", 12 }, { "rings", 16 }, { "cap_top", false }, { "cap_bottom", false } });
}

TEST_CASE("[Stage][Primitive][Cylinder] negative segment counts are not stored") {
	Ref<CylinderMesh> cylinder = heap_new(CylinderMesh);
	check_counts_refuse_negative(cylinder.ptr(), { "radial_segments", "rings" });
}

// Builds a cylinder with equal radii at both ends and keeps what the
// straight cylinder tests need.
struct StraightCylinder {
	static constexpr real_t RADIUS = 0.9f;
	static constexpr real_t HEIGHT = 3.2f;
	Vector<Vector3> points;
	Vector<Vector3> normals;

	StraightCylinder(bool in_top_cap, bool in_bottom_cap) {
		Array arrays = make_mesh_arrays();
		CylinderMesh::create_mesh_array(arrays, RADIUS, RADIUS, HEIGHT, 8, 5, in_top_cap, in_bottom_cap);
		points = vertices_of(arrays);
		normals = normals_of(arrays);
	}
};

TEST_CASE("[Primitive][Cylinder] side vertices are one radius from the axis") {
	const StraightCylinder cylinder(true, true);
	const bool on_the_tube = holds_for_every_index(cylinder.normals.size(), [&](int index) {
		if (!Math::is_equal_approx(cylinder.normals[index].y, 0)) {
			return true;
		}
		return Math::is_equal_approx(squared_distance_from_axis(cylinder.points[index]), StraightCylinder::RADIUS * StraightCylinder::RADIUS);
	});
	CHECK(on_the_tube);
}

TEST_CASE("[Primitive][Cylinder] normals point away from the axis or straight along it") {
	const StraightCylinder cylinder(true, true);
	const bool normals_fit = holds_for_every_index(cylinder.normals.size(), [&](int index) {
		const Vector3 from_axis = cylinder.points[index] - Vector3(0.f, cylinder.points[index].y, 0.f);
		const Vector3 unit_normal = cylinder.normals[index].normalized();
		return unit_normal.is_equal_approx(from_axis.normalized()) || Math::is_equal_approx(Math::abs(unit_normal.y), 1);
	});
	CHECK(normals_fit);
}

TEST_CASE("[Primitive][Cylinder] the caps lie half a height from the middle") {
	const StraightCylinder cylinder(true, true);
	const real_t half_height = 0.5 * StraightCylinder::HEIGHT;
	const bool caps_fit = holds_for_every_index(cylinder.normals.size(), [&](int index) {
		const Vector3 &normal = cylinder.normals[index];
		if (!is_vertical_normal(normal)) {
			return true;
		}
		return Math::is_equal_approx(cylinder.points[index].y, normal.y > 0 ? half_height : -half_height);
	});
	CHECK(caps_fit);
}

TEST_CASE("[Primitive][Cylinder] a cap is only built when asked for") {
	CHECK_FALSE(has_cap_facing_down(StraightCylinder(true, false).normals));
	CHECK(has_cap_facing_up(StraightCylinder(true, false).normals));
	CHECK_FALSE(has_cap_facing_up(StraightCylinder(false, true).normals));
	CHECK(has_cap_facing_down(StraightCylinder(false, true).normals));
}

TEST_CASE("[Primitive][Cylinder] a cone-shaped side follows the slope and keeps its normals square to it") {
	const real_t top_radius = 2.f;
	const real_t bottom_radius = 1.f;
	const real_t height = 1.f;
	Array arrays = make_mesh_arrays();
	CylinderMesh::create_mesh_array(arrays, top_radius, bottom_radius, height, 8, 5, false, false);
	const Vector<Vector3> points = vertices_of(arrays);
	const Vector<Vector3> normals = normals_of(arrays);

	const bool radius_follows_slope = holds_for_every_index(points.size(), [&](int index) {
		const real_t radius_here = ((top_radius - bottom_radius) / height) * (points[index].y - 0.5 * height) + top_radius;
		return Math::is_equal_approx(squared_distance_from_axis(points[index]), radius_here * radius_here);
	});
	CHECK(radius_follows_slope);

	// The slope runs from the bottom rim up to the vertex, so a normal has to be square to it.
	const bool normals_square_to_slope = holds_for_every_index(points.size(), [&](int index) {
		const Vector3 outward = Vector3(points[index].x, 0.f, points[index].z).normalized();
		const Vector3 bottom_rim = outward * bottom_radius + Vector3(0.f, -0.5 * height, 0.f);
		return Math::is_equal_approx(normals[index].dot(points[index] - bottom_rim), 0);
	});
	CHECK(normals_square_to_slope);
}

TEST_CASE("[Stage][Primitive][Plane] a new plane has usable defaults") {
	Ref<PlaneMesh> plane = heap_new(PlaneMesh);
	const Size2 size = plane->get_size();
	check_default_numbers(plane.ptr(), {}, { "subdivide_width", "subdivide_depth" });
	CHECK(size.x > 0);
	CHECK(size.y > 0);
	CHECK(is_one_of(plane->get_orientation(), { PlaneMesh::FACE_X, PlaneMesh::FACE_Y, PlaneMesh::FACE_Z }));
}

TEST_CASE("[Stage][Primitive][Plane] properties read back what was set") {
	Ref<PlaneMesh> plane = heap_new(PlaneMesh);
	check_property_round_trip(plane.ptr(), { { "size", Size2(3.2, 1.8) }, { "subdivide_width", 15 }, { "subdivide_depth", 29 }, { "center_offset", Vector3(-7.3, 0.4, -1.7) }, { "orientation", int(PlaneMesh::FACE_X) } });
}

TEST_CASE("[Stage][Primitive][Plane] negative subdivisions are not stored") {
	Ref<PlaneMesh> plane = heap_new(PlaneMesh);
	check_counts_refuse_negative(plane.ptr(), { "subdivide_width", "subdivide_depth" });
}

TEST_CASE("[Stage][Primitive][Quad] a new quad faces along z") {
	Ref<QuadMesh> quad = heap_new(QuadMesh);
	CHECK(quad->get_orientation() == PlaneMesh::FACE_Z);
}

TEST_CASE("[Stage][Primitive][Prism] a new prism has usable defaults") {
	Ref<PrismMesh> prism = heap_new(PrismMesh);
	const Vector3 size = prism->get_size();
	check_default_numbers(prism.ptr(), {}, { "left_to_right", "subdivide_width", "subdivide_height", "subdivide_depth" });
	CHECK(size[size.min_axis_index()] >= 0);
}

TEST_CASE("[Stage][Primitive][Prism] properties read back what was set") {
	Ref<PrismMesh> prism = heap_new(PrismMesh);
	check_property_round_trip(prism.ptr(), { { "left_to_right", 3.4f }, { "size", Vector3(4.3, 9.1, 0.43) }, { "subdivide_width", 36 }, { "subdivide_height", 5 }, { "subdivide_depth", 64 } });
}

TEST_CASE("[Stage][Primitive][Prism] negative subdivisions are not stored") {
	Ref<PrismMesh> prism = heap_new(PrismMesh);
	check_counts_refuse_negative(prism.ptr(), { "subdivide_width", "subdivide_height", "subdivide_depth" });
}

TEST_CASE("[Stage][Primitive][Sphere] a new sphere has usable defaults") {
	Ref<SphereMesh> sphere = heap_new(SphereMesh);
	check_default_numbers(sphere.ptr(), {}, { "radius", "height", "radial_segments", "rings" });
}

TEST_CASE("[Stage][Primitive][Sphere] properties read back what was set") {
	Ref<SphereMesh> sphere = heap_new(SphereMesh);
	check_property_round_trip(sphere.ptr(), { { "radius", 3.4f }, { "height", 2.2f }, { "radial_segments", 36 }, { "rings", 5 }, { "is_hemisphere", true } });
}

TEST_CASE("[Stage][Primitive][Sphere] negative segment counts are not stored") {
	Ref<SphereMesh> sphere = heap_new(SphereMesh);
	check_counts_refuse_negative(sphere.ptr(), { "radial_segments", "rings" });
}

TEST_CASE("[Primitive][Sphere] vertices lie on the sphere and normals point outward") {
	const real_t radius = 1.1f;
	Array arrays = make_mesh_arrays();
	SphereMesh::create_mesh_array(arrays, radius, 2 * radius, 8, 5);
	const Vector<Vector3> points = vertices_of(arrays);
	const Vector<Vector3> normals = normals_of(arrays);

	const bool on_the_surface = holds_for_every_index(points.size(), [&](int index) {
		return Math::is_equal_approx(points[index].length_squared(), radius * radius);
	});
	const bool facing_outward = holds_for_every_index(points.size(), [&](int index) {
		return Math::is_equal_approx(normals[index].normalized().dot(points[index].normalized()), 1);
	});
	CHECK(on_the_surface);
	CHECK(facing_outward);
}

TEST_CASE("[Stage][Primitive][Torus] a new torus has usable defaults") {
	Ref<TorusMesh> torus = heap_new(TorusMesh);
	check_default_numbers(torus.ptr(), { "inner_radius", "outer_radius" }, { "rings", "ring_segments" });
}

TEST_CASE("[Stage][Primitive][Torus] properties read back what was set") {
	Ref<TorusMesh> torus = heap_new(TorusMesh);
	check_property_round_trip(torus.ptr(), { { "inner_radius", 3.2f }, { "outer_radius", 9.5f }, { "rings", 19 }, { "ring_segments", 43 } });
}

TEST_CASE("[Stage][Primitive][TubeTrail] a new tube trail has usable defaults") {
	Ref<TubeTrailMesh> tube = heap_new(TubeTrailMesh);
	check_default_numbers(tube.ptr(), { "radius", "section_length" }, { "radial_steps", "sections", "section_rings" });
	CHECK(tube->get_builtin_bind_pose_count() >= 0);
}

TEST_CASE("[Stage][Primitive][TubeTrail] properties read back what was set") {
	Ref<TubeTrailMesh> tube = heap_new(TubeTrailMesh);
	const Ref<Curve> curve = heap_new(Curve);
	check_property_round_trip(tube.ptr(), { { "radius", 7.2f }, { "radial_steps", 9 }, { "sections", 33 }, { "section_length", 5.5f }, { "section_rings", 12 }, { "curve", curve } });
}

TEST_CASE("[Stage][Primitive][TubeTrail] the curve is held by reference") {
	check_curve_slot<TubeTrailMesh>();
}

TEST_CASE("[Stage][Primitive][RibbonTrail] a new ribbon trail has usable defaults") {
	Ref<RibbonTrailMesh> ribbon = heap_new(RibbonTrailMesh);
	check_default_numbers(ribbon.ptr(), { "size", "section_length" }, { "sections", "section_segments" });
	CHECK(ribbon->get_builtin_bind_pose_count() >= 0);
	CHECK(is_one_of(ribbon->get_shape(), { RibbonTrailMesh::SHAPE_CROSS, RibbonTrailMesh::SHAPE_FLAT }));
}

TEST_CASE("[Stage][Primitive][RibbonTrail] properties read back what was set") {
	Ref<RibbonTrailMesh> ribbon = heap_new(RibbonTrailMesh);
	const Ref<Curve> curve = heap_new(Curve);
	check_property_round_trip(ribbon.ptr(), { { "size", 4.3f }, { "sections", 16 }, { "section_length", 1.3f }, { "section_segments", 9 }, { "curve", curve } });
}

TEST_CASE("[Stage][Primitive][RibbonTrail] the curve is held by reference") {
	check_curve_slot<RibbonTrailMesh>();
}

TEST_CASE("[Stage][Primitive][Text] a new text mesh has usable defaults") {
	Ref<TextMesh> text = heap_new(TextMesh);
	CHECK(is_one_of(text->get_horizontal_alignment(), { HORIZONTAL_ALIGNMENT_LEFT, HORIZONTAL_ALIGNMENT_CENTER, HORIZONTAL_ALIGNMENT_RIGHT, HORIZONTAL_ALIGNMENT_FILL }));
	CHECK(is_one_of(text->get_vertical_alignment(), { VERTICAL_ALIGNMENT_TOP, VERTICAL_ALIGNMENT_CENTER, VERTICAL_ALIGNMENT_BOTTOM, VERTICAL_ALIGNMENT_FILL }));
	CHECK(is_one_of(text->get_autowrap_mode(), { TextSystem::AUTOWRAP_OFF, TextSystem::AUTOWRAP_ARBITRARY, TextSystem::AUTOWRAP_WORD, TextSystem::AUTOWRAP_WORD_SMART }));
	CHECK(is_one_of(text->get_text_direction(), { TextSystem::DIRECTION_AUTO, TextSystem::DIRECTION_LTR, TextSystem::DIRECTION_RTL }));
	CHECK(is_one_of(text->get_structured_text_bidi_override(), { TextSystem::STRUCTURED_TEXT_DEFAULT, TextSystem::STRUCTURED_TEXT_URI, TextSystem::STRUCTURED_TEXT_FILE, TextSystem::STRUCTURED_TEXT_EMAIL, TextSystem::STRUCTURED_TEXT_LIST, TextSystem::STRUCTURED_TEXT_SOURCE_CODE, TextSystem::STRUCTURED_TEXT_CUSTOM }));
	CHECK(text->get_font().is_null());
	CHECK(text->get_structured_text_bidi_override_options().is_empty());
	check_default_numbers(text.ptr(), { "font_size", "width", "depth", "curve_step", "pixel_size" }, { "line_spacing" });
}

TEST_CASE("[Stage][Primitive][Text] properties read back what was set") {
	Ref<TextMesh> text = heap_new(TextMesh);
	const Ref<Font> font = heap_new(Font);
	check_property_round_trip(text.ptr(),
			{ { "horizontal_alignment", int(HORIZONTAL_ALIGNMENT_RIGHT) },
					{ "vertical_alignment", int(VERTICAL_ALIGNMENT_BOTTOM) },
					{ "text", "Hello" },
					{ "font", font },
					{ "font_size", 12 },
					{ "line_spacing", 1.7f },
					{ "autowrap_mode", int(TextSystem::AUTOWRAP_WORD_SMART) },
					{ "text_direction", int(TextSystem::DIRECTION_RTL) },
					{ "language", "French" },
					{ "structured_text_bidi_override", int(TextSystem::STRUCTURED_TEXT_EMAIL) },
					{ "structured_text_bidi_override_options", Array() },
					{ "uppercase", true },
					{ "width", 0.6f },
					{ "depth", 1.7f },
					{ "curve_step", 4.8f },
					{ "pixel_size", 2.8f },
					{ "offset", Point2(30.8, 104.23) } });
}

TEST_CASE("[Stage][Primitive][Text] font, bidi options and offset can be set again, replaced and shared") {
	Ref<TextMesh> text = heap_new(TextMesh);
	Ref<Font> first_font = heap_new(Font);
	Ref<Font> second_font = heap_new(Font);
	const Array first_options = { 1 };
	const Array second_options = { "second" };
	const Point2 first_offset(30.8, 104.23);
	const Point2 second_offset(-30.8, -104.23);

	for (int repeat = 0; repeat < 3; repeat++) {
		text->set_font(first_font);
		text->set_structured_text_bidi_override_options(first_options);
		text->set_offset(first_offset);
	}
	CHECK(text->get_font() == first_font);
	CHECK(text->get_structured_text_bidi_override_options() == first_options);
	CHECK(text->get_offset() == first_offset);

	text->set_font(second_font);
	text->set_structured_text_bidi_override_options(second_options);
	text->set_offset(second_offset);
	CHECK(text->get_font() == second_font);
	CHECK(text->get_structured_text_bidi_override_options() == second_options);
	CHECK(text->get_offset() == second_offset);

	Ref<TextMesh> other = heap_new(TextMesh);
	other->set_font(second_font);
	CHECK(other->get_font() == second_font);
	CHECK(text->get_font() == second_font);
}

TEST_CASE("[Primitive] a cylinder with no height still has finite vertices and normals") {
	Array arrays = make_mesh_arrays();
	CylinderMesh::create_mesh_array(arrays, 1.0f, 2.0f, 0.0f, 8, 2);
	check_all_finite(arrays);
}

TEST_CASE("[Primitive] a sphere with no radius still has finite vertices and normals") {
	Array arrays = make_mesh_arrays();
	SphereMesh::create_mesh_array(arrays, 0.0f, 1.0f, 8, 4);
	check_all_finite(arrays);
}

} // namespace TestPrimitives

#endif // SPATIAL_DISABLED
