/**************************************************************************/
/*  curve.h                                                               */

#pragma once

#include "core/io/resource.h"
#include "scene/property_list_helper.h"

// A curve flattened into a polyline, so that a distance along the curve maps to a position quickly.
template <typename V>
struct BakedPolyline {
	// The segment that holds an offset, and how far along that segment the offset lies.
	struct Interval {
		int segment = -1;
		real_t fraction = 0.0;
	};

	struct Closest {
		V point;
		real_t offset = 0.0;
	};

	Vector<V> points;
	// The direction the curve travels in at each point, as a unit vector.
	Vector<V> forward;
	// The distance along the curve to each point. The first entry is 0.
	Vector<real_t> distances;
	real_t length = 0.0;

	void clear();
	// Takes the vertices and measures the distances between them.
	void set_vertices(const Vector<V> &in_points, const Vector<V> &in_forward);
	// Offsets outside the curve are clamped, because wrapping is the caller's job.
	Interval find_interval(real_t in_offset) const;
	V position_at(const Interval &in_interval, bool in_cubic) const;
	Closest closest_to(const V &in_target) const;
};

// A function y(x) made of cubic pieces between points sorted by x. The pieces can be sampled directly,
// or through a table of evenly spaced values that is rebuilt after an edit.
class Curve : public Resource {
	ORBLIT_CLASS(Curve, Resource);

public:
	static const char *SIGNAL_RANGE_CHANGED;
	static const char *SIGNAL_DOMAIN_CHANGED;

	enum TangentMode {
		TANGENT_FREE = 0,
		TANGENT_LINEAR,
		TANGENT_MODE_COUNT
	};

	struct Point {
		Vector2 position;
		real_t left_tangent = 0.0;
		real_t right_tangent = 0.0;
		TangentMode left_mode = TANGENT_FREE;
		TangentMode right_mode = TANGENT_FREE;

		Point() = default;
		Point(const Vector2 &in_position, real_t in_left_tangent = 0.0, real_t in_right_tangent = 0.0, TangentMode in_left_mode = TANGENT_FREE, TangentMode in_right_mode = TANGENT_FREE) :
				position(in_position),
				left_tangent(in_left_tangent),
				right_tangent(in_right_tangent),
				left_mode(in_left_mode),
				right_mode(in_right_mode) {}
	};

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	Curve();

	int get_point_count() const { return points.size(); }
	void set_point_count(int in_count);

	int add_point(Vector2 in_position,
			real_t in_left_tangent = 0,
			real_t in_right_tangent = 0,
			TangentMode in_left_mode = TANGENT_FREE,
			TangentMode in_right_mode = TANGENT_FREE);
	// Adds a point without telling the inspector to rebuild its property list.
	int add_point_no_update(Vector2 in_position,
			real_t in_left_tangent = 0,
			real_t in_right_tangent = 0,
			TangentMode in_left_mode = TANGENT_FREE,
			TangentMode in_right_mode = TANGENT_FREE);
	void remove_point(int in_index);
	void clear_points();

	// The index of the point that starts the piece holding the offset.
	int get_index(real_t in_offset) const;

	void set_point_value(int in_index, real_t in_value);
	// Moving a point past its neighbors changes its index, so this returns the new one.
	int set_point_offset(int in_index, real_t in_offset);
	Vector2 get_point_position(int in_index) const;

	Point get_point(int in_index) const;

	real_t get_min_value() const { return min_value; }
	void set_min_value(real_t in_min);
	real_t get_max_value() const { return max_value; }
	void set_max_value(real_t in_max);
	real_t get_value_range() const { return max_value - min_value; }

	real_t get_min_domain() const { return min_domain; }
	void set_min_domain(real_t in_min);
	real_t get_max_domain() const { return max_domain; }
	void set_max_domain(real_t in_max);
	real_t get_domain_range() const { return max_domain - min_domain; }
	real_t get_sample_offset(int in_index, int in_count) const;

	Array get_limits() const;
	void set_limits(const Array &in_limits);

	real_t sample(real_t in_offset) const;
	// Samples one piece without checking that the index or the offset belong to it.
	real_t sample_local_nocheck(int in_index, real_t in_local_offset) const;

	void clean_dupes();

	void set_point_left_tangent(int in_index, real_t in_tangent);
	void set_point_right_tangent(int in_index, real_t in_tangent);
	void set_point_left_mode(int in_index, TangentMode in_mode);
	void set_point_right_mode(int in_index, TangentMode in_mode);

	real_t get_point_left_tangent(int in_index) const;
	real_t get_point_right_tangent(int in_index) const;
	TangentMode get_point_left_mode(int in_index) const;
	TangentMode get_point_right_mode(int in_index) const;

	Array get_data() const;
	void set_data(const Array &in_data);

	void bake();
	int get_bake_resolution() const { return bake_resolution; }
	void set_bake_resolution(int in_resolution);
	real_t sample_baked(real_t in_offset) const;

