/**************************************************************************/
/*  animation_blend_space_1d.h                                            */

#pragma once

#include "scene/animation/animation_tree.h"

class AnimationNodeBlendSpace1D : public AnimationRootNode {
	ORBLIT_CLASS(AnimationNodeBlendSpace1D, AnimationRootNode);

	const String ERR_NO_BLEND_POINT = "No blend points exist, so blending cannot take place.";
	const String ERR_INVALID_POINT = "Cyclic sync modes require that all blend points in BlendSpace use non-nested Animation nodes with a finite, immutable length.";

public:
	enum BlendMode {
		BLEND_MODE_INTERPOLATED,
		BLEND_MODE_DISCRETE,
		BLEND_MODE_DISCRETE_CARRY,
	};

	enum SyncMode {
		SYNC_MODE_NONE, // Inactive animations are frozen (not advanced).
		SYNC_MODE_INDEPENDENT, // Inactive animations advance with weight=0 (previous "sync" behavior).
		SYNC_MODE_CYCLIC_MUTABLE, // Time-scaled with blend-weight-dependent cycle length (self-normalizing).
		SYNC_MODE_CYCLIC_CONSTANT, // Time-scaled to complete one cycle in cyclic_length seconds.
	};

protected:
	enum {
		MAX_BLEND_POINTS = 64
	};

	struct BlendPoint {
		StringName name;
		Ref<AnimationRootNode> node;
		float position = 0.0;

		void reset() {
			name = StringName();
			node = Ref<AnimationRootNode>();
			position = 0.0;
		}
	};

	BlendPoint blend_points[MAX_BLEND_POINTS];
	int blend_points_used = 0;

	float max_space = 1.0;
	float min_space = -1.0;

	float snap = 0.1;

	String value_label = "value";

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	StringName blend_position = "blend_position";
	StringName closest = "closest";

	BlendMode blend_mode = BLEND_MODE_INTERPOLATED;

	SyncMode sync_mode = SYNC_MODE_NONE;
	double cyclic_length = 0.0;
	double inverted_cycle_length = 0.0; // Cached 1/cyclic_length.
	LocalVector<double> cached_lengths;
	bool lengths_dirty = true;

	static void register_members();

	virtual void _tree_changed() override;
	virtual void _animation_node_renamed(const ObjectID &in_oid_arg, const String &in_old_name, const String &in_new_name) override;
	virtual void _animation_node_removed(const ObjectID &in_oid_arg, const StringName &in_node_arg) override;

	bool is_contain_invalid_point = false;
	void _check_can_sync();

public:
	virtual void validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const override;

	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual void get_child_nodes(LocalVector<ChildNode> *out_child_nodes) override;

	void add_blend_point(const Ref<AnimationRootNode> &in_node_arg, float in_position, int in_at_index = -1, const StringName &in_name_arg = "");
	void set_blend_point_position(int in_point, float in_position);
	void set_blend_point_node(int in_point, const Ref<AnimationRootNode> &in_node_arg);

	float get_blend_point_position(int in_point) const;
	Ref<AnimationRootNode> get_blend_point_node(int in_point) const;
	void set_blend_point_name(int in_point, const StringName &in_name_arg);
	const StringName &get_blend_point_name(int in_point) const;
	int find_blend_point_by_name(const StringName &in_name_arg) const;
	void remove_blend_point(int in_point);
	int get_blend_point_count() const;

	void reorder_blend_point(int in_from_index, int in_to_index);

	void set_min_space(float in_min);
	float get_min_space() const;

	void set_max_space(float in_max);
	float get_max_space() const;

	void set_snap(float in_snap);
	float get_snap() const;

	void set_value_label(const String &in_label);
	String get_value_label() const;

	void set_blend_mode(BlendMode in_blend_mode);
	BlendMode get_blend_mode() const;

	void set_cyclic_length(double in_length_arg);
	double get_cyclic_length() const;

	void set_sync_mode(SyncMode in_sync_mode);
	SyncMode get_sync_mode() const;

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;
	String get_caption() const override;

	Ref<AnimationNode> get_child_by_name(const StringName &in_name_arg) const override;
};

DECLARE_VARIANT_ENUM(AnimationNodeBlendSpace1D::BlendMode)
DECLARE_VARIANT_ENUM(AnimationNodeBlendSpace1D::SyncMode)
