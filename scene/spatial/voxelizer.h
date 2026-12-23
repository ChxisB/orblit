/**************************************************************************/
/*  voxelizer.h                                                           */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/plane.h"
#include "scene/resources/multimesh.h"

class BaseMaterial3D;
class Image;

// Turns triangle meshes into a sparse octree of colored voxels, and a distance field over it.
class Voxelizer {
public:
	enum BakeResult {
		BAKE_RESULT_OK,
		BAKE_RESULT_INVALID_PARAMETER,
		BAKE_RESULT_CANCELLED,
	};

	typedef bool (*BakeStepFunc)(int, int);

private:
	static constexpr uint32_t CHILD_EMPTY = 0xFFFFFFFF;
	// Each face is sampled on a grid of this many columns a side, and textures are read at this size.
	static constexpr int SCAN_COLUMNS = 4;
	static constexpr int TEXTURE_SIZE = 128;

	// What triangles add up to in one cell.
	struct Sample {
		Color albedo = Color(0, 0, 0, 0);
		Color emission = Color(0, 0, 0, 0);
		Vector3 normal;
		float alpha = 0.0; // How much of the cell is covered.

		void add(const Sample &in_other);
		void scale(float in_factor);
	};

	struct Cell {
		Sample value;
		uint32_t children[8] = { CHILD_EMPTY, CHILD_EMPTY, CHILD_EMPTY, CHILD_EMPTY, CHILD_EMPTY, CHILD_EMPTY, CHILD_EMPTY, CHILD_EMPTY };
		uint16_t x = 0;
		uint16_t y = 0;
		uint16_t z = 0;
		uint16_t level = 0;
	};

	struct MaterialCache {
		Vector<Color> albedo;
		Vector<Color> emission;
	};

	struct Face {
		Vector3 vertices[3];
		Vector3 normals[3];
		Vector2 uvs[3];
		Plane plane;
		int axis = 0; // The axis the face is most square to.
		const MaterialCache *material = nullptr;

		void interpolate(const Vector3 &in_point, Vector2 &r_uv, Vector3 &r_normal) const;
	};

	struct Progress {
		BakeStepFunc report = nullptr;
		int current = 0;
		int total = 0;

		// Counts one face, and returns false once the caller asks to stop.
		[[nodiscard]] bool advance();
	};

	LocalVector<Cell> cells;
	int cell_subdiv = 0;
	int leaf_voxel_count = 0;
	bool sorted = false;

	HashMap<Ref<Material>, MaterialCache> material_cache;
	float exposure_normalization = 1.0;
	AABB original_bounds;
	AABB po2_bounds; // The original bounds, widened to the cube the octree covers.
	int axis_cell_size[3] = {};
	Transform3D to_cell_space;

	static Vector<Color> _get_bake_texture(const Ref<Image> &in_image, const Color &in_color_mul, const Color &in_color_add);
	static Vector<Color> _bake_albedo(const Ref<BaseMaterial3D> &in_material);
	Vector<Color> _bake_emission(const Ref<BaseMaterial3D> &in_material) const;
	const MaterialCache &_get_material_cache(const Ref<Material> &in_material);

	bool _plot_surface(const Array &in_arrays, const Transform3D &in_xform, const MaterialCache &in_material, Progress &io_progress);
	void _plot_face(uint32_t in_cell, const Vector3i &in_position, const Face &in_face, const AABB &in_aabb);
	uint32_t _ensure_child(uint32_t in_parent, int in_octant, const Vector3i &in_position);
	static Sample _sample_point(const Face &in_face, const Vector3 &in_point);
	static Sample _sample_cell(const Face &in_face, const AABB &in_aabb);

	void _sort();
	void _fixup_plot(uint32_t in_cell);
	void _place_debug_cubes(uint32_t in_cell, const AABB &in_aabb, const Ref<MultiMesh> &in_multimesh, int &io_count) const;

public:
	void begin_bake(int in_subdiv, const AABB &in_bounds, float in_exposure_normalization);
	int get_bake_steps(Ref<Mesh> &in_mesh) const;
	BakeResult plot_mesh(const Transform3D &in_xform, Ref<Mesh> &in_mesh, const Vector<Ref<Material>> &in_materials, const Ref<Material> &in_override_material, BakeStepFunc in_bake_step_function);
	void end_bake();

	int get_voxel_gi_octree_depth() const;
	Vector3i get_voxel_gi_octree_size() const;
	int get_voxel_gi_cell_count() const;
	Vector<uint8_t> get_voxel_gi_octree_cells() const;
	Vector<uint8_t> get_voxel_gi_data_cells() const;
	Vector<int> get_voxel_gi_level_cell_count() const;
	BakeResult get_sdf_3d_image(Vector<uint8_t> &r_image, BakeStepFunc in_bake_step_function) const;

	Ref<MultiMesh> create_debug_multimesh() const;

	Transform3D get_to_cell_space_xform() const;
};
