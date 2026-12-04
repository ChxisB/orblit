/**************************************************************************/
/*  animation_blend_space_planar.h                                            */

#pragma once

#include "scene/animation/animation_tree.h"

class AnimationNodeBlendSpace2D : public AnimationRootNode {
	ORBLIT_CLASS(AnimationNodeBlendSpace2D, AnimationRootNode);

	const String ERR_NO_TRIANGLE = "No triangles exist, so blending cannot take place.";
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
		Vector2 position;

		void reset() {
			name = StringName();
			node = Ref<AnimationRootNode>();
			position = Vector2();
		}
	};

	BlendPoint blend_points[MAX_BLEND_POINTS];
	int blend_points_used = 0;

	struct BlendTriangle {
		int points[3] = {};
	};

	Vector<BlendTriangle> triangles;

	StringName blend_position = "blend_position";
	StringName closest = "closest";
	Vector2 max_space = Vector2(1, 1);
	Vector2 min_space = Vector2(-1, -1);
	Vector2 snap = Vector2(0.1, 0.1);
	String x_label = "x";
	String y_label = "y";
	BlendMode blend_mode = BLEND_MODE_INTERPOLATED;

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	void _set_triangles(const Vector<int> &in_triangles);
	Vector<int> _get_triangles() const;

	void _blend_triangle(const Vector2 &in_pos_arg, const LocalVector<Vector2> &in_points_arg, LocalVector<float> &out_weights);

	bool auto_triangles = true;
	bool triangles_dirty = false;

	void _update_triangles();
	void _queue_auto_triangles();

	SyncMode sync_mode = SYNC_MODE_NONE;
	double cyclic_length = 0.0;
	double inverted_cycle_length = 0.0; // Cached 1/cyclic_length.
	LocalVector<double> cached_lengths;
	bool lengths_dirty = true;

	void _validate_property(PropertyInfo &in_property) const;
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

	void add_blend_point(const Ref<AnimationRootNode> &in_node_arg, const Vector2 &in_position, int in_at_index = -1, const StringName &in_name_arg = StringName());
	void set_blend_point_position(int in_point, const Vector2 &in_position);
	void set_blend_point_node(int in_point, const Ref<AnimationRootNode> &in_node_arg);
	void set_blend_point_name(int in_point, const StringName &in_name_arg);
	const StringName &get_blend_point_name(int in_point) const;
	int find_blend_point_by_name(const StringName &in_name_arg) const;
	Vector2 get_blend_point_position(int in_point) const;
	Ref<AnimationRootNode> get_blend_point_node(int in_point) const;
	void remove_blend_point(int in_point);
	int get_blend_point_count() const;

	void reorder_blend_point(int in_from_index, int in_to_index);

	bool has_triangle(int in_x_arg, int in_y_arg, int in_z) const;
	void add_triangle(int in_x_arg, int in_y_arg, int in_z, int in_at_index = -1);
	int get_triangle_point(int in_triangle, int in_point);
	void remove_triangle(int in_triangle);
	int get_triangle_count() const;

	void set_min_space(const Vector2 &in_min);
	Vector2 get_min_space() const;

	void set_max_space(const Vector2 &in_max);
	Vector2 get_max_space() const;

	void set_snap(const Vector2 &in_snap);
	Vector2 get_snap() const;

	void set_x_label(const String &in_label);
	String get_x_label() const;

	void set_y_label(const String &in_label);
	String get_y_label() const;

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;
	virtual String get_caption() const override;

	Vector2 get_closest_point(const Vector2 &in_point);

	void set_auto_triangles(bool in_enable);
	bool get_auto_triangles() const;

	void set_blend_mode(BlendMode in_blend_mode);
	BlendMode get_blend_mode() const;

	void set_cyclic_length(double in_length_arg);
	double get_cyclic_length() const;

	void set_sync_mode(SyncMode in_sync_mode);
	SyncMode get_sync_mode() const;

	virtual Ref<AnimationNode> get_child_by_name(const StringName &in_name_arg) const override;
};

DECLARE_VARIANT_ENUM(AnimationNodeBlendSpace2D::BlendMode)
DECLARE_VARIANT_ENUM(AnimationNodeBlendSpace2D::SyncMode)
