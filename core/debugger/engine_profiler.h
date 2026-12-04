/**************************************************************************/
/*  engine_profiler.h                                                     */

#pragma once

#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"

class EngineProfiler : public RefCounted {
	ORBLIT_CLASS(EngineProfiler, RefCounted);

private:
	String registration;

protected:
	static void register_members();

public:
	virtual void toggle(bool in_enable, const Array &in_opts);
	virtual void add(const Array &in_data_arg);
	virtual void tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time);

	Error bind(const String &in_name_arg);
	Error unbind();
	bool is_bound() const { return registration.length() > 0; }

	ORBLIT_VIRTUAL2(_toggle, bool, Array);
	ORBLIT_VIRTUAL1(_add_frame, Array);
	ORBLIT_VIRTUAL4(_tick, double, double, double, double);

	virtual ~EngineProfiler();
};
