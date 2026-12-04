/**************************************************************************/
/*  entity_spatial.h                                                           */

#pragma once

#include "scene/resources/spatial/world_spatial.h"
#include "scene/stage/entity.h"

class Entity3DGizmo : public RefCounted {
	ORBLIT_CLASS(Entity3DGizmo, RefCounted);

public:
	virtual void create() = 0;
	virtual void transform() = 0;
	virtual void clear() = 0;
	virtual void redraw() = 0;
	virtual void free() = 0;

	Entity3DGizmo();
	virtual ~Entity3DGizmo() {}
};

class Entity3D : public Entity {
	ORBLIT_CLASS(Entity3D, Entity);

	friend class StageFTI;
	friend class StageFTITests;

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::NODE_3D;

	// Edit mode for the rotation.
	// THIS MODE ONLY AFFECTS HOW DATA IS EDITED AND SAVED
	// IT DOES _NOT_ AFFECT THE TRANSFORM LOGIC (see comment in TransformDirty).
	enum RotationEditMode {
		ROTATION_EDIT_MODE_EULER,
		ROTATION_EDIT_MODE_QUATERNION,
		ROTATION_EDIT_MODE_BASIS,
	};

private:
	// For the sake of ease of use, Entity3D can operate with Transforms (Basis+Origin), Quaternion/Scale and Euler Rotation/Scale.
	// Transform and Quaternion are stored in data.local_transform Basis (so quaternion is not really stored, but converted back/forth from 3x3 matrix on demand).
	// Euler needs to be kept separate because converting to Basis and back may result in a different vector (which is troublesome for users
	// editing in the inspector, not only because of the numerical precision loss but because they expect these rotations to be consistent, or support
	// "redundant" rotations for animation interpolation, like going from 0 to 720 degrees).
	//
	// As such, the system works in a way where if the local transform is set (via transform/basis/quaternion), the EULER rotation and scale becomes dirty.
	// It will remain dirty until reading back is attempted (for performance reasons). Likewise, if the Euler rotation scale are set, the local transform
	// will become dirty (and again, will not become valid again until read).
	//
	// All this is transparent from outside the Entity3D API, which allows everything to works by calling these functions in exchange.
	//
	// Additionally, setting either transform, quaternion, Euler rotation or scale makes the global transform dirty, which will be updated when read again.
	//
	// NOTE: Again, RotationEditMode is _independent_ of this mechanism, it is only meant to expose the right set of properties for editing (editor) and saving
	// (to scene, in order to keep the same values and avoid data loss on conversions). It has zero influence in the logic described above.
	enum TransformDirty {
		DIRTY_NONE = 0,
		DIRTY_EULER_ROTATION_AND_SCALE = 1,
		DIRTY_LOCAL_TRANSFORM = 2,
		DIRTY_GLOBAL_TRANSFORM = 4,
		DIRTY_GLOBAL_INTERPOLATED_TRANSFORM = 8,
	};

	mutable SelfList<Entity> xform_change;

	// This Data struct is to avoid namespace pollution in derived classes.

	struct Data {
		// Interpolated global transform - correct on the frame only.
		// Only used with FTI.
		Transform3D global_transform_interpolated;

		// Current xforms are either
		// * Used for everything (when not using FTI)
		// * Correct on the physics tick (when using FTI)
		mutable Transform3D global_transform;
		mutable Transform3D local_transform;

		// Only used with FTI.
		Transform3D local_transform_prev;

		mutable EulerOrder euler_rotation_order = EulerOrder::YXZ;
		mutable Vector3 euler_rotation;
		mutable Vector3 scale = Vector3(1, 1, 1);
		mutable RotationEditMode rotation_edit_mode = ROTATION_EDIT_MODE_EULER;

		mutable MTNumeric<uint32_t> dirty;

		Viewport *viewport = nullptr;

		bool top_level : 1;
		bool inside_world : 1;

		// This is cached, and only currently kept up to date in visual instances.
		// This is set if a visual instance is (a) in the tree AND (b) visible via is_visible_in_stage() call.
		bool vi_visible : 1;

		bool ignore_notification : 1;
		bool notify_local_transform : 1;
		bool notify_transform : 1;

		bool visible : 1;
		bool disable_scale : 1;

