/**************************************************************************/
/*  tile_map_layer.h                                                      */

#pragma once

#include "tile_set.h"

#include "systems/rendering/rendering_system_enums.h"

#include <initializer_list>

#ifndef NAVIGATION_PLANAR_DISABLED
class NavigationMeshSourceGeometryData2D;
#endif // NAVIGATION_PLANAR_DISABLED
class TileSetAtlasSource;
class RandomPCG;
struct DebugMeshData;

enum TileMapLayerDataFormat {
	TILE_MAP_LAYER_DATA_FORMAT_0 = 0,
	TILE_MAP_LAYER_DATA_FORMAT_MAX,
};

class TerrainConstraint {
private:
	Ref<TileSet> tile_set;
	Vector2i base_cell_coords;
	int bit = -1;
	int terrain = -1;

	int priority = 1;

public:
	bool operator<(const TerrainConstraint &in_other) const {
		if (base_cell_coords == in_other.base_cell_coords) {
			return bit < in_other.bit;
		}
		return base_cell_coords < in_other.base_cell_coords;
	}

	String to_string() const {
		return vformat("Constraint {pos:%s, bit:%d, terrain:%d, priority:%d}", base_cell_coords, bit, terrain, priority);
	}

	Vector2i get_base_cell_coords() const {
		return base_cell_coords;
	}

	bool is_center_bit() const {
		return bit == 0;
	}

	HashMap<Vector2i, TileSet::CellNeighbor> get_overlapping_coords_and_peering_bits() const;

	void set_terrain(int in_terrain) {
		terrain = in_terrain;
	}

	int get_terrain() const {
		return terrain;
	}

	void set_priority(int in_priority) {
		priority = in_priority;
	}

	int get_priority() const {
		return priority;
	}

	TerrainConstraint(Ref<TileSet> in_tile_set, const Vector2i &in_position, int in_terrain); // For the center terrain bit
	TerrainConstraint(Ref<TileSet> in_tile_set, const Vector2i &in_position, const TileSet::CellNeighbor &in_bit, int in_terrain); // For peering bits
	TerrainConstraint() {}
};

#ifdef DEBUG_ENABLED
class DebugQuadrant;
#endif // DEBUG_ENABLED
class RenderingQuadrant;
class PhysicsQuadrant;

struct CellData {
	Vector2i coords;
	TileMapCell cell;

	// Debug
	SelfList<CellData> debug_quadrant_list_element;

	// Rendering.
	Ref<RenderingQuadrant> rendering_quadrant;
	SelfList<CellData> rendering_quadrant_list_element;
	LocalVector<LocalVector<RID>> occluders;

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics.
	Ref<PhysicsQuadrant> physics_quadrant;
	SelfList<CellData> physics_quadrant_list_element;
#endif // PHYSICS_PLANAR_DISABLED

	// Navigation.
	LocalVector<RID> navigation_regions;

	// Scenes.
	String scene;

	// Runtime TileData cache.
	TileData *runtime_tile_data_cache = nullptr;

	// List elements.
	SelfList<CellData> dirty_list_element;

	bool operator<(const CellData &in_other) const {
		return coords < in_other.coords;
	}

	// Copies the values. List membership stays with the original.
	void operator=(const CellData &in_other) {
		coords = in_other.coords;
		cell = in_other.cell;
		occluders = in_other.occluders;
		navigation_regions = in_other.navigation_regions;
		scene = in_other.scene;
		runtime_tile_data_cache = in_other.runtime_tile_data_cache;
	}

	CellData(const CellData &in_other) :
			debug_quadrant_list_element(this),
			rendering_quadrant_list_element(this),
#ifndef PHYSICS_PLANAR_DISABLED
			physics_quadrant_list_element(this),
#endif // PHYSICS_PLANAR_DISABLED
			dirty_list_element(this) {
		coords = in_other.coords;
		cell = in_other.cell;
		occluders = in_other.occluders;
		navigation_regions = in_other.navigation_regions;
		scene = in_other.scene;
		runtime_tile_data_cache = in_other.runtime_tile_data_cache;
	}

