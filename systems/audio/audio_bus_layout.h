/**************************************************************************/
/*  audio_bus_layout.h                                                    */

#pragma once

#include "core/io/resource.h"

class AudioEffect;

class AudioBusLayout : public Resource {
	ORBLIT_CLASS(AudioBusLayout, Resource);

	friend class AudioSystem;

	struct Bus {
		StringName name;
		bool solo = false;
		bool mute = false;
		bool bypass = false;

		struct Effect {
			Ref<AudioEffect> effect;
			bool enabled = false;
		};

		Vector<Effect> effects;

		float volume_db = 0.0f;
		StringName send;

		Bus() {}
	};

	Vector<Bus> buses;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	AudioBusLayout();
};
