/**************************************************************************/
/*  voxel_terrain_3d.h                                                    */

#pragma once

#include "voxel_field.h"
#include "voxel_generator.h"
#include "voxel_mesher.h"

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/error/error_list.h"
#include "scene/resources/material.h"
#include "scene/spatial/entity_spatial.h"

class ArrayMesh;
class MeshInstance3D;
class StaticBody3D;

// Ground that can have caves and overhangs, made from a signed distance field in chunks of
// 16 cubed voxels. Chunks are generated from the seed around the viewer, meshed and given
// collision near the viewer, and dropped again when it moves on. A brush adds or carves a ball,
// a box or a capsule, and undo gives back the chunks it changed. Only the chunks a brush changed
// are kept when they leave the view and written by `save_edits`.
// A frame makes at most `generate_per_frame` chunks and `mesh_per_frame` meshes, and does nothing
// when the viewer has not moved to another chunk. Do not scale the entity: use `voxel_size`.
class VoxelTerrain3D final : public Entity3D {
	ORBLIT_CLASS(VoxelTerrain3D, Entity3D);

public:
	enum EditMode {
		EDIT_ADD,
		EDIT_CARVE,
	};
	// A brush at most this many voxels across keeps the chunks one edit generates in the hundreds.
	static constexpr float MAX_BRUSH_VOXELS = 64.0f;

private:
	static_assert(int(EDIT_ADD) == int(VoxelField::ADD) && int(EDIT_CARVE) == int(VoxelField::CARVE));

	struct ChunkView {
		MeshInstance3D *mesh = nullptr;
		StaticBody3D *body = nullptr; // A child of the mesh, so a mesh frees it.
	};

	VoxelField field;
	VoxelMesher mesher;
	VoxelGeneratorSettings generator_settings;
	VoxelGenerator generator{ VoxelGeneratorSettings() };
	Ref<Material> material;
	HashMap<Vector3i, ChunkView> views; // A chunk with a view and no mesh has no surface.
	HashSet<Vector3i> stale; // Chunks whose mesh no longer matches their samples.
	LocalVector<Vector3i> view_order; // Offsets from the viewer, nearest first.
	LocalVector<VoxelEdit> undo_stack;
	LocalVector<VoxelEdit> redo_stack;
	LocalVector<Vector3i> scratch;
	LocalVector<int16_t> padded;
	Vector3i viewer_chunk;
	bool settled = false;
	bool evict_pending = false;

	float voxel_size = 1.0f;
	int view_distance = 4;
	int view_height = 2;
	int collision_distance = 1;
	int generate_per_frame = 4;
	int mesh_per_frame = 2;
	int max_undo = 32;

	void rebuild_order();
	void restart_generation();
	bool is_within(const Vector3i &p_chunk, int p_distance, int p_height) const;
	bool is_near(const Vector3i &p_chunk) const;
	bool generate_missing();
	void generate_range(const Vector3i &p_first, const Vector3i &p_last);
	bool refresh_views();
	bool needs_refresh(const Vector3i &p_chunk) const;
	void refresh_chunk(const Vector3i &p_chunk);
	void evict();
	void free_view(ChunkView &r_view);
	void remove_view(const Vector3i &p_chunk);
	void mark_stale(const Vector3i &p_first, const Vector3i &p_last);
	void apply_edit(const VoxelShape &p_shape, EditMode p_mode);
	void step_history(LocalVector<VoxelEdit> &r_from, LocalVector<VoxelEdit> &r_to);
	Vector3 to_voxels(const Vector3 &p_world) const;
	MeshInstance3D *make_mesh_instance(const Vector3i &p_chunk, const VoxelMesher::Output &p_mesh);
	StaticBody3D *make_body(const VoxelMesher::Output &p_mesh);

protected:
	void _notification(int p_what);
	static void register_members();

public:
	void set_voxel_size(float p_meters);
	float get_voxel_size() const { return voxel_size; }
	void set_view_distance(int p_chunks);
	int get_view_distance() const { return view_distance; }
	void set_view_height(int p_chunks);
	int get_view_height() const { return view_height; }
	void set_collision_distance(int p_chunks);
	int get_collision_distance() const { return collision_distance; }
	void set_generate_per_frame(int p_chunks) { generate_per_frame = MAX(p_chunks, 1); }
	int get_generate_per_frame() const { return generate_per_frame; }
	void set_mesh_per_frame(int p_meshes) { mesh_per_frame = MAX(p_meshes, 1); }
	int get_mesh_per_frame() const { return mesh_per_frame; }
	void set_max_undo(int p_edits);
	int get_max_undo() const { return max_undo; }
	void set_material(const Ref<Material> &p_material);
	Ref<Material> get_material() const { return material; }

	void set_seed(int p_seed);
	int get_seed() const { return generator_settings.seed; }
	void set_base_height(float p_voxels);
	float get_base_height() const { return generator_settings.base_height; }
	void set_height_scale(float p_voxels);
	float get_height_scale() const { return generator_settings.height_scale; }
	void set_noise_frequency(float p_frequency);
	float get_noise_frequency() const { return generator_settings.frequency; }
	void set_cave_size(float p_size);
	float get_cave_size() const { return generator_settings.cave_size; }

	// Does one frame of streaming around a world point. The terrain does this itself each frame
	// around the active camera, or around its own origin when there is no camera.
	void update_streaming(const Vector3 &p_viewer);
	bool is_streaming_complete() const { return settled; }

	void edit_ball(const Vector3 &p_center, float p_radius, EditMode p_mode);
	void edit_box(const Vector3 &p_center, const Vector3 &p_half_extents, EditMode p_mode);
	void edit_capsule(const Vector3 &p_from, const Vector3 &p_to, float p_radius, EditMode p_mode);
	void undo();
	void redo();
	int get_undo_count() const { return undo_stack.size(); }
	int get_redo_count() const { return redo_stack.size(); }

	// The distance to the surface in meters, negative in the ground. NaN where no chunk is loaded.
	float get_distance_at(const Vector3 &p_world_point) const;
	int get_chunk_count() const { return field.get_chunk_count(); }
	int get_edited_chunk_count() const { return field.count_edited_chunks(); }
	int get_mesh_count() const;
	int get_body_count() const;
	int64_t get_memory_bytes() const;

	Error save_edits(const String &p_path) const;
	Error load_edits(const String &p_path);

	VoxelTerrain3D();
};

VARIANT_ENUM_CAST(VoxelTerrain3D::EditMode);