	CellData() :
			debug_quadrant_list_element(this),
			rendering_quadrant_list_element(this),
#ifndef PHYSICS_PLANAR_DISABLED
			physics_quadrant_list_element(this),
#endif // PHYSICS_PLANAR_DISABLED
			dirty_list_element(this) {
	}
};

// Y sorted layers that draw right to left order their cells with this.
struct CellDataYSortedXReversedComparator {
	_FORCE_INLINE_ bool operator()(const CellData &in_a_arg, const CellData &in_b_arg) const {
		return in_a_arg.coords.x == in_b_arg.coords.x ? (in_a_arg.coords.y < in_b_arg.coords.y) : (in_a_arg.coords.x > in_b_arg.coords.x);
	}
};

#ifdef DEBUG_ENABLED
class DebugQuadrant : public RefCounted {
	ORBLIT_CLASS(DebugQuadrant, RefCounted);

public:
	Vector2i quadrant_coords;
	SelfList<CellData>::List cells;
	RID canvas_item;

	RID physics_mesh;

	// A quadrant that never draws anything is freed.
	bool drawn_to = false;

	SelfList<DebugQuadrant> dirty_quadrant_list_element;

	DebugQuadrant() :
			dirty_quadrant_list_element(this) {
	}

	~DebugQuadrant() {
		cells.clear();
	}
};
#endif // DEBUG_ENABLED

class RenderingQuadrant : public RefCounted {
	ORBLIT_CLASS(RenderingQuadrant, RefCounted);

public:
	struct CoordsWorldComparator {
		_ALWAYS_INLINE_ bool operator()(const Vector2 &in_a_arg, const Vector2 &in_b_arg) const {
			// Top to bottom, then right to left.
			return in_a_arg.y == in_b_arg.y ? in_a_arg.x > in_b_arg.x : in_a_arg.y < in_b_arg.y;
		}
	};

	Vector2i quadrant_coords;
	SelfList<CellData>::List cells;
	List<RID> canvas_items;
	Vector2 canvas_items_position;

	SelfList<RenderingQuadrant> dirty_quadrant_list_element;

	RenderingQuadrant() :
			dirty_quadrant_list_element(this) {
	}

	~RenderingQuadrant() {
		cells.clear();
	}
};

#ifndef PHYSICS_PLANAR_DISABLED
class PhysicsQuadrant : public RefCounted {
	ORBLIT_CLASS(PhysicsQuadrant, RefCounted);

public:
	struct PhysicsBodyKey {
		int physics_layer = 0;
		Vector2 linear_velocity;
		real_t angular_velocity = 0.0;

		bool one_way_collision = false;
		real_t one_way_collision_margin = 0.0;

		int64_t y_origin = 0; // This is only used if one_way_collision is on, to avoid merging polygons vertically in that case.

		bool operator<(const PhysicsBodyKey &in_other) const {
			if (physics_layer == in_other.physics_layer) {
				if (linear_velocity == in_other.linear_velocity) {
					if (angular_velocity == in_other.angular_velocity) {
						if (one_way_collision == in_other.one_way_collision) {
							if (one_way_collision && y_origin != in_other.y_origin) {
								return y_origin < in_other.y_origin;
							}
							return one_way_collision_margin < in_other.one_way_collision_margin;
						}
						return one_way_collision < in_other.one_way_collision;
					}
					return angular_velocity < in_other.angular_velocity;
				}
				return linear_velocity < in_other.linear_velocity;
			}
			return physics_layer < in_other.physics_layer;
		}

