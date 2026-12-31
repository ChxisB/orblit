/**************************************************************************/
/*  destructible.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/random_pcg.h"
#include "scene/spatial/entity_spatial.h"

class RigidBody3D;

// Something that comes apart. Each child with a mesh is one piece. A piece stands still until a blast frees
// it, or until nothing holds it up.
class Destructible3D final : public Entity3D {
	ORBLIT_CLASS(Destructible3D, Entity3D);

	struct Piece {
		// An id, not a pointer: the game may clear debris away.
		ObjectID body;
		AABB bounds;
		LocalVector<uint32_t> touching;
		bool standing = true;
		bool support = false;
	};

	LocalVector<Piece> pieces;
	// Seeded the same way every run, so a blast breaks a thing the same way every time.
	RandomPCG random;

	uint32_t collision_layer = 1;
	uint32_t debris_layer = 1;
	uint32_t debris_mask = 1;
	float spin = 3.0f;
	float ragged_edge = 0.0f;
	float join_distance = 0.05f;
	bool collapse = true;

	void _build();
	void _add_piece(Entity3D *in_child);
	void _link();
	void _release(Piece &in_piece, const Vector3 &in_velocity);
	// Frees every standing piece with no path of standing pieces to a support, and says how many.
	int _drop_unheld();
	void _unwedge();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_collision_layer(uint32_t in_layer) { collision_layer = in_layer; }
	uint32_t get_collision_layer() const { return collision_layer; }
	void set_debris_layer(uint32_t in_layer) { debris_layer = in_layer; }
	uint32_t get_debris_layer() const { return debris_layer; }
	void set_debris_mask(uint32_t in_mask) { debris_mask = in_mask; }
	uint32_t get_debris_mask() const { return debris_mask; }
	void set_spin(float in_spin) { spin = MAX(in_spin, 0.0f); }
	float get_spin() const { return spin; }
	void set_ragged_edge(float in_ragged) { ragged_edge = CLAMP(in_ragged, 0.0f, 1.0f); }
	float get_ragged_edge() const { return ragged_edge; }
	void set_join_distance(float in_distance) { join_distance = MAX(in_distance, 0.0f); }
	float get_join_distance() const { return join_distance; }
	void set_collapse(bool in_collapse) { collapse = in_collapse; }
	bool is_collapse_enabled() const { return collapse; }

	// Frees the pieces whose center is within in_radius of in_point, and throws them away from it.
	// in_speed is in meters per second at the point. It halves by the edge of the blast.
	void blast(const Vector3 &in_point, float in_radius, float in_speed);
	int get_piece_count() const { return pieces.size(); }
	int get_standing_count() const;
};
