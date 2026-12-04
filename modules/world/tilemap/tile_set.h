/**************************************************************************/
/*  tile_set.h                                                            */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/rb_map.h"
#include "core/containers/rb_set.h"
#include "core/containers/span.h"
#include "core/io/resource.h"
#include "core/object/object.h"
#include "scene/planar/light_occluder_planar.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/physics_material.h"
#include "scene/resources/prefab.h"
#include "scene/stage/canvas_item.h"

#ifndef PHYSICS_PLANAR_DISABLED
#include "scene/resources/planar/convex_polygon_shape_planar.h"
#endif // PHYSICS_PLANAR_DISABLED

#ifndef NAVIGATION_PLANAR_DISABLED
#include "scene/resources/planar/navigation_polygon.h"
#endif // NAVIGATION_PLANAR_DISABLED

class ArrayMesh;
class TileSetSource;
class TileSetAtlasSource;
class TileData;

union TileMapCell {
	struct {
		int16_t source_id;
		int16_t coord_x;
		int16_t coord_y;
		int16_t alternative_tile;
	};

	uint64_t _u64t;

	static uint32_t hash(const TileMapCell &in_hash) {
		return hash_one_uint64(in_hash._u64t);
	}

	TileMapCell(int in_source_id = -1, Vector2i in_atlas_coords = Vector2i(-1, -1), int in_alternative_tile = -1) { // default are INVALID_SOURCE, INVALID_ATLAS_COORDS, INVALID_TILE_ALTERNATIVE
		source_id = in_source_id;
		set_atlas_coords(in_atlas_coords);
		alternative_tile = in_alternative_tile;
	}

	Vector2i get_atlas_coords() const {
		return Vector2i(coord_x, coord_y);
	}

	void set_atlas_coords(const Vector2i &out_coords) {
		coord_x = out_coords.x;
		coord_y = out_coords.y;
	}

	bool operator<(const TileMapCell &in_other) const {
		if (source_id == in_other.source_id) {
			if (coord_x == in_other.coord_x) {
				if (coord_y == in_other.coord_y) {
					return alternative_tile < in_other.alternative_tile;
				} else {
					return coord_y < in_other.coord_y;
				}
			} else {
				return coord_x < in_other.coord_x;
			}
		} else {
			return source_id < in_other.source_id;
		}
	}

	bool operator!=(const TileMapCell &in_other) const {
		return !(source_id == in_other.source_id && coord_x == in_other.coord_x && coord_y == in_other.coord_y && alternative_tile == in_other.alternative_tile);
	}
	bool operator==(const TileMapCell &in_other) const {
		return source_id == in_other.source_id && coord_x == in_other.coord_x && coord_y == in_other.coord_y && alternative_tile == in_other.alternative_tile;
	}
};

class TileMapPattern : public Resource {
	ORBLIT_CLASS(TileMapPattern, Resource);

	Size2i size;
	HashMap<Vector2i, TileMapCell> pattern;

	void _set_tile_data(const Vector<int> &in_data_arg);
	Vector<int> _get_tile_data() const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	static void register_members();

public:
	void set_cell(const Vector2i &in_coords, int in_source_id, const Vector2i in_atlas_coords, int in_alternative_tile = 0);
	bool has_cell(const Vector2i &in_coords) const;
	void remove_cell(const Vector2i &in_coords, bool in_update_size = true);
	int get_cell_source_id(const Vector2i &in_coords) const;
	Vector2i get_cell_atlas_coords(const Vector2i &in_coords) const;
	int get_cell_alternative_tile(const Vector2i &in_coords) const;

	const HashMap<Vector2i, TileMapCell> &get_pattern() const { return pattern; }
	TypedArray<Vector2i> get_used_cells() const;

	Size2i get_size() const;
	void set_size(const Size2i &in_size_arg);
	bool is_empty() const;

	void clear();
};

struct TileGrid;

class TileSet : public Resource {
	ORBLIT_CLASS(TileSet, Resource);

public:
	static const int INVALID_SOURCE; // -1;

	enum CellNeighbor {
		CELL_NEIGHBOR_RIGHT_SIDE = 0,
		CELL_NEIGHBOR_RIGHT_CORNER,
		CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE,
		CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER,
		CELL_NEIGHBOR_BOTTOM_SIDE,
		CELL_NEIGHBOR_BOTTOM_CORNER,
		CELL_NEIGHBOR_BOTTOM_LEFT_SIDE,
		CELL_NEIGHBOR_BOTTOM_LEFT_CORNER,
		CELL_NEIGHBOR_LEFT_SIDE,
		CELL_NEIGHBOR_LEFT_CORNER,
		CELL_NEIGHBOR_TOP_LEFT_SIDE,
		CELL_NEIGHBOR_TOP_LEFT_CORNER,
		CELL_NEIGHBOR_TOP_SIDE,
		CELL_NEIGHBOR_TOP_CORNER,
		CELL_NEIGHBOR_TOP_RIGHT_SIDE,
		CELL_NEIGHBOR_TOP_RIGHT_CORNER,
		CELL_NEIGHBOR_MAX,
	};

	static const char *CELL_NEIGHBOR_ENUM_TO_TEXT[];

	enum TerrainMode {
		TERRAIN_MODE_MATCH_CORNERS_AND_SIDES = 0,
		TERRAIN_MODE_MATCH_CORNERS,
		TERRAIN_MODE_MATCH_SIDES,
	};