		bool operator!=(const PhysicsBodyKey &in_other) const {
			return !this->operator==(in_other);
		}
		bool operator==(const PhysicsBodyKey &in_other) const {
			return physics_layer == in_other.physics_layer &&
					linear_velocity == in_other.linear_velocity &&
					angular_velocity == in_other.angular_velocity &&
					one_way_collision == in_other.one_way_collision &&
					one_way_collision_margin == in_other.one_way_collision_margin &&
					(!one_way_collision || y_origin == in_other.y_origin);
		}
	};

	struct PhysicsBodyKeyHasher {
		static uint32_t hash(const PhysicsBodyKey &in_hash) {
			uint32_t h = hash_murmur3_one_32(in_hash.physics_layer);
			h = hash_murmur3_one_real(in_hash.linear_velocity.x);
			h = hash_murmur3_one_real(in_hash.linear_velocity.y, h);
			h = hash_murmur3_one_real(in_hash.angular_velocity, h);
			if (in_hash.one_way_collision) {
				h = hash_murmur3_one_32(in_hash.y_origin, h);
			}
			return h;
		}
	};

	struct PhysicsBodyValue {
		RID body;
		Vector<Vector<Vector2>> polygons;
	};

	Vector2i quadrant_coords;
	SelfList<CellData>::List cells;

	HashMap<PhysicsBodyKey, PhysicsBodyValue, PhysicsBodyKeyHasher> bodies;
	LocalVector<Ref<ConvexPolygonShape2D>> shapes;

	SelfList<PhysicsQuadrant> dirty_quadrant_list_element;

	PhysicsQuadrant() :
			dirty_quadrant_list_element(this) {
	}

	~PhysicsQuadrant() {
		cells.clear();
	}
};
#endif // PHYSICS_PLANAR_DISABLED

class TileMapLayer : public Entity2D {
	ORBLIT_CLASS(TileMapLayer, Entity2D);

public:
	enum HighlightMode {
		HIGHLIGHT_MODE_DEFAULT,
		HIGHLIGHT_MODE_ABOVE,
		HIGHLIGHT_MODE_BELOW,
	};

	enum DebugVisibilityMode {
		DEBUG_VISIBILITY_MODE_DEFAULT,
		DEBUG_VISIBILITY_MODE_FORCE_SHOW,
		DEBUG_VISIBILITY_MODE_FORCE_HIDE,
	};

	enum DirtyFlags {
		DIRTY_FLAGS_LAYER_ENABLED = 0,

		DIRTY_FLAGS_LAYER_IN_TREE,
		DIRTY_FLAGS_LAYER_IN_CANVAS,
		DIRTY_FLAGS_LAYER_LOCAL_TRANSFORM,
		DIRTY_FLAGS_LAYER_VISIBILITY,
		DIRTY_FLAGS_LAYER_SELF_MODULATE,
		DIRTY_FLAGS_LAYER_Y_SORT_ENABLED,
		DIRTY_FLAGS_LAYER_Y_SORT_ORIGIN,
		DIRTY_FLAGS_LAYER_X_DRAW_ORDER_REVERSED,
		DIRTY_FLAGS_LAYER_Z_INDEX,
		DIRTY_FLAGS_LAYER_LIGHT_MASK,
		DIRTY_FLAGS_LAYER_TEXTURE_FILTER,
		DIRTY_FLAGS_LAYER_TEXTURE_REPEAT,
		DIRTY_FLAGS_LAYER_RENDERING_QUADRANT_SIZE,
		DIRTY_FLAGS_LAYER_COLLISION_ENABLED,
		DIRTY_FLAGS_LAYER_USE_KINEMATIC_BODIES,
		DIRTY_FLAGS_LAYER_PHYSICS_QUADRANT_SIZE,
		DIRTY_FLAGS_LAYER_COLLISION_VISIBILITY_MODE,
		DIRTY_FLAGS_LAYER_OCCLUSION_ENABLED,
		DIRTY_FLAGS_LAYER_NAVIGATION_ENABLED,
		DIRTY_FLAGS_LAYER_NAVIGATION_MAP,
		DIRTY_FLAGS_LAYER_NAVIGATION_VISIBILITY_MODE,
		DIRTY_FLAGS_LAYER_RUNTIME_UPDATE,
		DIRTY_FLAGS_LAYER_HIGHLIGHT_MODE,

