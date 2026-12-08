/**************************************************************************/
/*  remote_interpolator.cpp                                               */

#include "remote_interpolator.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

RemoteInterpolator::RemoteInterpolator() = default;
RemoteInterpolator::~RemoteInterpolator() = default;

void RemoteInterpolator::set_delay(double p_seconds) {
	ERR_FAIL_COND_MSG(!(p_seconds >= 0.0 && p_seconds <= MAX_DELAY), "The delay must be from 0 to 5 seconds.");
	delay = p_seconds;
}

void RemoteInterpolator::set_snap_distance(double p_distance) {
	ERR_FAIL_COND_MSG(!(p_distance > 0.0 && Math::is_finite(p_distance)), "The snap distance must be above 0.");
	snap_distance = p_distance;
}

void RemoteInterpolator::push(const Vector3 &p_position, double p_time) {
	ERR_FAIL_COND_MSG(!p_position.is_finite() || !Math::is_finite(p_time), "A position and its time must be finite.");
	if (count > 0) {
		const Sample &newest = at(count - 1);
		if (p_time <= newest.time) {
			return;
		}
		if (double(newest.position.distance_to(p_position)) > snap_distance) {
			clear();
		}
	}
	if (count == CAPACITY) {
		first = (first + 1) % CAPACITY;
		count--;
	}
	Sample &slot = samples[(first + count) % CAPACITY];
	slot.time = p_time;
	slot.position = p_position;
	count++;
}

void RemoteInterpolator::clear() {
	first = 0;
	count = 0;
}

Vector3 RemoteInterpolator::sample(double p_now) const {
	if (count == 0) {
		return Vector3();
	}
	const Sample &newest = at(count - 1);
	ERR_FAIL_COND_V_MSG(!Math::is_finite(p_now), newest.position, "The time must be finite.");
	const double drawn = p_now - delay;
	if (drawn >= newest.time) {
		return newest.position;
	}
	if (drawn <= at(0).time) {
		return at(0).position;
	}
	// The drawn time is inside the ring, and times grow, so a later sample is found.
	int right = 1;
	while (at(right).time < drawn) {
		right++;
	}
	const Sample &before = at(right - 1);
	const Sample &after = at(right);
	return before.position.lerp(after.position, real_t((drawn - before.time) / (after.time - before.time)));
}

void RemoteInterpolator::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_delay", "seconds"), &RemoteInterpolator::set_delay);
	ClassRegistry::bind_method(D_METHOD("get_delay"), &RemoteInterpolator::get_delay);
	ClassRegistry::bind_method(D_METHOD("set_snap_distance", "distance"), &RemoteInterpolator::set_snap_distance);
	ClassRegistry::bind_method(D_METHOD("get_snap_distance"), &RemoteInterpolator::get_snap_distance);
	ClassRegistry::bind_method(D_METHOD("push", "position", "time"), &RemoteInterpolator::push);
	ClassRegistry::bind_method(D_METHOD("clear"), &RemoteInterpolator::clear);
	ClassRegistry::bind_method(D_METHOD("is_empty"), &RemoteInterpolator::is_empty);
	ClassRegistry::bind_method(D_METHOD("get_sample_count"), &RemoteInterpolator::get_sample_count);
	ClassRegistry::bind_method(D_METHOD("sample", "now"), &RemoteInterpolator::sample);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "delay", PROPERTY_HINT_RANGE, "0,5,0.001,suffix:s"), "set_delay", "get_delay");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snap_distance", PROPERTY_HINT_RANGE, "0.001,1000,0.001,or_greater"), "set_snap_distance", "get_snap_distance");
}