		// Scene tree interpolation.
		bool fti_on_frame_xform_list : 1;
		bool fti_on_frame_property_list : 1;
		bool fti_on_tick_xform_list : 1;
		bool fti_on_tick_property_list : 1;
		bool fti_global_xform_interp_set : 1;
		bool fti_frame_xform_force_update : 1;
		bool fti_is_identity_xform : 1;
		bool fti_processed : 1;

		RID visibility_parent;

		Entity3D *parent = nullptr;

		// An unordered vector of `Spatial` children only.
		// This is a subset of the `Entity::children`, purely
		// an optimization for faster traversal.
		LocalVector<Entity3D *> node3d_children;
		uint32_t index_in_parent = UINT32_MAX;

#ifdef TOOLS_ENABLED
		Vector<Ref<Entity3DGizmo>> gizmos;
		bool gizmos_requested : 1;
		bool gizmos_disabled : 1;
		bool gizmos_dirty : 1;
		bool transform_gizmo_visible : 1;
#endif

	} data;

	EntityPath visibility_parent_path;

	_FORCE_INLINE_ uint32_t _read_dirty_mask() const { return is_group_processing() ? data.dirty.mt.get() : data.dirty.st; }
	_FORCE_INLINE_ bool _test_dirty_bits(uint32_t in_bits_arg) const { return (is_group_processing() ? data.dirty.mt.get() : data.dirty.st) & in_bits_arg; }
	void _replace_dirty_mask(uint32_t in_mask_arg) const;
	void _set_dirty_bits(uint32_t in_bits_arg) const;
	void _clear_dirty_bits(uint32_t in_bits_arg) const;

	void _update_gizmos();
	void _notify_dirty();
	void _propagate_transform_changed(Entity3D *in_origin);

	void _propagate_visibility_changed();

	void _propagate_visibility_parent();
	void _update_visibility_parent(bool in_update_root);
	void _propagate_transform_changed_deferred();

protected:
	_FORCE_INLINE_ void set_ignore_transform_notification(bool in_ignore) { data.ignore_notification = in_ignore; }

	_FORCE_INLINE_ void _update_local_transform() const;
	_FORCE_INLINE_ void _update_rotation_and_scale() const;

	void _set_vi_visible(bool in_visible) { data.vi_visible = in_visible; }
	bool _is_vi_visible() const { return data.vi_visible; }
	const Transform3D &_get_cached_global_transform_interpolated() const { return data.global_transform_interpolated; }

	// Calling this announces to the FTI system that a node has been moved,
	// or requires an update in terms of interpolation
	// (e.g. changing Camera zoom even if position hasn't changed).
	void fti_notify_node_changed(bool in_transform_changed = true);

	// Opportunity after FTI to update the servers
	// with global_transform_interpolated,
	// and any custom interpolated data in derived classes.
	// Make sure to call the parent class fti_update_systems(),
	// so all data is updated to the servers.
	virtual void fti_update_systems_xform() {}
	virtual void fti_update_systems_property() {}

	// Pump the FTI data, also gives a chance for inherited classes
	// to pump custom data, but they *must* call the base class here too.
	// This is the opportunity for classes to move current values for
	// transforms and properties to stored previous values,
	// and this should take place both on ticks, and during resets.
	virtual void fti_pump_xform();
	virtual void fti_pump_property() {}

	void _notification(int in_what);
	static void register_members();

	void _validate_property(PropertyInfo &in_property) const;

	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

public:
	enum {
		NOTIFICATION_TRANSFORM_CHANGED = 2000, // Keep in sync with Stage.
		NOTIFICATION_ENTER_WORLD = 41,
		NOTIFICATION_EXIT_WORLD = 42,
		NOTIFICATION_VISIBILITY_CHANGED = 43,
		NOTIFICATION_LOCAL_TRANSFORM_CHANGED = 44,
	};

	Entity3D *get_parent_entity_3d() const;

	Ref<World3D> get_world_3d() const;

	void set_position(const Vector3 &in_position);

	void set_rotation_edit_mode(RotationEditMode in_mode);
	RotationEditMode get_rotation_edit_mode() const;

	void set_rotation_order(EulerOrder in_order_arg);
	void set_rotation(const Vector3 &in_euler_rad);
	void set_rotation_degrees(const Vector3 &in_euler_degrees);
	void set_scale(const Vector3 &in_scale);

