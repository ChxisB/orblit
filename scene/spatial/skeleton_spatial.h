/**************************************************************************/
/*  skeleton_spatial.h                                                    */

#pragma once

#include "core/containers/a_hash_map.h"
#include "scene/resources/spatial/skin.h"
#include "scene/spatial/entity_spatial.h"

typedef int BoneId;

class Skeleton3D;
class SkeletonModifier3D;

class SkinReference : public RefCounted {
	ORBLIT_CLASS(SkinReference, RefCounted)
	friend class Skeleton3D;

	Skeleton3D *skeleton_node = nullptr;
	RID skeleton;
	Ref<Skin> skin;
	uint64_t skeleton_version = 0; // The bone list the binds were resolved against.
	LocalVector<uint32_t> skin_bone_indices; // One bone for each bind.

protected:
	static void register_members();

public:
	// Public for use as signal callback.
	void _skin_changed();

	RID get_skeleton() const;
	Ref<Skin> get_skin() const;
	~SkinReference();
};

class Skeleton3D : public Entity3D {
	ORBLIT_CLASS(Skeleton3D, Entity3D);

public:
	enum ModifierCallbackModeProcess {
		MODIFIER_CALLBACK_MODE_PROCESS_PHYSICS,
		MODIFIER_CALLBACK_MODE_PROCESS_IDLE,
		MODIFIER_CALLBACK_MODE_PROCESS_MANUAL,
	};

	enum {
		NOTIFICATION_UPDATE_SKELETON = 50
	};

private:
	friend class SkinReference;

	enum UpdateFlag {
		UPDATE_FLAG_NONE = 1,
		UPDATE_FLAG_MODIFIER = 2,
		UPDATE_FLAG_POSE = 4,
	};

	struct Bone {
		String name;

		int parent = -1;
		Vector<int> child_bones;

		Transform3D rest;
		Transform3D global_rest;

		bool enabled = true;
		bool pose_cache_dirty = true;
		Transform3D pose_cache;
		Vector3 pose_position;
		Quaternion pose_rotation;
		Vector3 pose_scale = Vector3(1, 1, 1);
		Transform3D global_pose;
		Vector3 skin_scale = Vector3(1, 1, 1);
		bool is_skin_scaled = false;
		int nested_set_offset = 0; // Place in a depth first walk of the hierarchy.
		int nested_set_span = 0; // Bones in the subtree, this one included.

		bool modifier_applied = false;
		Transform3D modifier_pose_cache; // The pose from before a modifier changed it.

		HashMap<StringName, Variant> metadata;

		void update_pose_cache() {
			if (pose_cache_dirty) {
				pose_cache.basis.set_quaternion_scale(pose_rotation, pose_scale);
				pose_cache.origin = pose_position;
				pose_cache_dirty = false;
			}
		}

		// Only the first change of a modifier run has the old pose to keep.
		void make_bone_modified() {
			if (modifier_applied) {
				return;
			}
			update_pose_cache();
			modifier_pose_cache = pose_cache;
			modifier_applied = true;
		}
	};

	// Modifier results last until the skins are written. This undoes them.
	struct BonePoseBackup {
		Vector3 pose_position;
		Quaternion pose_rotation;
		Vector3 pose_scale;

		void save(const Bone &in_bone) {
			pose_position = in_bone.pose_position;
			pose_rotation = in_bone.pose_rotation;
			pose_scale = in_bone.pose_scale;
		}

		void restore(Bone &out_bone) const {
			out_bone.pose_position = pose_position;
			out_bone.pose_rotation = pose_rotation;
			out_bone.pose_scale = pose_scale;
			out_bone.pose_cache_dirty = true;
		}
	};

	mutable LocalVector<Bone> bones;
	AHashMap<String, int> name_to_bone_index;
	mutable StringName concatenated_bone_names;
	uint64_t version = 1; // Counts bone list changes. Skins compare it.

	// Rebuilt from the parents while process_order_dirty is set.
	mutable bool process_order_dirty = false;
	mutable Vector<int> parentless_bones;
	mutable LocalVector<int> nested_set_offset_to_bone_index;
	mutable LocalVector<bool> bone_global_pose_dirty; // Indexed by Bone::nested_set_offset.

	mutable bool dirty = false;
	mutable bool rest_dirty = false;
	uint8_t update_flags = UPDATE_FLAG_NONE;
	bool updating = false;
	double update_delta = 0.0;

	bool show_rest_only = false;
	float motion_scale = 1.0;

	ModifierCallbackModeProcess modifier_callback_mode_process = MODIFIER_CALLBACK_MODE_PROCESS_IDLE;
	LocalVector<ObjectID> modifiers;
	bool modifiers_dirty = false;
	bool modifier_updating = false; // A modifier with partial influence is running.
#ifdef TOOLS_ENABLED
	bool saving = false;
#endif // TOOLS_ENABLED