		DIRTY_FLAGS_LAYER_GROUP_SELECTED_LAYERS,
		DIRTY_FLAGS_LAYER_GROUP_HIGHLIGHT_SELECTED,

		DIRTY_FLAGS_TILE_SET,

		DIRTY_FLAGS_MAX,
	};

private:
	static constexpr float FP_ADJUST = 0.00001;

	// Properties.
	HashMap<Vector2i, CellData> tile_map_layer_data;

	bool enabled = true;
	Ref<TileSet> tile_set;

	HighlightMode highlight_mode = HIGHLIGHT_MODE_DEFAULT;

	int y_sort_origin = 0;
	bool x_draw_order_reversed = false;
	int rendering_quadrant_size = 16;

	bool collision_enabled = true;
	bool use_kinematic_bodies = false;
	int physics_quadrant_size = 16;
	DebugVisibilityMode collision_visibility_mode = DEBUG_VISIBILITY_MODE_DEFAULT;

	bool occlusion_enabled = true;

	bool navigation_enabled = true;
	RID navigation_map_override;
	DebugVisibilityMode navigation_visibility_mode = DEBUG_VISIBILITY_MODE_DEFAULT;

	// Internal.
	bool pending_update = false;

	// Dirty flag. Allows knowing what was modified since the last update.
	struct {
		bool flags[DIRTY_FLAGS_MAX] = { false };
		SelfList<CellData>::List cell_list;
	} dirty;

	// Rect cache.
	mutable Rect2 rect_cache;
	mutable bool rect_cache_dirty = true;
	mutable Rect2i used_rect_cache;
	mutable bool used_rect_cache_dirty = true;

	// Runtime tile data.
	bool _runtime_update_tile_data_was_cleaned_up = false;
	void _build_runtime_update_tile_data(bool in_force_cleanup);
	void _build_runtime_update_tile_data_for_cell(CellData &out_cell_data, bool in_auto_add_to_dirty_list = false);
	bool _runtime_update_needs_all_cells_cleaned_up = false;
	void _clear_runtime_update_tile_data();
	void _clear_runtime_update_tile_data_for_cell(CellData &out_cell_data);
	void _update_cells_callback(bool in_force_cleanup);

	// The cells a terrain brush may change.
	struct TerrainStroke {
		Vector<Vector2i> cells; // The painted cells, last first, then neighbors.
		RBSet<Vector2i> painted;
		RBSet<Vector2i> reached;
	};

	template <typename F>
	void _for_changed_cells(bool in_all_cells, F in_visit);
	bool _is_dirty(std::initializer_list<DirtyFlags> in_flags) const;
	void _queue_dirty(DirtyFlags in_flag);
	void _mark_changed(DirtyFlags in_flag);
	void _forget_dirty_state();

	Vector2i _coords_to_quadrant_coords(const Vector2i &in_coords, const int in_quadrant_size) const;

	// Per-system methods.
#ifdef DEBUG_ENABLED
	HashMap<Vector2i, Ref<DebugQuadrant>> debug_quadrant_map;
	bool _debug_was_cleaned_up = true;
	void _debug_update(bool in_force_cleanup);
	void _debug_clear_quadrants();
	HashSet<Vector2i> _debug_list_quadrants(bool in_all_cells);
	void _debug_add_cells(bool in_all_cells);
	void _debug_redraw_quadrant(const Vector2i &in_quadrant_coords);
	void _draw_placeholder_dot(const RID &in_canvas_item, const Vector2 &in_offset, const Array &in_identity) const;
	void _physics_debug_changed();
#endif // DEBUG_ENABLED