	enum TileShape {
		TILE_SHAPE_SQUARE,
		TILE_SHAPE_ISOMETRIC,
		TILE_SHAPE_HALF_OFFSET_SQUARE,
		TILE_SHAPE_HEXAGON,
	};

	enum TileLayout {
		TILE_LAYOUT_STACKED,
		TILE_LAYOUT_STACKED_OFFSET,
		TILE_LAYOUT_STAIRS_RIGHT,
		TILE_LAYOUT_STAIRS_DOWN,
		TILE_LAYOUT_DIAMOND_RIGHT,
		TILE_LAYOUT_DIAMOND_DOWN,
	};

	enum TileOffsetAxis {
		TILE_OFFSET_AXIS_HORIZONTAL,
		TILE_OFFSET_AXIS_VERTICAL,
	};

	struct PrefabSource {
		Ref<Prefab> scene;
		Vector2 offset;
	};

	class TerrainsPattern {
		bool valid = false;
		int terrain = -1;
		int bits[TileSet::CELL_NEIGHBOR_MAX] = {};
		bool is_valid_bit[TileSet::CELL_NEIGHBOR_MAX] = {};

		int not_empty_terrains_count = 0;

	public:
		bool is_valid() const;
		bool is_erase_pattern() const;

		bool operator<(const TerrainsPattern &in_terrains_pattern) const;
		bool operator==(const TerrainsPattern &in_terrains_pattern) const;
		bool operator!=(const TerrainsPattern &in_terrains_pattern) const {
			return !operator==(in_terrains_pattern);
		}

		void set_terrain(int in_terrain);
		int get_terrain() const;

		void set_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit, int in_terrain);
		int get_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit) const;

		void from_array(Array in_terrains);
		Array as_array() const;

		TerrainsPattern(const TileSet *in_tile_set, int in_terrain_set);
		TerrainsPattern() {}
	};

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;

#ifdef TOOLS_ENABLED
	virtual uint32_t hash_edited_version_for_preview() const override { return 0; } // Not using preview, so disable it for performance.
#endif

private:
	// --- TileSet data ---
	// Basic shape and layout.
	TileShape tile_shape = TILE_SHAPE_SQUARE;
	TileLayout tile_layout = TILE_LAYOUT_STACKED;
	TileOffsetAxis tile_offset_axis = TILE_OFFSET_AXIS_HORIZONTAL;
	Size2i tile_size = Size2i(16, 16); //Size2(64, 64);

	// Rendering.
	bool uv_clipping = false;
	struct OcclusionLayer {
		uint32_t light_mask = 1;
		bool sdf_collision = false;
	};
	Vector<OcclusionLayer> occlusion_layers;

	Ref<ArrayMesh> tile_lines_mesh;
	Ref<ArrayMesh> tile_filled_mesh;
	mutable bool tile_meshes_dirty = true;

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics
	struct PhysicsLayer {
		uint32_t collision_layer = 1;
		uint32_t collision_mask = 1;
		real_t collision_priority = 1.0;
		Ref<PhysicsMaterial> physics_material;
	};
	Vector<PhysicsLayer> physics_layers;
#endif // PHYSICS_PLANAR_DISABLED

	// Terrains
	struct Terrain {
		String name;
		Color color;
	};
	struct TerrainSet {
		TerrainMode mode = TERRAIN_MODE_MATCH_CORNERS_AND_SIDES;
		Vector<Terrain> terrains;
	};
	Vector<TerrainSet> terrain_sets;

	HashMap<TerrainMode, Ref<ArrayMesh>> terrain_meshes;
	HashMap<TerrainMode, HashMap<CellNeighbor, Ref<ArrayMesh>>> terrain_peering_bits_meshes;
	bool terrain_bits_meshes_dirty = true;

	LocalVector<RBMap<TileSet::TerrainsPattern, RBSet<TileMapCell>>> per_terrain_pattern_tiles; // Cached data.
	bool terrains_cache_dirty = true;
	void _update_terrains_cache();

	// Navigation
	struct NavigationLayer {
		uint32_t layers = 1;
	};
	Vector<NavigationLayer> navigation_layers;

	// CustomData
	struct CustomDataLayer {
		String name;
		Variant::Type type = Variant::NIL;
	};
	Vector<CustomDataLayer> custom_data_layers;
	HashMap<String, int> custom_data_layers_by_name;

	// Per Atlas source data.
	HashMap<int, Ref<TileSetSource>> sources;
	Vector<int> source_ids;
	int next_source_id = 0;
	// ---------------------

	LocalVector<Ref<TileMapPattern>> patterns;

	void _compute_next_source_id();
	void _source_changed();

	// Tile proxies
	RBMap<int, int> source_level_proxies;
	RBMap<Array, Array> coords_level_proxies;
	RBMap<Array, Array> alternative_level_proxies;

	// Helpers
	TileGrid _grid() const;
	void _rebuild_terrain_meshes();
	void _rebuild_tile_meshes() const;

	// Terrain cache and icons.
	struct TerrainIcon;
	void _cache_atlas_terrains(int in_source_id, const TileSetAtlasSource &in_atlas);
	void _cache_tile_terrains(const TileMapCell &in_cell, const TileData &in_data);
	void _cache_empty_terrains();
	double _get_terrain_cell_weight(const TileMapCell &in_cell) const;
	LocalVector<int> _score_terrains(const TileData &in_data, int in_terrain_set) const;
	bool _try_rank_tile_icon(const TileSetAtlasSource &in_atlas, const Vector2i &in_coords, const TileData &in_data, LocalVector<LocalVector<TerrainIcon>> &io_best) const;
	bool _try_rank_atlas_icons(const TileSetAtlasSource &in_atlas, LocalVector<LocalVector<TerrainIcon>> &io_best) const;

	// Tile proxies.
	bool _get_tile_proxies(const String &in_level, Variant &out_ret) const;
	LocalVector<Array> _find_restored_proxies(const RBMap<Array, Array> &in_proxies) const;

