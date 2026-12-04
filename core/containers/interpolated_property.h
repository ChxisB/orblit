/**************************************************************************/
/*  interpolated_property.h                                               */

#pragma once

struct Vector2;

namespace InterpolatedPropertyFuncs {
float lerp(float in_a_arg, float in_b_arg, float in_fraction);
double lerp(double in_a_arg, double in_b_arg, float in_fraction);
Vector2 lerp(const Vector2 &in_a_arg, const Vector2 &in_b_arg, float in_fraction);
} //namespace InterpolatedPropertyFuncs

// This class is intended to reduce the boiler plate involved to
// support custom properties to be physics interpolated.

template <class T>
class InterpolatedProperty {
	// Only needs interpolating / updating the servers when
	// curr and prev are different.
	bool _needs_interpolating = false;

	// Each time we hit a physics tick, curr = prev,
	// BUT the server may be out of date, and needs an update
	// on the next frame, OR taking the node off the property update list.
	bool _server_stale = false;

	T _interpolated;
	T curr;
	T prev;

public:
	// FTI depends on the constant flow between current values
	// (on the current tick) and stored previous values (on the previous tick).
	// These should be updated both on each tick, and also on resets.
	void pump() {
		prev = curr;
		_needs_interpolating = false;
		_server_stale = true;
	}
	void reset() { pump(); }

	void set_interpolated_value(const T &in_val) {
		_interpolated = in_val;
	}
	const T &interpolated() const { return _interpolated; }

	// Returns true if an update to the server is needed.
	bool interpolate(float in_interpolation_fraction) {
		if (_needs_interpolating) {
			_interpolated = InterpolatedPropertyFuncs::lerp(prev, curr, in_interpolation_fraction);
			return true;
		}
		if (_server_stale) {
			_interpolated = curr;
			_server_stale = false;
			return true;
		}
		return false;
	}

	operator T() const {
		return curr;
	}

	bool operator==(const T &in_o) const {
		return in_o == curr;
	}

	bool operator!=(const T &in_o) const {
		return in_o != curr;
	}

	InterpolatedProperty &operator=(T in_val) {
		curr = in_val;
		_interpolated = in_val;
		_needs_interpolating = true;
		return *this;
	}
	InterpolatedProperty(T in_val) {
		curr = in_val;
		_interpolated = in_val;
		pump();
	}
	InterpolatedProperty() {
		// Ensure either the constructor is run,
		// or the memory is zeroed if using a fundamental type.
		_interpolated = T{};
		curr = T{};
		prev = T{};
	}
};
