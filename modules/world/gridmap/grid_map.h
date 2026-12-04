/**************************************************************************/
/*  grid_map.h                                                            */

#pragma once

#include "scene/resources/spatial/mesh_library.h"
#include "scene/spatial/entity_spatial.h"

class NavigationMesh;
class NavigationMeshSourceGeometryData3D;
#ifndef PHYSICS_SPATIAL_DISABLED
class PhysicsMaterial;
#endif // PHYSICS_SPATIAL_DISABLED

class GridMap : public Entity3D {
	ORBLIT_CLASS(GridMap, Entity3D);

	enum DebugVisibilityMode {
		DEBUG_VISIBILITY_MODE_DEFAULT,
		DEBUG_VISIBILITY_MODE_FORCE_SHOW,
		DEBUG_VISIBILITY_MODE_FORCE_HIDE,
	};

	union IndexKey {
		struct {
			int16_t x;
			int16_t y;
			int16_t z;
		};
		uint64_t key = 0;

		static uint32_t hash(const IndexKey &in_key) {
			return hash_one_uint64(in_key.key);
		}
		_FORCE_INLINE_ bool operator<(const IndexKey &in_key) const {
			return key < in_key.key;
		}
		_FORCE_INLINE_ bool operator==(const IndexKey &in_key) const {
			return key == in_key.key;
		}

		_FORCE_INLINE_ operator Vector3i() const {
			return Vector3i(x, y, z);
		}

		uint32_t hash() const { return operator Vector3i().hash(); }

		IndexKey(Vector3i in_vector) {
			x = (int16_t)in_vector.x;
			y = (int16_t)in_vector.y;
			z = (int16_t)in_vector.z;
		}
		IndexKey() {}
	};

	/**
	 * @brief A Cell is a single cell in the cube map space; it is defined by its coordinates and the populating Item, identified by int id.
	 */
	union Cell {
		struct {
			unsigned int item : 16;
			unsigned int rot : 5;
			unsigned int layer : 8;
		};
		uint32_t cell = 0;
	};

	/**
	 * @brief An Octant is a prism containing Cells, and possibly belonging to an Area.
	 * A GridMap can have multiple Octants.
	 */
	struct Octant {
		struct NavigationCell {
			RID region;
			Transform3D xform;
			RID navigation_mesh_debug_instance;
			uint32_t navigation_layers = 1;
		};

		struct MultimeshInstance {
			RID instance;
			RID multimesh;
			struct Item {
				int index = 0;
				Transform3D transform;
				IndexKey key;
			};

			Vector<Item> items; //tools only, for changing visibility
		};

		Vector<MultimeshInstance> multimesh_instances;
		HashSet<IndexKey> cells;
		RID collision_debug;
		RID collision_debug_instance;
#ifdef DEBUG_ENABLED
		RID navigation_debug_edge_connections_instance;
		Ref<ArrayMesh> navigation_debug_edge_connections_mesh;
#endif // DEBUG_ENABLED

		bool dirty = false;
		RID static_body;
		HashMap<IndexKey, NavigationCell> navigation_cell_ids;
	};

	union OctantKey {
		struct {
			int16_t x;
			int16_t y;
			int16_t z;
			int16_t empty;
		};

		uint64_t key = 0;

		static uint32_t hash(const OctantKey &in_key) {
			return hash_one_uint64(in_key.key);
		}
		_FORCE_INLINE_ bool operator==(const OctantKey &in_key) const {
			return key == in_key.key;
		}
		_FORCE_INLINE_ operator Vector3i() const {
			return Vector3i(x, y, z);
		}

		explicit OctantKey(const Vector3i &in_octant_coords) {
			x = (int16_t)in_octant_coords.x;
			y = (int16_t)in_octant_coords.y;
			z = (int16_t)in_octant_coords.z;
		}
		OctantKey() {}
	};

	OctantKey get_octant_key_from_cell_coords(const Vector3i &in_cell_coords) const;

#ifndef PHYSICS_SPATIAL_DISABLED
	uint32_t collision_layer = 1;
	uint32_t collision_mask = 1;
	real_t collision_priority = 1.0;
	DebugVisibilityMode collision_visibility_mode = DEBUG_VISIBILITY_MODE_DEFAULT;
	Ref<PhysicsMaterial> physics_material;
#endif // PHYSICS_SPATIAL_DISABLED
	bool bake_navigation = false;
	RID map_override;

	Transform3D last_transform;

	Vector3 cell_size = Vector3(2, 2, 2);
	int octant_size = 8;
	bool center_x = true;
	bool center_y = true;
	bool center_z = true;
	float cell_scale = 1.0;

	bool recreating_octants = false;

	Ref<MeshLibrary> mesh_library;

	HashMap<OctantKey, Octant *, OctantKey> octant_map;
	HashMap<IndexKey, Cell, IndexKey> cell_map;

