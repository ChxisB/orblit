/**************************************************************************/
/*  voxel_terrain_3d.h                                                    */

#pragma once

#include "voxel_field.h"
#include "voxel_generator.h"
#include "voxel_lod.h"
#include "voxel_mesher.h"
#include "voxel_palette.h"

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
// when the viewer has not moved to another chunk. Past the view, `lod_levels` levels of coarser
// ground are drawn without collision. A coarse mesh comes from the generator and the edited chunks,
// holds no chunk, and is made once the view is complete, `generate_per_frame` cells a frame.
// `STYLE_LOW_POLY` draws every triangle flat, with a color from the palette, and `jitter` moves the
// vertices so the facets are not on a grid. Collision follows the mesh that is drawn.
// Do not scale the entity: use `voxel_size`.
class VoxelTerrain3D final : public Entity3D {
	ORBLIT_CLASS(VoxelTerrain3D, Entity3D);

public:
	enum EditMode {
		EDIT_ADD,
		EDIT_CARVE,
	};
	enum Style {
		STYLE_SMOOTH,
		STYLE_LOW_POLY,
	};
	// A brush at most this many voxels across keeps the chunks one edit generates in the hundreds.
	static constexpr float MAX_BRUSH_VOXELS = 64.0f;

private:
	static_assert(int(EDIT_ADD) == int(VoxelField::ADD) && int(EDIT_CARVE) == int(VoxelField::CARVE));

	struct ChunkView {
		MeshInstance3D *mesh = nullptr;
		StaticBody3D *body = nullptr; // A child of the mesh, so a mesh frees it.
	};

	// The cells a level draws were worked out for these boxes.
	struct LodCache {
		VoxelLodBox box;
		VoxelLodBox inner;
	};

	VoxelField field;
	VoxelMesher mesher;
	VoxelGeneratorSettings generator_settings;
	VoxelGenerator generator{ VoxelGeneratorSettings() };
	Ref<Material> material;
	Ref<Material> drawn_material; // The material, or the vertex color one when a palette colors the faces.
	Ref<StandardMaterial3D> vertex_color_material;
	Style style = STYLE_SMOOTH;
	float jitter = 0.0f;
	VoxelPalette::Options palette_options;
	VoxelPalette palette{ VoxelPalette::Options() };
	HashMap<Vector3i, ChunkView> views; // A chunk with a view and no mesh has no surface.
	HashSet<Vector3i> stale; // Chunks whose mesh no longer matches their samples.
	LocalVector<Vector3i> view_order; // Offsets from the viewer, nearest first.
	VoxelLod lod;
	HashMap<Vector3i, ChunkView> lod_views[VoxelLod::MAX_LEVELS]; // Index 0 is level 1. A view has no body.
	HashSet<Vector3i> lod_stale[VoxelLod::MAX_LEVELS];
	LocalVector<Vector3i> lod_wanted[VoxelLod::MAX_LEVELS];
	LodCache lod_cache[VoxelLod::MAX_LEVELS];
	bool lod_cache_valid = false;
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
	int lod_levels = 0;

	void rebuild_order();
	void restart_generation();
	bool is_within(const Vector3i &in_chunk, int in_distance, int in_height_arg) const;
	bool is_near(const Vector3i &in_chunk) const;
	bool generate_missing();
	void generate_range(const Vector3i &in_first, const Vector3i &in_last);
	bool refresh_views();
	bool needs_refresh(const Vector3i &in_chunk) const;
	void refresh_chunk(const Vector3i &in_chunk);
	void evict();
	void free_view(ChunkView &out_view);
	void remove_view(const Vector3i &in_chunk);
	void mark_stale(const Vector3i &in_first, const Vector3i &in_last);
	void mark_all_stale();
	void update_lod_lists();
	void prune_lod(int in_level);
	void clear_lod();
	bool refresh_lod();
	bool needs_lod_refresh(const VoxelLodCell &in_cell) const;
	void build_lod_cell(const VoxelLodCell &in_cell);
	VoxelMeshStyle make_style(const Vector3i &in_cell_origin) const;
	bool is_colored() const { return style == STYLE_LOW_POLY && palette_options.gradient.is_valid(); }
	void apply_material();
	void restyle();
	void refresh_low_poly_look();
	void palette_changed();
	void apply_edit(const VoxelShape &in_shape, EditMode in_mode);
	void step_history(LocalVector<VoxelEdit> &out_from, LocalVector<VoxelEdit> &out_to);
	Vector3 to_voxels(const Vector3 &in_world) const;
	MeshInstance3D *make_mesh_instance(const Vector3 &in_position, const VoxelMesher::Output &in_mesh);
	StaticBody3D *make_body(const VoxelMesher::Output &in_mesh);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_voxel_size(float in_meters);
	float get_voxel_size() const { return voxel_size; }
	void set_view_distance(int in_chunks);
	int get_view_distance() const { return view_distance; }
	void set_view_height(int in_chunks);
	int get_view_height() const { return view_height; }
	void set_collision_distance(int in_chunks);
	int get_collision_distance() const { return collision_distance; }
	void set_generate_per_frame(int in_chunks) { generate_per_frame = MAX(in_chunks, 1); }
	int get_generate_per_frame() const { return generate_per_frame; }
	void set_mesh_per_frame(int in_meshes) { mesh_per_frame = MAX(in_meshes, 1); }
	int get_mesh_per_frame() const { return mesh_per_frame; }
	void set_max_undo(int in_edits);
	int get_max_undo() const { return max_undo; }
	// Levels of coarser ground past the view, each twice as wide as the one before and meshed from
	// samples twice as far apart. 0 draws only the view.
	void set_lod_levels(int in_levels);
	int get_lod_levels() const { return lod_levels; }
	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const { return material; }