	void ensure_default_setup(real_t in_min, real_t in_max);

protected:
	bool _set(const StringName &in_name, const Variant &in_value) { return property_helper.property_set_value(in_name, in_value); }
	bool _get(const StringName &in_name, Variant &out_ret) const { return property_helper.property_get_value(in_name, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list) const { property_helper.get_property_list(in_list); }
	bool _property_can_revert(const StringName &in_name) const { return property_helper.property_can_revert(in_name); }
	bool _property_get_revert(const StringName &in_name, Variant &out_property) const { return property_helper.property_get_revert(in_name, out_property); }

	static void register_members();

private:
	// The smallest span the value range and the domain can be squeezed to.
	static constexpr double MIN_VALUE_SPAN = 0.01;
	static constexpr double MIN_DOMAIN_SPAN = 0.01;
	// A stored point is its position, both tangents and both tangent modes.
	static constexpr int VALUES_PER_POINT = 5;

	static bool is_stored_point(const Array &in_data, int in_first);

	bool _filter_property(const String &in_name, int in_index) const;

	void mark_dirty();
	// Places the point so the list stays sorted by x, and returns where it landed.
	int insert_point(const Point &in_point);
	int insertion_index(real_t in_offset) const;
	// Keeps the tangents of linear-mode points aimed at their neighbors.
	void refresh_linear_tangents(int in_index);
	void _set_point_position(int in_index, const Vector2 &in_position);
	void bake_values() const;

	LocalVector<Point> points;
	mutable bool baked_dirty = false;
	mutable Vector<real_t> baked_values;
	int bake_resolution = 100;
	real_t min_value = 0.0;
	real_t max_value = 1.0;
	real_t min_domain = 0.0;
	real_t max_domain = 1.0;
};

DECLARE_VARIANT_ENUM(Curve::TangentMode)

// A 2D path of cubic Bezier pieces. Each point carries handles that are offsets from the point itself.
class Curve2D : public Resource {
	ORBLIT_CLASS(Curve2D, Resource);

	struct Point {
		Vector2 in;
		Vector2 out;
		Vector2 position;
	};
	using Interval = BakedPolyline<Vector2>::Interval;

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	LocalVector<Point> points;
	mutable bool baked_cache_dirty = false;
	mutable BakedPolyline<Vector2> baked;
	real_t bake_interval = 5.0;

	void mark_dirty();
	void bake_if_dirty() const;
	Transform2D sample_posture(const Interval &in_interval) const;

	Dictionary _get_data() const;
	void _set_data(const Dictionary &in_data);

	// Inserts at the index, or at the end when the index is out of range.
	void insert_point(const Point &in_point, int in_at_index);
	bool _filter_property(const String &in_name, int in_index) const;

protected:
	bool _set(const StringName &in_name, const Variant &in_value) { return property_helper.property_set_value(in_name, in_value); }
	bool _get(const StringName &in_name, Variant &out_ret) const { return property_helper.property_get_value(in_name, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list) const { property_helper.get_property_list(in_list); }
	bool _property_can_revert(const StringName &in_name) const { return property_helper.property_can_revert(in_name); }
	bool _property_get_revert(const StringName &in_name, Variant &out_property) const { return property_helper.property_get_revert(in_name, out_property); }

	static void register_members();

public:
	int get_point_count() const;
	void set_point_count(int in_count);
	void add_point(const Vector2 &in_position, const Vector2 &in_in = Vector2(), const Vector2 &in_out = Vector2(), int in_at_index = -1);
	void set_point_position(int in_index, const Vector2 &in_position);
	Vector2 get_point_position(int in_index) const;
	void set_point_in(int in_index, const Vector2 &in_in);
	Vector2 get_point_in(int in_index) const;
	void set_point_out(int in_index, const Vector2 &in_out);
	Vector2 get_point_out(int in_index) const;
	void remove_point(int in_index);
	void clear_points();

	// Position on the piece that starts at the point, with t from 0 to 1.
	Vector2 sample(int in_index, real_t in_t) const;
	// Same, with the piece and t packed into one number.
	Vector2 samplef(real_t in_findex) const;

	void set_bake_interval(real_t in_interval);
	real_t get_bake_interval() const;

	real_t get_baked_length() const;
	Vector2 sample_baked(real_t in_offset, bool in_cubic = false) const;
	Transform2D sample_baked_with_rotation(real_t in_offset, bool in_cubic = false) const;
	PackedVector2Array get_points() const;
	PackedVector2Array get_baked_points() const;
	Vector2 get_closest_point(const Vector2 &in_to_point) const;
	real_t get_closest_offset(const Vector2 &in_to_point) const;

	// Adds points where the curve bends by more than the tolerance in degrees. Meant for drawing.
	PackedVector2Array tessellate(int in_max_stages = 5, real_t in_tolerance_degrees = 4) const;
	// Splits pieces until no segment is longer than the length. Meant for baking.
	PackedVector2Array tessellate_even_length(int in_max_stages = 5, real_t in_length = 20.0) const;

	Curve2D();
};

// A 3D path of cubic Bezier pieces. Points also carry a tilt, and the path can be closed into a loop.
class Curve3D : public Resource {
	ORBLIT_CLASS(Curve3D, Resource);

