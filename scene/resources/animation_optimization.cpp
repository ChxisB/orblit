/**************************************************************************/
/*  animation_optimization.cpp                                            */

#include "scene/resources/animation.h"

#include <type_traits>

// Animation::optimize drops keys that the interpolation between their
// neighbors already reproduces. Only tracks that interpolate in straight lines
// qualify, because a curve cannot be rebuilt from its ends. A nearest track
// holds each value until the next key, so it keeps every key that changes the
// value.

struct AnimationOptimizer {
	template <typename V>
	using KeyOf = Animation::TKey<V>;

	// How far a dropped key may stray from the original track.
	struct Tolerance {
		// Largest relative difference between the speeds on both sides of a key.
		real_t velocity;
		// Largest direction change between both sides of a key. The cosine test uses twice this value.
		real_t angular;
		// Differences below this count as no difference.
		real_t precision;
		// A nearest track has no slope to compare.
		bool nearest;
		// Float values are angles in radians, so 359 degrees sits next to 0.
		bool unwrap_angles;
	};

	static real_t value_gap(float in_a, float in_b) {
		return std::abs(in_a - in_b);
	}

	template <typename V>
	static real_t value_gap(const V &in_a, const V &in_b) {
		return (in_a - in_b).length();
	}

	// A key on a neighbor's time is a duplicate. A key within the precision of both neighbors adds
	// nothing.
	template <typename K>
	static bool is_duplicate_or_still(const K &in_a, const K &in_b, const K &in_c, const Tolerance &in_tolerance) {
		if (Math::is_equal_approx(in_a.time, in_b.time) || Math::is_equal_approx(in_b.time, in_c.time)) {
			return true;
		}
		return value_gap(in_a.value, in_b.value) < in_tolerance.precision && value_gap(in_b.value, in_c.value) < in_tolerance.precision;
	}

	// True when the slower speed is within the allowed error of the faster one.
	static bool speeds_match(double in_a, double in_b, real_t in_velocity_error) {
		const double ratio = in_a < in_b ? in_a / in_b : in_b / in_a;
		return ratio >= 1.0 - in_velocity_error;
	}

	// The middle key is redundant when the speed before and after it is the same.
	template <typename K>
	static bool scalar_key_is_redundant(const K &in_a, const K &in_b, const K &in_c, const Tolerance &in_tolerance) {
		if (is_duplicate_or_still(in_a, in_b, in_c, in_tolerance)) {
			return true;
		}
		if (in_tolerance.nearest) {
			return false;
		}
		const double before = (in_b.value - in_a.value) / (in_b.time - in_a.time);
		const double after = (in_c.value - in_b.value) / (in_c.time - in_b.time);
		// Test equality and zero before the ratio, so a zero speed never becomes a divisor.
		if (std::abs(before - after) < in_tolerance.precision) {
			return true;
		}
		if (std::abs(before) < in_tolerance.precision || std::abs(after) < in_tolerance.precision) {
			return false;
		}
		// A change of direction is a corner and must stay.
		return !std::signbit(before * after) && speeds_match(std::abs(before), std::abs(after), in_tolerance.velocity);
	}

	template <typename K>
	static bool vector_key_is_redundant(const K &in_a, const K &in_b, const K &in_c, const Tolerance &in_tolerance) {
		if (is_duplicate_or_still(in_a, in_b, in_c, in_tolerance)) {
			return true;
		}
		if (in_tolerance.nearest) {
			return false;
		}
		const auto velocity_before = (in_b.value - in_a.value) / (in_b.time - in_a.time);
		const auto velocity_after = (in_c.value - in_b.value) / (in_c.time - in_b.time);
		const double speed_before = velocity_before.length();
		const double speed_after = velocity_after.length();
		// The vectors are compared, so a turn at the same speed keeps its key.
		if (value_gap(velocity_before, velocity_after) < in_tolerance.precision) {
			return true;
		}
		if (std::abs(speed_before) < in_tolerance.precision || std::abs(speed_after) < in_tolerance.precision) {
			return false;
		}
		const bool same_direction = velocity_before.normalized().dot(velocity_after.normalized()) >= 1.0 - in_tolerance.angular * 2.0;
		return same_direction && speeds_match(std::abs(speed_before), std::abs(speed_after), in_tolerance.velocity);
	}