	HashMap<Vector2i, Ref<RenderingQuadrant>> rendering_quadrant_map;
	bool _rendering_was_cleaned_up = true;
	bool _occlusion_was_cleaned_up = true;
	void _rendering_update(bool in_force_cleanup);
	void _rendering_notification(int in_what);
	Color _highlight_color(const Color &in_modulate) const;
	void _rendering_quadrants_update_cell(CellData &out_cell_data, SelfList<RenderingQuadrant>::List &out_dirty_rendering_quadrant_list);
	void _rendering_occluders_clear_cell(CellData &out_cell_data);
	void _rendering_occluders_update_cell(CellData &out_cell_data);
	void _rendering_occluders_update_layer(CellData &io_cell_data, const TileData *in_tile_data, uint32_t in_layer);
	void _rendering_update_occluders(bool in_cleanup);
	void _rendering_place_occluders();
	void _rendering_clear_quadrants();
	void _rendering_redraw_quadrants(const Color &in_modulate);
	void _rendering_redraw_quadrant(RenderingQuadrant &io_quadrant, const Color &in_modulate);
	RID _rendering_add_canvas_item(RenderingQuadrant &io_quadrant, const Ref<Material> &in_material, int in_z_index, const Color &in_modulate);
	void _rendering_set_item_look(const RID &in_canvas_item, const Color &in_modulate) const;
	void _rendering_assign_draw_order();
	void _rendering_apply_look(const Color &in_modulate) const;
	Ref<RenderingQuadrant> _rendering_quadrant_for(const Vector2i &in_coords, int in_tile_y_sort_origin);
#ifdef DEBUG_ENABLED
	void _rendering_draw_cell_debug(const RID &in_canvas_item, const Vector2 &in_quadrant_pos, const CellData &out_cell_data);
#endif // DEBUG_ENABLED

#ifndef PHYSICS_PLANAR_DISABLED
	HashMap<Vector2i, Ref<PhysicsQuadrant>> physics_quadrant_map;
	HashMap<RID, Vector2i> bodies_coords; // Mapping for RID to coords.
	bool _physics_was_cleaned_up = true;
	void _physics_update(bool in_force_cleanup);
	void _physics_notification(int in_what);
	void _physics_quadrants_update_cell(CellData &out_cell_data, SelfList<PhysicsQuadrant>::List &out_dirty_physics_quadrant_list);
	template <typename F>
	void _for_each_body(F in_visit) const;
	void _physics_clear_quadrants();
	void _physics_free_bodies(PhysicsQuadrant &io_quadrant);
	void _physics_rebuild_dirty_quadrants();
	void _physics_build_bodies(PhysicsQuadrant &io_quadrant);
	void _physics_collect_cell(PhysicsQuadrant &io_quadrant, const CellData &in_cell_data, uint32_t in_layer);
	void _physics_add_body(PhysicsQuadrant &io_quadrant, const PhysicsQuadrant::PhysicsBodyKey &in_key);
	void _physics_add_shapes(PhysicsQuadrant &io_quadrant, const PhysicsQuadrant::PhysicsBodyKey &in_key, const PhysicsQuadrant::PhysicsBodyValue &in_body);
#ifdef DEBUG_ENABLED
	void _physics_draw_quadrant_debug(const RID &in_canvas_item, DebugQuadrant &out_debug_quadrant);
	void _physics_collect_debug_mesh(const Vector2i &in_debug_coords, const PhysicsQuadrant &in_quadrant, RandomPCG &io_generator, DebugMeshData &io_mesh) const;
#endif // DEBUG_ENABLED
#endif // PHYSICS_PLANAR_DISABLED

#ifndef NAVIGATION_PLANAR_DISABLED
	bool _navigation_was_cleaned_up = true;
	void _navigation_update(bool in_force_cleanup);
	void _navigation_notification(int in_what);
	void _navigation_clear_cell(CellData &out_cell_data);
	void _navigation_update_cell(CellData &out_cell_data);
#ifdef DEBUG_ENABLED
	void _navigation_draw_cell_debug(const RID &in_canvas_item, const Vector2 &in_quadrant_pos, const CellData &out_cell_data);
	bool _try_draw_navigation_polygons(const RID &in_canvas_item, const Ref<NavigationPolygon> &in_navigation_mesh, RandomPCG &io_generator) const;
#endif // DEBUG_ENABLED
#endif // NAVIGATION_PLANAR_DISABLED

