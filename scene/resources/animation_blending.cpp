/**************************************************************************/
/*  animation_blending.cpp                                                */
/**************************************************************************/

#include "scene/resources/animation.h"

#include <utility>

// Blending of animated values. Every operation takes the keys it needs as a
// fixed-size list of pointers, so one code path serves pairs (add, subtract,
// blend, interpolate), four keys (cubic) and six keys (makima).
namespace animation_blending {

template <class T>
T as(const Variant &in_value) {
	return in_value.operator T();
}

template <int N>
struct Keys {
	const Variant *at[N];

	const Variant &operator[](int in_index) const { return *at[in_index]; }
};

// One native value per key, for example the Vector2 of every key.
template <class T, int N>
struct Lane {
	T at[N];

	const T &operator[](int in_index) const { return at[in_index]; }
};

template <class T, int N>
Lane<T, N> native_lane(const Keys<N> &in_keys) {
	Lane<T, N> lane;
	for (int i = 0; i < N; i++) {
		lane.at[i] = as<T>(in_keys[i]);
	}
	return lane;
}

// Takes one component out of every value of a lane, for example every position.
template <class T, int N, class Part>
auto part_lane(const Lane<T, N> &in_lane, Part in_part) {
	Lane<std::decay_t<decltype(in_part(in_lane.at[0]))>, N> part;
	for (int i = 0; i < N; i++) {
		part.at[i] = in_part(in_lane.at[i]);
	}
	return part;
}

Keys<2> pair(const Variant &in_a, const Variant &in_b) {
	return Keys<2>{ { &in_a, &in_b } };
}

bool is_whole_number_type(Variant::Type in_type) {
	switch (in_type) {
		case Variant::INT:
		case Variant::RECT2I:
		case Variant::VECTOR2I:
		case Variant::VECTOR3I:
		case Variant::VECTOR4I:
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
			return true;
		default:
			return false;
	}
}

// Whole numbers are blended as floats and rounded back. A bool blends the same way.
bool is_cast_blended(Variant::Type in_type) {
	return in_type == Variant::BOOL || is_whole_number_type(in_type);
}

// A byte array is unsigned and has no sensible blend, so it takes the fallback.
bool is_blendable_array(const Variant &in_value) {
	return in_value.is_array() && in_value.get_type() != Variant::PACKED_BYTE_ARRAY;
}

const Variant &nearest_key(const Variant &in_from, const Variant &in_to, float in_weight) {
	return in_weight < 0.5 ? in_from : in_to;
}

// Casts every key to its float form and runs `in_blend` on the cast keys.
template <int N, class Blend>
Variant blend_as_floats(const Keys<N> &in_keys, Blend in_blend) {
	Variant floats[N];
	Keys<N> cast_keys;
	for (int i = 0; i < N; i++) {
		floats[i] = Animation::cast_to_blendwise(in_keys[i]);
		cast_keys.at[i] = &floats[i];
	}
	return in_blend(cast_keys);
}

// Mixed int and float keys are all blended as floats. Other mixed keys
// cannot be blended, so the key being blended from wins. Arrays pass through
// and are matched element by element.
template <int N, class Core>
Variant blend_matching_types(const Keys<N> &in_keys, int in_from, Core in_core) {
	const Variant &from = in_keys[in_from];
	bool same_type = true;
	bool all_numbers = true;
	for (int i = 0; i < N; i++) {
		same_type = same_type && in_keys[i].get_type() == from.get_type();
		all_numbers = all_numbers && in_keys[i].is_num();
	}
	if (same_type) {
		return in_core(in_keys);
	}
	if (all_numbers) {
		return blend_as_floats(in_keys, in_core);
	}
	return from.is_array() ? in_core(in_keys) : from;
}

// The array operands of one operation, matched up element by element.
// Where the arrays differ in length, the shorter one is padded with its last
// element, or with a zero value when it is empty. Polygon animation relies on this.
template <int N>
class ArrayKeys {
	Array arrays[N];
	Variant pads[N];
	int from_index;
	int shared_length;
	int longest_length;
	bool from_is_longer;

