/**************************************************************************/
/*  missing_node.h                                                        */

#pragma once

#include "scene/stage/entity.h"

class MissingNode : public Entity {
	ORBLIT_CLASS(MissingNode, Entity)
	HashMap<StringName, Variant> properties;

	String original_class;
	String original_scene;
	bool recording_properties = false;
	bool recording_signals = false;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

#ifdef DEBUG_ENABLED
	virtual Error connect(const StringName &in_signal, const Callable &in_callable, uint32_t in_flags_arg = 0) override;
#endif

	static void register_members();

public:
	void set_original_class(const String &in_class);
	String get_original_class() const;

	void set_original_scene(const String &in_scene_arg);
	String get_original_scene() const;

	void set_recording_properties(bool in_enable);
	bool is_recording_properties() const;

	void set_recording_signals(bool in_enable);
	bool is_recording_signals() const;

	virtual PackedStringArray get_configuration_warnings() const override;

	MissingNode();
};
