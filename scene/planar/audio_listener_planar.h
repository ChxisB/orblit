/**************************************************************************/
/*  audio_listener_planar.h                                                   */

#pragma once

#include "scene/planar/entity_planar.h"

class AudioListener2D : public Entity2D {
	ORBLIT_CLASS(AudioListener2D, Entity2D);

private:
	bool current = false;

	friend class Viewport;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _notification(int in_what);

	static void register_members();

public:
	void make_current();
	void clear_current();
	bool is_current() const;

	AudioListener2D();
};