protected:
	static void register_members();

public:
	// --- Accessors for TileSet data ---

	// -- Shape and layout --
	void set_tile_shape(TileShape in_shape);
	TileShape get_tile_shape() const;
	void set_tile_layout(TileLayout in_layout);
	TileLayout get_tile_layout() const;
	void set_tile_offset_axis(TileOffsetAxis in_alignment);
	TileOffsetAxis get_tile_offset_axis() const;
	void set_tile_size(Size2i in_size_arg);
	Size2i get_tile_size() const;

	// -- Sources management --
	int get_next_source_id() const;
	int get_source_count() const;
	int get_source_id(int in_index) const;
	int add_source(Ref<TileSetSource> in_tile_set_source, int in_source_id_override = -1);
	void set_source_id(int in_source_id, int in_new_id);
	void remove_source(int in_source_id);
	void remove_source_ptr(TileSetSource *in_tile_set_source); // Not exposed
	bool has_source(int in_source_id) const;
	Ref<TileSetSource> get_source(int in_source_id) const;

	// Rendering
	void set_uv_clipping(bool in_uv_clipping);
	bool is_uv_clipping() const;

	int get_occlusion_layers_count() const;
	void add_occlusion_layer(int in_index = -1);
	void move_occlusion_layer(int in_from_index, int in_to_pos);
	void remove_occlusion_layer(int in_index);
	void set_occlusion_layer_light_mask(int in_layer_index, int in_light_mask);
	int get_occlusion_layer_light_mask(int in_layer_index) const;
	void set_occlusion_layer_sdf_collision(int in_layer_index, bool in_sdf_collision);
	bool get_occlusion_layer_sdf_collision(int in_layer_index) const;

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics
	int get_physics_layers_count() const;
	void add_physics_layer(int in_index = -1);
	void move_physics_layer(int in_from_index, int in_to_pos);
	void remove_physics_layer(int in_index);
	void set_physics_layer_collision_layer(int in_layer_index, uint32_t in_layer);
	uint32_t get_physics_layer_collision_layer(int in_layer_index) const;
	void set_physics_layer_collision_mask(int in_layer_index, uint32_t in_mask_arg);
	uint32_t get_physics_layer_collision_mask(int in_layer_index) const;
	void set_physics_layer_collision_priority(int in_layer_index, real_t in_priority);
	real_t get_physics_layer_collision_priority(int in_layer_index) const;
	void set_physics_layer_physics_material(int in_layer_index, Ref<PhysicsMaterial> in_physics_material);
	Ref<PhysicsMaterial> get_physics_layer_physics_material(int in_layer_index) const;
#endif // PHYSICS_PLANAR_DISABLED

	// Terrain sets
	int get_terrain_sets_count() const;
	void add_terrain_set(int in_index = -1);
	void move_terrain_set(int in_from_index, int in_to_pos);
	void remove_terrain_set(int in_index);
	void set_terrain_set_mode(int in_terrain_set, TerrainMode in_terrain_mode);
	TerrainMode get_terrain_set_mode(int in_terrain_set) const;

	// Terrains
	int get_terrains_count(int in_terrain_set) const;
	void add_terrain(int in_terrain_set, int in_index = -1);
	void move_terrain(int in_terrain_set, int in_from_index, int in_to_pos);
	void remove_terrain(int in_terrain_set, int in_index);
	void clear_terrains(int in_terrain_set);
	void set_terrain_name(int in_terrain_set, int in_terrain_index, String in_name_arg);
	String get_terrain_name(int in_terrain_set, int in_terrain_index) const;
	void set_terrain_color(int in_terrain_set, int in_terrain_index, Color in_color);
	Color get_terrain_color(int in_terrain_set, int in_terrain_index) const;
	bool is_valid_terrain_peering_bit_for_mode(TileSet::TerrainMode in_terrain_mode, TileSet::CellNeighbor in_peering_bit) const;
	bool is_valid_terrain_peering_bit(int in_terrain_set, TileSet::CellNeighbor in_peering_bit) const;

#ifndef NAVIGATION_PLANAR_DISABLED
	// Navigation
	int get_navigation_layers_count() const;
	void add_navigation_layer(int in_index = -1);
	void move_navigation_layer(int in_from_index, int in_to_pos);
	void remove_navigation_layer(int in_index);
	void set_navigation_layer_layers(int in_layer_index, uint32_t in_layers);
	uint32_t get_navigation_layer_layers(int in_layer_index) const;
	void set_navigation_layer_layer_value(int in_layer_index, int in_layer_number, bool in_value);
	bool get_navigation_layer_layer_value(int in_layer_index, int in_layer_number) const;