	void set_global_position(const Vector3 &in_position);
	void set_global_basis(const Basis &in_basis);
	void set_global_rotation(const Vector3 &in_euler_rad);
	void set_global_rotation_degrees(const Vector3 &in_euler_degrees);

	Vector3 get_position() const;

	EulerOrder get_rotation_order() const;
	Vector3 get_rotation() const;
	Vector3 get_rotation_degrees() const;
	Vector3 get_scale() const;

	Vector3 get_global_position() const;
	Basis get_global_basis() const;
	Vector3 get_global_rotation() const;
	Vector3 get_global_rotation_degrees() const;

	void set_transform(const Transform3D &in_transform);
	void set_basis(const Basis &in_basis);
	void set_quaternion(const Quaternion &in_quaternion);
	void set_global_transform(const Transform3D &in_transform);

	Transform3D get_transform() const;
	Basis get_basis() const;
	Quaternion get_quaternion() const;
	Transform3D get_global_transform() const;

	Transform3D get_global_transform_interpolated() const;

#ifdef TOOLS_ENABLED
	virtual Transform3D get_global_gizmo_transform() const;
	virtual Transform3D get_local_gizmo_transform() const;
	virtual void set_transform_gizmo_visible(bool in_enabled) { data.transform_gizmo_visible = in_enabled; }
	virtual bool is_transform_gizmo_visible() const { return data.transform_gizmo_visible; }
#endif
	virtual void reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform = true) override;

	void set_disable_gizmos(bool in_enabled);
	void update_gizmos();
	void set_subgizmo_selection(Ref<Entity3DGizmo> in_gizmo, int in_id_arg, Transform3D in_transform = Transform3D());
	void clear_subgizmo_selection();
	Vector<Ref<Entity3DGizmo>> get_gizmos() const;
	TypedArray<Entity3DGizmo> get_gizmos_bind() const;
	void add_gizmo(Ref<Entity3DGizmo> in_gizmo);
	void remove_gizmo(Ref<Entity3DGizmo> in_gizmo);
	void clear_gizmos();

	void set_as_top_level(bool in_enabled);
	void set_as_top_level_keep_local(bool in_enabled);
	bool is_set_as_top_level() const;

	void set_disable_scale(bool in_enabled);
	bool is_scale_disabled() const;

	_FORCE_INLINE_ bool is_inside_world() const { return data.inside_world; }

	Transform3D get_relative_transform(const Entity *in_parent) const;

	void rotate(const Vector3 &in_axis, real_t in_angle);
	void rotate_x(real_t in_angle);
	void rotate_y(real_t in_angle);
	void rotate_z(real_t in_angle);
	void translate(const Vector3 &in_offset_arg);
	void scale(const Vector3 &in_ratio);

	void rotate_object_local(const Vector3 &in_axis, real_t in_angle);
	void scale_object_local(const Vector3 &in_scale);
	void translate_object_local(const Vector3 &in_offset_arg);

	void global_rotate(const Vector3 &in_axis, real_t in_angle);
	void global_scale(const Vector3 &in_scale);
	void global_translate(const Vector3 &in_offset_arg);

	void look_at(const Vector3 &in_target, const Vector3 &in_up = Vector3::UP, bool in_use_model_front = false);
	void look_at_from_position(const Vector3 &in_pos_arg, const Vector3 &in_target, const Vector3 &in_up = Vector3::UP, bool in_use_model_front = false);

	Vector3 to_local(Vector3 in_global) const;
	Vector3 to_global(Vector3 in_local) const;

	void set_notify_transform(bool in_enabled);
	bool is_transform_notification_enabled() const;

	void set_notify_local_transform(bool in_enabled);
	bool is_local_transform_notification_enabled() const;

	void orthonormalize();
	void set_identity();

	void set_visible(bool in_visible);
	void show();
	void hide();
	bool is_visible() const;
	bool is_visible_in_stage() const;

	void force_update_transform();

	void set_visibility_parent(const EntityPath &in_path);
	EntityPath get_visibility_parent() const;

	Entity3D();
	~Entity3D();
};

DECLARE_VARIANT_ENUM(Entity3D::RotationEditMode)
