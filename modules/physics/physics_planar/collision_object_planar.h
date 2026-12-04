/**************************************************************************/
/*  collision_object_planar.h                                                 */

#pragma once

#include "broad_phase_planar.h"
#include "shape_planar.h"

#include "core/containers/self_list.h"
#include "core/object/object_id.h"

class OrblitSpace2D;

class OrblitCollisionObject2D : public OrblitShapeOwner2D {
public:
	enum Type {
		TYPE_AREA,
		TYPE_BODY
	};

private:
	Type type;
	RID self;
	ObjectID instance_id;
	ObjectID canvas_instance_id;
	bool pickable = true;

	struct Shape {
		Transform2D xform;
		Transform2D xform_inv;
		OrblitBroadPhase2D::ID bpid = 0;
		Rect2 aabb_cache; //for rayqueries
		OrblitShape2D *shape = nullptr;
		bool disabled = false;
		bool one_way_collision = false;
		real_t one_way_collision_margin = 0.0;
		Vector2 one_way_collision_direction = Vector2(0.0, 1.0);
	};

	Vector<Shape> shapes;
	OrblitSpace2D *space = nullptr;
	Transform2D transform;
	Transform2D inv_transform;
	uint32_t collision_mask = 1;
	uint32_t collision_layer = 1;
	real_t collision_priority = 1.0;
	bool _static = true;

	SelfList<OrblitCollisionObject2D> pending_shape_update_list;

	Rect2 _get_shape_broadphase_aabb(const Shape &in_shape) const;
	void _update_shapes();

protected:
	void _update_shapes_with_motion(const Vector2 &in_motion);
	void _unregister_shapes();

	_FORCE_INLINE_ void _set_transform(const Transform2D &in_transform, bool in_update_shapes = true) {
		transform = in_transform;
		if (in_update_shapes) {
			_update_shapes();
		}
	}
	_FORCE_INLINE_ void _set_inv_transform(const Transform2D &in_transform) { inv_transform = in_transform; }
	void _set_static(bool in_static);

	virtual void _shapes_changed() = 0;
	void _set_space(OrblitSpace2D *in_space);

	OrblitCollisionObject2D(Type in_type_arg);

public:
	_FORCE_INLINE_ void set_self(const RID &in_self) { self = in_self; }
	_FORCE_INLINE_ RID get_self() const { return self; }

	_FORCE_INLINE_ void set_instance_id(const ObjectID &in_instance_id) { instance_id = in_instance_id; }
	_FORCE_INLINE_ ObjectID get_instance_id() const { return instance_id; }

	_FORCE_INLINE_ void set_canvas_instance_id(const ObjectID &in_canvas_instance_id) { canvas_instance_id = in_canvas_instance_id; }
	_FORCE_INLINE_ ObjectID get_canvas_instance_id() const { return canvas_instance_id; }

	void _shape_changed() override;

	_FORCE_INLINE_ Type get_type() const { return type; }
	void add_shape(OrblitShape2D *in_shape, const Transform2D &in_transform = Transform2D(), bool in_disabled = false);
	void set_shape(int in_index, OrblitShape2D *in_shape);
	void set_shape_transform(int in_index, const Transform2D &in_transform);

	_FORCE_INLINE_ int get_shape_count() const { return shapes.size(); }
	_FORCE_INLINE_ OrblitShape2D *get_shape(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].shape;
	}
	_FORCE_INLINE_ const Transform2D &get_shape_transform(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].xform;
	}
	_FORCE_INLINE_ const Transform2D &get_shape_inv_transform(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].xform_inv;
	}
	_FORCE_INLINE_ const Rect2 &get_shape_aabb(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].aabb_cache;
	}

	_FORCE_INLINE_ const Transform2D &get_transform() const { return transform; }
	_FORCE_INLINE_ const Transform2D &get_inv_transform() const { return inv_transform; }
	_FORCE_INLINE_ OrblitSpace2D *get_space() const { return space; }

	void set_shape_disabled(int in_idx_arg, bool in_disabled);
	_FORCE_INLINE_ bool is_shape_disabled(int in_idx_arg) const {
		RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, shapes.size(), false);
		return shapes[in_idx_arg].disabled;
	}

	_FORCE_INLINE_ void set_shape_as_one_way_collision(int in_idx_arg, bool in_one_way_collision, real_t in_margin, const Vector2 &in_direction) {
		CRASH_IF_BAD_INDEX(in_idx_arg, shapes.size());
		shapes.write[in_idx_arg].one_way_collision = in_one_way_collision;
		shapes.write[in_idx_arg].one_way_collision_margin = in_margin;
		shapes.write[in_idx_arg].one_way_collision_direction = in_direction;
	}
	_FORCE_INLINE_ bool is_shape_set_as_one_way_collision(int in_idx_arg) const {
		CRASH_IF_BAD_INDEX(in_idx_arg, shapes.size());
		return shapes[in_idx_arg].one_way_collision;
	}

	_FORCE_INLINE_ real_t get_shape_one_way_collision_margin(int in_idx_arg) const {
		CRASH_IF_BAD_INDEX(in_idx_arg, shapes.size());
		return shapes[in_idx_arg].one_way_collision_margin;
	}

	Vector2 get_shape_one_way_collision_direction(int in_idx_arg) const {
		CRASH_IF_BAD_INDEX(in_idx_arg, shapes.size());
		return shapes[in_idx_arg].one_way_collision_direction;
	}

	void set_collision_mask(uint32_t in_mask_arg) {
		collision_mask = in_mask_arg;
		_shape_changed();
	}
	_FORCE_INLINE_ uint32_t get_collision_mask() const { return collision_mask; }

	void set_collision_layer(uint32_t in_layer) {
		collision_layer = in_layer;
		_shape_changed();
	}
	_FORCE_INLINE_ uint32_t get_collision_layer() const { return collision_layer; }

	_FORCE_INLINE_ void set_collision_priority(real_t in_priority) {
		RETURN_IF_MSG(in_priority <= 0, "Priority must be greater than 0.");
		collision_priority = in_priority;
		_shape_changed();
	}
	_FORCE_INLINE_ real_t get_collision_priority() const { return collision_priority; }

	void remove_shape(OrblitShape2D *in_shape) override;
	void remove_shape(int in_index);

	virtual void set_space(OrblitSpace2D *in_space) = 0;

	_FORCE_INLINE_ bool is_static() const { return _static; }

	void set_pickable(bool in_pickable) { pickable = in_pickable; }
	_FORCE_INLINE_ bool is_pickable() const { return pickable; }

	_FORCE_INLINE_ bool collides_with(OrblitCollisionObject2D *in_other) const {
		return in_other->collision_layer & collision_mask;
	}

	_FORCE_INLINE_ bool interacts_with(const OrblitCollisionObject2D *in_other) const {
		return collision_layer & in_other->collision_mask || in_other->collision_layer & collision_mask;
	}

	virtual ~OrblitCollisionObject2D() {}
};
