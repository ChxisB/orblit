/**************************************************************************/
/*  ground_collision.cpp                                                  */

#include "ground_collision.h"

#include "core/variant/dictionary.h"
#include "systems/physics_spatial/physics_system_spatial.h"

GroundCollision::Piece GroundCollision::_create_piece() const {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	Piece piece;
	piece.shape = system->shape_create(PS3DE::SHAPE_HEIGHTMAP);
	piece.body = system->body_create();
	system->body_set_mode(piece.body, PS3DE::BODY_MODE_STATIC);
	system->body_attach_object_instance_id(piece.body, owner);
	system->body_set_collision_layer(piece.body, layer);
	system->body_set_collision_mask(piece.body, mask);
	system->body_set_state(piece.body, PS3DE::BODY_STATE_TRANSFORM, transform);
	system->body_set_space(piece.body, space);
	return piece;
}

void GroundCollision::set_tile(const Vector2i &in_coord, int in_side, const Vector<real_t> &in_heights, const Transform3D &in_placement) {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	if (system == nullptr) {
		return;
	}
	RETURN_IF_MSG(in_side < 2 || in_heights.size() != in_side * in_side, "Heights must be a square of at least two samples.");

	// A shape with no solid sample has no height range, so such a tile gets no body.
	bool has_solid = false;
	for (const real_t height : in_heights) {
		has_solid = has_solid || !Math::is_nan(height);
	}
	if (!has_solid) {
		remove_tile(in_coord);
		return;
	}

	// No min or max height is given. Each backend finds them from the finite samples.
	Dictionary data;
	data["width"] = in_side;
	data["depth"] = in_side;
	data["heights"] = in_heights;

	const HashMap<Vector2i, Piece>::Iterator found = pieces.find(in_coord);
	if (found != pieces.end()) {
		system->shape_set_data(found->value.shape, data);
		system->body_set_shape_transform(found->value.body, 0, in_placement);
		return;
	}
	// The data goes in before the shape joins the body, so the body never sees an empty shape.
	const Piece piece = _create_piece();
	system->shape_set_data(piece.shape, data);
	system->body_add_shape(piece.body, piece.shape, in_placement);
	pieces.insert(in_coord, piece);
}

void GroundCollision::remove_tile(const Vector2i &in_coord) {
	const HashMap<Vector2i, Piece>::Iterator found = pieces.find(in_coord);
	if (found == pieces.end()) {
		return;
	}
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	system->free_rid(found->value.body);
	system->free_rid(found->value.shape);
	pieces.erase(in_coord);
}

void GroundCollision::clear() {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	// The system can be gone at shutdown, and it frees what it owns then.
	if (system != nullptr) {
		for (const KeyValue<Vector2i, Piece> &entry : pieces) {
			system->free_rid(entry.value.body);
			system->free_rid(entry.value.shape);
		}
	}
	pieces.clear();
}

void GroundCollision::set_space(const RID &in_space) {
	space = in_space;
	for (const KeyValue<Vector2i, Piece> &entry : pieces) {
		PhysicsSystem3D::get_singleton()->body_set_space(entry.value.body, space);
	}
}

void GroundCollision::set_transform(const Transform3D &in_transform) {
	transform = in_transform;
	for (const KeyValue<Vector2i, Piece> &entry : pieces) {
		PhysicsSystem3D::get_singleton()->body_set_state(entry.value.body, PS3DE::BODY_STATE_TRANSFORM, transform);
	}
}

void GroundCollision::set_filter(uint32_t in_layer, uint32_t in_mask_arg) {
	layer = in_layer;
	mask = in_mask_arg;
	for (const KeyValue<Vector2i, Piece> &entry : pieces) {
		PhysicsSystem3D::get_singleton()->body_set_collision_layer(entry.value.body, layer);
		PhysicsSystem3D::get_singleton()->body_set_collision_mask(entry.value.body, mask);
	}
}