	void _recreate_octant_data();

#ifndef PHYSICS_SPATIAL_DISABLED
	static void _append_body_shapes(RID in_body, Array &r_shapes);
	bool _shows_collision_shapes() const;
	void _setup_body(Octant &r_octant) const;
	void _apply_collision_properties(RID in_body) const;
	void _update_physics_bodies_collision_properties();
	void _update_physics_bodies_characteristics();
	void _add_cell_shapes(Octant &r_octant, const Transform3D &in_cell_xform, int in_item, Vector<Vector3> &r_debug_lines) const;
	static void _add_collision_debug_surface(RID in_mesh, const Vector<Vector3> &in_lines);
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
	static void _free_navigation(Octant &r_octant);
	RID _create_region(const Octant::NavigationCell &in_cell, const Ref<NavigationMesh> &in_navigation_mesh) const;
	void _assign_region_map(RID in_region, RID in_world_map) const;
	void _add_cell_navigation(Octant &r_octant, const IndexKey &in_key, const Transform3D &in_cell_xform, int in_item) const;
	void _restore_navigation(const OctantKey &in_key);
#endif // NAVIGATION_SPATIAL_DISABLED
	static void _place_instance(RID in_instance, RID in_scenario, const Transform3D &in_xform);
	static void _free_multimeshes(Octant &r_octant);
	void _add_octant(const OctantKey &in_key);
	void _erase_cell(const IndexKey &in_key, const OctantKey &in_octant_key);
	Ref<Mesh> _item_mesh(int in_item) const;
	Transform3D _cell_transform(const IndexKey &in_key, const Cell &in_cell) const;
	void _rebuild_octant(const OctantKey &in_key);
	void _add_multimesh(Octant &r_octant, int in_item, const Vector<Octant::MultimeshInstance::Item> &in_placements);
	void _octant_enter_world(const OctantKey &in_key);
	void _octant_exit_world(const OctantKey &in_key);
	bool _octant_update(const OctantKey &in_key);
	void _octant_clean_up(const OctantKey &in_key);
	void _octant_transform(const OctantKey &in_key);
#if defined(DEBUG_ENABLED) && !defined(NAVIGATION_SPATIAL_DISABLED)
	static void _ensure_edge_connections(Octant &r_octant);
	static void _hide_edge_connections(const Octant &in_octant);
	Vector<Vector3> _edge_connection_triangles(const Octant &in_octant) const;
	void _show_edge_connections(Octant &r_octant, const Vector<Vector3> &in_triangles);
	void _update_octant_navigation_debug_edge_connections_mesh(const OctantKey &in_key);
	void _navigation_map_changed(RID in_map);
	void _update_navigation_debug_edge_connections();
#endif // defined(DEBUG_ENABLED) && !defined(NAVIGATION_SPATIAL_DISABLED)
#ifdef DEBUG_ENABLED
	static void _free_edge_connections(Octant &r_octant);
#endif // DEBUG_ENABLED
	bool awaiting_update = false;

	void _queue_octants_dirty();
	void _update_octants_callback();

	void _clear_internal();

	Vector3 _get_offset() const;
#if !defined(NAVIGATION_SPATIAL_DISABLED) && !defined(PHYSICS_SPATIAL_DISABLED)
	Array _shapes_to_bake(const AABB &in_baking_bounds) const;
#endif
	bool _try_load_cells(const Vector<int> &in_data);
	void _load_baked_meshes(const Array &in_meshes);
	RID _create_baked_instance(const Ref<Mesh> &in_mesh) const;
	void _enter_world();
	void _apply_transform();
	void _exit_world();
	bool _octant_has_item(const Octant &in_octant, int in_item) const;
	TypedArray<Vector3i> _octant_coords_in_bounds(const AABB &in_bounds, bool in_used_only) const;

	struct BakedMesh {
		Ref<Mesh> mesh;
		RID instance;
	};

	Vector<BakedMesh> baked_meshes;

	bool debug_show_octants = false;
	Color debug_octant_color = Color(1.0, 1.0, 1.0, 1.0);
#ifdef DEBUG_ENABLED
	bool debug_dirty = false;
	Ref<StandardMaterial3D> debug_octant_line_material;

	void _debug_update();
	void _debug_update_octants();
	void _debug_clear_octants();

	RID debug_octant_line_mesh_rid;
	HashMap<OctantKey, RID, OctantKey> debug_octant_instances;

	void _ensure_debug_line_material();
	void _rebuild_debug_line_mesh();
	Transform3D _debug_octant_transform(const OctantKey &in_key, const Transform3D &in_map_xform) const;
	Array _build_octant_line_mesh_arrays() const;
#endif // DEBUG_ENABLED

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	void _notification(int in_what);
	void _update_visibility();
	static void register_members();

public:
	enum {
		INVALID_CELL_ITEM = -1
	};

#ifndef PHYSICS_SPATIAL_DISABLED
	void set_collision_layer(uint32_t in_layer);
	uint32_t get_collision_layer() const;

	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	void set_collision_layer_value(int in_layer_number, bool in_value);
	bool get_collision_layer_value(int in_layer_number) const;

