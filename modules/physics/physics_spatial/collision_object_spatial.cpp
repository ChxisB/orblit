/**************************************************************************/
/*  collision_object_spatial.cpp                                               */

#include "collision_object_spatial.h"

#include "physics_system_spatial.h"
#include "space_spatial.h"

void OrblitCollisionObject3D::add_shape(OrblitShape3D *in_shape, const Transform3D &in_transform, bool in_disabled) {
	Shape s;
	s.shape = in_shape;
	s.xform = in_transform;
	s.xform_inv = s.xform.affine_inverse();
	s.bpid = 0; //needs update
	s.disabled = in_disabled;
	shapes.push_back(s);
	in_shape->add_owner(this);

	if (!pending_shape_update_list.in_list()) {
		OrblitPhysicsSystem3D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
}

void OrblitCollisionObject3D::set_shape(int in_index, OrblitShape3D *in_shape) {
	RETURN_IF_BAD_INDEX(in_index, shapes.size());
	shapes[in_index].shape->remove_owner(this);
	shapes.write[in_index].shape = in_shape;

	in_shape->add_owner(this);
	if (!pending_shape_update_list.in_list()) {
		OrblitPhysicsSystem3D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
}

void OrblitCollisionObject3D::set_shape_transform(int in_index, const Transform3D &in_transform) {
	RETURN_IF_BAD_INDEX(in_index, shapes.size());

	shapes.write[in_index].xform = in_transform;
	shapes.write[in_index].xform_inv = in_transform.affine_inverse();
	if (!pending_shape_update_list.in_list()) {
		OrblitPhysicsSystem3D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
}

void OrblitCollisionObject3D::set_shape_disabled(int in_idx_arg, bool in_disabled) {
	RETURN_IF_BAD_INDEX(in_idx_arg, shapes.size());

	OrblitCollisionObject3D::Shape &shape = shapes.write[in_idx_arg];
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
			OrblitPhysicsSystem3D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
		}
	} else if (!in_disabled && shape.bpid == 0) {
		if (!pending_shape_update_list.in_list()) {
			OrblitPhysicsSystem3D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
		}
	}
}

void OrblitCollisionObject3D::remove_shape(OrblitShape3D *in_shape) {
	//remove a shape, all the times it appears
	for (int i = 0; i < shapes.size(); i++) {
		if (shapes[i].shape == in_shape) {
			remove_shape(i);
			i--;
		}
	}
}

void OrblitCollisionObject3D::remove_shape(int in_index) {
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
		OrblitPhysicsSystem3D::orblit_singleton->pending_shape_update_list.add(&pending_shape_update_list);
	}
}

void OrblitCollisionObject3D::_set_static(bool in_static) {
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

void OrblitCollisionObject3D::_unregister_shapes() {
	for (int i = 0; i < shapes.size(); i++) {
		Shape &s = shapes.write[i];
		if (s.bpid > 0) {
			space->get_broadphase()->remove(s.bpid);
			s.bpid = 0;
		}
	}
}

AABB OrblitCollisionObject3D::_get_shape_broadphase_aabb(const Shape &in_shape) const {
	return (transform * in_shape.xform).xform(in_shape.shape->get_aabb());
}

// Slack around each broadphase box, as box2d does. Each pair the slack lets in costs a shape test every step, and a
// box that leaves its slack only grows the tree in place, so a tight slack is cheaper on a pile. Settled bodies
// jitter far less than this.
static constexpr real_t BROADPHASE_MARGIN = 0.05;

void OrblitCollisionObject3D::_move_shape_in_broadphase(int in_index, const AABB &in_aabb_arg) {
	Shape &s = shapes.write[in_index];
	if (s.bpid != 0 && s.broadphase_aabb.encloses(in_aabb_arg)) {
		return;
	}
	s.broadphase_aabb = in_aabb_arg.grow(BROADPHASE_MARGIN);
	if (s.bpid == 0) {
		s.bpid = space->get_broadphase()->create(this, in_index, s.broadphase_aabb, _static);
		space->get_broadphase()->set_static(s.bpid, _static);
	}
	space->get_broadphase()->move(s.bpid, s.broadphase_aabb);
}

void OrblitCollisionObject3D::_fit_shapes() {
	if (!space) {
		return;
	}

	for (int i = 0; i < shapes.size(); i++) {
		Shape &s = shapes.write[i];
		if (s.disabled) {
			continue;
		}

		//not quite correct, should compute the next matrix..
		s.aabb_cache = _get_shape_broadphase_aabb(s);

		Vector3 scale = (transform * s.xform).get_basis().get_scale();
		s.area_cache = s.shape->get_volume() * scale.x * scale.y * scale.z;

		broadphase_stale = broadphase_stale || s.bpid == 0 || !s.broadphase_aabb.encloses(s.aabb_cache);
	}
}

void OrblitCollisionObject3D::_update_broadphase() {
	if (!broadphase_stale) {
		return;
	}
	broadphase_stale = false;
	for (int i = 0; i < shapes.size(); i++) {
		if (!shapes[i].disabled) {
			_move_shape_in_broadphase(i, shapes[i].aabb_cache);
		}
	}
}

void OrblitCollisionObject3D::_update_shapes() {
	_fit_shapes();
	_update_broadphase();
}

void OrblitCollisionObject3D::_update_shapes_with_motion(const Vector3 &in_motion) {
	if (!space) {
		return;
	}

	for (int i = 0; i < shapes.size(); i++) {
		Shape &s = shapes.write[i];
		if (s.disabled) {
			continue;
		}

		//not quite correct, should compute the next matrix..
		AABB shape_aabb = _get_shape_broadphase_aabb(s);
		shape_aabb.merge_with(AABB(shape_aabb.position + in_motion, shape_aabb.size)); //use motion
		s.aabb_cache = shape_aabb;

		_move_shape_in_broadphase(i, shape_aabb);
	}
}

void OrblitCollisionObject3D::_set_space(OrblitSpace3D *in_space) {
	OrblitSpace3D *old_space = space;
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

void OrblitCollisionObject3D::_shape_changed() {
	shape_version++;
	_update_shapes();
	_shapes_changed();
}

OrblitCollisionObject3D::OrblitCollisionObject3D(Type in_type_arg) :
		pending_shape_update_list(this) {
	type = in_type_arg;
}