#endif // NAVIGATION_PLANAR_DISABLED

	// Custom data
	int get_custom_data_layers_count() const;
	void add_custom_data_layer(int in_index = -1);
	void move_custom_data_layer(int in_from_index, int in_to_pos);
	void remove_custom_data_layer(int in_index);
	int get_custom_data_layer_by_name(String in_value) const;
	void set_custom_data_layer_name(int in_layer_id, String in_value);
	bool has_custom_data_layer_by_name(const String &in_value) const;
	String get_custom_data_layer_name(int in_layer_id) const;
	void set_custom_data_layer_type(int in_layer_id, Variant::Type in_value);
	Variant::Type get_custom_data_layer_type(int in_layer_id) const;

	// Tiles proxies.
	void set_source_level_tile_proxy(int in_source_from, int in_source_to);
	int get_source_level_tile_proxy(int in_source_from);
	bool has_source_level_tile_proxy(int in_source_from);
	void remove_source_level_tile_proxy(int in_source_from);

	void set_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_source_to, Vector2i in_coords_to);
	Array get_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from);
	bool has_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from);
	void remove_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from);

	void set_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from, int in_source_to, Vector2i in_coords_to, int in_alternative_to);
	Array get_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from);
	bool has_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from);
	void remove_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from);

	Array get_source_level_tile_proxies() const;
	Array get_coords_level_tile_proxies() const;
	Array get_alternative_level_tile_proxies() const;

	Array map_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from) const;

	void cleanup_invalid_tile_proxies();
	void clear_tile_proxies();

	// Patterns.
	int add_pattern(Ref<TileMapPattern> in_pattern, int in_index = -1);
	Ref<TileMapPattern> get_pattern(int in_index);
	void remove_pattern(int in_index);
	int get_patterns_count();

	// Terrains.
	RBSet<TerrainsPattern> get_terrains_pattern_set(int in_terrain_set);
	RBSet<TileMapCell> get_tiles_for_terrains_pattern(int in_terrain_set, TerrainsPattern in_terrain_tile_pattern);
	TileMapCell get_random_tile_from_terrains_pattern(int in_terrain_set, TerrainsPattern in_terrain_tile_pattern);

	// Helpers
	Vector<Vector2> get_tile_shape_polygon() const;
	void draw_tile_shape(CanvasItem *in_canvas_item, Transform2D in_transform, Color in_color, bool in_filled = false, Ref<Texture2D> in_texture = Ref<Texture2D>()) const;

	// Used by TileMap/TileMapLayer
	Vector2 map_to_local(const Vector2i &in_pos_arg) const;
	Vector2i local_to_map(const Vector2 &in_pos_arg) const;
	bool is_existing_neighbor(TileSet::CellNeighbor in_cell_neighbor) const;
	Vector2i get_neighbor_cell(const Vector2i &in_coords, TileSet::CellNeighbor in_cell_neighbor) const;
	TypedArray<Vector2i> get_surrounding_cells(const Vector2i &in_coords) const;
	Vector2i map_pattern(const Vector2i &in_position_in_tilemap, const Vector2i &in_coords_in_pattern, Ref<TileMapPattern> in_pattern) const;
	void draw_cells_outline(CanvasItem *in_canvas_item, const RBSet<Vector2i> &in_cells, Color in_color, Transform2D in_transform = Transform2D()) const;

	Vector<Point2> get_terrain_polygon(int in_terrain_set);
	Vector<Point2> get_terrain_peering_bit_polygon(int in_terrain_set, TileSet::CellNeighbor in_bit);
	void draw_terrains(CanvasItem *in_canvas_item, Transform2D in_transform, const TileData *in_tile_data);
	Vector<Vector<Ref<Texture2D>>> generate_terrains_icons(Size2i in_size_arg);

	// Resource management
	virtual void reset_state() override;

	// Helpers.
	static Vector2i transform_coords_layout(const Vector2i &in_coords, TileSet::TileOffsetAxis in_offset_axis, TileSet::TileLayout in_from_layout, TileSet::TileLayout in_to_layout);

	TileSet();
	~TileSet();
};

class TileSetSource : public Resource {
	ORBLIT_CLASS(TileSetSource, Resource);

protected:
	const TileSet *tile_set = nullptr;

	static void register_members();

public:
	static const Vector2i INVALID_ATLAS_COORDS; // Vector2i(-1, -1);
	static const int INVALID_TILE_ALTERNATIVE; // -1;

	// Not exposed.
	virtual void set_tile_set(const TileSet *in_tile_set);
	TileSet *get_tile_set() const;
	virtual void notify_tile_data_properties_should_change() {}
	virtual void add_occlusion_layer(int in_index) {}
	virtual void move_occlusion_layer(int in_from_index, int in_to_pos) {}
	virtual void remove_occlusion_layer(int in_index) {}
	virtual void add_physics_layer(int in_index) {}
	virtual void move_physics_layer(int in_from_index, int in_to_pos) {}
	virtual void remove_physics_layer(int in_index) {}
	virtual void add_terrain_set(int in_index) {}
	virtual void move_terrain_set(int in_from_index, int in_to_pos) {}
	virtual void remove_terrain_set(int in_index) {}
	virtual void add_terrain(int in_terrain_set, int in_index) {}
	virtual void move_terrain(int in_terrain_set, int in_from_index, int in_to_pos) {}
	virtual void remove_terrain(int in_terrain_set, int in_index) {}
	virtual void add_navigation_layer(int in_index) {}
	virtual void move_navigation_layer(int in_from_index, int in_to_pos) {}
	virtual void remove_navigation_layer(int in_index) {}
	virtual void add_custom_data_layer(int in_index) {}
	virtual void move_custom_data_layer(int in_from_index, int in_to_pos) {}
	virtual void remove_custom_data_layer(int in_index) {}
	virtual void reset_state() override;

