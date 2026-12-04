/**************************************************************************/
/*  skin.h                                                                */

#pragma once

#include "core/io/resource.h"

class Skin : public Resource {
	ORBLIT_CLASS(Skin, Resource)

	struct Bind {
		int bone = -1;
		StringName name;
		Transform3D pose;
	};

	Vector<Bind> binds;

	Bind *binds_ptr = nullptr;
	int bind_count = 0;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	virtual void reset_state() override;
	static void register_members();

public:
	void set_bind_count(int in_size_arg);
	inline int get_bind_count() const { return bind_count; }

	void add_bind(int in_bone, const Transform3D &in_pose);
	void add_named_bind(const String &in_name_arg, const Transform3D &in_pose);

	void set_bind_bone(int in_index, int in_bone);
	void set_bind_pose(int in_index, const Transform3D &in_pose);
	void set_bind_name(int in_index, const StringName &in_name_arg);

	inline int get_bind_bone(int in_index) const {
		RETURN_VALUE_IF_BAD_INDEX(in_index, bind_count, -1);
		return binds_ptr[in_index].bone;
	}

	inline StringName get_bind_name(int in_index) const {
		RETURN_VALUE_IF_BAD_INDEX(in_index, bind_count, StringName());
		return binds_ptr[in_index].name;
	}

	inline Transform3D get_bind_pose(int in_index) const {
		RETURN_VALUE_IF_BAD_INDEX(in_index, bind_count, Transform3D());
		return binds_ptr[in_index].pose;
	}

	void clear_binds();

	Skin();
};
