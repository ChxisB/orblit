/**************************************************************************/
/*  animation_library.h                                                   */

#pragma once

#include "core/containers/rb_map.h"
#include "core/variant/typed_array.h"
#include "scene/resources/animation.h"

class AnimationLibrary : public Resource {
	ORBLIT_CLASS(AnimationLibrary, Resource)

	void _set_data(const Dictionary &in_data_arg);
	Dictionary _get_data() const;

	TypedArray<StringName> _get_animation_list() const;

	void _animation_changed(const StringName &in_name_arg);

	friend class AnimationMixer; // For faster access.
	RBMap<StringName, Ref<Animation>, StringName::AlphCompare> animations;

protected:
	static void register_members();

public:
	static bool is_valid_animation_name(const String &in_name_arg);
	static bool is_valid_library_name(const String &in_name_arg);
	static String validate_library_name(const String &in_name_arg);

	Error add_animation(const StringName &in_name_arg, const Ref<Animation> &in_animation);
	void remove_animation(const StringName &in_name_arg);
	void rename_animation(const StringName &in_name_arg, const StringName &in_new_name);
	bool has_animation(const StringName &in_name_arg) const;
	Ref<Animation> get_animation(const StringName &in_name_arg) const;
	void get_animation_list(LocalVector<StringName> *in_animations) const;
	int get_animation_list_size() const;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	AnimationLibrary();
};