	// Tiles.
	virtual int get_tiles_count() const = 0;
	virtual Vector2i get_tile_id(int tile_index) const = 0;
	virtual bool has_tile(Vector2i in_atlas_coords) const = 0;

	// Alternative tiles.
	virtual int get_alternative_tiles_count(const Vector2i in_atlas_coords) const = 0;
	virtual int get_alternative_tile_id(const Vector2i in_atlas_coords, int in_index) const = 0;
	virtual bool has_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_tile) const = 0;
};

class TileSetAtlasSource : public TileSetSource {
	ORBLIT_CLASS(TileSetAtlasSource, TileSetSource);

public:
	enum TileAnimationMode {
		TILE_ANIMATION_MODE_DEFAULT,
		TILE_ANIMATION_MODE_RANDOM_START_TIMES,
		TILE_ANIMATION_MODE_MAX,
	};

	enum TransformBits {
		TRANSFORM_FLIP_H = 1 << 12,
		TRANSFORM_FLIP_V = 1 << 13,
		TRANSFORM_TRANSPOSE = 1 << 14,
	};

	static const int16_t UNTRANSFORM_MASK = ~(TileSetAtlasSource::TRANSFORM_FLIP_H + TileSetAtlasSource::TRANSFORM_FLIP_V + TileSetAtlasSource::TRANSFORM_TRANSPOSE);

private:
	struct TileAlternativesData {
		Vector2i size_in_atlas = Vector2i(1, 1);
		Vector2i texture_offset;

		// Animation
		int animation_columns = 0;
		Vector2i animation_separation;
		real_t animation_speed = 1.0;
		TileSetAtlasSource::TileAnimationMode animation_mode = TILE_ANIMATION_MODE_DEFAULT;
		LocalVector<real_t> animation_frames_durations;

		// Alternatives
		HashMap<int, TileData *> alternatives;
		Vector<int> alternatives_ids;
		int next_alternative_id = 1;
	};

	bool initializing = true;

	Ref<Texture2D> texture;
	Vector2i margins;
	Vector2i separation;
	Size2i texture_region_size = Size2i(16, 16);

	HashMap<Vector2i, TileAlternativesData> tiles;
	Vector<Vector2i> tiles_ids;
	HashMap<Vector2i, Vector2i> _coords_mapping_cache; // Maps any coordinate to the including tile

	TileData *_get_atlas_tile_data(Vector2i in_atlas_coords, int in_alternative_tile);
	const TileData *_get_atlas_tile_data(Vector2i in_atlas_coords, int in_alternative_tile) const;

	void _compute_next_alternative_id(const Vector2i in_atlas_coords);

	void _clear_coords_mapping_cache(Vector2i in_atlas_coords);
	void _create_coords_mapping_cache(Vector2i in_atlas_coords);

	bool use_texture_padding = true;
	Ref<CanvasTexture> padded_texture;
	bool padded_texture_needs_update = false;
	void _queue_update_padded_texture();
	Ref<ImageTexture> _create_padded_image_texture(const Ref<Texture2D> &in_source);
	void _update_padded_texture();
	void _pad_canvas_texture(const CanvasTexture &in_layered);
	void _try_emit_changed();

	// Saved properties.
	struct TileField;
	static Span<TileField> _tile_fields();
	void _list_tile_fields(const Vector2i &in_coords, List<PropertyInfo> *out_list) const;
	bool _set_tile_frame(const Vector2i &in_coords, const Vector<String> &in_path, const Variant &in_value);
	bool _set_alternative_property(const Vector2i &in_coords, const Vector<String> &in_path, const Variant &in_value);
	bool _get_tile_frame(const Vector2i &in_coords, const Vector<String> &in_path, Variant &out_ret) const;
	bool _get_alternative_property(const Vector2i &in_coords, const Vector<String> &in_path, Variant &out_ret) const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	void _notification(int in_notification);
	static void register_members();

public:
	// Not exposed.
	virtual void set_tile_set(const TileSet *in_tile_set) override;
	const TileSet *get_tile_set() const;
	virtual void notify_tile_data_properties_should_change() override;
	virtual void add_occlusion_layer(int in_index) override;
	virtual void move_occlusion_layer(int in_from_index, int in_to_pos) override;
	virtual void remove_occlusion_layer(int in_index) override;
#ifndef PHYSICS_PLANAR_DISABLED
	virtual void add_physics_layer(int in_index) override;
	virtual void move_physics_layer(int in_from_index, int in_to_pos) override;
	virtual void remove_physics_layer(int in_index) override;
#endif // PHYSICS_PLANAR_DISABLED
	virtual void add_terrain_set(int in_index) override;
	virtual void move_terrain_set(int in_from_index, int in_to_pos) override;
	virtual void remove_terrain_set(int in_index) override;
	virtual void add_terrain(int in_terrain_set, int in_index) override;
	virtual void move_terrain(int in_terrain_set, int in_from_index, int in_to_pos) override;
	virtual void remove_terrain(int in_terrain_set, int in_index) override;
#ifndef NAVIGATION_PLANAR_DISABLED
	virtual void add_navigation_layer(int in_index) override;
	virtual void move_navigation_layer(int in_from_index, int in_to_pos) override;
	virtual void remove_navigation_layer(int in_index) override;
#endif // NAVIGATION_PLANAR_DISABLED
	virtual void add_custom_data_layer(int in_index) override;
	virtual void move_custom_data_layer(int in_from_index, int in_to_pos) override;
	virtual void remove_custom_data_layer(int in_index) override;
	virtual void reset_state() override;

