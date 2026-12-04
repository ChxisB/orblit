/**************************************************************************/
/*  curve.cpp                                                             */

#include "curve.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

#include <cfloat> // FLT_EPSILON

const char *Curve::SIGNAL_RANGE_CHANGED = "range_changed";
const char *Curve::SIGNAL_DOMAIN_CHANGED = "domain_changed";

template <typename V>
void BakedPolyline<V>::clear() {
	points.clear();
	forward.clear();
	distances.clear();
	length = 0.0;
}

template <typename V>
void BakedPolyline<V>::set_vertices(const Vector<V> &in_points, const Vector<V> &in_forward) {
	points = in_points;
	forward = in_forward;

	const int count = points.size();
	distances.resize(count);
	length = 0.0;
	if (count == 0) {
		return;
	}

	const V *vertex = points.ptr();
	real_t *distance = distances.ptrw();
	distance[0] = 0.0;
	for (int i = 0; i + 1 < count; ++i) {
		distance[i + 1] = distance[i] + vertex[i].distance_to(vertex[i + 1]);
	}
	length = distance[count - 1];
}

template <typename V>
typename BakedPolyline<V>::Interval BakedPolyline<V>::find_interval(real_t in_offset) const {
	Interval interval;
	const int count = points.size();
	RETURN_VALUE_IF_MSG(count < 2, interval, "Less than two points in cache");

	const real_t offset = CLAMP(in_offset, 0.0, length);

	// Bisect for the segment whose far end is the first distance at or past the offset.
	int low = 0;
	int high = count;
	int middle = (low + high) / 2;
	while (low < middle) {
		if (offset <= distances[middle]) {
			high = middle;
		} else {
			low = middle;
		}
		middle = (low + high) / 2;
	}

	const real_t begin = distances[middle];
	const real_t finish = distances[middle + 1];
	RETURN_VALUE_IF_MSG(offset < begin || offset > finish, interval, "Offset out of range.");

	interval.segment = middle;
	const real_t span = finish - begin;
	if (span < FLT_EPSILON) {
		// Two vertices on the same spot have no direction to measure along, so any fraction would do.
		interval.fraction = 0.5;
		RETURN_VALUE_AFTER_ERROR_MSG(interval, "Zero length interval.");
	}
	interval.fraction = (offset - begin) / span;
	return interval;
}

template <typename V>
V BakedPolyline<V>::position_at(const Interval &in_interval, bool in_cubic) const {
	const int segment = in_interval.segment;
	const int count = points.size();
	RETURN_VALUE_IF_BAD_INDEX_MSG(segment, count - 1, V(), "Invalid interval");

	const V *vertex = points.ptr();
	if (!in_cubic) {
		return vertex[segment].lerp(vertex[segment + 1], in_interval.fraction);
	}
	// The ends of the polyline have no outer neighbor, so they borrow the nearest vertex.
	const V &before = segment > 0 ? vertex[segment - 1] : vertex[segment];
	const V &after = segment < count - 2 ? vertex[segment + 2] : vertex[segment + 1];
	return vertex[segment].cubic_interpolate(vertex[segment + 1], before, after, in_interval.fraction);
}

template <typename V>
typename BakedPolyline<V>::Closest BakedPolyline<V>::closest_to(const V &in_target) const {
	Closest nearest;
	const int count = points.size();
	if (count == 0) {
		return nearest;
	}
	nearest.point = points[0];

	real_t nearest_squared = -1.0f;
	for (int i = 0; i + 1 < count; ++i) {
		const real_t segment_length = distances[i + 1] - distances[i];
		const V origin = points[i];
		const V direction = (points[i + 1] - origin) / segment_length;
		const real_t along = CLAMP((in_target - origin).dot(direction), 0.0f, segment_length);
		const V projected = origin + direction * along;
		const real_t squared = projected.distance_squared_to(in_target);
		if (nearest_squared < 0.0f || squared < nearest_squared) {
			nearest_squared = squared;
			nearest.point = projected;
			nearest.offset = distances[i] + along;
		}
	}
	return nearest;
}

namespace CurveMath {

// The bake splits each piece at most this many times, so a piece becomes at most 1024 chunks.
constexpr int BAKE_STAGES = 10;

template <typename V>
struct BezierSpan {
	V start;
	V handle_out;
	V handle_in;
	V finish;

	V at(real_t in_t) const {
		return start.bezier_interpolate(handle_out, handle_in, finish, in_t);
	}

	// The unit direction of travel. A handle sitting on its own end point makes the derivative vanish
	// at that end, so the direction there comes from the next distinct control point instead.
	V direction_at(real_t in_t) const {
		if (Math::is_zero_approx(in_t)) {
			if (handle_out.is_equal_approx(start)) {
				return handle_out.is_equal_approx(handle_in) ? (finish - start).normalized() : (handle_in - start).normalized();
			}
		} else if (Math::is_zero_approx(in_t - 1.0f)) {
			if (handle_in.is_equal_approx(finish)) {
				return handle_in.is_equal_approx(handle_out) ? (finish - start).normalized() : (finish - handle_out).normalized();
			}
		}
		if (handle_out.is_equal_approx(finish) && handle_in.is_equal_approx(start)) {
			return (finish - start).normalized();
		}
		return start.bezier_derivative(handle_out, handle_in, finish, in_t).normalized();
	}
};

// Reads a list of points as a chain of Bezier pieces. A closed chain has one more piece, from the
// last point back to the first. Every point type needs a position, an `in` handle and an `out` handle.
template <typename P>
class Spline {
public:
	using Vec = decltype(P::position);

	Spline(const LocalVector<P> &in_points, bool in_closed) :
			points(in_points), closed(in_closed) {}

	int point_count() const { return points.size(); }
	const P &point(int in_index) const { return points[in_index]; }

	int span_count() const {
		const int count = point_count();
		if (count == 0) {
			return 0;
		}
		return closed ? count : count - 1;
	}

	int end_index(int in_span) const {
		return (closed && in_span + 1 == point_count()) ? 0 : in_span + 1;
	}

	BezierSpan<Vec> span(int in_span) const {
		const P &from = points[in_span];
		const P &to = points[end_index(in_span)];
		return { from.position, from.position + from.out, to.position + to.in, to.position };
	}

	// A point on the piece that starts at the index. Indices past the end give the end of the chain.
	Vec position_at(int in_index, real_t in_t) const {
		const int count = point_count();
		RETURN_VALUE_IF(count == 0, Vec());
		if (in_index < 0) {
			return points[0].position;
		}
		if (in_index >= count - 1 && !closed) {
			return points[count - 1].position;
		}
		return span(MIN(in_index, count - 1)).at(in_t);
	}