	bool _scenes_was_cleaned_up = true;
	void _scenes_update(bool in_force_cleanup);
	void _scenes_clear_cell(CellData &out_cell_data);
	void _scenes_update_cell(CellData &out_cell_data);
	void _place_scene(Entity *in_scene, const CellData &in_cell_data);
#ifdef DEBUG_ENABLED
	void _scenes_draw_cell_debug(const RID &in_canvas_item, const Vector2 &in_quadrant_pos, const CellData &out_cell_data);
#endif // DEBUG_ENABLED
	void _set_scene_transform_with_alternative(Entity2D *in_scene_arg, const Vector2 &in_cell_position, const int in_alternative_id);

	// Terrains.
	template <typename F>
	void _for_each_peering_bit(int in_terrain_set, F in_visit) const;
	template <typename F>
	TerrainStroke _trace_terrain_stroke(const Vector<Vector2i> &in_coords_array, F in_reaches) const;
	TileData *_find_terrain_tile(const Vector2i &in_coords, int in_terrain_set) const;
	TileSet::TerrainsPattern _get_terrains_pattern_at(const Vector2i &in_coords, int in_terrain_set) const;
	bool _try_find_common_terrain(const TerrainConstraint &in_bit, int in_terrain_set, bool in_ignore_empty_terrains, int &out_terrain) const;
	bool _is_bit_surrounded(const TerrainConstraint &in_constraint, const Vector2i &in_coords, TileSet::CellNeighbor in_bit, const RBSet<Vector2i> &in_centers) const;
	TileSet::CellNeighbor _find_neighbor_bit(const Vector2i &in_from, const Vector2i &in_to) const;
	HashMap<Vector2i, TileSet::TerrainsPattern> _fill_terrain_stroke(const TerrainStroke &in_stroke, int in_terrain_set, RBSet<TerrainConstraint> &io_constraints, bool in_ignore_empty_terrains) const;
	void _paint_terrain(const HashMap<Vector2i, TileSet::TerrainsPattern> &in_fill, const Vector<Vector2i> &in_painted, int in_terrain_set);
	Vector2i _get_pattern_coords(const Vector2i &in_coords, const Vector2i &in_min) const;
	TileSet::TerrainsPattern _get_best_terrain_pattern_for_constraints(int in_terrain_set, const Vector2i &in_position, const RBSet<TerrainConstraint> &in_constraints, TileSet::TerrainsPattern in_current_pattern) const;
	RBSet<TerrainConstraint> _get_terrain_constraints_from_added_pattern(const Vector2i &in_position, int in_terrain_set, TileSet::TerrainsPattern in_terrains_pattern) const;
	RBSet<TerrainConstraint> _get_terrain_constraints_from_painted_cells_list(const RBSet<Vector2i> &in_painted, int in_terrain_set, bool in_ignore_empty_terrains) const;

	void _tile_set_changed();

	void _renamed();
	void _update_notify_local_transform();

	// Internal updates.
	void _queue_internal_update();
	void _deferred_internal_update();
	void _internal_update(bool in_force_cleanup);

	virtual void _physics_interpolated_changed() override;

protected:
	void _notification(int in_what);

	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	virtual void _update_self_texture_filter(RenderingSystemEnums::CanvasItemTextureFilter in_texture_filter) override;
	virtual void _update_self_texture_repeat(RenderingSystemEnums::CanvasItemTextureRepeat in_texture_repeat) override;

public:
#ifdef TOOLS_ENABLED
	virtual bool _edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const override;
#endif