	HashSet<SkinReference *> skin_bindings;

	void _make_dirty();
	void _update_deferred(UpdateFlag in_update_flag);
	void _update_skeleton();
	void _update_skins();
	int _find_bound_bone(const Skin &in_skin, int in_bind) const;

	void _process_changed();
	void _make_modifiers_dirty();
	void _child_changed(const Entity *in_child);
	void _find_modifiers();
	void _process_modifiers();
	void _process_modifier(SkeletonModifier3D &io_modifier);
	void _blend_modified_bones(real_t in_influence);

	void _update_process_order() const;
	void _drop_missing_parents() const;
	void _cut_parent_loops() const;
	void _link_children() const;
	void _number_bones() const;
	void _number_subtree(int in_bone, int &io_offset) const;

	void _update_all_bone_transforms() const;
	void _update_global_transforms() const;
	void _update_bone_global_pose(int in_bone) const;
	const Transform3D &_get_local_pose(Bone &io_bone) const;
	void _make_bone_global_poses_dirty() const;
	void _make_bone_global_pose_subtree_dirty(int in_bone) const;

	template <typename Change>
	void _change_pose(int in_bone, Change &&in_change);
	int _find_skin_scale_bone(const String &in_path) const;
	void _list_bone_properties(int in_bone, List<PropertyInfo> *out_list) const;

protected:
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;
	void _notification(int in_what);
	TypedArray<StringName> _get_bone_meta_list_bind(int in_bone) const;
	static void register_members();

	virtual void add_child_notify(Entity *in_child) override;
	virtual void move_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

public:
	// Skeleton creation API
	uint64_t get_version() const;
	int add_bone(const String &in_name_arg);
	int find_bone(const String &in_name_arg) const;
	String get_bone_name(int in_bone) const;
	void set_bone_name(int in_bone, const String &in_name_arg);
	StringName get_concatenated_bone_names() const;

	bool is_bone_parent_of(int in_bone, int in_parent_bone_id) const;

	void set_bone_parent(int in_bone, int in_parent);
	int get_bone_parent(int in_bone) const;

	void unparent_bone_and_rest(int in_bone);

	Vector<int> get_bone_children(int in_bone) const;
	Vector<int> get_parentless_bones() const;

	int get_bone_count() const;

	void set_bone_rest(int in_bone, const Transform3D &in_rest);
	Transform3D get_bone_rest(int in_bone) const;
	Transform3D get_bone_global_rest(int in_bone) const;

	void set_bone_enabled(int in_bone, bool in_enabled);
	bool is_bone_enabled(int in_bone) const;

	void set_show_rest_only(bool in_enabled);
	bool is_show_rest_only() const;
	void clear_bones();

	void set_motion_scale(float in_motion_scale);
	float get_motion_scale() const;

	// bone metadata
	Variant get_bone_meta(int in_bone, const StringName &in_key) const;
	void get_bone_meta_list(int in_bone, List<StringName> *in_list_arg) const;
	bool has_bone_meta(int in_bone, const StringName &in_key) const;
	void set_bone_meta(int in_bone, const StringName &in_key, const Variant &in_value);

	// Posing API
	Transform3D get_bone_pose(int in_bone) const;
	Vector3 get_bone_pose_position(int in_bone) const;
	Quaternion get_bone_pose_rotation(int in_bone) const;
	Vector3 get_bone_pose_scale(int in_bone) const;
	void set_bone_pose(int in_bone, const Transform3D &in_pose);
	void set_bone_pose_position(int in_bone, const Vector3 &in_position);
	void set_bone_pose_rotation(int in_bone, const Quaternion &in_rotation);
	void set_bone_pose_scale(int in_bone, const Vector3 &in_scale);

	void set_bone_skin_scale(int in_bone, const Vector3 &in_skin_scale);
	Vector3 get_bone_skin_scale(int in_bone) const;

	Transform3D get_bone_global_pose(int in_bone) const;
	void set_bone_global_pose(int in_bone, const Transform3D &in_pose);

	void reset_bone_pose(int in_bone, bool in_reset_bone_skin_scale = false);
	void reset_bone_poses(bool in_reset_bone_skin_scale = false);

	void localize_rests(); // Used for loaders and tools.

	Ref<Skin> create_skin_from_rest_transforms();

	Ref<SkinReference> register_skin(const Ref<Skin> &in_skin);

	void force_update_all_dirty_bones();
	void force_update_all_bone_transforms();
	void force_update_bone_children_transforms(int in_bone);
	void force_update_deferred();

	void set_modifier_callback_mode_process(ModifierCallbackModeProcess in_mode);
	ModifierCallbackModeProcess get_modifier_callback_mode_process() const;

	void advance(double in_delta_arg);

	~Skeleton3D();
};

DECLARE_VARIANT_ENUM(Skeleton3D::ModifierCallbackModeProcess);