	// Same as position_at, with the piece number in the whole part and t in the fraction.
	Vec position_at_packed(real_t in_findex) const {
		const real_t findex = CLAMP(in_findex, (real_t)0.0, (real_t)points.size());
		return position_at((int)findex, Math::fmod(findex, (real_t)1.0));
	}

private:
	const LocalVector<P> &points;
	bool closed;
};

// A spot on a flattened spline, remembered with the piece and the t that produced it.
template <typename V>
struct SplineSample {
	V position;
	real_t t = 0.0;
	int span = 0;
};

template <typename V>
using SampleList = LocalVector<SplineSample<V>>;

template <typename V>
struct SplitContext {
	const BezierSpan<V> &bezier;
	int span;
	int max_depth;
	// Degrees turned into a dot product for the bend rule, a length for the chord rule.
	real_t threshold;
	SampleList<V> &out;
};

template <typename V>
using SplitFunction = void (*)(const SplitContext<V> &, const SplineSample<V> &, const SplineSample<V> &, int);

// A repeated point has no direction, so it never counts as a bend.
template <typename V>
bool bends_past(const V &in_begin, const V &in_mid, const V &in_end, real_t in_threshold) {
	if (in_begin == in_mid || in_mid == in_end) {
		return false;
	}
	return (in_mid - in_begin).normalized().dot((in_end - in_mid).normalized()) < in_threshold;
}

// Halves the range until the stage limit, keeping each midpoint where the curve turns sharply there.
// The results are appended in order of t. The samples at the two ends of the range are not added.
template <typename V>
void split_at_bends(const SplitContext<V> &in_context, const SplineSample<V> &in_begin, const SplineSample<V> &in_end, int in_depth) {
	const real_t mid_t = in_begin.t + (in_end.t - in_begin.t) * 0.5;
	const SplineSample<V> mid{ in_context.bezier.at(mid_t), mid_t, in_context.span };
	const bool descend = in_depth < in_context.max_depth;

	if (descend) {
		split_at_bends(in_context, in_begin, mid, in_depth + 1);
	}
	if (bends_past(in_begin.position, mid.position, in_end.position, in_context.threshold)) {
		in_context.out.push_back(mid);
	}
	if (descend) {
		split_at_bends(in_context, mid, in_end, in_depth + 1);
	}
}

// Halves the range while its chord is longer than the threshold, keeping every midpoint it makes.
template <typename V>
void split_by_length(const SplitContext<V> &in_context, const SplineSample<V> &in_begin, const SplineSample<V> &in_end, int in_depth) {
	const bool too_long = in_begin.position.distance_to(in_end.position) > in_context.threshold;
	if (!too_long || in_depth >= in_context.max_depth) {
		return;
	}
	const real_t mid_t = (in_begin.t + in_end.t) * 0.5;
	const SplineSample<V> mid{ in_context.bezier.at(mid_t), mid_t, in_context.span };

	split_by_length(in_context, in_begin, mid, in_depth + 1);
	in_context.out.push_back(mid);
	split_by_length(in_context, mid, in_end, in_depth + 1);
}

// Walks the pieces in order and lists the first point, then for each piece its split points
// and its end point.
template <typename P>
SampleList<typename Spline<P>::Vec> flatten(const Spline<P> &in_spline, int in_max_stages, real_t in_threshold, SplitFunction<typename Spline<P>::Vec> in_split) {
	using V = typename Spline<P>::Vec;
	SampleList<V> samples;
	if (in_spline.point_count() == 0) {
		return samples;
	}
	samples.push_back({ in_spline.point(0).position, 0.0, 0 });

	for (int i = 0; i < in_spline.span_count(); ++i) {
		const BezierSpan<V> bezier = in_spline.span(i);
		const SplitContext<V> context{ bezier, i, in_max_stages, in_threshold, samples };
		in_split(context, { bezier.at(0.0), 0.0, i }, { bezier.at(1.0), 1.0, i }, 0);
		samples.push_back({ bezier.finish, 1.0, i });
	}
	return samples;
}

template <typename P>
SampleList<typename Spline<P>::Vec> flatten_by_bends(const Spline<P> &in_spline, int in_max_stages, real_t in_tolerance_degrees) {
	const real_t threshold = Math::cos(Math::deg_to_rad(in_tolerance_degrees));
	return flatten(in_spline, in_max_stages, threshold, &split_at_bends<typename Spline<P>::Vec>);
}

template <typename P>
SampleList<typename Spline<P>::Vec> flatten_by_length(const Spline<P> &in_spline, int in_max_stages, real_t in_length) {
	return flatten(in_spline, in_max_stages, in_length, &split_by_length<typename Spline<P>::Vec>);
}

template <typename V>
Vector<V> positions_of(const SampleList<V> &in_samples) {
	Vector<V> positions;
	positions.resize(in_samples.size());
	V *out = positions.ptrw();
	for (uint32_t i = 0; i < in_samples.size(); ++i) {
		out[i] = in_samples[i].position;
	}
	return positions;
}

// The direction of travel at every sample. The lone sample of a one-point spline has no piece to
// ask, so it gets the stand-in direction.
template <typename P>
Vector<typename Spline<P>::Vec> forward_directions(const Spline<P> &in_spline, const SampleList<typename Spline<P>::Vec> &in_samples, const typename Spline<P>::Vec &in_lone_direction) {
	using V = typename Spline<P>::Vec;
	Vector<V> forward;
	forward.resize(in_samples.size());
	V *out = forward.ptrw();
	if (in_spline.span_count() == 0) {
		out[0] = in_lone_direction;
		return forward;
	}

	int cached_span = -1;
	BezierSpan<V> bezier;
	for (uint32_t i = 0; i < in_samples.size(); ++i) {
		const SplineSample<V> &sample = in_samples[i];
		if (sample.span != cached_span) {
			bezier = in_spline.span(sample.span);
			cached_span = sample.span;
		}
		out[i] = bezier.direction_at(sample.t);
	}
	return forward;
}

// Blends the tilt of the two points that bound each sample's piece. The ends are read directly,
// because a blend at exactly 1 can miss the end value by a rounding step.
template <typename P>
Vector<real_t> tilts_at(const Spline<P> &in_spline, const SampleList<typename Spline<P>::Vec> &in_samples) {
	Vector<real_t> tilts;
	tilts.resize(in_samples.size());
	real_t *out = tilts.ptrw();
	for (uint32_t i = 0; i < in_samples.size(); ++i) {
		const auto &sample = in_samples[i];
		const real_t start_tilt = in_spline.point(sample.span).tilt;
		if (sample.t == 0.0) {
			out[i] = start_tilt;
			continue;
		}
		const real_t end_tilt = in_spline.point(in_spline.end_index(sample.span)).tilt;
		out[i] = sample.t == 1.0 ? end_tilt : Math::lerp(start_tilt, end_tilt, sample.t);
	}
	return tilts;
}

#ifdef TOOLS_ENABLED
// For each control point, the index of its sample. A closed spline lists its first point again at
// the end.
template <typename P>
Vector<size_t> control_point_indices(const Spline<P> &in_spline, const SampleList<typename Spline<P>::Vec> &in_samples) {
	Vector<size_t> indices;
	indices.resize(in_spline.span_count() + 1);
	size_t *out = indices.ptrw();
	out[0] = 0;
	// The last sample of a piece is its end point, which is the next control point.
	for (uint32_t i = 1; i < in_samples.size(); ++i) {
		out[in_samples[i].span + 1] = i;
	}
	return indices;
}
#endif

// Looking straight up or down leaves a Y-up frame undefined, so X is the reference there.
Basis initial_frame(const Vector3 &in_forward) {
	const Vector3 reference = std::abs(in_forward.dot(Vector3(0, 1, 0))) > 1.0 - UNIT_EPSILON ? Vector3(1, 0, 0) : Vector3(0, 1, 0);
	return Basis::looking_at(in_forward, reference);
}

// Parallel transport keeps the up vector from spinning along the path, which the Frenet frame
// does not. See Dougan, Carl. "The parallel transport frame." Game Programming Gems 2 (2001): 215-219.
void carry_up_vectors(const Vector<Vector3> &in_forward, Vector3 *out_up) {
	Basis previous = initial_frame(in_forward[0]);
	out_up[0] = previous.get_column(1);
	for (int i = 1; i < in_forward.size(); ++i) {
		Basis rotation;
		rotation.rotate_to_align(-previous.get_column(2), in_forward[i]);
		Basis frame = rotation * previous;
		// Rounding errors add up along a long path, so the frame is made orthonormal again.
		frame.orthonormalize();
		out_up[i] = frame.get_column(1);
		previous = frame;
	}
}

// A loop is a path whose two ends meet and face the same way. The alignment must not be too tight,
// or it never holds for a coarse bake interval.
bool is_loop(const BakedPolyline<Vector3> &in_baked) {
	const int last = in_baked.points.size() - 1;
	if (!in_baked.points[0].is_equal_approx(in_baked.points[last])) {
		return false;
	}
	const real_t alignment = in_baked.forward[0].dot(in_baked.forward[last]);
	return !(alignment < 1.0 - UNIT_EPSILON);
}

// Spreads the gap between the first and the last up vector along the path, so that the two ends
// of a loop agree.
void twist_loop_ends_together(const BakedPolyline<Vector3> &in_baked, Vector3 *io_up) {
	const int count = in_baked.points.size();
	const Vector3 up_start = io_up[0];
	const Vector3 up_end = io_up[count - 1];
	const real_t sign = SIGN(up_end.cross(up_start).dot(in_baked.forward[0]));
	const real_t full_angle = Quaternion(up_end, up_start).get_angle();
	if (std::abs(full_angle) < CMP_EPSILON) {
		return;
	}
	for (int i = 1; i < count; ++i) {
		const real_t fraction = in_baked.distances[i] / in_baked.length;
		const real_t angle = Math::lerp((real_t)0.0, full_angle, fraction);
		const Basis twist(in_baked.forward[i] * sign, angle);
		io_up[i] = twist.xform(io_up[i]);
	}
}

PackedVector3Array compute_up_vectors(const BakedPolyline<Vector3> &in_baked) {
	const int count = in_baked.points.size();
	PackedVector3Array up;
	up.resize(count);
	Vector3 *out = up.ptrw();
	if (count == 1) {
		out[0] = Vector3(0.0, 1.0, 0.0);
		return up;
	}
	carry_up_vectors(in_baked.forward, out);
	if (is_loop(in_baked)) {
		twist_loop_ends_together(in_baked, out);
	}
	return up;
}

real_t slope_between(const Vector2 &in_from, const Vector2 &in_to) {
	const Vector2 direction = (in_to - in_from).normalized();
	return direction.y / direction.x;
}

// True when one of the two tangents that face each other follows the line between the points.
bool has_linear_tangent(const Curve::Point &in_left, const Curve::Point &in_right) {
	return in_left.right_mode == Curve::TANGENT_LINEAR || in_right.left_mode == Curve::TANGENT_LINEAR;
}

// Aims each facing tangent that is in linear mode along the line. Both ends of a line share one slope.
void aim_linear_tangents(Curve::Point &io_left, Curve::Point &io_right, real_t in_slope) {
	if (io_left.right_mode == Curve::TANGENT_LINEAR) {
		io_left.right_tangent = in_slope;
	}
	if (io_right.left_mode == Curve::TANGENT_LINEAR) {
		io_right.left_tangent = in_slope;
	}
}

bool is_tangent_mode(const Variant &in_value) {
	if (in_value.get_type() != Variant::INT) {
		return false;
	}
	const int mode = in_value;
	return mode >= 0 && mode < Curve::TANGENT_MODE_COUNT;
}

} // namespace CurveMath