	const HashMap<Vector2i, CellData> &get_tile_map_layer_data() const {
		return tile_map_layer_data;
	}

	// Rect caching.
	Rect2 get_rect(bool &out_changed) const;

	// Terrains.
	HashMap<Vector2i, TileSet::TerrainsPattern> terrain_fill_constraints(const Vector<Vector2i> &in_to_replace, int in_terrain_set, const RBSet<TerrainConstraint> &in_constraints) const; // Not exposed.
	HashMap<Vector2i, TileSet::TerrainsPattern> terrain_fill_connect(const Vector<Vector2i> &in_coords_array, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains = true) const; // Not exposed.
	HashMap<Vector2i, TileSet::TerrainsPattern> terrain_fill_path(const Vector<Vector2i> &in_coords_array, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains = true) const; // Not exposed.
	HashMap<Vector2i, TileSet::TerrainsPattern> terrain_fill_pattern(const Vector<Vector2i> &in_coords_array, int in_terrain_set, TileSet::TerrainsPattern in_terrains_pattern, bool in_ignore_empty_terrains = true) const; // Not exposed.

	// Not exposed to users.
	TileMapCell get_cell(const Vector2i &in_coords) const;

	static void compute_transformed_tile_dest_rect(Rect2 &out_dest_rect, bool &out_transpose, const Vector2 &in_position, const Vector2 &in_dest_rect_size, const TileData *in_tile_data, int in_alternative_tile);
	static void draw_tile(RID in_canvas_item, const Vector2 &in_position, const Ref<TileSet> in_tile_set, int in_atlas_source_id, const Vector2i &in_atlas_coords, int in_alternative_tile, int in_frame_arg = -1, const TileData *in_tile_data_override = nullptr, real_t in_normalized_animation_offset = 0.0);

	////////////// Exposed functions //////////////

	// --- Cells manipulation ---
	// Generic cells manipulations and data access.
	void set_cell(const Vector2i &in_coords, int in_source_id = TileSet::INVALID_SOURCE, const Vector2i &in_atlas_coords = TileSetSource::INVALID_ATLAS_COORDS, int in_alternative_tile = 0);
	void erase_cell(const Vector2i &in_coords);
	void fix_invalid_tiles();
	void clear();

	int get_cell_source_id(const Vector2i &in_coords) const;
	Vector2i get_cell_atlas_coords(const Vector2i &in_coords) const;
	int get_cell_alternative_tile(const Vector2i &in_coords) const;
	TileData *get_cell_tile_data(const Vector2i &in_coords) const; // Helper method to make accessing the data easier.

	TypedArray<Vector2i> get_used_cells() const;
	TypedArray<Vector2i> get_used_cells_by_id(int in_source_id = TileSet::INVALID_SOURCE, const Vector2i &in_atlas_coords = TileSetSource::INVALID_ATLAS_COORDS, int in_alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE) const;
	Rect2i get_used_rect() const;

	bool is_cell_flipped_h(const Vector2i &in_coords) const;
	bool is_cell_flipped_v(const Vector2i &in_coords) const;
	bool is_cell_transposed(const Vector2i &in_coords) const;

	// Patterns.
	Ref<TileMapPattern> get_pattern(TypedArray<Vector2i> in_coords_array);
	void set_pattern(const Vector2i &in_position, const Ref<TileMapPattern> in_pattern);

	// Terrains.
	void set_cells_terrain_connect(TypedArray<Vector2i> in_cells, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains = true);
	void set_cells_terrain_path(TypedArray<Vector2i> in_path, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains = true);

#ifndef PHYSICS_PLANAR_DISABLED
	// --- Physics helpers ---
	bool has_body_rid(RID in_physics_body) const;
	Vector2i get_coords_for_body_rid(RID in_physics_body) const; // For finding tiles from collision.
#endif // PHYSICS_PLANAR_DISABLED

