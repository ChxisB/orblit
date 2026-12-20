/**************************************************************************/
/*  ground_scatter.h                                                      */

#pragma once

#include "ground_prop.h"
#include "ground_tile.h"

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/math/random_pcg.h"
#include "core/math/transform_spatial.h"

class Ground3D;
class MultiMeshInstance3D;

// The props of a ground: where they go and how they are drawn. A tile stores
// the instances. One instance is four floats: x and z in texels from the
// corner of the tile, the yaw and the scale. The height comes from the ground
// when the instance is drawn, so a sculpt moves the props with the surface.
// Each tile, prop and block of texels is one node, so the view range of a
// prop hides whole blocks.
class GroundScatter final {
public:
	// A call that would place more props than this does nothing.
	static constexpr int MAX_PER_CALL = 20000;

private:
	struct Candidate {
		Vector2 position;
		float yaw = 0.0f;
		float scale = 1.0f;
	};

	Ground3D &owner;
	const LocalVector<Ref<GroundProp>> &props;
	// Tile coordinate, then (prop, block) to the node that draws it.
	HashMap<Vector2i, HashMap<Vector2i, MultiMeshInstance3D *>> nodes;

	bool _is_valid_circle(int in_prop, const Vector2 &in_center, float in_radius) const;
	Vector2 _to_local(const Vector2i &in_coord, float in_texel_x, float in_texel_z) const;
	Vector<Vector2i> _tiles_in(const Vector2 &in_center, float in_radius) const;
	int _count_inside(int in_prop, const Vector2 &in_center, float in_radius) const;
	Vector<float> _keep_outside(const Vector2i &in_coord, const Vector<float> &in_data_arg, const Vector2 &in_center, float in_radius) const;

	Candidate _roll(const GroundProp &in_prop, const Vector2 &in_center, float in_radius, RandomPCG &in_random) const;
	Vector3 _normal_at(const Vector2 &in_position) const;
	bool _is_placeable(const GroundProp &in_prop, const Vector2 &in_position) const;
	void _store(const Candidate &in_candidate, HashMap<Vector2i, Vector<float>> &out_placed) const;

	Transform3D _instance_transform(const GroundProp &in_prop, const Vector2i &in_coord, const float *in_instance) const;
	HashMap<Vector2i, Vector<float>> _block_buffers(const Vector2i &in_coord, const GroundTile &in_tile) const;
	MultiMeshInstance3D *_make_node();
	void _free_unused(HashMap<Vector2i, MultiMeshInstance3D *> &out_live, const HashMap<Vector2i, Vector<float>> &in_buffers);
	void _fill(MultiMeshInstance3D &out_node, const GroundProp &in_prop, const Vector<float> &in_buffer_arg) const;
	void _draw_tile(const Vector2i &in_coord);

public:
	// Tops the circle up to the density of the prop. It counts the instances
	// already inside and adds only the difference. A spot on a hole or on a
	// slope over the limit gets nothing and is not tried again. The same seed
	// gives the same places. Takes the center and radius in local units.
	void scatter(int in_prop, const Vector2 &in_center, float in_radius, int64_t in_seed);
	void erase(int in_prop, const Vector2 &in_center, float in_radius);

	void set_instances(const Vector2i &in_coord, int in_prop, const Vector<float> &in_data_arg);

	// Draws the tile again, and the three tiles before it, which borrow the
	// heights of this one.
	void draw_around(const Vector2i &in_coord);
	// Draws every tile again and frees the nodes of tiles that are gone.
	void draw_all();

	GroundScatter(Ground3D &in_owner, const LocalVector<Ref<GroundProp>> &in_props);
};