Curve::Curve() {
	property_helper.setup_for_instance(base_property_helper, this);
}

void Curve::set_point_count(int in_count) {
	RETURN_IF(in_count < 0);
	const int old_count = points.size();
	if (in_count == old_count) {
		return;
	}

	if (in_count < old_count) {
		points.resize(in_count);
		mark_dirty();
	} else {
		// New points start at the far end of the domain, so the list stays sorted.
		const real_t offset = old_count == 0 ? CLAMP((real_t)0.0, min_domain, max_domain) : max_domain;
		const real_t value = CLAMP((real_t)0.0, min_value, max_value);
		for (int i = old_count; i < in_count; ++i) {
			insert_point(Point(Vector2(offset, value)));
			mark_dirty();
		}
	}
	notify_property_list_changed();
}

int Curve::insertion_index(real_t in_offset) const {
	if (points.is_empty()) {
		return 0;
	}
	if (points.size() == 1) {
		return in_offset - points[0].position.x > 0 ? 1 : 0;
	}
	const int index = get_index(in_offset);
	if (index == 0 && in_offset < points[0].position.x) {
		return 0;
	}
	return index + 1;
}

int Curve::insert_point(const Point &in_point) {
	Point point = in_point;
	point.position.x = CLAMP(point.position.x, min_domain, max_domain);
	point.position.y = CLAMP(point.position.y, min_value, max_value);

	const int index = insertion_index(point.position.x);
	points.insert(index, point);
	refresh_linear_tangents(index);
	return index;
}

int Curve::add_point_no_update(Vector2 in_position, real_t in_left_tangent, real_t in_right_tangent, TangentMode in_left_mode, TangentMode in_right_mode) {
	const int index = insert_point(Point(in_position, in_left_tangent, in_right_tangent, in_left_mode, in_right_mode));
	mark_dirty();
	return index;
}

int Curve::add_point(Vector2 in_position, real_t in_left_tangent, real_t in_right_tangent, TangentMode in_left_mode, TangentMode in_right_mode) {
	const int index = add_point_no_update(in_position, in_left_tangent, in_right_tangent, in_left_mode, in_right_mode);
	notify_property_list_changed();
	return index;
}

int Curve::get_index(real_t in_offset) const {
	RETURN_VALUE_IF(points.is_empty(), -1);

	int low = 0;
	int high = points.size() - 1;
	while (high - low > 1) {
		const int middle = (low + high) / 2;
		const real_t left = points[middle].position.x;
		const real_t right = points[middle + 1].position.x;
		if (left < in_offset && right < in_offset) {
			low = middle;
		} else if (left > in_offset) {
			high = middle;
		} else {
			return middle;
		}
	}
	// Past the last point, the last point's piece is the answer.
	if (in_offset > points[high].position.x) {
		return high;
	}
	return low;
}

void Curve::clean_dupes() {
	bool removed = false;
	for (uint32_t i = 1; i < points.size(); ++i) {
		// The gap is previous minus current, so for points sorted by x every pair counts as a duplicate.
		const real_t gap = points[i - 1].position.x - points[i].position.x;
		if (gap <= CMP_EPSILON) {
			points.remove_at(i);
			--i;
			removed = true;
		}
	}
	if (removed) {
		mark_dirty();
	}
}

void Curve::set_point_left_tangent(int in_index, real_t in_tangent) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].left_tangent = in_tangent;
	points[in_index].left_mode = TANGENT_FREE;
	mark_dirty();
}

void Curve::set_point_right_tangent(int in_index, real_t in_tangent) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].right_tangent = in_tangent;
	points[in_index].right_mode = TANGENT_FREE;
	mark_dirty();
}

void Curve::set_point_left_mode(int in_index, TangentMode in_mode) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	Point &point = points[in_index];
	point.left_mode = in_mode;
	if (in_index > 0 && in_mode == TANGENT_LINEAR) {
		point.left_tangent = CurveMath::slope_between(point.position, points[in_index - 1].position);
	}
	mark_dirty();
}

void Curve::set_point_right_mode(int in_index, TangentMode in_mode) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	Point &point = points[in_index];
	point.right_mode = in_mode;
	if ((uint32_t)in_index + 1 < points.size() && in_mode == TANGENT_LINEAR) {
		point.right_tangent = CurveMath::slope_between(point.position, points[in_index + 1].position);
	}
	mark_dirty();
}

real_t Curve::get_point_left_tangent(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), 0);
	return points[in_index].left_tangent;
}

real_t Curve::get_point_right_tangent(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), 0);
	return points[in_index].right_tangent;
}

Curve::TangentMode Curve::get_point_left_mode(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), TANGENT_FREE);
	return points[in_index].left_mode;
}

Curve::TangentMode Curve::get_point_right_mode(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), TANGENT_FREE);
	return points[in_index].right_mode;
}

void Curve::remove_point(int in_index) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points.remove_at(in_index);
	mark_dirty();
	notify_property_list_changed();
}

void Curve::clear_points() {
	if (points.is_empty()) {
		return;
	}
	points.clear();
	mark_dirty();
	notify_property_list_changed();
}

void Curve::_set_point_position(int in_index, const Vector2 &in_position) {
	// The value goes first, because setting the offset can move the point to a new index.
	set_point_value(in_index, in_position.y);
	set_point_offset(in_index, in_position.x);
}

void Curve::set_point_value(int in_index, real_t in_value) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].position.y = in_value;
	refresh_linear_tangents(in_index);
	mark_dirty();
}

int Curve::set_point_offset(int in_index, real_t in_offset) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), -1);
	Point moved = points[in_index];
	points.remove_at(in_index);
	moved.position.x = in_offset;
	const int new_index = insert_point(moved);

	// The point left its old neighbors and joined new ones, and both groups need new tangents.
	if (new_index != in_index) {
		refresh_linear_tangents(in_index);
	}
	refresh_linear_tangents(new_index);
	mark_dirty();
	return new_index;
}

Vector2 Curve::get_point_position(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Vector2(0, 0));
	return points[in_index].position;
}

Curve::Point Curve::get_point(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Point());
	return points[in_index];
}

void Curve::refresh_linear_tangents(int in_index) {
	// The slope is always measured away from the edited point. On a vertical line the x difference
	// is +0 in both directions, so the sign of the infinite slope depends on that choice.
	Point &edited = points[in_index];
	if (in_index > 0) {
		Point &before = points[in_index - 1];
		if (CurveMath::has_linear_tangent(before, edited)) {
			CurveMath::aim_linear_tangents(before, edited, CurveMath::slope_between(edited.position, before.position));
		}
	}
	if ((uint32_t)in_index + 1 < points.size()) {
		Point &after = points[in_index + 1];
		if (CurveMath::has_linear_tangent(edited, after)) {
			CurveMath::aim_linear_tangents(edited, after, CurveMath::slope_between(edited.position, after.position));
		}
	}
}

void Curve::set_min_value(real_t in_min) {
	min_value = MIN(in_min, max_value - MIN_VALUE_SPAN);
	// A point below the new minimum drags it down, so no point ends up outside the range.
	for (const Point &point : points) {
		min_value = MIN(min_value, point.position.y);
	}
	emit_signal(CACHED_NAME(SIGNAL_RANGE_CHANGED));
}

void Curve::set_max_value(real_t in_max) {
	max_value = MAX(in_max, min_value + MIN_VALUE_SPAN);
	for (const Point &point : points) {
		max_value = MAX(max_value, point.position.y);
	}
	emit_signal(CACHED_NAME(SIGNAL_RANGE_CHANGED));
}

void Curve::set_min_domain(real_t in_min) {
	min_domain = MIN(in_min, max_domain - MIN_DOMAIN_SPAN);
	if (!points.is_empty() && min_domain > points[0].position.x) {
		min_domain = points[0].position.x;
	}
	mark_dirty();
	emit_signal(CACHED_NAME(SIGNAL_DOMAIN_CHANGED));
}