	template <size_t... I>
	ArrayKeys(const Keys<N> &in_keys, int in_from, std::index_sequence<I...>) :
			arrays{ as<Array>(in_keys[I])... }, from_index(in_from) {
		const int from_size = arrays[from_index].size();
		const int to_size = arrays[from_index + 1].size();
		from_is_longer = from_size > to_size;
		shared_length = MIN(from_size, to_size);
		longest_length = MAX(from_size, to_size);
		if (longest_length == 0) {
			return;
		}
		Variant zero = arrays[from_is_longer ? from_index : from_index + 1][0];
		zero.zero();
		for (int k = 0; k < N; k++) {
			pads[k] = arrays[k].is_empty() ? zero : arrays[k][arrays[k].size() - 1];
		}
	}

public:
	// `in_from` is the index of the key being blended from. The key after it is the one blended to.
	ArrayKeys(const Keys<N> &in_keys, int in_from) :
			ArrayKeys(in_keys, in_from, std::make_index_sequence<N>()) {}

	int length_with_all_elements() const { return longest_length; }

	// The longer array keeps its extra elements only when the weight leaves them in play.
	int length_for(float in_weight) const {
		const bool keeps_extra = from_is_longer ? !Math::is_equal_approx(in_weight, 1.0f) : !Math::is_zero_approx(in_weight);
		return keeps_extra ? longest_length : shared_length;
	}

	// The weight at which the result equals the longer array.
	float longer_weight() const { return from_is_longer ? 0.0f : 1.0f; }

