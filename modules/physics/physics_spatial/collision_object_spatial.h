/**************************************************************************/
/*  collision_object_spatial.h                                                 */

#pragma once

#include "broad_phase_spatial.h"
#include "shape_spatial.h"

#include "core/containers/self_list.h"

#ifdef DEBUG_ENABLED
#define MAX_OBJECT_DISTANCE 3.1622776601683791e+18

#define MAX_OBJECT_DISTANCE_X2 (MAX_OBJECT_DISTANCE * MAX_OBJECT_DISTANCE)
#endif

class OrblitSpace3D;

class OrblitCollisionObject3D : public OrblitShapeOwner3D {
public:
	enum Type {
		TYPE_AREA,
		TYPE_BODY,
		TYPE_SOFT_BODY,
	};

private:
	Type type;
	RID self;
	ObjectID instance_id;
	uint32_t collision_layer = 1;
	uint32_t collision_mask = 1;
	real_t collision_priority = 1.0;

	struct Shape {
		Transform3D xform;
		Transform3D xform_inv;
		OrblitBroadPhase3D::ID bpid;
		AABB aabb_cache; //for rayqueries
		// The broadphase holds this fat box, so small moves inside it skip the tree and the re-pairing.
		AABB broadphase_aabb;
		real_t area_cache = 0.0;
		OrblitShape3D *shape = nullptr;
		bool disabled = false;
	};

	Vector<Shape> shapes;
	// Counts shape changes, so a pair knows when the contacts it kept no longer fit the shapes.
	uint32_t shape_version = 0;
	OrblitSpace3D *space = nullptr;
	Transform3D transform;
	Transform3D inv_transform;
	bool _static = true;
	// A shape left its broadphase box, and the broadphase has not heard yet.
	bool broadphase_stale = false;

	SelfList<OrblitCollisionObject3D> pending_shape_update_list;

	AABB _get_shape_broadphase_aabb(const Shape &in_shape) const;
	void _update_shapes();
	void _move_shape_in_broadphase(int in_index, const AABB &in_aabb_arg);

protected:
	// Fits the shape boxes to the transform. It touches nothing shared, so many objects can run it at once.
	void _fit_shapes();
	// Hands the broadphase every shape that left its box. The broadphase is shared, so one thread runs this.
	void _update_broadphase();
	void _update_shapes_with_motion(const Vector3 &in_motion);
	void _unregister_shapes();

	_FORCE_INLINE_ void _set_transform(const Transform3D &in_transform, bool in_update_shapes = true) {
#ifdef DEBUG_ENABLED

		RETURN_IF_MSG(in_transform.origin.length_squared() > MAX_OBJECT_DISTANCE_X2, "Object went too far away (more than '" + itos(MAX_OBJECT_DISTANCE) + "' units from origin).");
#endif

		transform = in_transform;
		if (in_update_shapes) {
			_update_shapes();
		}
	}
	_FORCE_INLINE_ void _set_inv_transform(const Transform3D &in_transform) { inv_transform = in_transform; }
	void _set_static(bool in_static);

	virtual void _shapes_changed() = 0;
	void _set_space(OrblitSpace3D *in_space);

	bool ray_pickable = true;

	OrblitCollisionObject3D(Type in_type_arg);

public:
	_FORCE_INLINE_ void set_self(const RID &in_self) { self = in_self; }
	_FORCE_INLINE_ RID get_self() const { return self; }

	_FORCE_INLINE_ void set_instance_id(const ObjectID &in_instance_id) { instance_id = in_instance_id; }
	_FORCE_INLINE_ ObjectID get_instance_id() const { return instance_id; }

	void _shape_changed() override;

	_FORCE_INLINE_ Type get_type() const { return type; }
	void add_shape(OrblitShape3D *in_shape, const Transform3D &in_transform = Transform3D(), bool in_disabled = false);
	void set_shape(int in_index, OrblitShape3D *in_shape);
	void set_shape_transform(int in_index, const Transform3D &in_transform);
	_FORCE_INLINE_ int get_shape_count() const { return shapes.size(); }
	_FORCE_INLINE_ uint32_t get_shape_version() const { return shape_version; }
	_FORCE_INLINE_ OrblitShape3D *get_shape(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].shape;
	}
	_FORCE_INLINE_ const Transform3D &get_shape_transform(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].xform;
	}
	_FORCE_INLINE_ const Transform3D &get_shape_inv_transform(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].xform_inv;
	}
	_FORCE_INLINE_ const AABB &get_shape_aabb(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].aabb_cache;
	}
	_FORCE_INLINE_ real_t get_shape_area(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, shapes.size());
		return shapes[in_index].area_cache;
	}

	_FORCE_INLINE_ const Transform3D &get_transform() const { return transform; }
	_FORCE_INLINE_ const Transform3D &get_inv_transform() const { return inv_transform; }
	_FORCE_INLINE_ OrblitSpace3D *get_space() const { return space; }

	_FORCE_INLINE_ void set_ray_pickable(bool in_enable) { ray_pickable = in_enable; }
	_FORCE_INLINE_ bool is_ray_pickable() const { return ray_pickable; }

	void set_shape_disabled(int in_idx_arg, bool in_disabled);
	_FORCE_INLINE_ bool is_shape_disabled(int in_idx_arg) const {
		RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, shapes.size(), false);
		return shapes[in_idx_arg].disabled;
	}

	_FORCE_INLINE_ void set_collision_layer(uint32_t in_layer) {
		collision_layer = in_layer;
		_shape_changed();
	}
	_FORCE_INLINE_ uint32_t get_collision_layer() const { return collision_layer; }

	_FORCE_INLINE_ void set_collision_mask(uint32_t in_mask_arg) {
		collision_mask = in_mask_arg;
		_shape_changed();
	}
	_FORCE_INLINE_ uint32_t get_collision_mask() const { return collision_mask; }

	_FORCE_INLINE_ void set_collision_priority(real_t in_priority) {
		RETURN_IF_MSG(in_priority <= 0, "Priority must be greater than 0.");
		collision_priority = in_priority;
		_shape_changed();
	}
	_FORCE_INLINE_ real_t get_collision_priority() const { return collision_priority; }

	_FORCE_INLINE_ bool collides_with(OrblitCollisionObject3D *in_other) const {
		return in_other->collision_layer & collision_mask;
	}

	_FORCE_INLINE_ bool interacts_with(const OrblitCollisionObject3D *in_other) const {
		return collision_layer & in_other->collision_mask || in_other->collision_layer & collision_mask;
	}

	void remove_shape(OrblitShape3D *in_shape) override;
	void remove_shape(int in_index);

	virtual void set_space(OrblitSpace3D *in_space) = 0;

	_FORCE_INLINE_ bool is_static() const { return _static; }

	virtual ~OrblitCollisionObject3D() {}
};