	// --- Runtime ---
	void update_internals();
	void notify_runtime_tile_data_update();
	ORBLIT_VIRTUAL1R(bool, _use_tile_data_runtime_update, Vector2i);
	ORBLIT_VIRTUAL2(_tile_data_runtime_update, Vector2i, TileData *);
	ORBLIT_VIRTUAL2(_update_cells, TypedArray<Vector2i>, bool);

	// --- Shortcuts to methods defined in TileSet ---
	Vector2i map_pattern(const Vector2i &in_position_in_tilemap, const Vector2i &in_coords_in_pattern, Ref<TileMapPattern> in_pattern);
	TypedArray<Vector2i> get_surrounding_cells(const Vector2i &in_coords);
	Vector2i get_neighbor_cell(const Vector2i &in_coords, TileSet::CellNeighbor in_cell_neighbor) const;
	Vector2 map_to_local(const Vector2i &in_pos_arg) const;
	Vector2i local_to_map(const Vector2 &in_pos_arg) const;

	// --- Accessors ---
	void set_tile_map_data_from_array(const Vector<uint8_t> &in_data_arg);
	Vector<uint8_t> get_tile_map_data_as_array() const;

	void set_enabled(bool in_enabled);
	bool is_enabled() const;
	void set_tile_set(const Ref<TileSet> &in_tile_set);
	Ref<TileSet> get_tile_set() const;

	void set_highlight_mode(HighlightMode in_highlight_mode);
	HighlightMode get_highlight_mode() const;

	virtual void set_self_modulate(const Color &in_self_modulate) override;
	virtual void set_y_sort_enabled(bool in_y_sort_enabled) override;
	void set_y_sort_origin(int in_y_sort_origin);
	int get_y_sort_origin() const;
	void set_x_draw_order_reversed(bool in_x_draw_order_reversed);
	bool is_x_draw_order_reversed() const;
	virtual void set_z_index(int in_z_index) override;
	virtual void set_light_mask(int in_light_mask) override;
	void set_rendering_quadrant_size(int in_size_arg);
	int get_rendering_quadrant_size() const;

	void set_collision_enabled(bool in_enabled);
	bool is_collision_enabled() const;
	void set_use_kinematic_bodies(bool in_use_kinematic_bodies);
	bool is_using_kinematic_bodies() const;
	void set_collision_visibility_mode(DebugVisibilityMode in_show_collision);
	DebugVisibilityMode get_collision_visibility_mode() const;
	void set_physics_quadrant_size(int in_size_arg);
	int get_physics_quadrant_size() const;

	void set_occlusion_enabled(bool in_enabled);
	bool is_occlusion_enabled() const;

	void set_navigation_enabled(bool in_enabled);
	bool is_navigation_enabled() const;
	void set_navigation_map(RID in_map);
	RID get_navigation_map() const;
	void set_navigation_visibility_mode(DebugVisibilityMode in_show_navigation);
	DebugVisibilityMode get_navigation_visibility_mode() const;

private:
#ifndef NAVIGATION_PLANAR_DISABLED
	static Callable _navmesh_source_geometry_parsing_callback;
	static RID _navmesh_source_geometry_parser;
#endif // NAVIGATION_PLANAR_DISABLED

public:
#ifndef NAVIGATION_PLANAR_DISABLED
	static void navmesh_parse_init();
	static void navmesh_parse_source_geometry(const Ref<NavigationPolygon> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData2D> in_source_geometry_data, Entity *in_node_arg);
#endif // NAVIGATION_PLANAR_DISABLED

	TileMapLayer();
	~TileMapLayer();
};

DECLARE_VARIANT_ENUM(TileMapLayer::DebugVisibilityMode);