	// Builds an array of `in_length` elements. `in_element(keys, in_extra)`
	// gets the matching element of every key and says whether it lies past the shorter array.
	template <class Element>
	Array map(int in_length, Element in_element) const {
		Array result;
		result.set_typed(MAX(arrays[from_index].get_typed_builtin(), arrays[from_index + 1].get_typed_builtin()), StringName(), Variant());
		result.resize(in_length);
		for (int i = 0; i < in_length; i++) {
			Keys<N> elements;
			for (int k = 0; k < N; k++) {
				elements.at[k] = i < arrays[k].size() ? &arrays[k][i] : &pads[k];
			}
			result[i] = in_element(elements, i >= shared_length);
		}
		return result;
	}
};

template <class Box, class Combine>
Variant combine_boxes(const Variant &in_a, const Variant &in_b, Combine in_combine) {
	const Box box_a = as<Box>(in_a);
	const Box box_b = as<Box>(in_b);
	return Box(in_combine(box_a.position, box_b.position), in_combine(box_a.size, box_b.size));
}

template <class Combine>
Variant combine_planes(const Variant &in_a, const Variant &in_b, Combine in_combine) {
	const Plane plane_a = as<Plane>(in_a);
	const Plane plane_b = as<Plane>(in_b);
	return Plane(in_combine(plane_a.normal, plane_b.normal), in_combine(plane_a.d, plane_b.d));
}

template <class T>
Variant product(const Variant &in_a, const Variant &in_b) {
	return as<T>(in_a) * as<T>(in_b);
}

template <class T>
Variant weighted_sum(const Variant &in_a, const Variant &in_b, float in_weight) {
	return as<T>(in_a) + as<T>(in_b) * in_weight;
}

template <class T>
Variant lerp_values(const Variant &in_a, const Variant &in_b, float in_weight) {
	return as<T>(in_a).lerp(as<T>(in_b), in_weight);
}

// Strings blend as arrays of character codes. Both arrays first take the
// length the weight asks for, so the blend can add or drop characters.
template <class Blend>
Variant blend_strings(const Keys<2> &in_keys, float in_weight, Blend in_blend) {
	Array codes_a = as<Array>(Animation::cast_to_blendwise(in_keys[0]));
	Array codes_b = as<Array>(Animation::cast_to_blendwise(in_keys[1]));
	const int size_a = codes_a.size();
	const int size_b = codes_b.size();
	const int mid_size = (int)(int64_t)Math::round(Math::lerp((double)size_a, (double)size_b, (double)in_weight));
	(size_a > size_b ? codes_a : codes_b).resize(mid_size);
	return Animation::cast_from_blendwise(in_blend(codes_a, codes_b), in_keys[0].get_type());
}

Variant add_core(const Keys<2> &in_keys) {
	const Variant &a = in_keys[0];
	const Variant &b = in_keys[1];
	if (is_whole_number_type(a.get_type())) {
		return Animation::cast_from_blendwise(blend_as_floats(in_keys, add_core), a.get_type());
	}
	const auto sum = [](const auto &in_x, const auto &in_y) { return in_x + in_y; };
	switch (a.get_type()) {
		case Variant::NIL:
			return Variant();
		case Variant::FLOAT:
			return as<double>(a) + as<double>(b);
		case Variant::RECT2:
			return combine_boxes<Rect2>(a, b, sum);
		case Variant::AABB:
			return combine_boxes<AABB>(a, b, sum);
		case Variant::PLANE:
			return combine_planes(a, b, sum);
		case Variant::BASIS:
			return product<Basis>(a, b);
		case Variant::QUATERNION:
			return product<Quaternion>(a, b);
		case Variant::TRANSFORM2D:
			return product<Transform2D>(a, b);
		case Variant::TRANSFORM3D:
			return product<Transform3D>(a, b);
		case Variant::BOOL:
		case Variant::STRING:
		case Variant::STRING_NAME:
			// Tween adds the end value to the start, so the end value is the sum.
			return b;
		default:
			if (is_blendable_array(a)) {
				const ArrayKeys<2> arrays(in_keys, 0);
				return arrays.map(arrays.length_with_all_elements(), [](const Keys<2> &in_elements, bool) { return Animation::add_variant(in_elements[0], in_elements[1]); });
			}
			return Variant::evaluate(Variant::OP_ADD, a, b);
	}
}

Variant subtract_core(const Keys<2> &in_keys) {
	const Variant &a = in_keys[0];
	const Variant &b = in_keys[1];
	if (is_whole_number_type(a.get_type())) {
		return Animation::cast_from_blendwise(blend_as_floats(in_keys, subtract_core), a.get_type());
	}
	const auto difference = [](const auto &in_x, const auto &in_y) { return in_x - in_y; };
	switch (a.get_type()) {
		case Variant::NIL:
			return Variant();
		case Variant::FLOAT:
			return as<double>(a) - as<double>(b);
		case Variant::RECT2:
			return combine_boxes<Rect2>(a, b, difference);
		case Variant::AABB:
			return combine_boxes<AABB>(a, b, difference);
		case Variant::PLANE:
			return combine_planes(a, b, difference);
		case Variant::BASIS:
			return as<Basis>(b).inverse() * as<Basis>(a);
		case Variant::QUATERNION:
			return as<Quaternion>(b).inverse() * as<Quaternion>(a);
		case Variant::TRANSFORM2D:
			return as<Transform2D>(b).affine_inverse() * as<Transform2D>(a);
		case Variant::TRANSFORM3D:
			return as<Transform3D>(b).affine_inverse() * as<Transform3D>(a);
		case Variant::BOOL:
		case Variant::STRING:
		case Variant::STRING_NAME:
			// Tween subtracts the start value from the end, so the end value stays.
			return a;
		default:
			if (is_blendable_array(a)) {
				const ArrayKeys<2> arrays(in_keys, 0);
				return arrays.map(arrays.length_with_all_elements(), [](const Keys<2> &in_elements, bool) { return Animation::subtract_variant(in_elements[0], in_elements[1]); });
			}
			return Variant::evaluate(Variant::OP_SUBTRACT, a, b);
	}
}

Variant blend_core(const Keys<2> &in_keys, float in_weight) {
	const Variant &a = in_keys[0];
	const Variant &b = in_keys[1];
	if (is_cast_blended(a.get_type())) {
		return Animation::cast_from_blendwise(blend_as_floats(in_keys, [in_weight](const Keys<2> &in_cast) { return blend_core(in_cast, in_weight); }), a.get_type());
	}
	const auto weighted = [in_weight](const auto &in_x, const auto &in_y) { return in_x + in_y * in_weight; };
	switch (a.get_type()) {
		case Variant::NIL:
			return Variant();
		case Variant::FLOAT:
			return as<double>(a) + as<double>(b) * in_weight;
		case Variant::VECTOR2:
			return weighted_sum<Vector2>(a, b, in_weight);
		case Variant::VECTOR3:
			return weighted_sum<Vector3>(a, b, in_weight);
		case Variant::VECTOR4:
			return weighted_sum<Vector4>(a, b, in_weight);
		case Variant::COLOR:
			return weighted_sum<Color>(a, b, in_weight);
		case Variant::BASIS:
			return weighted_sum<Basis>(a, b, in_weight);
		case Variant::RECT2:
			return combine_boxes<Rect2>(a, b, weighted);
		case Variant::AABB:
			return combine_boxes<AABB>(a, b, weighted);
		case Variant::PLANE:
			return combine_planes(a, b, weighted);
		case Variant::QUATERNION:
			return as<Quaternion>(a) * Quaternion().slerp(as<Quaternion>(b), in_weight);
		case Variant::TRANSFORM2D:
			return as<Transform2D>(a) * Transform2D().interpolate_with(as<Transform2D>(b), in_weight);
		case Variant::TRANSFORM3D:
			return as<Transform3D>(a) * Transform3D().interpolate_with(as<Transform3D>(b), in_weight);
		case Variant::STRING:
		case Variant::STRING_NAME:
			return blend_strings(in_keys, in_weight, [in_weight](const Variant &in_x, const Variant &in_y) { return Animation::blend_variant(in_x, in_y, in_weight); });
		default:
			if (is_blendable_array(a)) {
				const ArrayKeys<2> arrays(in_keys, 0);
				return arrays.map(arrays.length_for(in_weight), [in_weight](const Keys<2> &in_elements, bool) { return Animation::blend_variant(in_elements[0], in_elements[1], in_weight); });
			}
			return nearest_key(a, b, in_weight);
	}
}

Variant interpolate_core(const Keys<2> &in_keys, float in_weight, bool in_snap_array_element) {
	const Variant &a = in_keys[0];
	const Variant &b = in_keys[1];
	if (is_cast_blended(a.get_type())) {
		// Whole-number arrays have always been blended without snapping.
		return Animation::cast_from_blendwise(blend_as_floats(in_keys, [in_weight](const Keys<2> &in_cast) { return interpolate_core(in_cast, in_weight, false); }), a.get_type());
	}
	const auto lerped = [in_weight](const auto &in_x, const auto &in_y) { return in_x.lerp(in_y, in_weight); };
	switch (a.get_type()) {
		case Variant::NIL:
			return Variant();
		case Variant::FLOAT:
			return Math::lerp(as<double>(a), as<double>(b), (double)in_weight);
		case Variant::VECTOR2:
			return lerp_values<Vector2>(a, b, in_weight);
		case Variant::VECTOR3:
			return lerp_values<Vector3>(a, b, in_weight);
		case Variant::VECTOR4:
			return lerp_values<Vector4>(a, b, in_weight);
		case Variant::COLOR:
			return lerp_values<Color>(a, b, in_weight);
		case Variant::BASIS:
			return lerp_values<Basis>(a, b, in_weight);
		case Variant::RECT2:
			return combine_boxes<Rect2>(a, b, lerped);
		case Variant::AABB:
			return combine_boxes<AABB>(a, b, lerped);
		case Variant::PLANE: {
			const Plane plane_a = as<Plane>(a);
			const Plane plane_b = as<Plane>(b);
			return Plane(plane_a.normal.lerp(plane_b.normal, in_weight), Math::lerp((double)plane_a.d, (double)plane_b.d, (double)in_weight));
		}
		case Variant::QUATERNION:
			return as<Quaternion>(a).slerp(as<Quaternion>(b), in_weight);
		case Variant::TRANSFORM2D:
			return as<Transform2D>(a).interpolate_with(as<Transform2D>(b), in_weight);
		case Variant::TRANSFORM3D:
			return as<Transform3D>(a).interpolate_with(as<Transform3D>(b), in_weight);
		case Variant::STRING:
		case Variant::STRING_NAME:
			return blend_strings(in_keys, in_weight, [in_weight](const Variant &in_x, const Variant &in_y) { return Animation::interpolate_variant(in_x, in_y, in_weight, true); });
		default:
			if (is_blendable_array(a)) {
				const ArrayKeys<2> arrays(in_keys, 0);
				const float extra_weight = in_snap_array_element ? arrays.longer_weight() : in_weight;
				return arrays.map(arrays.length_for(in_weight), [in_weight, extra_weight](const Keys<2> &in_elements, bool in_extra) { return Animation::interpolate_variant(in_elements[0], in_elements[1], in_extra ? extra_weight : in_weight); });
			}
			return nearest_key(a, b, in_weight);
	}
}

// Samples the cubic spline through four keys: before, from, to and after.
struct CubicSampler {
	static constexpr int FROM_INDEX = 1;