void Curve::set_max_domain(real_t in_max) {
	max_domain = MAX(in_max, min_domain + MIN_DOMAIN_SPAN);
	if (!points.is_empty() && max_domain < points[points.size() - 1].position.x) {
		max_domain = points[points.size() - 1].position.x;
	}
	mark_dirty();
	emit_signal(CACHED_NAME(SIGNAL_DOMAIN_CHANGED));
}

real_t Curve::get_sample_offset(int in_index, int in_count) const {
	if (in_count < 2) {
		return min_domain;
	}
	// Both ends of the domain are samples, so the last one reads the last point.
	return min_domain + get_domain_range() * in_index / (in_count - 1);
}

Array Curve::get_limits() const {
	Array limits;
	limits.resize(4);
	limits[0] = min_value;
	limits[1] = max_value;
	limits[2] = min_domain;
	limits[3] = max_domain;
	return limits;
}

void Curve::set_limits(const Array &in_limits) {
	if (in_limits.size() != 4) {
		PRINT_EDITOR_WARNING(vformat(R"(Could not find Curve limit values when deserializing "%s". Resetting limits to default values.)", this->get_path()));
		min_value = 0.0;
		max_value = 1.0;
		min_domain = 0.0;
		max_domain = 1.0;
		return;
	}
	// The setters are skipped on purpose, because their ordering rules must not apply while loading.
	min_value = in_limits[0];
	max_value = in_limits[1];
	min_domain = in_limits[2];
	max_domain = in_limits[3];
}

real_t Curve::sample(real_t in_offset) const {
	if (points.is_empty()) {
		return 0;
	}
	if (points.size() == 1) {
		return points[0].position.y;
	}

	const int index = get_index(in_offset);
	if (index + 1 == (int)points.size()) {
		return points[index].position.y;
	}
	const real_t local_offset = in_offset - points[index].position.x;
	if (index == 0 && local_offset <= 0) {
		return points[0].position.y;
	}
	return sample_local_nocheck(index, local_offset);
}

real_t Curve::sample_local_nocheck(int in_index, real_t in_local_offset) const {
	const Point &from = points[in_index];
	const Point &to = points[in_index + 1];

	const real_t width = to.position.x - from.position.x;
	if (Math::is_zero_approx(width)) {
		return to.position.y;
	}
	const real_t t = in_local_offset / width;

	// The inner Bezier control points sit a third of the width in from each end, along the tangents.
	const real_t third = width / 3.0;
	const real_t control_from = from.position.y + third * from.right_tangent;
	const real_t control_to = to.position.y - third * to.left_tangent;
	return Math::bezier_interpolate(from.position.y, control_from, control_to, to.position.y, t);
}

bool Curve::_filter_property(const String &in_name, int in_index) const {
	if (in_index == 0) {
		return in_name != "left_tangent" && in_name != "left_mode";
	}
	if (in_index == get_point_count() - 1) {
		return in_name != "right_tangent" && in_name != "right_mode";
	}
	return true;
}

void Curve::mark_dirty() {
	baked_dirty = true;
	emit_changed();
}

Array Curve::get_data() const {
	Array data;
	data.resize(points.size() * VALUES_PER_POINT);
	for (uint32_t i = 0; i < points.size(); ++i) {
		const Point &point = points[i];
		const int first = i * VALUES_PER_POINT;
		data[first] = point.position;
		data[first + 1] = point.left_tangent;
		data[first + 2] = point.right_tangent;
		data[first + 3] = point.left_mode;
		data[first + 4] = point.right_mode;
	}
	return data;
}

bool Curve::is_stored_point(const Array &in_data, int in_first) {
	return in_data[in_first].get_type() == Variant::VECTOR2 &&
			in_data[in_first + 1].is_num() &&
			in_data[in_first + 2].get_type() == Variant::FLOAT &&
			CurveMath::is_tangent_mode(in_data[in_first + 3]) &&
			CurveMath::is_tangent_mode(in_data[in_first + 4]);
}

void Curve::set_data(const Array &in_data) {
	RETURN_IF(in_data.size() % VALUES_PER_POINT != 0);
	const int new_count = in_data.size() / VALUES_PER_POINT;
	for (int i = 0; i < new_count; ++i) {
		RETURN_IF(!is_stored_point(in_data, i * VALUES_PER_POINT));
	}

	const int old_count = points.size();
	if (new_count != old_count) {
		points.resize(new_count);
	}
	for (int i = 0; i < new_count; ++i) {
		const int first = i * VALUES_PER_POINT;
		Point &point = points[i];
		point.position = in_data[first];
		point.left_tangent = in_data[first + 1];
		point.right_tangent = in_data[first + 2];
		point.left_mode = (TangentMode)(int)in_data[first + 3];
		point.right_mode = (TangentMode)(int)in_data[first + 4];
	}

	mark_dirty();
	if (new_count != old_count) {
		notify_property_list_changed();
	}
}

void Curve::bake() {
	bake_values();
}

void Curve::bake_values() const {
	// Cleared first so that an empty curve gets zeros at both ends, not leftovers of an earlier bake.
	baked_values.clear();
	baked_values.resize_initialized(bake_resolution);
	real_t *values = baked_values.ptrw();

	for (int i = 1; i < bake_resolution - 1; ++i) {
		const real_t offset = get_domain_range() * i / static_cast<real_t>(bake_resolution - 1) + min_domain;
		values[i] = sample(offset);
	}
	if (!points.is_empty()) {
		values[0] = points[0].position.y;
		values[bake_resolution - 1] = points[points.size() - 1].position.y;
	}
	baked_dirty = false;
}

void Curve::set_bake_resolution(int in_resolution) {
	RETURN_IF(in_resolution < 1);
	RETURN_IF(in_resolution > 1000);
	bake_resolution = in_resolution;
	baked_dirty = true;
}

real_t Curve::sample_baked(real_t in_offset) const {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_offset), 0, "Offset is non-finite");

	// A curve that was never edited has no table yet, so one is made on first use.
	if (baked_dirty) {
		bake_values();
	}
	if (baked_values.is_empty()) {
		return points.is_empty() ? 0 : points[0].position.y;
	}
	if (baked_values.size() == 1) {
		return baked_values[0];
	}

	const real_t *values = baked_values.ptr();
	const int last = baked_values.size() - 1;
	real_t position = (in_offset - min_domain) / get_domain_range() * last;
	int index = Math::floor(position);
	if (index < 0) {
		index = 0;
		position = 0;
	} else if (index > last) {
		index = last;
		position = 0;
	}
	if (index == last) {
		return values[last];
	}
	return Math::lerp(values[index], values[index + 1], position - index);
}

void Curve::ensure_default_setup(real_t in_min, real_t in_max) {
	if (points.is_empty() && min_value == 0 && max_value == 1) {
		add_point(Vector2(0, 1));
		add_point(Vector2(1, 1));
		set_min_value(in_min);
		set_max_value(in_max);
	}
}