	struct Point {
		Vector3 in;
		Vector3 out;
		Vector3 position;
		real_t tilt = 0.0;
	};
	using Interval = BakedPolyline<Vector3>::Interval;

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	LocalVector<Point> points;
	bool closed = false;
	real_t bake_interval = 0.2;
	bool up_vector_enabled = true;

	mutable bool baked_cache_dirty = false;
	mutable BakedPolyline<Vector3> baked;
	mutable Vector<real_t> baked_tilt_cache;
	mutable PackedVector3Array baked_up_vector_cache;
#ifdef TOOLS_ENABLED
	// The baked vertex of each control point, for the path gizmo.
	mutable Vector<size_t> points_in_cache;
#endif

	void mark_dirty();
	void bake_if_dirty() const;
	real_t sample_tilt(const Interval &in_interval) const;
	Basis posture_at_vertex(int in_vertex) const;
	Basis sample_posture(const Interval &in_interval, bool in_apply_tilt = false) const;

	Dictionary _get_data() const;
	void _set_data(const Dictionary &in_data);

	// Inserts at the index, or at the end when the index is out of range.
	void insert_point(const Point &in_point, int in_at_index);
	bool _filter_property(const String &in_name, int in_index) const;

protected:
	bool _set(const StringName &in_name, const Variant &in_value) { return property_helper.property_set_value(in_name, in_value); }
	bool _get(const StringName &in_name, Variant &out_ret) const { return property_helper.property_get_value(in_name, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list) const { property_helper.get_property_list(in_list); }
	bool _property_can_revert(const StringName &in_name) const { return property_helper.property_can_revert(in_name); }
	bool _property_get_revert(const StringName &in_name, Variant &out_property) const { return property_helper.property_get_revert(in_name, out_property); }

	static void register_members();

public:
#ifdef TOOLS_ENABLED
	// The orientation at a control point, for the path gizmo.
	Basis get_point_baked_posture(int in_index, bool in_apply_tilt = false) const;
#endif

	int get_point_count() const;
	void set_point_count(int in_count);
	void add_point(const Vector3 &in_position, const Vector3 &in_in = Vector3(), const Vector3 &in_out = Vector3(), int in_at_index = -1);
	void set_point_position(int in_index, const Vector3 &in_position);
	Vector3 get_point_position(int in_index) const;
	void set_point_tilt(int in_index, real_t in_tilt);
	real_t get_point_tilt(int in_index) const;
	void set_point_in(int in_index, const Vector3 &in_in);
	Vector3 get_point_in(int in_index) const;
	void set_point_out(int in_index, const Vector3 &in_out);
	Vector3 get_point_out(int in_index) const;
	void remove_point(int in_index);
	void clear_points();

	// Position on the piece that starts at the point, with t from 0 to 1.
	Vector3 sample(int in_index, real_t in_t) const;
	// Same, with the piece and t packed into one number.
	Vector3 samplef(real_t in_findex) const;

	void set_closed(bool in_closed);
	bool is_closed() const;
	void set_bake_interval(real_t in_interval);
	real_t get_bake_interval() const;
	void set_up_vector_enabled(bool in_enable);
	bool is_up_vector_enabled() const;

	real_t get_baked_length() const;
	Vector3 sample_baked(real_t in_offset, bool in_cubic = false) const;
	Transform3D sample_baked_with_rotation(real_t in_offset, bool in_cubic = false, bool in_apply_tilt = false) const;
	real_t sample_baked_tilt(real_t in_offset) const;
	Vector3 sample_baked_up_vector(real_t in_offset, bool in_apply_tilt = false) const;
	PackedVector3Array get_baked_points() const;
	Vector<real_t> get_baked_tilts() const;
	PackedVector3Array get_baked_up_vectors() const;
	Vector<real_t> get_baked_dist_cache() const;
	Vector3 get_closest_point(const Vector3 &in_to_point) const;
	real_t get_closest_offset(const Vector3 &in_to_point) const;
	PackedVector3Array get_points() const;

	// Adds points where the curve bends by more than the tolerance in degrees. Meant for drawing.
	PackedVector3Array tessellate(int in_max_stages = 5, real_t in_tolerance_degrees = 4) const;
	// Splits pieces until no segment is longer than the length. Meant for baking.
	PackedVector3Array tessellate_even_length(int in_max_stages = 5, real_t in_length = 0.2) const;

	Curve3D();
};