	void set_collision_mask_value(int in_layer_number, bool in_value);
	bool get_collision_mask_value(int in_layer_number) const;

	void set_collision_priority(real_t in_priority);
	real_t get_collision_priority() const;

	void set_collision_visibility_mode(DebugVisibilityMode in_visibility_mode);
	DebugVisibilityMode get_collision_visibility_mode() const;

	void set_physics_material(Ref<PhysicsMaterial> in_material);
	Ref<PhysicsMaterial> get_physics_material() const;

	Array get_collision_shapes() const;
#endif // PHYSICS_SPATIAL_DISABLED

	void set_bake_navigation(bool in_bake_navigation);
	bool is_baking_navigation();

#ifndef NAVIGATION_SPATIAL_DISABLED
	void set_navigation_map(RID in_navigation_map);
	RID get_navigation_map() const;
#endif // NAVIGATION_SPATIAL_DISABLED

	void set_mesh_library(const Ref<MeshLibrary> &in_mesh_library);
	Ref<MeshLibrary> get_mesh_library() const;

	void set_cell_size(const Vector3 &in_size_arg);
	Vector3 get_cell_size() const;

	void set_octant_size(int in_size_arg);
	int get_octant_size() const;

	void set_center_x(bool in_enable);
	bool get_center_x() const;
	void set_center_y(bool in_enable);
	bool get_center_y() const;
	void set_center_z(bool in_enable);
	bool get_center_z() const;

	void set_cell_item(const Vector3i &in_position, int in_item, int in_rot = 0);
	int get_cell_item(const Vector3i &in_position) const;
	int get_cell_item_orientation(const Vector3i &in_position) const;
	Basis get_cell_item_basis(const Vector3i &in_position) const;
	Basis get_basis_with_orthogonal_index(int in_index) const;
	int get_orthogonal_index_from_basis(const Basis &in_basis) const;

	Vector3i local_to_map(const Vector3 &in_local_position) const;
	Vector3 map_to_local(const Vector3i &in_map_position) const;

	void set_cell_scale(float in_scale);
	float get_cell_scale() const;

	TypedArray<Vector3i> get_used_cells() const;
	TypedArray<Vector3i> get_used_cells_by_item(int in_item) const;

	TypedArray<Vector3i> get_used_octants() const;
	TypedArray<Vector3i> get_used_octants_by_item(int in_item) const;

	TypedArray<Vector3i> get_used_cells_in_octant(const Vector3i &in_octant_coords) const;
	TypedArray<Vector3i> get_used_cells_in_octant_by_item(const Vector3i &in_octant_coords, int in_item) const;

	// Fastpath functions for native modules that do not use Variant/TypedArray.
	LocalVector<IndexKey> get_index_keys_in_bounds(const AABB &in_bounds_arg, bool in_used_only = true) const;
	LocalVector<OctantKey> get_octant_keys_in_bounds(const AABB &in_bounds_arg, bool in_used_only = true) const;

	TypedArray<Vector3i> get_octants_in_bounds(const AABB &in_bounds_arg) const;
	TypedArray<Vector3i> get_used_octants_in_bounds(const AABB &in_bounds_arg) const;

	Vector3i get_octant_coords_from_cell_coords(const Vector3i &in_cell_coords) const;

#ifndef PHYSICS_SPATIAL_DISABLED
	RID get_physics_body_from_octant_coord(const Vector3i &in_octant_coords) const;
#endif

	Array get_meshes() const;

	void clear_baked_meshes();
	void make_baked_meshes(bool in_gen_lightmap_uv = false, float in_lightmap_uv_texel_size = 0.1);

	void clear();

	Array get_bake_meshes();
	RID get_bake_mesh_instance(int in_idx_arg);

	void set_debug_show_octants(bool in_enable);
	bool get_debug_show_octants() const;

	void set_debug_octant_color(const Color &in_color);
	Color get_debug_octant_color() const;

#ifndef NAVIGATION_SPATIAL_DISABLED
private:
	static Callable _navmesh_source_geometry_parsing_callback;
	static RID _navmesh_source_geometry_parser;
#endif // NAVIGATION_SPATIAL_DISABLED

public:
#ifndef NAVIGATION_SPATIAL_DISABLED
	static void navmesh_parse_init();
	static void navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg);
#endif // NAVIGATION_SPATIAL_DISABLED

	GridMap();
	~GridMap();
};

DECLARE_VARIANT_ENUM(GridMap::DebugVisibilityMode);