	template <typename K>
	static bool rotation_key_is_redundant(const K &in_a, const K &in_b, const K &in_c, const Tolerance &in_tolerance) {
		if (is_duplicate_or_still(in_a, in_b, in_c, in_tolerance)) {
			return true;
		}
		if (in_tolerance.nearest) {
			return false;
		}
		const Quaternion axis_before = in_a.value * in_b.value * in_a.value.inverse();
		const Quaternion axis_after = in_b.value * in_c.value * in_b.value.inverse();
		const bool same_axis = axis_before.get_axis().dot(axis_after.get_axis()) >= 1.0 - in_tolerance.angular * 2.0;
		if (!same_axis) {
			return false;
		}
		// The arc cosine of the dot product is half the rotation angle.
		const double half_turn_before = Math::acos(in_a.value.dot(in_b.value));
		const double half_turn_after = Math::acos(in_b.value.dot(in_c.value));
		if (half_turn_before + half_turn_after >= Math::PI / 2) {
			return false; // Together the turns reach 180 degrees, so the path is not straight.
		}
		const double speed_before = half_turn_before / (in_b.time - in_a.time);
		const double speed_after = half_turn_after / (in_c.time - in_b.time);
		if (std::abs(speed_before - speed_after) < in_tolerance.precision) {
			return true;
		}
		if (std::abs(speed_before) < in_tolerance.precision || std::abs(speed_after) < in_tolerance.precision) {
			return false;
		}
		return speeds_match(speed_before, speed_after, in_tolerance.velocity);
	}

	// The signed distance of the turn from one angle to another, less than a full turn.
	static float turn_between(float in_from, float in_to) {
		return std::fmod(in_to - in_from, Math::TAU);
	}

	// The angle that reaches the same place as the turn but goes the short way round.
	static float shortest_way_round(float in_from, float in_turn) {
		return in_from + std::fmod(2.0 * in_turn, Math::TAU) - in_turn;
	}

	static bool angle_key_is_redundant(const KeyOf<float> &in_a, KeyOf<float> in_b, KeyOf<float> in_c, const Tolerance &in_tolerance) {
		const float turn_before = turn_between(in_a.value, in_b.value);
		in_b.value = shortest_way_round(in_a.value, turn_before);
		const float turn_after = turn_between(in_b.value, in_c.value);
		in_c.value = shortest_way_round(in_b.value, turn_after);
		if (std::abs(std::abs(turn_before) + std::abs(turn_after)) >= Math::PI) {
			return false; // Together the turns reach 180 degrees, so the path is not straight.
		}
		return scalar_key_is_redundant(in_a, in_b, in_c, in_tolerance);
	}

	// Walks the keys once and keeps every key that is not redundant, so a track of any size costs
	// linear time. A key is compared with the last key kept and the key after it. When the key is
	// dropped, the next key takes its place as the candidate.
	template <typename K, typename Redundant, typename Matching>
	static void drop_redundant_keys(LocalVector<K> &io_keys, Redundant in_is_redundant, Matching in_is_matching) {
		if (io_keys.size() >= 3) {
			uint32_t last_kept = 0;
			uint32_t candidate = 1;
			for (uint32_t next = 2; next < io_keys.size(); next++) {
				if (!in_is_redundant(io_keys[last_kept], io_keys[candidate], io_keys[next])) {
					io_keys[++last_kept] = io_keys[candidate];
				}
				candidate = next;
			}
			io_keys[++last_kept] = io_keys[candidate];
			io_keys.resize(last_kept + 1);
		}
		// Two keys with the same value are one key.
		if (io_keys.size() == 2 && in_is_matching(io_keys[0], io_keys[1])) {
			io_keys.remove_at(1);
		}
	}

	template <typename K, typename Redundant>
	static void reduce_keys(LocalVector<K> &io_keys, const Tolerance &in_tolerance, Redundant in_is_redundant) {
		drop_redundant_keys(
				io_keys,
				[&](const K &in_a, const K &in_b, const K &in_c) { return in_is_redundant(in_a, in_b, in_c, in_tolerance); },
				[&](const K &in_a, const K &in_b) { return value_gap(in_a.value, in_b.value) < in_tolerance.precision; });
	}

	// Value tracks store Variants. The keys are read as the type of the first key.
	template <typename V>
	static KeyOf<V> retype(const KeyOf<Variant> &in_key) {
		KeyOf<V> key;
		key.time = in_key.time;
		key.value = in_key.value;
		return key;
	}

	template <typename V>
	static bool value_key_is_redundant(const KeyOf<V> &in_a, const KeyOf<V> &in_b, const KeyOf<V> &in_c, const Tolerance &in_tolerance) {
		if constexpr (std::is_same_v<V, float>) {
			return in_tolerance.unwrap_angles ? angle_key_is_redundant(in_a, in_b, in_c, in_tolerance) : scalar_key_is_redundant(in_a, in_b, in_c, in_tolerance);
		} else if constexpr (std::is_same_v<V, Quaternion>) {
			return rotation_key_is_redundant(in_a, in_b, in_c, in_tolerance);
		} else {
			return vector_key_is_redundant(in_a, in_b, in_c, in_tolerance);
		}
	}