void Curve::register_members() {
	// Points.
	ClassRegistry::bind_method(D_METHOD("get_point_count"), &Curve::get_point_count);
	ClassRegistry::bind_method(D_METHOD("set_point_count", "count"), &Curve::set_point_count);
	ClassRegistry::bind_method(D_METHOD("add_point", "position", "left_tangent", "right_tangent", "left_mode", "right_mode"), &Curve::add_point, DEFVAL(0), DEFVAL(0), DEFVAL(TANGENT_FREE), DEFVAL(TANGENT_FREE));
	ClassRegistry::bind_method(D_METHOD("remove_point", "index"), &Curve::remove_point);
	ClassRegistry::bind_method(D_METHOD("clear_points"), &Curve::clear_points);
	ClassRegistry::bind_method(D_METHOD("get_point_position", "index"), &Curve::get_point_position);
	ClassRegistry::bind_method(D_METHOD("set_point_value", "index", "y"), &Curve::set_point_value);
	ClassRegistry::bind_method(D_METHOD("set_point_offset", "index", "offset"), &Curve::set_point_offset);

	// Sampling.
	ClassRegistry::bind_method(D_METHOD("sample", "offset"), &Curve::sample);
	ClassRegistry::bind_method(D_METHOD("sample_baked", "offset"), &Curve::sample_baked);

	// Tangents.
	ClassRegistry::bind_method(D_METHOD("get_point_left_tangent", "index"), &Curve::get_point_left_tangent);
	ClassRegistry::bind_method(D_METHOD("get_point_right_tangent", "index"), &Curve::get_point_right_tangent);
	ClassRegistry::bind_method(D_METHOD("get_point_left_mode", "index"), &Curve::get_point_left_mode);
	ClassRegistry::bind_method(D_METHOD("get_point_right_mode", "index"), &Curve::get_point_right_mode);
	ClassRegistry::bind_method(D_METHOD("set_point_left_tangent", "index", "tangent"), &Curve::set_point_left_tangent);
	ClassRegistry::bind_method(D_METHOD("set_point_right_tangent", "index", "tangent"), &Curve::set_point_right_tangent);
	ClassRegistry::bind_method(D_METHOD("set_point_left_mode", "index", "mode"), &Curve::set_point_left_mode);
	ClassRegistry::bind_method(D_METHOD("set_point_right_mode", "index", "mode"), &Curve::set_point_right_mode);

	// Value range and domain.
	ClassRegistry::bind_method(D_METHOD("get_min_value"), &Curve::get_min_value);
	ClassRegistry::bind_method(D_METHOD("set_min_value", "min"), &Curve::set_min_value);
	ClassRegistry::bind_method(D_METHOD("get_max_value"), &Curve::get_max_value);
	ClassRegistry::bind_method(D_METHOD("set_max_value", "max"), &Curve::set_max_value);
	ClassRegistry::bind_method(D_METHOD("get_value_range"), &Curve::get_value_range);
	ClassRegistry::bind_method(D_METHOD("get_min_domain"), &Curve::get_min_domain);
	ClassRegistry::bind_method(D_METHOD("set_min_domain", "min"), &Curve::set_min_domain);
	ClassRegistry::bind_method(D_METHOD("get_max_domain"), &Curve::get_max_domain);
	ClassRegistry::bind_method(D_METHOD("set_max_domain", "max"), &Curve::set_max_domain);
	ClassRegistry::bind_method(D_METHOD("get_domain_range"), &Curve::get_domain_range);

	// Storage and baking.
	ClassRegistry::bind_method(D_METHOD("_get_limits"), &Curve::get_limits);
	ClassRegistry::bind_method(D_METHOD("_set_limits", "data"), &Curve::set_limits);
	ClassRegistry::bind_method(D_METHOD("clean_dupes"), &Curve::clean_dupes);
	ClassRegistry::bind_method(D_METHOD("bake"), &Curve::bake);
	ClassRegistry::bind_method(D_METHOD("get_bake_resolution"), &Curve::get_bake_resolution);
	ClassRegistry::bind_method(D_METHOD("set_bake_resolution", "resolution"), &Curve::set_bake_resolution);
	ClassRegistry::bind_method(D_METHOD("_get_data"), &Curve::get_data);
	ClassRegistry::bind_method(D_METHOD("_set_data", "data"), &Curve::set_data);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_domain", PROPERTY_HINT_RANGE, "-1024,1024,0.01,or_greater,or_less", PROPERTY_USAGE_EDITOR), "set_min_domain", "get_min_domain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_domain", PROPERTY_HINT_RANGE, "-1024,1024,0.01,or_greater,or_less", PROPERTY_USAGE_EDITOR), "set_max_domain", "get_max_domain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_value", PROPERTY_HINT_RANGE, "-1024,1024,0.01,or_greater,or_less", PROPERTY_USAGE_EDITOR), "set_min_value", "get_min_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_value", PROPERTY_HINT_RANGE, "-1024,1024,0.01,or_greater,or_less", PROPERTY_USAGE_EDITOR), "set_max_value", "get_max_value");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "_limits", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_limits", "_get_limits");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bake_resolution", PROPERTY_HINT_RANGE, "1,1000,1"), "set_bake_resolution", "get_bake_resolution");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_data", "_get_data");
	ADD_ARRAY_COUNT("Points", "point_count", "set_point_count", "get_point_count", "point_");

	ADD_SIGNAL(MethodInfo(SIGNAL_RANGE_CHANGED));
	ADD_SIGNAL(MethodInfo(SIGNAL_DOMAIN_CHANGED));

	BIND_ENUM_VALUE(TANGENT_FREE);
	BIND_ENUM_VALUE(TANGENT_LINEAR);
	BIND_ENUM_VALUE(TANGENT_MODE_COUNT);

	Point defaults;
	const String mode_hint = "Free,Linear";

	base_property_helper.set_prefix("point_");
	base_property_helper.set_array_length_getter(&Curve::get_point_count);
	base_property_helper.set_property_filter(&Curve::_filter_property);
	base_property_helper.register_property(PropertyInfo(Variant::VECTOR2, "position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.position, &Curve::_set_point_position, &Curve::get_point_position);
	base_property_helper.register_property(PropertyInfo(Variant::FLOAT, "left_tangent", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.left_tangent, &Curve::set_point_left_tangent, &Curve::get_point_left_tangent);
	base_property_helper.register_property(PropertyInfo(Variant::INT, "left_mode", PROPERTY_HINT_ENUM, mode_hint, PROPERTY_USAGE_EDITOR), defaults.left_mode, &Curve::set_point_left_mode, &Curve::get_point_left_mode);
	base_property_helper.register_property(PropertyInfo(Variant::FLOAT, "right_tangent", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.right_tangent, &Curve::set_point_right_tangent, &Curve::get_point_right_tangent);
	base_property_helper.register_property(PropertyInfo(Variant::INT, "right_mode", PROPERTY_HINT_ENUM, mode_hint, PROPERTY_USAGE_EDITOR), defaults.right_mode, &Curve::set_point_right_mode, &Curve::get_point_right_mode);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}

Curve2D::Curve2D() {
	property_helper.setup_for_instance(base_property_helper, this);
}

int Curve2D::get_point_count() const {
	return points.size();
}

void Curve2D::set_point_count(int in_count) {
	RETURN_IF(in_count < 0);
	const int old_count = points.size();
	if (in_count == old_count) {
		return;
	}

	if (in_count < old_count) {
		points.resize(in_count);
		mark_dirty();
	} else {
		for (int i = old_count; i < in_count; ++i) {
			insert_point(Point(), -1);
		}
	}
	notify_property_list_changed();
}

void Curve2D::insert_point(const Point &in_point, int in_at_index) {
	if ((uint32_t)in_at_index < points.size()) {
		points.insert(in_at_index, in_point);
	} else {
		points.push_back(in_point);
	}
	mark_dirty();
}

void Curve2D::add_point(const Vector2 &in_position, const Vector2 &in_in, const Vector2 &in_out, int in_at_index) {
	Point point;
	point.position = in_position;
	point.in = in_in;
	point.out = in_out;
	insert_point(point, in_at_index);
	notify_property_list_changed();
}

void Curve2D::set_point_position(int in_index, const Vector2 &in_position) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].position = in_position;
	mark_dirty();
}

Vector2 Curve2D::get_point_position(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Vector2());
	return points[in_index].position;
}

void Curve2D::set_point_in(int in_index, const Vector2 &in_in) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].in = in_in;
	mark_dirty();
}

Vector2 Curve2D::get_point_in(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Vector2());
	return points[in_index].in;
}

void Curve2D::set_point_out(int in_index, const Vector2 &in_out) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].out = in_out;
	mark_dirty();
}

Vector2 Curve2D::get_point_out(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Vector2());
	return points[in_index].out;
}

void Curve2D::remove_point(int in_index) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points.remove_at(in_index);
	mark_dirty();
	notify_property_list_changed();
}

void Curve2D::clear_points() {
	if (points.is_empty()) {
		return;
	}
	points.clear();
	mark_dirty();
	notify_property_list_changed();
}

Vector2 Curve2D::sample(int in_index, real_t in_t) const {
	return CurveMath::Spline(points, false).position_at(in_index, in_t);
}

Vector2 Curve2D::samplef(real_t in_findex) const {
	return CurveMath::Spline(points, false).position_at_packed(in_findex);
}

void Curve2D::mark_dirty() {
	baked_cache_dirty = true;
	emit_changed();
}

void Curve2D::set_bake_interval(real_t in_interval) {
	bake_interval = in_interval;
	mark_dirty();
}

real_t Curve2D::get_bake_interval() const {
	return bake_interval;
}

void Curve2D::bake_if_dirty() const {
	if (!baked_cache_dirty) {
		return;
	}
	baked_cache_dirty = false;
	baked.clear();
	if (points.is_empty()) {
		return;
	}

	const CurveMath::Spline spline(points, false);
	const auto samples = CurveMath::flatten_by_length(spline, CurveMath::BAKE_STAGES, bake_interval);
	baked.set_vertices(CurveMath::positions_of(samples), CurveMath::forward_directions(spline, samples, Vector2(0.0, 0.1)));
}

real_t Curve2D::get_baked_length() const {
	bake_if_dirty();
	return baked.length;
}

Transform2D Curve2D::sample_posture(const Interval &in_interval) const {
	const int segment = in_interval.segment;
	RETURN_VALUE_IF_BAD_INDEX_MSG(segment, baked.forward.size() - 1, Transform2D(), "Invalid interval");

	const Vector2 forward = baked.forward[segment].slerp(baked.forward[segment + 1], in_interval.fraction).normalized();
	const Vector2 side(-forward.y, forward.x);
	return Transform2D(forward, side, Vector2(0.0, 0.0));
}

