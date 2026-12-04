/**************************************************************************/
/*  collision_object_planar.h                                                 */

#pragma once

#include "core/containers/rb_map.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/planar/shape_planar.h"
#include "scene/stage/viewport.h"
#include "systems/physics_planar/physics_system_planar_enums.h"

class CollisionObject2D : public Entity2D {
	ORBLIT_CLASS(CollisionObject2D, Entity2D);

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::COLLISION_OBJECT_2D;

	enum DisableMode {
		DISABLE_MODE_REMOVE,
		DISABLE_MODE_MAKE_STATIC,
		DISABLE_MODE_KEEP_ACTIVE,
	};

private:
	uint32_t collision_layer = 1;
	uint32_t collision_mask = 1;
	real_t collision_priority = 1.0;

	bool area = false;
	RID rid;
	uint32_t callback_lock = 0;
	bool pickable = false;

	DisableMode disable_mode = DISABLE_MODE_REMOVE;

	PS2DE::BodyMode body_mode = PS2DE::BODY_MODE_STATIC;

	struct ShapeData {
		ObjectID owner_id;
		Transform2D xform;
		struct Shape {
			Ref<Shape2D> shape;
			int index = 0;
		};

		Vector<Shape> shapes;

		bool disabled = false;
		bool one_way_collision = false;
		real_t one_way_collision_margin = 0.0;
		Vector2 one_way_collision_direction = Vector2(0.0, 1.0);
	};

	int total_subshapes = 0;

	RBMap<uint32_t, ShapeData> shapes;
	bool only_update_transform_changes = false; // This is used for sync to physics.

	void _apply_disabled();
	void _apply_enabled();

protected:
	_FORCE_INLINE_ void lock_callback() { callback_lock++; }
	_FORCE_INLINE_ void unlock_callback() {
		RETURN_IF(callback_lock == 0);
		callback_lock--;
	}

	CollisionObject2D(RID in_rid, bool in_area);

	void _notification(int in_what);
	static void register_members();

	void _update_pickable();
	friend class Viewport;
	void _input_event_call(Viewport *in_viewport, const Ref<InputEvent> &in_input_event, int in_shape);
	void _mouse_enter();
	void _mouse_exit();

	void _mouse_shape_enter(int in_shape);
	void _mouse_shape_exit(int in_shape);

	void set_only_update_transform_changes(bool in_enable);
	bool is_only_update_transform_changes_enabled() const;

	void set_body_mode(PS2DE::BodyMode in_mode);

	virtual void _space_changed(const RID &in_new_space);

	ORBLIT_VIRTUAL3(_input_event, RequiredParam<Viewport>, RequiredParam<InputEvent>, int)
	ORBLIT_VIRTUAL0(_mouse_enter)
	ORBLIT_VIRTUAL0(_mouse_exit)
	ORBLIT_VIRTUAL1(_mouse_shape_enter, int)
	ORBLIT_VIRTUAL1(_mouse_shape_exit, int)
public:
	void set_collision_layer(uint32_t in_layer);
	uint32_t get_collision_layer() const;

	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	void set_collision_layer_value(int in_layer_number, bool in_value);
	bool get_collision_layer_value(int in_layer_number) const;

	void set_collision_mask_value(int in_layer_number, bool in_value);
	bool get_collision_mask_value(int in_layer_number) const;

	void set_collision_priority(real_t in_priority);
	real_t get_collision_priority() const;

	void set_disable_mode(DisableMode in_mode);
	DisableMode get_disable_mode() const;

	uint32_t create_shape_owner(Object *in_owner);
	void remove_shape_owner(uint32_t owner);
	void get_shape_owners(List<uint32_t> *out_owners_arg);
	PackedInt32Array _get_shape_owners();

	void shape_owner_set_transform(uint32_t in_owner, const Transform2D &in_transform);
	Transform2D shape_owner_get_transform(uint32_t in_owner) const;
	Object *shape_owner_get_owner(uint32_t in_owner) const;

	void shape_owner_set_disabled(uint32_t in_owner, bool in_disabled);
	bool is_shape_owner_disabled(uint32_t in_owner) const;

	void shape_owner_set_one_way_collision(uint32_t in_owner, bool in_enable);
	bool is_shape_owner_one_way_collision_enabled(uint32_t in_owner) const;

	void shape_owner_set_one_way_collision_margin(uint32_t in_owner, real_t in_margin);
	real_t get_shape_owner_one_way_collision_margin(uint32_t in_owner) const;

	void shape_owner_set_one_way_collision_direction(uint32_t in_owner, const Vector2 &in_direction);
	Vector2 get_shape_owner_one_way_collision_direction(uint32_t in_owner) const;

	void shape_owner_add_shape(uint32_t in_owner, RequiredParam<Shape2D> in_shape);
	int shape_owner_get_shape_count(uint32_t in_owner) const;
	Ref<Shape2D> shape_owner_get_shape(uint32_t in_owner, int in_shape) const;
	int shape_owner_get_shape_index(uint32_t in_owner, int in_shape) const;

	void shape_owner_remove_shape(uint32_t in_owner, int in_shape);
	void shape_owner_clear_shapes(uint32_t in_owner);

	uint32_t shape_find_owner(int in_shape_index) const;

	void set_pickable(bool in_enabled);
	bool is_pickable() const;

	PackedStringArray get_configuration_warnings() const override;

	_FORCE_INLINE_ RID get_rid() const { return rid; }

	CollisionObject2D();
	~CollisionObject2D();
};

DECLARE_VARIANT_ENUM(CollisionObject2D::DisableMode);