	float weight;
	real_t pre_time;
	real_t to_time;
	real_t post_time;

	CubicSampler with_weight(float in_weight) const { return { in_weight, pre_time, to_time, post_time }; }

	double operator()(const Lane<double, 4> &in_lane) const {
		return Math::cubic_interpolate_in_time(in_lane[1], in_lane[2], in_lane[0], in_lane[3], (double)weight, (double)to_time, (double)pre_time, (double)post_time);
	}

	Quaternion operator()(const Lane<Quaternion, 4> &in_lane) const {
		return in_lane[1].spherical_cubic_interpolate_in_time(in_lane[2], in_lane[0], in_lane[3], weight, to_time, pre_time, post_time);
	}

	template <class Vector>
	Vector operator()(const Lane<Vector, 4> &in_lane) const {
		return in_lane[1].cubic_interpolate_in_time(in_lane[2], in_lane[0], in_lane[3], weight, to_time, pre_time, post_time);
	}
};

// Samples the modified Akima spline through six keys: two before, from, to and two after.
struct MakimaSampler {
	static constexpr int FROM_INDEX = 2;

	float weight;
	real_t pre_pre_time;
	real_t pre_time;
	real_t to_time;
	real_t post_time;
	real_t post_post_time;

	MakimaSampler with_weight(float in_weight) const { return { in_weight, pre_pre_time, pre_time, to_time, post_time, post_post_time }; }