Vector2 Curve2D::sample_baked(real_t in_offset, bool in_cubic) const {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_offset), Vector2(), "Offset is non-finite");
	bake_if_dirty();
	RETURN_VALUE_IF_MSG(baked.points.is_empty(), Vector2(), "No points in Curve2D.");
	if (baked.points.size() == 1) {
		return baked.points[0];
	}
	return baked.position_at(baked.find_interval(in_offset), in_cubic);
}

Transform2D Curve2D::sample_baked_with_rotation(real_t in_offset, bool in_cubic) const {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_offset), Transform2D(), "Offset is non-finite");
	bake_if_dirty();
	const int count = baked.points.size();
	RETURN_VALUE_IF_MSG(count == 0, Transform2D(), "No points in Curve2D.");
	if (count == 1) {
		Transform2D lone;
		lone.set_origin(baked.points[0]);
		RETURN_VALUE_AFTER_ERROR_MSG(lone, "Only 1 point in Curve2D.");
	}

	const Interval interval = baked.find_interval(in_offset);
	Transform2D frame = sample_posture(interval);
	frame.set_origin(baked.position_at(interval, in_cubic));
	return frame;
}

PackedVector2Array Curve2D::get_baked_points() const {
	bake_if_dirty();
	return baked.points;
}

Vector2 Curve2D::get_closest_point(const Vector2 &in_to_point) const {
	bake_if_dirty();
	RETURN_VALUE_IF_MSG(baked.points.is_empty(), Vector2(), "No points in Curve2D.");
	return baked.closest_to(in_to_point).point;
}

real_t Curve2D::get_closest_offset(const Vector2 &in_to_point) const {
	bake_if_dirty();
	RETURN_VALUE_IF_MSG(baked.points.is_empty(), 0.0f, "No points in Curve2D.");
	return baked.closest_to(in_to_point).offset;
}

PackedVector2Array Curve2D::get_points() const {
	PackedVector2Array packed;
	packed.resize(points.size() * 3);
	Vector2 *out = packed.ptrw();
	for (uint32_t i = 0; i < points.size(); ++i) {
		out[i * 3 + 0] = points[i].in;
		out[i * 3 + 1] = points[i].out;
		out[i * 3 + 2] = points[i].position;
	}
	return packed;
}

Dictionary Curve2D::_get_data() const {
	Dictionary data;
	data["points"] = get_points();
	return data;
}

void Curve2D::_set_data(const Dictionary &in_data) {
	RETURN_IF(!in_data.has("points"));

	const PackedVector2Array packed = in_data["points"];
	RETURN_IF(packed.size() % 3 != 0);
	const int old_count = points.size();
	const int new_count = packed.size() / 3;
	if (new_count != old_count) {
		points.resize(new_count);
	}

	const Vector2 *in = packed.ptr();
	for (int i = 0; i < new_count; ++i) {
		points[i].in = in[i * 3 + 0];
		points[i].out = in[i * 3 + 1];
		points[i].position = in[i * 3 + 2];
	}

	mark_dirty();
	if (new_count != old_count) {
		notify_property_list_changed();
	}
}

PackedVector2Array Curve2D::tessellate(int in_max_stages, real_t in_tolerance_degrees) const {
	return CurveMath::positions_of(CurveMath::flatten_by_bends(CurveMath::Spline(points, false), in_max_stages, in_tolerance_degrees));
}

PackedVector2Array Curve2D::tessellate_even_length(int in_max_stages, real_t in_length) const {
	RETURN_VALUE_IF_MSG(points.size() < 2, PackedVector2Array(), "Curve must have at least 2 control points");
	return CurveMath::positions_of(CurveMath::flatten_by_length(CurveMath::Spline(points, false), in_max_stages, in_length));
}

bool Curve2D::_filter_property(const String &in_name, int in_index) const {
	if (in_index == 0) {
		return in_name != "in";
	}
	if (in_index == get_point_count() - 1) {
		return in_name != "out";
	}
	return true;
}

void Curve2D::register_members() {
	// Points.
	ClassRegistry::bind_method(D_METHOD("get_point_count"), &Curve2D::get_point_count);
	ClassRegistry::bind_method(D_METHOD("set_point_count", "count"), &Curve2D::set_point_count);
	ClassRegistry::bind_method(D_METHOD("add_point", "position", "in", "out", "index"), &Curve2D::add_point, DEFVAL(Vector2()), DEFVAL(Vector2()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("set_point_position", "idx", "position"), &Curve2D::set_point_position);
	ClassRegistry::bind_method(D_METHOD("get_point_position", "idx"), &Curve2D::get_point_position);
	ClassRegistry::bind_method(D_METHOD("set_point_in", "idx", "position"), &Curve2D::set_point_in);
	ClassRegistry::bind_method(D_METHOD("get_point_in", "idx"), &Curve2D::get_point_in);
	ClassRegistry::bind_method(D_METHOD("set_point_out", "idx", "position"), &Curve2D::set_point_out);
	ClassRegistry::bind_method(D_METHOD("get_point_out", "idx"), &Curve2D::get_point_out);
	ClassRegistry::bind_method(D_METHOD("remove_point", "idx"), &Curve2D::remove_point);
	ClassRegistry::bind_method(D_METHOD("clear_points"), &Curve2D::clear_points);

	// Sampling.
	ClassRegistry::bind_method(D_METHOD("sample", "idx", "t"), &Curve2D::sample);
	ClassRegistry::bind_method(D_METHOD("samplef", "fofs"), &Curve2D::samplef);
	ClassRegistry::bind_method(D_METHOD("set_bake_interval", "distance"), &Curve2D::set_bake_interval);
	ClassRegistry::bind_method(D_METHOD("get_bake_interval"), &Curve2D::get_bake_interval);

	// Baked results.
	ClassRegistry::bind_method(D_METHOD("get_baked_length"), &Curve2D::get_baked_length);
	ClassRegistry::bind_method(D_METHOD("sample_baked", "offset", "cubic"), &Curve2D::sample_baked, DEFVAL(0.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("sample_baked_with_rotation", "offset", "cubic"), &Curve2D::sample_baked_with_rotation, DEFVAL(0.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_baked_points"), &Curve2D::get_baked_points);
	ClassRegistry::bind_method(D_METHOD("get_closest_point", "to_point"), &Curve2D::get_closest_point);
	ClassRegistry::bind_method(D_METHOD("get_closest_offset", "to_point"), &Curve2D::get_closest_offset);
	ClassRegistry::bind_method(D_METHOD("tessellate", "max_stages", "tolerance_degrees"), &Curve2D::tessellate, DEFVAL(5), DEFVAL(4));
	ClassRegistry::bind_method(D_METHOD("tessellate_even_length", "max_stages", "tolerance_length"), &Curve2D::tessellate_even_length, DEFVAL(5), DEFVAL(20.0));

	// Storage.
	ClassRegistry::bind_method(D_METHOD("_get_data"), &Curve2D::_get_data);
	ClassRegistry::bind_method(D_METHOD("_set_data", "data"), &Curve2D::_set_data);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bake_interval", PROPERTY_HINT_RANGE, "0.01,512,0.01"), "set_bake_interval", "get_bake_interval");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_data", "_get_data");
	ADD_ARRAY_COUNT("Points", "point_count", "set_point_count", "get_point_count", "point_");

	Point defaults;

	base_property_helper.set_prefix("point_");
	base_property_helper.set_array_length_getter(&Curve2D::get_point_count);
	base_property_helper.set_property_filter(&Curve2D::_filter_property);
	base_property_helper.register_property(PropertyInfo(Variant::VECTOR2, "position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.position, &Curve2D::set_point_position, &Curve2D::get_point_position);
	base_property_helper.register_property(PropertyInfo(Variant::VECTOR2, "in", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.in, &Curve2D::set_point_in, &Curve2D::get_point_in);
	base_property_helper.register_property(PropertyInfo(Variant::VECTOR2, "out", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.out, &Curve2D::set_point_out, &Curve2D::get_point_out);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}

Curve3D::Curve3D() {
	property_helper.setup_for_instance(base_property_helper, this);
}

int Curve3D::get_point_count() const {
	return points.size();
}

void Curve3D::set_point_count(int in_count) {
	RETURN_IF(in_count < 0);
	const int old_count = points.size();
	if (in_count == old_count) {
		return;
	}

	if (in_count < old_count) {
		points.resize(in_count);
		mark_dirty();
	} else {
		for (int i = old_count; i < in_count; ++i) {
			insert_point(Point(), -1);
		}
	}
	notify_property_list_changed();
}

void Curve3D::insert_point(const Point &in_point, int in_at_index) {
	if ((uint32_t)in_at_index < points.size()) {
		points.insert(in_at_index, in_point);
	} else {
		points.push_back(in_point);
	}
	mark_dirty();
}

void Curve3D::add_point(const Vector3 &in_position, const Vector3 &in_in, const Vector3 &in_out, int in_at_index) {
	Point point;
	point.position = in_position;
	point.in = in_in;
	point.out = in_out;
	insert_point(point, in_at_index);
	notify_property_list_changed();
}

void Curve3D::set_point_position(int in_index, const Vector3 &in_position) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].position = in_position;
	mark_dirty();
}

Vector3 Curve3D::get_point_position(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Vector3());
	return points[in_index].position;
}

void Curve3D::set_point_tilt(int in_index, real_t in_tilt) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].tilt = in_tilt;
	mark_dirty();
}

real_t Curve3D::get_point_tilt(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), 0);
	return points[in_index].tilt;
}