	// Base properties.
	void set_texture(Ref<Texture2D> in_texture);
	Ref<Texture2D> get_texture() const;
	void set_margins(Vector2i in_margins);
	Vector2i get_margins() const;
	void set_separation(Vector2i in_separation);
	Vector2i get_separation() const;
	void set_texture_region_size(Vector2i in_tile_size);
	Vector2i get_texture_region_size() const;

	// Padding.
	void set_use_texture_padding(bool in_use_padding);
	bool get_use_texture_padding() const;

	// Base tiles.
	void create_tile(const Vector2i in_atlas_coords, const Vector2i in_size_arg = Vector2i(1, 1));
	void remove_tile(Vector2i in_atlas_coords);
	virtual bool has_tile(Vector2i in_atlas_coords) const override;
	void move_tile_in_atlas(Vector2i in_atlas_coords, Vector2i in_new_atlas_coords = INVALID_ATLAS_COORDS, Vector2i in_new_size = Vector2i(-1, -1));
	Vector2i get_tile_size_in_atlas(Vector2i in_atlas_coords) const;

	virtual int get_tiles_count() const override;
	virtual Vector2i get_tile_id(int in_index) const override;

	bool has_room_for_tile(Vector2i in_atlas_coords, Vector2i in_size_arg, int in_animation_columns, Vector2i in_animation_separation, int in_frames_count, Vector2i in_ignored_tile = INVALID_ATLAS_COORDS) const;
	PackedVector2Array get_tiles_to_be_removed_on_change(Ref<Texture2D> in_texture, Vector2i in_margins, Vector2i in_separation, Vector2i in_texture_region_size);
	Vector2i get_tile_at_coords(Vector2i in_atlas_coords) const;

	bool has_tiles_outside_texture() const;
	Vector<Vector2i> get_tiles_outside_texture() const;
	void clear_tiles_outside_texture();

	// Animation.
	void set_tile_animation_columns(const Vector2i in_atlas_coords, int in_frame_columns);
	int get_tile_animation_columns(const Vector2i in_atlas_coords) const;
	void set_tile_animation_separation(const Vector2i in_atlas_coords, const Vector2i in_separation);
	Vector2i get_tile_animation_separation(const Vector2i in_atlas_coords) const;
	void set_tile_animation_speed(const Vector2i in_atlas_coords, real_t in_speed);
	real_t get_tile_animation_speed(const Vector2i in_atlas_coords) const;
	void set_tile_animation_mode(const Vector2i in_atlas_coords, const TileSetAtlasSource::TileAnimationMode in_mode);
	TileSetAtlasSource::TileAnimationMode get_tile_animation_mode(const Vector2i in_atlas_coords) const;
	void set_tile_animation_frames_count(const Vector2i in_atlas_coords, int in_frames_count);
	int get_tile_animation_frames_count(const Vector2i in_atlas_coords) const;
	void set_tile_animation_frame_duration(const Vector2i in_atlas_coords, int in_frame_index, real_t in_duration);
	real_t get_tile_animation_frame_duration(const Vector2i in_atlas_coords, int in_frame_index) const;
	real_t get_tile_animation_total_duration(const Vector2i in_atlas_coords) const;

	// Alternative tiles.
	int create_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_id_override = -1);
	void remove_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_tile);
	void set_alternative_tile_id(const Vector2i in_atlas_coords, int in_alternative_tile, int in_new_id);
	virtual bool has_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_tile) const override;
	int get_next_alternative_tile_id(const Vector2i in_atlas_coords) const;

	virtual int get_alternative_tiles_count(const Vector2i in_atlas_coords) const override;
	virtual int get_alternative_tile_id(const Vector2i in_atlas_coords, int in_index) const override;

	// Get data associated to a tile.
	TileData *get_tile_data(const Vector2i in_atlas_coords, int in_alternative_tile) const;

	// Helpers.
	Vector2i get_atlas_grid_size() const;
	Rect2i get_tile_texture_region(Vector2i in_atlas_coords, int in_frame_arg = 0) const;
	bool is_position_in_tile_texture_region(const Vector2i in_atlas_coords, int in_alternative_tile, Vector2 in_position) const;
	bool is_rect_in_tile_texture_region(const Vector2i in_atlas_coords, int in_alternative_tile, Rect2 in_rect_arg) const;

	static int alternative_no_transform(int in_alternative_id);

	// Getters for texture and tile region (padded or not)
	Ref<Texture2D> get_runtime_texture() const;
	Rect2i get_runtime_tile_texture_region(Vector2i in_atlas_coords, int in_frame_arg = 0) const;

	~TileSetAtlasSource();
};

class TileSetScenesCollectionSource : public TileSetSource {
	ORBLIT_CLASS(TileSetScenesCollectionSource, TileSetSource);

private:
	struct SceneData {
		Ref<Prefab> scene;
		bool display_placeholder = false;
	};
	Vector<int> scenes_ids;
	HashMap<int, SceneData> scenes;
	int next_scene_id = 1;

	bool initializing = true;

	void _compute_next_alternative_id();
	void _try_emit_changed();

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	void _notification(int in_notification);
	static void register_members();

public:
	// Tiles.
	int get_tiles_count() const override;
	Vector2i get_tile_id(int in_tile_index) const override;
	bool has_tile(Vector2i in_atlas_coords) const override;