	double operator()(const Lane<double, 6> &in_lane) const {
		return Animation::makima_interpolate_in_time(in_lane[2], in_lane[3], in_lane[1], in_lane[4], in_lane[0], in_lane[5], (double)weight, (double)to_time, (double)pre_time, (double)post_time, (double)pre_pre_time, (double)post_post_time);
	}

	Quaternion operator()(const Lane<Quaternion, 6> &in_lane) const {
		return Animation::spherical_makima_interpolate_in_time(in_lane[2], in_lane[3], in_lane[1], in_lane[4], in_lane[0], in_lane[5], weight, to_time, pre_time, post_time, pre_pre_time, post_post_time);
	}

	template <class Vector>
	Vector operator()(const Lane<Vector, 6> &in_lane) const {
		return Animation::makima_interpolate_in_time(in_lane[2], in_lane[3], in_lane[1], in_lane[4], in_lane[0], in_lane[5], weight, to_time, pre_time, post_time, pre_pre_time, post_post_time);
	}
};

template <class Box, int N, class Sampler>
Variant smooth_box(const Keys<N> &in_keys, const Sampler &in_sampler) {
	const Lane<Box, N> boxes = native_lane<Box>(in_keys);
	return Box(in_sampler(part_lane(boxes, [](const Box &in_box) { return in_box.position; })), in_sampler(part_lane(boxes, [](const Box &in_box) { return in_box.size; })));
}

template <int N, class Sampler>
Variant smooth_plane(const Keys<N> &in_keys, const Sampler &in_sampler) {
	const Lane<Plane, N> planes = native_lane<Plane>(in_keys);
	return Plane(in_sampler(part_lane(planes, [](const Plane &in_plane) { return in_plane.normal; })), in_sampler(part_lane(planes, [](const Plane &in_plane) { return (double)in_plane.d; })));
}

template <int N, class Sampler>
Variant smooth_color(const Keys<N> &in_keys, const Sampler &in_sampler) {
	const Lane<Color, N> colors = native_lane<Color>(in_keys);
	float channels[4];
	for (int i = 0; i < 4; i++) {
		channels[i] = in_sampler(part_lane(colors, [i](const Color &in_color) { return (double)in_color[i]; }));
	}
	return Color(channels[0], channels[1], channels[2], channels[3]);
}

template <int N, class Sampler>
Variant smooth_basis(const Keys<N> &in_keys, const Sampler &in_sampler) {
	const Lane<Basis, N> bases = native_lane<Basis>(in_keys);
	Vector3 rows[3];
	for (int i = 0; i < 3; i++) {
		rows[i] = in_sampler(part_lane(bases, [i](const Basis &in_basis) { return in_basis.rows[i]; }));
	}
	return Basis(rows[0], rows[1], rows[2]);
}

// Each column is sampled on its own, so the result can skew between keys.
template <int N, class Sampler>
Variant smooth_transform_2d(const Keys<N> &in_keys, const Sampler &in_sampler) {
	const Lane<Transform2D, N> transforms = native_lane<Transform2D>(in_keys);
	Vector2 columns[3];
	for (int i = 0; i < 3; i++) {
		columns[i] = in_sampler(part_lane(transforms, [i](const Transform2D &in_transform) { return in_transform[i]; }));
	}
	return Transform2D(columns[0], columns[1], columns[2]);
}

// Each row and the origin are sampled on their own, so the result can skew between keys.
template <int N, class Sampler>
Variant smooth_transform_3d(const Keys<N> &in_keys, const Sampler &in_sampler) {
	const Lane<Transform3D, N> transforms = native_lane<Transform3D>(in_keys);
	Vector3 rows[3];
	for (int i = 0; i < 3; i++) {
		rows[i] = in_sampler(part_lane(transforms, [i](const Transform3D &in_transform) { return in_transform.basis.rows[i]; }));
	}
	const Vector3 origin = in_sampler(part_lane(transforms, [](const Transform3D &in_transform) { return in_transform.origin; }));
	return Transform3D(rows[0], rows[1], rows[2], origin);
}

template <int N, class Sampler>
Variant smooth_keys(const Keys<N> &in_keys, const Sampler &in_sampler, bool in_snap_array_element);

template <int N, class Sampler>
Variant smooth_arrays(const Keys<N> &in_keys, const Sampler &in_sampler, bool in_snap_array_element) {
	const ArrayKeys<N> arrays(in_keys, Sampler::FROM_INDEX);
	const Sampler extra_sampler = in_snap_array_element ? in_sampler.with_weight(arrays.longer_weight()) : in_sampler;
	return arrays.map(arrays.length_for(in_sampler.weight), [&](const Keys<N> &in_elements, bool in_extra) {
		return smooth_keys(in_elements, in_extra ? extra_sampler : in_sampler, false);
	});
}

template <int N, class Sampler>
Variant smooth_core(const Keys<N> &in_keys, const Sampler &in_sampler, bool in_snap_array_element) {
	const Variant &from = in_keys[Sampler::FROM_INDEX];
	const Variant &to = in_keys[Sampler::FROM_INDEX + 1];
	if (is_cast_blended(from.get_type())) {
		return Animation::cast_from_blendwise(blend_as_floats(in_keys, [&](const Keys<N> &in_cast) { return smooth_core(in_cast, in_sampler, in_snap_array_element); }), from.get_type());
	}
	switch (from.get_type()) {
		case Variant::NIL:
			return Variant();
		case Variant::FLOAT:
			return in_sampler(native_lane<double>(in_keys));
		case Variant::VECTOR2:
			return in_sampler(native_lane<Vector2>(in_keys));
		case Variant::VECTOR3:
			return in_sampler(native_lane<Vector3>(in_keys));
		case Variant::VECTOR4:
			return in_sampler(native_lane<Vector4>(in_keys));
		case Variant::QUATERNION:
			return in_sampler(native_lane<Quaternion>(in_keys));
		case Variant::RECT2:
			return smooth_box<Rect2>(in_keys, in_sampler);
		case Variant::AABB:
			return smooth_box<AABB>(in_keys, in_sampler);
		case Variant::PLANE:
			return smooth_plane(in_keys, in_sampler);
		case Variant::COLOR:
			return smooth_color(in_keys, in_sampler);
		case Variant::BASIS:
			return smooth_basis(in_keys, in_sampler);
		case Variant::TRANSFORM2D:
			return smooth_transform_2d(in_keys, in_sampler);
		case Variant::TRANSFORM3D:
			return smooth_transform_3d(in_keys, in_sampler);
		case Variant::STRING:
		case Variant::STRING_NAME:
			// Strings change both length and character codes, which a spline over
			// fewer than four keys cannot follow, so they blend linearly.
			return Animation::interpolate_variant(from, to, in_sampler.weight);
		default:
			if (is_blendable_array(from)) {
				return smooth_arrays(in_keys, in_sampler, in_snap_array_element);
			}
			return nearest_key(from, to, in_sampler.weight);
	}
}

template <int N, class Sampler>
Variant smooth_keys(const Keys<N> &in_keys, const Sampler &in_sampler, bool in_snap_array_element) {
	return blend_matching_types(in_keys, Sampler::FROM_INDEX, [&](const Keys<N> &in_matched) { return smooth_core(in_matched, in_sampler, in_snap_array_element); });
}

char32_t as_code_point(float in_value) {
	const char32_t code = (char32_t)Math::round(in_value);
	const bool is_surrogate = (code & 0xfffff800) == 0xd800;
	return code == 0 || is_surrogate || code > 0x10ffff ? U' ' : code;
}

template <class Int, class FloatArray>
Vector<Int> round_each(const FloatArray &in_values) {
	Vector<Int> rounded;
	rounded.resize(in_values.size());
	for (int i = 0; i < in_values.size(); i++) {
		rounded.write[i] = (Int)Math::round(in_values[i]);
	}
	return rounded;
}

} // namespace animation_blending

