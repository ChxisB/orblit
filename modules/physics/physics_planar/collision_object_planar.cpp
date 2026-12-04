/**************************************************************************/
/*  collision_object_planar.cpp                                               */

#include "collision_object_planar.h"

#include "physics_system_planar.h"
#include "space_planar.h"

void OrblitCollisionObject2D::add_shape(OrblitShape2D *in_shape, const Transform2D &in_transform, bool in_disabled) {
	Shape s;
	s.shape = in_shape;
	s.xform = in_transform;
	s.xform_inv = s.xform.affine_inverse();
	s.bpid = 0; //needs update
	s.disabled = in_disabled;
	s.one_way_collision = false;
	s.one_way_collision_margin = 0;
	s.one_way_collision_direction = Vector2(0, 1);
	shapes.push_back(s);
	in_shape->add_owner(this);

	if (!pending_shape_update_list.in_list()) {
		OrblitPhysicsSystem2D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
}

void OrblitCollisionObject2D::set_shape(int in_index, OrblitShape2D *in_shape) {
	RETURN_IF_BAD_INDEX(in_index, shapes.size());
	shapes[in_index].shape->remove_owner(this);
	shapes.write[in_index].shape = in_shape;

	in_shape->add_owner(this);

	if (!pending_shape_update_list.in_list()) {
		OrblitPhysicsSystem2D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
}

void OrblitCollisionObject2D::set_shape_transform(int in_index, const Transform2D &in_transform) {
	RETURN_IF_BAD_INDEX(in_index, shapes.size());

	shapes.write[in_index].xform = in_transform;
	shapes.write[in_index].xform_inv = in_transform.affine_inverse();

	if (!pending_shape_update_list.in_list()) {
		OrblitPhysicsSystem2D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
}

void OrblitCollisionObject2D::set_shape_disabled(int in_idx_arg, bool in_disabled) {
	RETURN_IF_BAD_INDEX(in_idx_arg, shapes.size());

	OrblitCollisionObject2D::Shape &shape = shapes.write[in_idx_arg];
	if (shape.disabled == in_disabled) {
		return;
	}

	shape.disabled = in_disabled;

	if (!space) {
		return;
	}

	if (in_disabled && shape.bpid != 0) {
		space->get_broadphase()->remove(shape.bpid);
		shape.bpid = 0;
		if (!pending_shape_update_list.in_list()) {
			OrblitPhysicsSystem2D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
		}
	} else if (!in_disabled && shape.bpid == 0) {
		if (!pending_shape_update_list.in_list()) {
			OrblitPhysicsSystem2D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
		}
	}
}

void OrblitCollisionObject2D::remove_shape(OrblitShape2D *in_shape) {
	//remove a shape, all the times it appears
	for (int i = 0; i < shapes.size(); i++) {
		if (shapes[i].shape == in_shape) {
			remove_shape(i);
			i--;
		}
	}
}

void OrblitCollisionObject2D::remove_shape(int in_index) {
	//remove anything from shape to be erased to end, so subindices don't change
	RETURN_IF_BAD_INDEX(in_index, shapes.size());
	for (int i = in_index; i < shapes.size(); i++) {
		if (shapes[i].bpid == 0) {
			continue;
		}
		//should never get here with a null owner
		space->get_broadphase()->remove(shapes[i].bpid);
		shapes.write[i].bpid = 0;
	}
	shapes[in_index].shape->remove_owner(this);
	shapes.remove_at(in_index);

	if (!pending_shape_update_list.in_list()) {
		OrblitPhysicsSystem2D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
	// _update_shapes();
	// _shapes_changed();
}

void OrblitCollisionObject2D::_set_static(bool in_static) {
	if (_static == in_static) {
		return;
	}
	_static = in_static;

	if (!space) {
		return;
	}
	for (int i = 0; i < get_shape_count(); i++) {
		const Shape &s = shapes[i];
		if (s.bpid > 0) {
			space->get_broadphase()->set_static(s.bpid, _static);
		}
	}
}

void OrblitCollisionObject2D::_unregister_shapes() {
	for (int i = 0; i < shapes.size(); i++) {
		Shape &s = shapes.write[i];
		if (s.bpid > 0) {
			space->get_broadphase()->remove(s.bpid);
			s.bpid = 0;
		}
	}
}

Rect2 OrblitCollisionObject2D::_get_shape_broadphase_aabb(const Shape &in_shape) const {
	Rect2 aabb = (transform * in_shape.xform).xform(in_shape.shape->get_aabb());
	// The margin comes from the box itself. Taking it from the cached box grew the result on each update.
	aabb.grow_by((aabb.size.x + aabb.size.y) * 0.5 * 0.05);
	return aabb;
}

void OrblitCollisionObject2D::_update_shapes() {
	if (!space) {
		return;
	}

	for (int i = 0; i < shapes.size(); i++) {
		Shape &s = shapes.write[i];
		if (s.disabled) {
			continue;
		}

		//not quite correct, should compute the next matrix..
		const Rect2 shape_aabb = _get_shape_broadphase_aabb(s);
		s.aabb_cache = shape_aabb;

		if (s.bpid == 0) {
			s.bpid = space->get_broadphase()->create(this, i, shape_aabb, _static);
			space->get_broadphase()->set_static(s.bpid, _static);
		}

		space->get_broadphase()->move(s.bpid, shape_aabb);
	}
}

void OrblitCollisionObject2D::_update_shapes_with_motion(const Vector2 &in_motion) {
	if (!space) {
		return;
	}

	for (int i = 0; i < shapes.size(); i++) {
		Shape &s = shapes.write[i];
		if (s.disabled) {
			continue;
		}

		//not quite correct, should compute the next matrix..
		Rect2 shape_aabb = _get_shape_broadphase_aabb(s);
		shape_aabb = shape_aabb.merge(Rect2(shape_aabb.position + in_motion, shape_aabb.size)); //use motion
		s.aabb_cache = shape_aabb;

		if (s.bpid == 0) {
			s.bpid = space->get_broadphase()->create(this, i, shape_aabb, _static);
			space->get_broadphase()->set_static(s.bpid, _static);
		}

		space->get_broadphase()->move(s.bpid, shape_aabb);
	}
}

void OrblitCollisionObject2D::_set_space(OrblitSpace2D *in_space) {
	OrblitSpace2D *old_space = space;
	space = in_space;

	if (old_space) {
		old_space->remove_object(this);

		for (int i = 0; i < shapes.size(); i++) {
			Shape &s = shapes.write[i];
			if (s.bpid) {
				old_space->get_broadphase()->remove(s.bpid);
				s.bpid = 0;
			}
		}
	}

	if (space) {
		space->add_object(this);
		_update_shapes();
	}
}

void OrblitCollisionObject2D::_shape_changed() {
	_update_shapes();
	_shapes_changed();
}

OrblitCollisionObject2D::OrblitCollisionObject2D(Type in_type_arg) :
		pending_shape_update_list(this) {
	type = in_type_arg;
}
