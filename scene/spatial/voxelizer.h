/**************************************************************************/
/*  voxelizer.h                                                           */

#pragma once

#include "scene/resources/multimesh.h"

class Image;

class Voxelizer {
public:
	enum BakeResult {
		BAKE_RESULT_OK,
		BAKE_RESULT_INVALID_PARAMETER,
		BAKE_RESULT_CANCELLED,
	};

	typedef bool (*BakeStepFunc)(int, int);

private:
	enum : uint32_t {
		CHILD_EMPTY = 0xFFFFFFFF
	};

	struct Cell {
		uint32_t children[8];
		float albedo[3] = {}; //albedo in RGB24
		float emission[3] = {}; //accumulated light in 16:16 fixed point (needs to be integer for moving lights fast)
		float normal[3] = {};
		float alpha = 0.0; //used for upsampling
		uint16_t x = 0;
		uint16_t y = 0;
		uint16_t z = 0;
		uint16_t level = 0;

		Cell() {
			for (int i = 0; i < 8; i++) {
				children[i] = CHILD_EMPTY;
			}
		}
	};

	Vector<Cell> bake_cells;
	int cell_subdiv = 0;

	struct CellSort {
		union {
			uint64_t key = 0;
			struct {
				uint64_t z : 16;
				uint64_t y : 16;
				uint64_t x : 16;
				uint64_t level : 16;
			};
		};

		int32_t index = 0;

		_FORCE_INLINE_ bool operator<(const CellSort &in_cell_sort) const {
			return key < in_cell_sort.key;
		}
	};

	struct MaterialCache {
		//128x128 textures
		Vector<Color> albedo;
		Vector<Color> emission;
	};

	HashMap<Ref<Material>, MaterialCache> material_cache;
	float exposure_normalization = 1.0;
	AABB original_bounds;
	AABB po2_bounds;
	int axis_cell_size[3] = {};

	Transform3D to_cell_space;

	int color_scan_cell_width = 4;
	int bake_texture_size = 128;
	float cell_size = 0.0;

	int max_original_cells = 0;
	int leaf_voxel_count = 0;

	Vector<Color> _get_bake_texture(Ref<Image> in_image_arg, const Color &in_color_mul, const Color &in_color_add);
	MaterialCache _get_material_cache(Ref<Material> in_material);

	void _plot_face(int in_idx_arg, int in_level, int in_x_arg, int in_y_arg, int in_z, const Vector3 *in_vtx, const Vector3 *in_normal, const Vector2 *in_uv, const MaterialCache &in_material, const AABB &in_aabb_arg);
	void _fixup_plot(int in_idx_arg, int in_level);
	void _debug_mesh(int in_idx_arg, int in_level, const AABB &in_aabb_arg, Ref<MultiMesh> &in_multimesh, int &idx);

	bool sorted = false;
	void _sort();

public:
	void begin_bake(int in_subdiv, const AABB &in_bounds_arg, float in_exposure_normalization);
	int get_bake_steps(Ref<Mesh> &in_mesh) const;
	BakeResult plot_mesh(const Transform3D &in_xform, Ref<Mesh> &in_mesh, const Vector<Ref<Material>> &in_materials, const Ref<Material> &in_override_material, BakeStepFunc in_bake_step_function);
	void end_bake();

	int get_voxel_gi_octree_depth() const;
	Vector3i get_voxel_gi_octree_size() const;
	int get_voxel_gi_cell_count() const;
	Vector<uint8_t> get_voxel_gi_octree_cells() const;
	Vector<uint8_t> get_voxel_gi_data_cells() const;
	Vector<int> get_voxel_gi_level_cell_count() const;
	BakeResult get_sdf_3d_image(Vector<uint8_t> &out_image_arg, BakeStepFunc in_bake_step_function) const;

	Ref<MultiMesh> create_debug_multimesh();

	Transform3D get_to_cell_space_xform() const;
	Voxelizer();
};