// Angles are wrapped into one turn and moved to the same side of the rest
// angle, so the blend never crosses the opposite of the rest direction.
double Animation::interpolate_via_rest(double in_from, double in_to, double in_weight, double in_rest) {
	const double rest = Math::fposmod(in_rest, Math::TAU);
	const auto unwrap_near_rest = [rest](double in_angle) {
		const double angle = Math::fposmod(in_angle, Math::TAU);
		if (rest < Math::PI) {
			return angle > rest + Math::PI ? angle - Math::TAU : angle;
		}
		return angle < rest - Math::PI ? angle + Math::TAU : angle;
	};
	const double from = unwrap_near_rest(in_from);
	const double to = unwrap_near_rest(in_to);
	return Math::fposmod(from + (to - rest) * in_weight, Math::TAU);
}

Quaternion Animation::interpolate_via_rest(const Quaternion &in_from, const Quaternion &in_to, real_t in_weight, const Quaternion &in_rest) {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!in_from.is_normalized() || !in_to.is_normalized() || !in_rest.is_normalized(), Quaternion(), "The start, end and rest quaternions must be normalized.");
#endif
	return (in_from * Quaternion().slerp(in_rest.inverse() * in_to, in_weight)).normalized();
}

bool Animation::is_variant_interpolatable(const Variant in_value) {
	const Variant::Type type = in_value.get_type();
	const bool is_plain_value = type >= Variant::BOOL && type <= Variant::STRING_NAME;
	// A byte array is unsigned, so it is left out because blending works on floats.
	return is_plain_value || type == Variant::ARRAY || type >= Variant::PACKED_INT32_ARRAY;
}