void Curve3D::set_point_in(int in_index, const Vector3 &in_in) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].in = in_in;
	mark_dirty();
}

Vector3 Curve3D::get_point_in(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Vector3());
	return points[in_index].in;
}

void Curve3D::set_point_out(int in_index, const Vector3 &in_out) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points[in_index].out = in_out;
	mark_dirty();
}

Vector3 Curve3D::get_point_out(int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size(), Vector3());
	return points[in_index].out;
}

void Curve3D::remove_point(int in_index) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	points.remove_at(in_index);
	mark_dirty();
	// A loop needs at least two points.
	if (closed && points.size() < 2) {
		set_closed(false);
	}
	notify_property_list_changed();
}

void Curve3D::clear_points() {
	if (points.is_empty()) {
		return;
	}
	points.clear();
	mark_dirty();
	notify_property_list_changed();
}

Vector3 Curve3D::sample(int in_index, real_t in_t) const {
	return CurveMath::Spline(points, closed).position_at(in_index, in_t);
}

Vector3 Curve3D::samplef(real_t in_findex) const {
	return CurveMath::Spline(points, closed).position_at_packed(in_findex);
}

void Curve3D::set_closed(bool in_closed) {
	if (closed == in_closed) {
		return;
	}
	closed = in_closed;
	mark_dirty();
	notify_property_list_changed();
}

bool Curve3D::is_closed() const {
	return closed;
}

void Curve3D::mark_dirty() {
	baked_cache_dirty = true;
	emit_changed();
}

void Curve3D::set_bake_interval(real_t in_interval) {
	bake_interval = in_interval;
	mark_dirty();
}

real_t Curve3D::get_bake_interval() const {
	return bake_interval;
}

void Curve3D::set_up_vector_enabled(bool in_enable) {
	up_vector_enabled = in_enable;
	mark_dirty();
}

bool Curve3D::is_up_vector_enabled() const {
	return up_vector_enabled;
}

void Curve3D::bake_if_dirty() const {
	if (!baked_cache_dirty) {
		return;
	}
	baked_cache_dirty = false;
	baked.clear();
	baked_tilt_cache.clear();
	baked_up_vector_cache.clear();
#ifdef TOOLS_ENABLED
	points_in_cache.clear();
#endif
	if (points.is_empty()) {
		return;
	}

	// A closed curve of one point bakes as that point, like an open one.
	const CurveMath::Spline spline(points, closed && points.size() > 1);
	const auto samples = CurveMath::flatten_by_length(spline, CurveMath::BAKE_STAGES, bake_interval);
	baked.set_vertices(CurveMath::positions_of(samples), CurveMath::forward_directions(spline, samples, Vector3(0.0, 0.0, 1.0)));
	baked_tilt_cache = CurveMath::tilts_at(spline, samples);
#ifdef TOOLS_ENABLED
	points_in_cache = CurveMath::control_point_indices(spline, samples);
#endif
	if (up_vector_enabled) {
		baked_up_vector_cache = CurveMath::compute_up_vectors(baked);
	}
}

real_t Curve3D::get_baked_length() const {
	bake_if_dirty();
	return baked.length;
}

real_t Curve3D::sample_tilt(const Interval &in_interval) const {
	const int segment = in_interval.segment;
	RETURN_VALUE_IF_BAD_INDEX_MSG(segment, baked_tilt_cache.size() - 1, 0.0, "Invalid interval");
	return Math::lerp(baked_tilt_cache[segment], baked_tilt_cache[segment + 1], in_interval.fraction);
}

Basis Curve3D::posture_at_vertex(int in_vertex) const {
	const Vector3 up = up_vector_enabled ? baked_up_vector_cache[in_vertex] : Vector3(0.0, 1.0, 0.0);
	return Basis::looking_at(baked.forward[in_vertex], up);
}

Basis Curve3D::sample_posture(const Interval &in_interval, bool in_apply_tilt) const {
	const int segment = in_interval.segment;
	RETURN_VALUE_IF_BAD_INDEX_MSG(segment, baked.points.size() - 1, Basis(), "Invalid interval");
	if (up_vector_enabled) {
		RETURN_VALUE_IF_BAD_INDEX_MSG(segment, baked_up_vector_cache.size() - 1, Basis(), "Invalid interval");
	}

	const Basis frame = posture_at_vertex(segment).slerp(posture_at_vertex(segment + 1), in_interval.fraction).orthonormalized();
	if (!in_apply_tilt) {
		return frame;
	}
	const Vector3 tangent = -frame.get_column(2);
	return Basis(tangent, sample_tilt(in_interval)) * frame;
}

#ifdef TOOLS_ENABLED
Basis Curve3D::get_point_baked_posture(int in_index, bool in_apply_tilt) const {
	bake_if_dirty();
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_index, points_in_cache.size(), Basis(), "Invalid control point index");

	const Basis frame = posture_at_vertex((int)points_in_cache[in_index]);
	if (!in_apply_tilt) {
		return frame;
	}
	// A closed curve lists its first point again at the end, so the index wraps.
	const real_t tilt = points[in_index % points.size()].tilt;
	const Vector3 tangent = -frame.get_column(2);
	return Basis(tangent, tilt) * frame;
}
#endif

Vector3 Curve3D::sample_baked(real_t in_offset, bool in_cubic) const {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_offset), Vector3(), "Offset is non-finite");
	bake_if_dirty();
	RETURN_VALUE_IF_MSG(baked.points.is_empty(), Vector3(), "No points in Curve3D.");
	if (baked.points.size() == 1) {
		return baked.points[0];
	}
	return baked.position_at(baked.find_interval(in_offset), in_cubic);
}

Transform3D Curve3D::sample_baked_with_rotation(real_t in_offset, bool in_cubic, bool in_apply_tilt) const {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_offset), Transform3D(), "Offset is non-finite");
	bake_if_dirty();
	const int count = baked.points.size();
	RETURN_VALUE_IF_MSG(count == 0, Transform3D(), "No points in Curve3D.");
	if (count == 1) {
		Transform3D lone;
		lone.origin = baked.points[0];
		RETURN_VALUE_AFTER_ERROR_MSG(lone, "Only 1 point in Curve3D.");
	}

	const Interval interval = baked.find_interval(in_offset);
	return Transform3D(sample_posture(interval, in_apply_tilt), baked.position_at(interval, in_cubic));
}

real_t Curve3D::sample_baked_tilt(real_t in_offset) const {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_offset), 0, "Offset is non-finite");
	bake_if_dirty();
	const int count = baked_tilt_cache.size();
	RETURN_VALUE_IF_MSG(count == 0, 0, "No tilts in Curve3D.");
	if (count == 1) {
		return baked_tilt_cache[0];
	}
	return sample_tilt(baked.find_interval(in_offset));
}

Vector3 Curve3D::sample_baked_up_vector(real_t in_offset, bool in_apply_tilt) const {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_offset), Vector3(0, 1, 0), "Offset is non-finite");
	bake_if_dirty();
	RETURN_VALUE_IF_MSG(!up_vector_enabled, Vector3(0, 1, 0), "No up vectors in Curve3D.");
	if (baked_up_vector_cache.size() == 1) {
		return baked_up_vector_cache[0];
	}
	return sample_posture(baked.find_interval(in_offset), in_apply_tilt).get_column(1);
}

PackedVector3Array Curve3D::get_baked_points() const {
	bake_if_dirty();
	return baked.points;
}

Vector<real_t> Curve3D::get_baked_tilts() const {
	bake_if_dirty();
	return baked_tilt_cache;
}

PackedVector3Array Curve3D::get_baked_up_vectors() const {
	bake_if_dirty();
	return baked_up_vector_cache;
}

Vector<real_t> Curve3D::get_baked_dist_cache() const {
	bake_if_dirty();
	return baked.distances;
}

