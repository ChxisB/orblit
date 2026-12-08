/**************************************************************************/
/*  remote_interpolator.h                                                 */

#pragma once

#include "core/math/vector3.h"
#include "core/object/ref_counted.h"

// Draws a remote entity a little in the past. The owner pushes each position it
// hears with the time it heard it, and asks for the position `delay` seconds
// before now. That moment lies between two heard positions, so the entity
// glides instead of jumping at every update. The interpolator reads no clock,
// so the owner picks the time base. Every time must come from the same one.
class RemoteInterpolator : public RefCounted {
	ORBLIT_CLASS(RemoteInterpolator, RefCounted);

public:
	static constexpr int CAPACITY = 32;
	static constexpr double MAX_DELAY = 5.0;

private:
	struct Sample {
		double time = 0.0;
		Vector3 position;
	};

	// A ring. The oldest sample is at `first`, and times only grow along it.
	Sample samples[CAPACITY];
	int first = 0;
	int count = 0;
	double delay = 0.1;
	double snap_distance = 10.0;

	const Sample &at(int in_index) const { return samples[(first + in_index) % CAPACITY]; }

protected:
	static void register_members();

public:
	void set_delay(double in_seconds);
	double get_delay() const { return delay; }
	void set_snap_distance(double in_distance);
	double get_snap_distance() const { return snap_distance; }

	// Adds a heard position. A time that is not after the newest one is dropped,
	// so a late or repeated packet changes nothing. A jump of more than the snap
	// distance forgets the older positions, so a teleport does not slide.
	void push(const Vector3 &in_position, double in_time);
	void clear();

	bool is_empty() const { return count == 0; }
	int get_sample_count() const { return count; }
	// The position `delay` seconds before `in_now`. It holds the oldest position
	// before the first one was heard and the newest after the last one. It is
	// zero while empty.
	Vector3 sample(double in_now) const;

	RemoteInterpolator();
	~RemoteInterpolator();
};
