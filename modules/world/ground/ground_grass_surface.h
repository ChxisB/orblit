/**************************************************************************/
/*  ground_grass_surface.h                                                */

#pragma once

#include "ground_grass.h"

#include "scene/resources/material.h"
#include "scene/spatial/multimesh_instance_spatial.h"

// Draws the grass of one Ground3D. Every instance is the same tuft and carries
// its ring cell. The vertex shader places it around the camera, so the CPU
// only reads the entities that push the blades.
class GroundGrassSurface final : public MultiMeshInstance3D {
	ORBLIT_CLASS(GroundGrassSurface, MultiMeshInstance3D);

	Ref<ShaderMaterial> material;
	// The density and range the tufts were built for.
	Vector2 built;
	Vector2 wind;
	// How far the gusts have moved, in cells of the shader noise.
	Vector2 drift;
	float push_radius = 0.0f;
	int pushed = 0;

	void _build_tufts(const GroundGrass &in_grass);
	Vector2 _get_blowing_wind() const;
	void _blow();
	void _update_pushers();

protected:
	void _notification(int in_what);

public:
	static constexpr int MAX_PUSHERS = 8;

	// Takes the look of the grass. The tufts are built again only when the
	// density or the range changes.
	void show_grass(const GroundGrass &in_grass);
	// The ground sets its textures on this.
	const Ref<ShaderMaterial> &get_material() const { return material; }

	GroundGrassSurface();
};
