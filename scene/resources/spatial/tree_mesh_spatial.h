/**************************************************************************/
/*  tree_mesh_spatial.h                                                   */

#pragma once

#include "core/io/resource.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"

// Every setting of a tree. The grow, tube and leaf passes read one of these and nothing else.
struct TreeShape {
	int seed = 0;
	float trunk_height = 4.0f;
	float trunk_radius = 0.25f;
	float taper = 0.15f;
	int radial_segments = 8;
	int length_segments = 6;
	int branch_levels = 2;
	int branches_per_level = 5;
	float branch_length_ratio = 0.6f;
	float spread = 50.0f;
	float droop = 0.2f;
	float wobble = 0.2f;
	bool leaves_enabled = true;
	int leaves_per_branch = 6;
	float leaf_size = 0.6f;
	float growth = 1.0f;
};

class TreeMesh3D : public Resource {
	ORBLIT_CLASS(TreeMesh3D, Resource);

	TreeShape shape;
	Ref<Material> trunk_material;
	Ref<Material> leaf_material;

protected:
	static void register_members();

public:
	// A trunk surface, then a leaf surface when the tree has leaves. Empty when nothing has grown yet.
	Ref<ArrayMesh> build_mesh() const;

	void set_seed(int in_seed);
	int get_seed() const { return shape.seed; }
	void set_trunk_height(float in_height_arg);
	float get_trunk_height() const { return shape.trunk_height; }
	void set_trunk_radius(float in_radius);
	float get_trunk_radius() const { return shape.trunk_radius; }
	void set_taper(float in_taper);
	float get_taper() const { return shape.taper; }
	void set_radial_segments(int in_segments);
	int get_radial_segments() const { return shape.radial_segments; }
	void set_length_segments(int in_segments);
	int get_length_segments() const { return shape.length_segments; }
	void set_branch_levels(int in_levels);
	int get_branch_levels() const { return shape.branch_levels; }
	void set_branches_per_level(int in_count);
	int get_branches_per_level() const { return shape.branches_per_level; }
	void set_branch_length_ratio(float in_ratio);
	float get_branch_length_ratio() const { return shape.branch_length_ratio; }
	void set_spread(float in_degrees);
	float get_spread() const { return shape.spread; }
	void set_droop(float in_droop);
	float get_droop() const { return shape.droop; }
	void set_wobble(float in_wobble);
	float get_wobble() const { return shape.wobble; }
	void set_leaves_enabled(bool in_enabled);
	bool get_leaves_enabled() const { return shape.leaves_enabled; }
	void set_leaves_per_branch(int in_count);
	int get_leaves_per_branch() const { return shape.leaves_per_branch; }
	void set_leaf_size(float in_size_arg);
	float get_leaf_size() const { return shape.leaf_size; }
	void set_growth(float in_growth);
	float get_growth() const { return shape.growth; }

	void set_trunk_material(const Ref<Material> &in_material);
	Ref<Material> get_trunk_material() const { return trunk_material; }
	void set_leaf_material(const Ref<Material> &in_material);
	Ref<Material> get_leaf_material() const { return leaf_material; }
};