	// Alternative tiles.
	int get_alternative_tiles_count(const Vector2i in_atlas_coords) const override;
	int get_alternative_tile_id(const Vector2i in_atlas_coords, int in_index) const override;
	bool has_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_tile) const override;

	// Scenes accessors. Lot are similar to "Alternative tiles".
	int get_scene_tiles_count() { return get_alternative_tiles_count(Vector2i()); }
	int get_scene_tile_id(int in_index) { return get_alternative_tile_id(Vector2i(), in_index); }
	bool has_scene_tile_id(int in_id_arg) { return has_alternative_tile(Vector2i(), in_id_arg); }
	int create_scene_tile(Ref<Prefab> in_prefab = Ref<Prefab>(), int in_id_override = -1);
	void set_scene_tile_id(int in_id_arg, int in_new_id);
	void set_scene_tile_scene(int in_id_arg, Ref<Prefab> in_prefab);
	Ref<Prefab> get_scene_tile_scene(int in_id_arg) const;
	void set_scene_tile_display_placeholder(int in_id_arg, bool in_prefab);
	bool get_scene_tile_display_placeholder(int in_id_arg) const;
	void remove_scene_tile(int in_id_arg);
	int get_next_scene_tile_id() const;
};

class TileData : public Object {
	ORBLIT_CLASS(TileData, Object);

private:
	const TileSet *tile_set = nullptr;
	bool allow_transform = true;

	// Rendering
	bool flip_h = false;
	bool flip_v = false;
	bool transpose = false;
	Vector2i texture_origin;
	Ref<Material> material;
	Color modulate = Color(1.0, 1.0, 1.0, 1.0);
	int z_index = 0;
	int y_sort_origin = 0;
	struct OcclusionLayerTileData {
		struct PolygonOccluderTileData {
			Ref<OccluderPolygon2D> occluder_polygon;
			mutable HashMap<int, Ref<OccluderPolygon2D>> transformed_polygon_occluders;
		};
		Vector<PolygonOccluderTileData> polygons;
	};
	Vector<OcclusionLayerTileData> occluders;

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics
	struct PhysicsLayerTileData {
		struct PolygonShapeTileData {
			LocalVector<Vector2> polygon;
			LocalVector<Ref<ConvexPolygonShape2D>> shapes;
			mutable HashMap<int, LocalVector<Ref<ConvexPolygonShape2D>>> transformed_shapes;
			bool one_way = false;
			float one_way_margin = 1.0;
		};

		Vector2 linear_velocity;
		double angular_velocity = 0.0;
		Vector<PolygonShapeTileData> polygons;
	};
	Vector<PhysicsLayerTileData> physics;
// TODO add support for areas.
#endif // PHYSICS_PLANAR_DISABLED

	// Terrain
	int terrain_set = -1;
	int terrain = -1;
	int terrain_peering_bits[16] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };

#ifndef NAVIGATION_PLANAR_DISABLED
	// Navigation
	struct NavigationLayerTileData {
		Ref<NavigationPolygon> navigation_polygon;
		mutable HashMap<int, Ref<NavigationPolygon>> transformed_navigation_polygon;
	};
	Vector<NavigationLayerTileData> navigation;
#endif // NAVIGATION_PLANAR_DISABLED

	// Misc
	double probability = 1.0;

	// Custom data
	Vector<Variant> custom_data;

	// Saved properties, one set, get and list helper for each kind of layer.
	bool _set_occlusion_property(int in_layer, const Vector<String> &in_path, const Variant &in_value);
	bool _set_occlusion_layer_value(int in_layer, const String &in_field, const Variant &in_value);
	bool _get_occlusion_property(int in_layer, const Vector<String> &in_path, Variant &out_ret) const;
	void _list_occlusion(List<PropertyInfo> *out_list) const;
#ifndef PHYSICS_PLANAR_DISABLED
	bool _set_physics_property(int in_layer, const Vector<String> &in_path, const Variant &in_value);
	bool _set_collision_polygon_value(const Vector2i &in_at, const String &in_field, const Variant &in_value);
	bool _get_physics_property(int in_layer, const Vector<String> &in_path, Variant &out_ret) const;
	void _list_physics(List<PropertyInfo> *out_list) const;
#endif // PHYSICS_PLANAR_DISABLED
	void _list_peering_bits(List<PropertyInfo> *out_list) const;
#ifndef NAVIGATION_PLANAR_DISABLED
	bool _set_navigation_property(int in_layer, const String &in_field, const Variant &in_value);
	bool _get_navigation_property(int in_layer, const String &in_field, Variant &out_ret) const;
	void _list_navigation(List<PropertyInfo> *out_list) const;
#endif // NAVIGATION_PLANAR_DISABLED
	bool _set_custom_data_property(int in_layer, const Variant &in_value);
	bool _get_custom_data_property(int in_layer, Variant &out_ret) const;
	void _list_custom_data(List<PropertyInfo> *out_list) const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	static void register_members();

public:
	// Not exposed.
	void set_tile_set(const TileSet *in_tile_set);
	void notify_tile_data_properties_should_change();
	void add_occlusion_layer(int in_index);
	void move_occlusion_layer(int in_from_index, int in_to_pos);
	void remove_occlusion_layer(int in_index);
#ifndef PHYSICS_PLANAR_DISABLED
	void add_physics_layer(int in_index);
	void move_physics_layer(int in_from_index, int in_to_pos);
	void remove_physics_layer(int in_index);