Vector3 Curve3D::get_closest_point(const Vector3 &in_to_point) const {
	bake_if_dirty();
	RETURN_VALUE_IF_MSG(baked.points.is_empty(), Vector3(), "No points in Curve3D.");
	return baked.closest_to(in_to_point).point;
}

real_t Curve3D::get_closest_offset(const Vector3 &in_to_point) const {
	bake_if_dirty();
	RETURN_VALUE_IF_MSG(baked.points.is_empty(), 0.0f, "No points in Curve3D.");
	return baked.closest_to(in_to_point).offset;
}

PackedVector3Array Curve3D::get_points() const {
	PackedVector3Array packed;
	packed.resize(points.size() * 3);
	Vector3 *out = packed.ptrw();
	for (uint32_t i = 0; i < points.size(); ++i) {
		out[i * 3 + 0] = points[i].in;
		out[i * 3 + 1] = points[i].out;
		out[i * 3 + 2] = points[i].position;
	}
	return packed;
}

Dictionary Curve3D::_get_data() const {
	Vector<real_t> tilts;
	tilts.resize(points.size());
	real_t *out = tilts.ptrw();
	for (uint32_t i = 0; i < points.size(); ++i) {
		out[i] = points[i].tilt;
	}

	Dictionary data;
	data["points"] = get_points();
	data["tilts"] = tilts;
	return data;
}

void Curve3D::_set_data(const Dictionary &in_data) {
	RETURN_IF(!in_data.has("points"));
	RETURN_IF(!in_data.has("tilts"));

	const PackedVector3Array packed = in_data["points"];
	RETURN_IF(packed.size() % 3 != 0);
	const int old_count = points.size();
	const int new_count = packed.size() / 3;
	const Vector<real_t> tilts = in_data["tilts"];
	RETURN_IF(tilts.size() < new_count);
	if (new_count != old_count) {
		points.resize(new_count);
	}

	const Vector3 *in = packed.ptr();
	for (int i = 0; i < new_count; ++i) {
		points[i].in = in[i * 3 + 0];
		points[i].out = in[i * 3 + 1];
		points[i].position = in[i * 3 + 2];
		points[i].tilt = tilts[i];
	}

	mark_dirty();
	if (new_count != old_count) {
		notify_property_list_changed();
	}
}

PackedVector3Array Curve3D::tessellate(int in_max_stages, real_t in_tolerance_degrees) const {
	return CurveMath::positions_of(CurveMath::flatten_by_bends(CurveMath::Spline(points, closed), in_max_stages, in_tolerance_degrees));
}

PackedVector3Array Curve3D::tessellate_even_length(int in_max_stages, real_t in_length) const {
	RETURN_VALUE_IF_MSG(points.size() < 2, PackedVector3Array(), "Curve must have at least 2 control points");
	return CurveMath::positions_of(CurveMath::flatten_by_length(CurveMath::Spline(points, closed), in_max_stages, in_length));
}

bool Curve3D::_filter_property(const String &in_name, int in_index) const {
	if (!closed && in_index == 0) {
		return in_name != "in";
	}
	if (!closed && in_index == get_point_count() - 1) {
		return in_name != "out";
	}
	return true;
}

void Curve3D::register_members() {
	// Points.
	ClassRegistry::bind_method(D_METHOD("get_point_count"), &Curve3D::get_point_count);
	ClassRegistry::bind_method(D_METHOD("set_point_count", "count"), &Curve3D::set_point_count);
	ClassRegistry::bind_method(D_METHOD("add_point", "position", "in", "out", "index"), &Curve3D::add_point, DEFVAL(Vector3()), DEFVAL(Vector3()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("set_point_position", "idx", "position"), &Curve3D::set_point_position);
	ClassRegistry::bind_method(D_METHOD("get_point_position", "idx"), &Curve3D::get_point_position);
	ClassRegistry::bind_method(D_METHOD("set_point_tilt", "idx", "tilt"), &Curve3D::set_point_tilt);
	ClassRegistry::bind_method(D_METHOD("get_point_tilt", "idx"), &Curve3D::get_point_tilt);
	ClassRegistry::bind_method(D_METHOD("set_point_in", "idx", "position"), &Curve3D::set_point_in);
	ClassRegistry::bind_method(D_METHOD("get_point_in", "idx"), &Curve3D::get_point_in);
	ClassRegistry::bind_method(D_METHOD("set_point_out", "idx", "position"), &Curve3D::set_point_out);
	ClassRegistry::bind_method(D_METHOD("get_point_out", "idx"), &Curve3D::get_point_out);
	ClassRegistry::bind_method(D_METHOD("remove_point", "idx"), &Curve3D::remove_point);
	ClassRegistry::bind_method(D_METHOD("clear_points"), &Curve3D::clear_points);

	// Sampling and shape settings.
	ClassRegistry::bind_method(D_METHOD("sample", "idx", "t"), &Curve3D::sample);
	ClassRegistry::bind_method(D_METHOD("samplef", "fofs"), &Curve3D::samplef);
	ClassRegistry::bind_method(D_METHOD("set_closed", "closed"), &Curve3D::set_closed);
	ClassRegistry::bind_method(D_METHOD("is_closed"), &Curve3D::is_closed);
	ClassRegistry::bind_method(D_METHOD("set_bake_interval", "distance"), &Curve3D::set_bake_interval);
	ClassRegistry::bind_method(D_METHOD("get_bake_interval"), &Curve3D::get_bake_interval);
	ClassRegistry::bind_method(D_METHOD("set_up_vector_enabled", "enable"), &Curve3D::set_up_vector_enabled);
	ClassRegistry::bind_method(D_METHOD("is_up_vector_enabled"), &Curve3D::is_up_vector_enabled);

	// Baked results.
	ClassRegistry::bind_method(D_METHOD("get_baked_length"), &Curve3D::get_baked_length);
	ClassRegistry::bind_method(D_METHOD("sample_baked", "offset", "cubic"), &Curve3D::sample_baked, DEFVAL(0.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("sample_baked_with_rotation", "offset", "cubic", "apply_tilt"), &Curve3D::sample_baked_with_rotation, DEFVAL(0.0), DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("sample_baked_up_vector", "offset", "apply_tilt"), &Curve3D::sample_baked_up_vector, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_baked_points"), &Curve3D::get_baked_points);
	ClassRegistry::bind_method(D_METHOD("get_baked_tilts"), &Curve3D::get_baked_tilts);
	ClassRegistry::bind_method(D_METHOD("get_baked_up_vectors"), &Curve3D::get_baked_up_vectors);
	ClassRegistry::bind_method(D_METHOD("get_closest_point", "to_point"), &Curve3D::get_closest_point);
	ClassRegistry::bind_method(D_METHOD("get_closest_offset", "to_point"), &Curve3D::get_closest_offset);
	ClassRegistry::bind_method(D_METHOD("tessellate", "max_stages", "tolerance_degrees"), &Curve3D::tessellate, DEFVAL(5), DEFVAL(4));
	ClassRegistry::bind_method(D_METHOD("tessellate_even_length", "max_stages", "tolerance_length"), &Curve3D::tessellate_even_length, DEFVAL(5), DEFVAL(0.2));

	// Storage.
	ClassRegistry::bind_method(D_METHOD("_get_data"), &Curve3D::_get_data);
	ClassRegistry::bind_method(D_METHOD("_set_data", "data"), &Curve3D::_set_data);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "closed"), "set_closed", "is_closed");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bake_interval", PROPERTY_HINT_RANGE, "0.01,512,0.01"), "set_bake_interval", "get_bake_interval");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_data", "_get_data");
	ADD_ARRAY_COUNT("Points", "point_count", "set_point_count", "get_point_count", "point_");

	ADD_GROUP("Up Vector", "up_vector_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "up_vector_enabled"), "set_up_vector_enabled", "is_up_vector_enabled");

	Point defaults;

	base_property_helper.set_prefix("point_");
	base_property_helper.set_array_length_getter(&Curve3D::get_point_count);
	base_property_helper.set_property_filter(&Curve3D::_filter_property);
	base_property_helper.register_property(PropertyInfo(Variant::VECTOR3, "position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.position, &Curve3D::set_point_position, &Curve3D::get_point_position);
	base_property_helper.register_property(PropertyInfo(Variant::VECTOR3, "in", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.in, &Curve3D::set_point_in, &Curve3D::get_point_in);
	base_property_helper.register_property(PropertyInfo(Variant::VECTOR3, "out", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.out, &Curve3D::set_point_out, &Curve3D::get_point_out);
	base_property_helper.register_property(PropertyInfo(Variant::FLOAT, "tilt", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR), defaults.tilt, &Curve3D::set_point_tilt, &Curve3D::get_point_tilt);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}