bool Animation::needs_type_cast(const Variant &in_from, const Variant &in_to) {
	const Variant::Type from_type = in_from.get_type();
	const Variant::Type to_type = in_to.get_type();
	return (from_type == Variant::FLOAT && to_type == Variant::INT) || (from_type == Variant::INT && to_type == Variant::FLOAT);
}

bool Animation::validate_type_match(const Variant &in_from, Variant &out_to) {
	if (in_from.get_type() == out_to.get_type()) {
		return true;
	}
	if (!needs_type_cast(in_from, out_to)) {
		RETURN_VALUE_AFTER_ERROR_MSG(false, "Type mismatch between initial and final value: " + Variant::get_type_name(in_from.get_type()) + " and " + Variant::get_type_name(out_to.get_type()));
	}
	// A float track accepts an int end value and the other way round.
	if (in_from.get_type() == Variant::FLOAT) {
		out_to = double(out_to);
	} else {
		out_to = int(out_to);
	}
	return true;
}

Variant Animation::cast_to_blendwise(const Variant in_value) {
	switch (in_value.get_type()) {
		case Variant::BOOL:
		case Variant::INT:
			return in_value.operator double();
		case Variant::STRING:
		case Variant::STRING_NAME:
			return string_to_array(in_value);
		case Variant::RECT2I:
			return in_value.operator Rect2();
		case Variant::VECTOR2I:
			return in_value.operator Vector2();
		case Variant::VECTOR3I:
			return in_value.operator Vector3();
		case Variant::VECTOR4I:
			return in_value.operator Vector4();
		case Variant::PACKED_INT32_ARRAY:
			return in_value.operator PackedFloat32Array();
		case Variant::PACKED_INT64_ARRAY:
			return in_value.operator PackedFloat64Array();
		default:
			return in_value;
	}
}