#endif // PHYSICS_PLANAR_DISABLED
	void add_terrain_set(int in_index);
	void move_terrain_set(int in_from_index, int in_to_pos);
	void remove_terrain_set(int in_index);
	void add_terrain(int in_terrain_set, int in_index);
	void move_terrain(int in_terrain_set, int in_from_index, int in_to_pos);
	void remove_terrain(int in_terrain_set, int in_index);
	void add_navigation_layer(int in_index);
	void move_navigation_layer(int in_from_index, int in_to_pos);
	void remove_navigation_layer(int in_index);
	void add_custom_data_layer(int in_index);
	void move_custom_data_layer(int in_from_index, int in_to_pos);
	void remove_custom_data_layer(int in_index);
	void set_allow_transform(bool in_allow_transform);
	bool is_allowing_transform() const;

	// To duplicate a TileData object, needed for runtiume update.
	TileData *duplicate();

	// Rendering
	void set_flip_h(bool in_flip_h);
	bool get_flip_h() const;
	void set_flip_v(bool in_flip_v);
	bool get_flip_v() const;
	void set_transpose(bool in_transpose);
	bool get_transpose() const;

	void set_texture_origin(Vector2i in_texture_origin);
	Vector2i get_texture_origin() const;
	void set_material(Ref<Material> in_material);
	Ref<Material> get_material() const;
	void set_modulate(Color in_modulate);
	Color get_modulate() const;
	void set_z_index(int in_z_index);
	int get_z_index() const;
	void set_y_sort_origin(int in_y_sort_origin);
	int get_y_sort_origin() const;

	void set_occluder_polygons_count(int in_layer_id, int in_polygons_count);
	int get_occluder_polygons_count(int in_layer_id) const;
	void add_occluder_polygon(int in_layer_id);
	void remove_occluder_polygon(int in_layer_id, int in_polygon_index);
	void set_occluder_polygon(int in_layer_id, int in_polygon_index, const Ref<OccluderPolygon2D> &in_occluder_polygon);
	Ref<OccluderPolygon2D> get_occluder_polygon(int in_layer_id, int in_polygon_index, bool in_flip_h = false, bool in_flip_v = false, bool in_transpose = false) const;

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics
	void set_constant_linear_velocity(int in_layer_id, const Vector2 &in_velocity);
	Vector2 get_constant_linear_velocity(int in_layer_id) const;
	void set_constant_angular_velocity(int in_layer_id, real_t in_velocity);
	real_t get_constant_angular_velocity(int in_layer_id) const;
	void set_collision_polygons_count(int in_layer_id, int in_shapes_count);
	int get_collision_polygons_count(int in_layer_id) const;
	void add_collision_polygon(int in_layer_id);
	void remove_collision_polygon(int in_layer_id, int in_polygon_index);
	void set_collision_polygon_points(int in_layer_id, int in_polygon_index, Vector<Vector2> in_polygon);
	Vector<Vector2> get_collision_polygon_points(int in_layer_id, int in_polygon_index) const;
	void set_collision_polygon_one_way(int in_layer_id, int in_polygon_index, bool in_one_way);
	bool is_collision_polygon_one_way(int in_layer_id, int in_polygon_index) const;
	void set_collision_polygon_one_way_margin(int in_layer_id, int in_polygon_index, float in_one_way_margin);
	float get_collision_polygon_one_way_margin(int in_layer_id, int in_polygon_index) const;
	int get_collision_polygon_shapes_count(int in_layer_id, int in_polygon_index) const;
	Ref<ConvexPolygonShape2D> get_collision_polygon_shape(int in_layer_id, int in_polygon_index, int shape_index, bool in_flip_h = false, bool in_flip_v = false, bool in_transpose = false) const;
#endif // PHYSICS_PLANAR_DISABLED

	// Terrain
	void set_terrain_set(int in_terrain_id);
	int get_terrain_set() const;
	void set_terrain(int in_terrain_id);
	int get_terrain() const;
	void set_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit, int in_terrain_id);
	int get_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit) const;
	bool is_valid_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit) const;

	TileSet::TerrainsPattern get_terrains_pattern() const; // Not exposed.

#ifndef NAVIGATION_PLANAR_DISABLED
	// Navigation
	void set_navigation_polygon(int in_layer_id, Ref<NavigationPolygon> in_navigation_polygon);
	Ref<NavigationPolygon> get_navigation_polygon(int in_layer_id, bool in_flip_h = false, bool in_flip_v = false, bool in_transpose = false) const;
#endif // NAVIGATION_PLANAR_DISABLED

	// Misc
	void set_probability(float in_probability);
	float get_probability() const;

	// Custom data.
	void set_custom_data(String in_layer_name, Variant in_value);
	Variant get_custom_data(String in_layer_name) const;
	bool has_custom_data(const String &in_layer_name) const;
	void set_custom_data_by_layer_id(int in_layer_id, Variant in_value);
	Variant get_custom_data_by_layer_id(int in_layer_id) const;

	// Polygons.
	static PackedVector2Array get_transformed_vertices(const PackedVector2Array &in_vertices, bool in_flip_h, bool in_flip_v, bool in_transpose, bool in_preserve_winding_order = false);
};

DECLARE_VARIANT_ENUM(TileSet::CellNeighbor);
DECLARE_VARIANT_ENUM(TileSet::TerrainMode);
DECLARE_VARIANT_ENUM(TileSet::TileShape);
DECLARE_VARIANT_ENUM(TileSet::TileLayout);
DECLARE_VARIANT_ENUM(TileSet::TileOffsetAxis);

DECLARE_VARIANT_ENUM(TileSetAtlasSource::TileAnimationMode);