	template <typename V>
	static bool value_keys_match(const KeyOf<Variant> &in_a, const KeyOf<Variant> &in_b, const Tolerance &in_tolerance) {
		const V first = in_a.value;
		V second = in_b.value;
		if constexpr (std::is_same_v<V, float>) {
			if (in_tolerance.unwrap_angles) {
				second = shortest_way_round(first, turn_between(first, second));
			}
		}
		return value_gap(first, second) < in_tolerance.precision;
	}

	template <typename V>
	static void reduce_variant_keys(LocalVector<KeyOf<Variant>> &io_keys, const Tolerance &in_tolerance) {
		drop_redundant_keys(
				io_keys,
				[&](const KeyOf<Variant> &in_a, const KeyOf<Variant> &in_b, const KeyOf<Variant> &in_c) {
					return value_key_is_redundant<V>(retype<V>(in_a), retype<V>(in_b), retype<V>(in_c), in_tolerance);
				},
				[&](const KeyOf<Variant> &in_a, const KeyOf<Variant> &in_b) { return value_keys_match<V>(in_a, in_b, in_tolerance); });
	}

	static void reduce_value_track(Animation::ValueTrack *io_track, const Tolerance &in_tolerance) {
		if (io_track->keys.is_empty()) {
			return;
		}
		switch (io_track->keys[0].value.get_type()) {
			case Variant::FLOAT:
				reduce_variant_keys<float>(io_track->keys, in_tolerance);
				break;
			case Variant::VECTOR2:
				reduce_variant_keys<Vector2>(io_track->keys, in_tolerance);
				break;
			case Variant::VECTOR3:
				reduce_variant_keys<Vector3>(io_track->keys, in_tolerance);
				break;
			case Variant::QUATERNION:
				reduce_variant_keys<Quaternion>(io_track->keys, in_tolerance);
				break;
			default:
				break; // Other value types have no distance to measure.
		}
	}

	static void reduce_track(Animation::Track *io_track, Tolerance in_tolerance) {
		const Animation::InterpolationType mode = io_track->interpolation;
		const bool is_angle_track = io_track->type == Animation::TYPE_VALUE && mode == Animation::INTERPOLATION_LINEAR_ANGLE;
		if (mode != Animation::INTERPOLATION_NEAREST && mode != Animation::INTERPOLATION_LINEAR && !is_angle_track) {
			return;
		}
		in_tolerance.nearest = mode == Animation::INTERPOLATION_NEAREST;
		in_tolerance.unwrap_angles = is_angle_track;

		switch (io_track->type) {
			case Animation::TYPE_POSITION_3D:
				reduce_keys(static_cast<Animation::PositionTrack *>(io_track)->keys, in_tolerance, vector_key_is_redundant<KeyOf<Vector3>>);
				break;
			case Animation::TYPE_SCALE_3D:
				reduce_keys(static_cast<Animation::ScaleTrack *>(io_track)->keys, in_tolerance, vector_key_is_redundant<KeyOf<Vector3>>);
				break;
			case Animation::TYPE_ROTATION_3D:
				reduce_keys(static_cast<Animation::RotationTrack *>(io_track)->keys, in_tolerance, rotation_key_is_redundant<KeyOf<Quaternion>>);
				break;
			case Animation::TYPE_BLEND_SHAPE:
				reduce_keys(static_cast<Animation::BlendShapeTrack *>(io_track)->keys, in_tolerance, scalar_key_is_redundant<KeyOf<float>>);
				break;
			case Animation::TYPE_VALUE:
				reduce_value_track(static_cast<Animation::ValueTrack *>(io_track), in_tolerance);
				break;
			default:
				break; // The other track types have no value that can be compared.
		}
	}
};

void Animation::optimize(real_t in_allowed_velocity_err, real_t in_allowed_angular_err, int in_precision) {
	const real_t precision = Math::pow(0.1, in_precision);
	const AnimationOptimizer::Tolerance tolerance = { in_allowed_velocity_err, in_allowed_angular_err, precision, false, false };
	for (Track *track : tracks) {
		// The keys of a compressed track are packed into pages and cannot be changed one by one.
		if (track->compressed_track < 0) {
			AnimationOptimizer::reduce_track(track, tolerance);
		}
	}
}