Variant Animation::cast_from_blendwise(const Variant in_value, const Variant::Type in_type_arg) {
	switch (in_type_arg) {
		case Variant::BOOL:
			return in_value.operator real_t() >= 0.5;
		case Variant::INT:
			return (int64_t)Math::round(in_value.operator double());
		case Variant::STRING:
			return array_to_string(in_value);
		case Variant::STRING_NAME:
			return StringName(array_to_string(in_value));
		case Variant::RECT2I:
			return Rect2i(in_value.operator Rect2().round());
		case Variant::VECTOR2I:
			return Vector2i(in_value.operator Vector2().round());
		case Variant::VECTOR3I:
			return Vector3i(in_value.operator Vector3().round());
		case Variant::VECTOR4I:
			return Vector4i(in_value.operator Vector4().round());
		case Variant::PACKED_INT32_ARRAY:
			return animation_blending::round_each<int32_t>(in_value.operator PackedFloat32Array());
		case Variant::PACKED_INT64_ARRAY:
			return animation_blending::round_each<int64_t>(in_value.operator PackedFloat64Array());
		default:
			return in_value;
	}
}

Variant Animation::string_to_array(const Variant in_value) {
	if (!in_value.is_string()) {
		return in_value;
	}
	const String text = in_value.operator String();
	PackedFloat32Array codes;
	codes.resize(text.length());
	for (int i = 0; i < text.length(); i++) {
		codes.write[i] = (float)text[i];
	}
	return codes;
}

Variant Animation::array_to_string(const Variant in_value) {
	if (!in_value.is_array()) {
		return in_value;
	}
	const PackedFloat32Array codes = in_value.operator PackedFloat32Array();
	String text;
	for (int i = 0; i < codes.size(); i++) {
		text += animation_blending::as_code_point(codes[i]);
	}
	return text;
}

Variant Animation::add_variant(const Variant &a, const Variant &b) {
	return animation_blending::blend_matching_types(animation_blending::pair(a, b), 0, animation_blending::add_core);
}

Variant Animation::subtract_variant(const Variant &a, const Variant &b) {
	return animation_blending::blend_matching_types(animation_blending::pair(a, b), 0, animation_blending::subtract_core);
}

Variant Animation::blend_variant(const Variant &a, const Variant &b, float c) {
	return animation_blending::blend_matching_types(animation_blending::pair(a, b), 0, [c](const animation_blending::Keys<2> &in_keys) { return animation_blending::blend_core(in_keys, c); });
}

Variant Animation::interpolate_variant(const Variant &a, const Variant &b, float c, bool in_snap_array_element) {
	return animation_blending::blend_matching_types(animation_blending::pair(a, b), 0, [c, in_snap_array_element](const animation_blending::Keys<2> &in_keys) { return animation_blending::interpolate_core(in_keys, c, in_snap_array_element); });
}

Variant Animation::cubic_interpolate_in_time_variant(const Variant &pre_a, const Variant &a, const Variant &b, const Variant &post_b, float c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, bool in_snap_array_element) {
	const animation_blending::Keys<4> keys{ { &pre_a, &a, &b, &post_b } };
	return animation_blending::smooth_keys(keys, animation_blending::CubicSampler{ c, in_pre_a_t, in_b_t, in_post_b_t }, in_snap_array_element);
}

Variant Animation::makima_interpolate_in_time_variant(const Variant &pre_pre_a, const Variant &pre_a, const Variant &a, const Variant &b, const Variant &post_b, const Variant &post_post_b, float c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t, bool in_snap_array_element) {
	const animation_blending::Keys<6> keys{ { &pre_pre_a, &pre_a, &a, &b, &post_b, &post_post_b } };
	return animation_blending::smooth_keys(keys, animation_blending::MakimaSampler{ c, in_pre_pre_a_t, in_pre_a_t, in_b_t, in_post_b_t, in_post_post_b_t }, in_snap_array_element);
}
