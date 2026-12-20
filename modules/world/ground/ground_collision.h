/**************************************************************************/
/*  ground_collision.h                                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/rid.h"
#include "core/containers/vector.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2i.h"
#include "core/object/object_id.h"

// The physics half of a ground. Each tile has one static body with one
// height map shape, so an edit sets the data of one shape. The bodies follow
// the space, the transform and the layers of the ground. Without a physics
// system it keeps nothing and every call does nothing.
class GroundCollision final {
	struct Piece {
		RID body;
		RID shape;
	};

	ObjectID owner;
	HashMap<Vector2i, Piece> pieces;
	RID space;
	Transform3D transform;
	uint32_t layer = 1;
	uint32_t mask = 1;

	Piece _create_piece() const;

public:
	// A ray result names `in_owner` as the collider.
	explicit GroundCollision(ObjectID in_owner) :
			owner(in_owner) {}

	// Owns RIDs, so a copy would free them twice.
	GroundCollision(const GroundCollision &) = delete;
	GroundCollision &operator=(const GroundCollision &) = delete;
	~GroundCollision() { clear(); }

	// `in_heights` is `in_side` by `in_side` samples, row by row. NaN is a hole.
	// The shape is one unit between samples. `in_placement` puts the middle of
	// the shape in the ground and scales it.
	void set_tile(const Vector2i &in_coord, int in_side, const Vector<real_t> &in_heights, const Transform3D &in_placement);
	void remove_tile(const Vector2i &in_coord);
	void clear();

	// An empty RID takes the bodies out of the world.
	void set_space(const RID &in_space);
	void set_transform(const Transform3D &in_transform);
	void set_filter(uint32_t in_layer, uint32_t in_mask_arg);
};