	// Smooth is the surface that is meshed from the field. Low poly flattens it into triangles.
	void set_style(Style in_style);
	Style get_style() const { return style; }
	// How far low poly vertices move, in voxels, from 0 to 1. A value that is not finite is ignored.
	void set_jitter(float in_voxels);
	float get_jitter() const { return jitter; }
	// The colors of a low poly terrain by height. With no gradient the faces have no color. The
	// terrain meshes again when the gradient changes.
	void set_palette(const Ref<Gradient> &in_gradient);
	Ref<Gradient> get_palette() const { return palette_options.gradient; }
	// A value that is not finite is ignored.
	void set_palette_min_height(float in_meters);
	float get_palette_min_height() const { return palette_options.min_height; }
	void set_palette_max_height(float in_meters);
	float get_palette_max_height() const { return palette_options.max_height; }
	void set_cliff_color(const Color &in_color);
	Color get_cliff_color() const { return palette_options.cliff_color; }
	// The angle from level ground, 0 to 90 degrees, past which a face takes the cliff color.
	void set_cliff_slope(float in_degrees);
	float get_cliff_slope() const { return palette_options.cliff_slope; }

	void set_seed(int in_seed);
	int get_seed() const { return generator_settings.seed; }
	void set_base_height(float in_voxels);
	float get_base_height() const { return generator_settings.base_height; }
	void set_height_scale(float in_voxels);
	float get_height_scale() const { return generator_settings.height_scale; }
	void set_noise_frequency(float in_frequency);
	float get_noise_frequency() const { return generator_settings.frequency; }
	void set_cave_size(float in_size_arg);
	float get_cave_size() const { return generator_settings.cave_size; }
	// Takes the ground height from a float image in place of noise. A null image gives the noise
	// back. A picture that is not usable is refused and the ground stays as it was.
	void set_height_map(const Ref<Image> &in_image_arg, const Vector2 &in_origin, float in_meters_per_pixel);
	bool has_height_map() const { return !generator_settings.heights.is_empty(); }

	// Does one frame of streaming around a world point. The terrain does this itself each frame
	// around the active camera, or around its own origin when there is no camera.
	void update_streaming(const Vector3 &in_viewer);
	bool is_streaming_complete() const { return settled; }

	void edit_ball(const Vector3 &in_center, float in_radius, EditMode in_mode);
	void edit_box(const Vector3 &in_center, const Vector3 &in_half_extents, EditMode in_mode);
	void edit_capsule(const Vector3 &in_from, const Vector3 &in_to, float in_radius, EditMode in_mode);
	void undo();
	void redo();
	int get_undo_count() const { return undo_stack.size(); }
	int get_redo_count() const { return redo_stack.size(); }

	// The distance to the surface in meters, negative in the ground. NaN where no chunk is loaded.
	float get_distance_at(const Vector3 &in_world_point) const;
	// The first point where a ray enters the ground, as `hit`, `position`, `normal` and `distance`,
	// in world meters. A ray that starts in the ground hits at distance 0. `hit` is false when the
	// ray reaches `max_distance` or a chunk that is not loaded, and then holds no other key.
	Dictionary raycast(const Vector3 &in_from, const Vector3 &in_direction, float in_max_distance) const;
	int get_chunk_count() const { return field.get_chunk_count(); }
	int get_edited_chunk_count() const { return field.count_edited_chunks(); }
	int get_mesh_count() const;
	int get_lod_mesh_count() const;
	int get_body_count() const;
	int64_t get_memory_bytes() const;

	Error save_edits(const String &in_path) const;
	Error load_edits(const String &in_path);

	VoxelTerrain3D();
};

DECLARE_VARIANT_ENUM(VoxelTerrain3D::EditMode);
DECLARE_VARIANT_ENUM(VoxelTerrain3D::Style);
