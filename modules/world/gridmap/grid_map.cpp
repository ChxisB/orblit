/**************************************************************************/
/*  grid_map.cpp                                                          */

#include "grid_map.h"

#include "core/config/engine.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/surface_tool.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/physics_material.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "systems/navigation_spatial/navigation_system_spatial.h"
#endif // NAVIGATION_SPATIAL_DISABLED

// Cells further out than this on any axis are refused.
static constexpr int CELL_LIMIT = 1 << 20;

// The 24 ways to turn a cube so that its faces stay on the grid. A cell stores the index.
static const Basis _ortho_bases[24] = {
	Basis(1, 0, 0, 0, 1, 0, 0, 0, 1),
	Basis(0, -1, 0, 1, 0, 0, 0, 0, 1),
	Basis(-1, 0, 0, 0, -1, 0, 0, 0, 1),
	Basis(0, 1, 0, -1, 0, 0, 0, 0, 1),
	Basis(1, 0, 0, 0, 0, -1, 0, 1, 0),
	Basis(0, 0, 1, 1, 0, 0, 0, 1, 0),
	Basis(-1, 0, 0, 0, 0, 1, 0, 1, 0),
	Basis(0, 0, -1, -1, 0, 0, 0, 1, 0),
	Basis(1, 0, 0, 0, -1, 0, 0, 0, -1),
	Basis(0, 1, 0, 1, 0, 0, 0, 0, -1),
	Basis(-1, 0, 0, 0, 1, 0, 0, 0, -1),
	Basis(0, -1, 0, -1, 0, 0, 0, 0, -1),
	Basis(1, 0, 0, 0, 0, 1, 0, -1, 0),
	Basis(0, 0, -1, 1, 0, 0, 0, -1, 0),
	Basis(-1, 0, 0, 0, 0, -1, 0, -1, 0),
	Basis(0, 0, 1, -1, 0, 0, 0, -1, 0),
	Basis(0, 0, 1, 0, 1, 0, -1, 0, 0),
	Basis(0, -1, 0, 0, 0, 1, -1, 0, 0),
	Basis(0, 0, -1, 0, -1, 0, -1, 0, 0),
	Basis(0, 1, 0, 0, 0, -1, -1, 0, 0),
	Basis(0, 0, 1, 0, -1, 0, 1, 0, 0),
	Basis(0, 1, 0, 0, 0, 1, 1, 0, 0),
	Basis(0, 0, -1, 0, 1, 0, 1, 0, 0),
	Basis(0, -1, 0, 0, 0, -1, 1, 0, 0)
};

static bool _is_valid_cell(const Vector3i &in_position) {
	RETURN_VALUE_IF_BAD_INDEX(Math::abs(in_position.x), CELL_LIMIT, false);
	RETURN_VALUE_IF_BAD_INDEX(Math::abs(in_position.y), CELL_LIMIT, false);
	RETURN_VALUE_IF_BAD_INDEX(Math::abs(in_position.z), CELL_LIMIT, false);
	return true;
}

// Cells 0 to size - 1 belong to octant 0, and cells -size to -1 to octant -1.
static int _octant_of(int in_cell, int in_size) {
	return in_cell > 0 ? in_cell / in_size : (in_cell - (in_size - 1)) / in_size;
}

static real_t _snap_to_axis(real_t in_value) {
	if (in_value > 0.5) {
		return 1.0;
	}
	if (in_value < -0.5) {
		return -1.0;
	}
	return 0;
}

// Calls visit for every point of the box from first to last, both included. x runs fastest.
template <typename Visitor>
static void _for_each_in_box(const Vector3i &in_first, const Vector3i &in_last, Visitor in_visit) {
	for (int z = in_first.z; z <= in_last.z; z++) {
		for (int y = in_first.y; y <= in_last.y; y++) {
			for (int x = in_first.x; x <= in_last.x; x++) {
				in_visit(Vector3i(x, y, z));
			}
		}
	}
}

struct CellBox {
	Vector3i first;
	Vector3i last;
};

static CellBox _cells_touching(const AABB &in_bounds, const Vector3 &in_cell_size) {
	// A cell that only starts on the far face of the bounds is left out.
	const Vector3 last_point = in_bounds.get_end() - Vector3(CMP_EPSILON, CMP_EPSILON, CMP_EPSILON);
	return { Vector3i((in_bounds.position / in_cell_size).floor()), Vector3i((last_point / in_cell_size).floor()) };
}

bool GridMap::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == "data") {
		const Dictionary saved = in_value;
		if (saved.has("cells") && !_try_load_cells(saved["cells"])) {
			return false;
		}
		_recreate_octant_data();
		return true;
	}
	if (in_name_arg == "baked_meshes") {
		_load_baked_meshes(in_value);
		return true;
	}
	return false;
}

// Three integers to a cell: the 64 bit position key, then the 32 bit cell.
bool GridMap::_try_load_cells(const Vector<int> &in_data) {
	RETURN_VALUE_IF(in_data.size() % 3, false);

	cell_map.clear();
	const int *words = in_data.ptr();
	for (int i = 0; i < in_data.size(); i += 3) {
		IndexKey key;
		key.key = decode_uint64((const uint8_t *)&words[i]);
		Cell cell;
		cell.cell = decode_uint32((const uint8_t *)&words[i + 2]);
		cell_map[key] = cell;
	}
	return true;
}

void GridMap::_load_baked_meshes(const Array &in_meshes) {
	clear_baked_meshes();

	for (int i = 0; i < in_meshes.size(); i++) {
		BakedMesh baked;
		baked.mesh = in_meshes[i];
		CONTINUE_IF(baked.mesh.is_null());
		baked.instance = _create_baked_instance(baked.mesh);
		baked_meshes.push_back(baked);
	}

	_recreate_octant_data();
}

bool GridMap::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == "data") {
		Vector<int> words;
		words.resize(cell_map.size() * 3);
		int *next = words.ptrw();
		for (const KeyValue<IndexKey, Cell> &E : cell_map) {
			encode_uint64(E.key.key, (uint8_t *)next);
			encode_uint32(E.value.cell, (uint8_t *)(next + 2));
			next += 3;
		}

		Dictionary saved;
		saved["cells"] = words;
		out_ret = saved;
		return true;
	}
	if (in_name_arg == "baked_meshes") {
		Array meshes;
		meshes.resize(baked_meshes.size());
		for (int i = 0; i < baked_meshes.size(); i++) {
			meshes[i] = baked_meshes[i].mesh;
		}
		out_ret = meshes;
		return true;
	}
	return false;
}

void GridMap::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (!baked_meshes.is_empty()) {
		in_list_arg->push_back(PropertyInfo(Variant::ARRAY, "baked_meshes", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE));
	}

	in_list_arg->push_back(PropertyInfo(Variant::DICTIONARY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE));
}

#ifndef PHYSICS_SPATIAL_DISABLED
static bool _is_layer_number(int in_layer_number) {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return true;
}

static uint32_t _with_layer_bit(uint32_t in_layers, int in_layer_number, bool in_value) {
	const uint32_t bit = 1u << (in_layer_number - 1);
	return in_value ? in_layers | bit : in_layers & ~bit;
}

void GridMap::set_collision_layer(uint32_t in_layer) {
	collision_layer = in_layer;
	_update_physics_bodies_collision_properties();
}

uint32_t GridMap::get_collision_layer() const {
	return collision_layer;
}

void GridMap::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
	_update_physics_bodies_collision_properties();
}

uint32_t GridMap::get_collision_mask() const {
	return collision_mask;
}

void GridMap::set_collision_layer_value(int in_layer_number, bool in_value) {
	if (_is_layer_number(in_layer_number)) {
		set_collision_layer(_with_layer_bit(collision_layer, in_layer_number, in_value));
	}
}

bool GridMap::get_collision_layer_value(int in_layer_number) const {
	return _is_layer_number(in_layer_number) && (collision_layer & (1u << (in_layer_number - 1)));
}

void GridMap::set_collision_mask_value(int in_layer_number, bool in_value) {
	if (_is_layer_number(in_layer_number)) {
		set_collision_mask(_with_layer_bit(collision_mask, in_layer_number, in_value));
	}
}

bool GridMap::get_collision_mask_value(int in_layer_number) const {
	return _is_layer_number(in_layer_number) && (collision_mask & (1u << (in_layer_number - 1)));
}

void GridMap::set_collision_priority(real_t in_priority) {
	collision_priority = in_priority;
	_update_physics_bodies_collision_properties();
}

real_t GridMap::get_collision_priority() const {
	return collision_priority;
}

void GridMap::set_collision_visibility_mode(DebugVisibilityMode in_visibility_mode) {
	if (collision_visibility_mode == in_visibility_mode) {
		return;
	}
	collision_visibility_mode = in_visibility_mode;
	_recreate_octant_data();
}

GridMap::DebugVisibilityMode GridMap::get_collision_visibility_mode() const {
	return collision_visibility_mode;
}

void GridMap::set_physics_material(Ref<PhysicsMaterial> in_material) {
	physics_material = in_material;
	_update_physics_bodies_characteristics();
}

Ref<PhysicsMaterial> GridMap::get_physics_material() const {
	return physics_material;
}

void GridMap::_apply_collision_properties(RID in_body) const {
	PhysicsSystem3D::get_singleton()->body_set_collision_layer(in_body, collision_layer);
	PhysicsSystem3D::get_singleton()->body_set_collision_mask(in_body, collision_mask);
	PhysicsSystem3D::get_singleton()->body_set_collision_priority(in_body, collision_priority);
}

void GridMap::_update_physics_bodies_collision_properties() {
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		_apply_collision_properties(E.value->static_body);
	}
}

void GridMap::_update_physics_bodies_characteristics() {
	real_t friction = 1.0;
	real_t bounce = 0.0;
	if (physics_material.is_valid()) {
		friction = physics_material->computed_friction();
		bounce = physics_material->computed_bounce();
	}
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		PhysicsSystem3D::get_singleton()->body_set_param(E.value->static_body, PS3DE::BODY_PARAM_FRICTION, friction);
		PhysicsSystem3D::get_singleton()->body_set_param(E.value->static_body, PS3DE::BODY_PARAM_BOUNCE, bounce);
	}
}

// Appends the world transform and then the shape, for every shape of the body.
void GridMap::_append_body_shapes(RID in_body, Array &r_shapes) {
	const Transform3D body_xform = PhysicsSystem3D::get_singleton()->body_get_state(in_body, PS3DE::BODY_STATE_TRANSFORM);
	const int count = PhysicsSystem3D::get_singleton()->body_get_shape_count(in_body);
	for (int i = 0; i < count; i++) {
		const RID shape = PhysicsSystem3D::get_singleton()->body_get_shape(in_body, i);
		const Transform3D shape_xform = PhysicsSystem3D::get_singleton()->body_get_shape_transform(in_body, i);
		r_shapes.push_back(body_xform * shape_xform);
		r_shapes.push_back(shape);
	}
}

Array GridMap::get_collision_shapes() const {
	Array shapes;
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		_append_body_shapes(E.value->static_body, shapes);
	}
	return shapes;
}

RID GridMap::get_physics_body_from_octant_coord(const Vector3i &in_octant_coords) const {
	Octant *const *octant = octant_map.getptr(OctantKey(in_octant_coords));
	return octant ? (*octant)->static_body : RID();
}
#endif // PHYSICS_SPATIAL_DISABLED

void GridMap::set_bake_navigation(bool in_bake_navigation) {
	bake_navigation = in_bake_navigation;
	_recreate_octant_data();
}

bool GridMap::is_baking_navigation() {
	return bake_navigation;
}

#ifndef NAVIGATION_SPATIAL_DISABLED
void GridMap::set_navigation_map(RID in_navigation_map) {
	map_override = in_navigation_map;
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		for (const KeyValue<IndexKey, Octant::NavigationCell> &F : E.value->navigation_cell_ids) {
			if (F.value.region.is_valid()) {
				NavigationSystem3D::get_singleton()->region_set_map(F.value.region, map_override);
			}
		}
	}
}

RID GridMap::get_navigation_map() const {
	if (map_override.is_valid()) {
		return map_override;
	}
	return is_inside_stage() ? get_world_3d()->get_navigation_map() : RID();
}
#endif // NAVIGATION_SPATIAL_DISABLED

void GridMap::set_mesh_library(const Ref<MeshLibrary> &in_mesh_library) {
	const Callable rebuild = member_callable(this, &GridMap::_recreate_octant_data);
	if (mesh_library.is_valid()) {
		mesh_library->disconnect_changed(rebuild);
	}
	mesh_library = in_mesh_library;
	if (mesh_library.is_valid()) {
		mesh_library->connect_changed(rebuild);
	}

	_recreate_octant_data();
	emit_signal(CoreStringName(changed));
}

Ref<MeshLibrary> GridMap::get_mesh_library() const {
	return mesh_library;
}

void GridMap::set_cell_size(const Vector3 &in_size_arg) {
	RETURN_IF(in_size_arg.x < 0.001 || in_size_arg.y < 0.001 || in_size_arg.z < 0.001);
	cell_size = in_size_arg;
	_recreate_octant_data();
	emit_signal(CACHED_NAME("cell_size_changed"), cell_size);
}

Vector3 GridMap::get_cell_size() const {
	return cell_size;
}

void GridMap::set_octant_size(int in_size_arg) {
	RETURN_IF(in_size_arg == 0);
	octant_size = in_size_arg;
	_recreate_octant_data();
}

int GridMap::get_octant_size() const {
	return octant_size;
}

void GridMap::set_center_x(bool in_enable) {
	center_x = in_enable;
	_recreate_octant_data();
}

bool GridMap::get_center_x() const {
	return center_x;
}

void GridMap::set_center_y(bool in_enable) {
	center_y = in_enable;
	_recreate_octant_data();
}

bool GridMap::get_center_y() const {
	return center_y;
}

void GridMap::set_center_z(bool in_enable) {
	center_z = in_enable;
	_recreate_octant_data();
}

bool GridMap::get_center_z() const {
	return center_z;
}

void GridMap::set_cell_scale(float in_scale) {
	cell_scale = in_scale;
	_recreate_octant_data();
}

float GridMap::get_cell_scale() const {
	return cell_scale;
}

void GridMap::set_cell_item(const Vector3i &in_position, int in_item, int in_rot) {
	// Editing a cell throws the baked meshes away.
	if (!baked_meshes.is_empty() && !recreating_octants) {
		clear_baked_meshes();
		_recreate_octant_data();
	}
	if (!_is_valid_cell(in_position)) {
		return;
	}

	const IndexKey key(in_position);
	const OctantKey octant_key = get_octant_key_from_cell_coords(in_position);
	if (in_item < 0) {
		_erase_cell(key, octant_key);
		return;
	}
	RETURN_IF_BAD_INDEX(in_rot, 24);

	if (!octant_map.has(octant_key)) {
		_add_octant(octant_key);
	}
	Octant &octant = *octant_map[octant_key];
	octant.cells.insert(key);
	octant.dirty = true;
	_queue_octants_dirty();

	Cell cell;
	cell.item = in_item;
	cell.rot = in_rot;
	cell_map[key] = cell;
}

void GridMap::_erase_cell(const IndexKey &in_key, const OctantKey &in_octant_key) {
	if (!cell_map.has(in_key)) {
		return;
	}
	RETURN_IF(!octant_map.has(in_octant_key));
	Octant &octant = *octant_map[in_octant_key];
	octant.cells.erase(in_key);
	octant.dirty = true;
	cell_map.erase(in_key);
	_queue_octants_dirty();
}

int GridMap::get_cell_item(const Vector3i &in_position) const {
	if (!_is_valid_cell(in_position)) {
		return INVALID_CELL_ITEM;
	}
	const Cell *cell = cell_map.getptr(IndexKey(in_position));
	return cell ? int(cell->item) : int(INVALID_CELL_ITEM);
}

int GridMap::get_cell_item_orientation(const Vector3i &in_position) const {
	if (!_is_valid_cell(in_position)) {
		return -1;
	}
	const Cell *cell = cell_map.getptr(IndexKey(in_position));
	return cell ? int(cell->rot) : -1;
}

Basis GridMap::get_cell_item_basis(const Vector3i &in_position) const {
	const int orientation = get_cell_item_orientation(in_position);
	return orientation == -1 ? Basis() : get_basis_with_orthogonal_index(orientation);
}

Basis GridMap::get_basis_with_orthogonal_index(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, 24, Basis());

	return _ortho_bases[in_index];
}

int GridMap::get_orthogonal_index_from_basis(const Basis &in_basis) const {
	Basis snapped = in_basis;
	for (int row = 0; row < 3; row++) {
		for (int column = 0; column < 3; column++) {
			snapped[row][column] = _snap_to_axis(snapped[row][column]);
		}
	}

	for (int i = 0; i < 24; i++) {
		if (_ortho_bases[i] == snapped) {
			return i;
		}
	}
	return 0;
}

GridMap::OctantKey GridMap::get_octant_key_from_cell_coords(const Vector3i &in_cell_coords) const {
	return OctantKey(get_octant_coords_from_cell_coords(in_cell_coords));
}

Vector3i GridMap::get_octant_coords_from_cell_coords(const Vector3i &in_cell_coords) const {
	return Vector3i(
			_octant_of(in_cell_coords.x, octant_size),
			_octant_of(in_cell_coords.y, octant_size),
			_octant_of(in_cell_coords.z, octant_size));
}

Vector3i GridMap::local_to_map(const Vector3 &in_local_position) const {
	return Vector3i((in_local_position / cell_size).floor());
}

// Where an item sits inside its cell: the middle of each centered axis, else the low face.
Vector3 GridMap::_get_offset() const {
	return Vector3(
			cell_size.x * 0.5 * int(center_x),
			cell_size.y * 0.5 * int(center_y),
			cell_size.z * 0.5 * int(center_z));
}

Vector3 GridMap::map_to_local(const Vector3i &in_map_position) const {
	return Vector3(in_map_position) * cell_size + _get_offset();
}

Transform3D GridMap::_cell_transform(const IndexKey &in_key, const Cell &in_cell) const {
	Transform3D xform;
	xform.basis = get_basis_with_orthogonal_index(in_cell.rot);
	xform.set_origin(Vector3(in_key.x, in_key.y, in_key.z) * cell_size + _get_offset());
	xform.basis.scale(Vector3(cell_scale, cell_scale, cell_scale));
	return xform;
}

TypedArray<Vector3i> GridMap::get_used_cells() const {
	TypedArray<Vector3i> cells;
	cells.resize(cell_map.size());
	int i = 0;
	for (const KeyValue<IndexKey, Cell> &E : cell_map) {
		cells[i++] = Vector3i(E.key);
	}
	return cells;
}

TypedArray<Vector3i> GridMap::get_used_cells_by_item(int in_item) const {
	TypedArray<Vector3i> cells;
	for (const KeyValue<IndexKey, Cell> &E : cell_map) {
		if ((int)E.value.item == in_item) {
			cells.push_back(Vector3i(E.key));
		}
	}
	return cells;
}

TypedArray<Vector3i> GridMap::get_used_octants() const {
	TypedArray<Vector3i> octants;
	octants.resize(octant_map.size());
	int i = 0;
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		octants[i++] = Vector3i(E.key);
	}
	return octants;
}

bool GridMap::_octant_has_item(const Octant &in_octant, int in_item) const {
	for (const IndexKey &key : in_octant.cells) {
		if ((int)cell_map[key].item == in_item) {
			return true;
		}
	}
	return false;
}

TypedArray<Vector3i> GridMap::get_used_octants_by_item(int in_item) const {
	TypedArray<Vector3i> octants;
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		if (_octant_has_item(*E.value, in_item)) {
			octants.push_back(Vector3i(E.key));
		}
	}
	return octants;
}

TypedArray<Vector3i> GridMap::get_used_cells_in_octant(const Vector3i &in_octant_coords) const {
	TypedArray<Vector3i> cells;
	Octant *const *octant = octant_map.getptr(OctantKey(in_octant_coords));
	if (octant) {
		for (const IndexKey &key : (*octant)->cells) {
			cells.push_back(Vector3i(key));
		}
	}
	return cells;
}

TypedArray<Vector3i> GridMap::get_used_cells_in_octant_by_item(const Vector3i &in_octant_coords, int in_item) const {
	TypedArray<Vector3i> cells;
	Octant *const *octant = octant_map.getptr(OctantKey(in_octant_coords));
	if (octant) {
		for (const IndexKey &key : (*octant)->cells) {
			if ((int)cell_map[key].item == in_item) {
				cells.push_back(Vector3i(key));
			}
		}
	}
	return cells;
}

LocalVector<GridMap::IndexKey> GridMap::get_index_keys_in_bounds(const AABB &in_bounds_arg, bool in_used_only) const {
	LocalVector<IndexKey> keys;
	if (!in_bounds_arg.has_volume()) {
		return keys;
	}

	const CellBox box = _cells_touching(in_bounds_arg, cell_size);
	_for_each_in_box(box.first, box.last, [&](const Vector3i &in_cell) {
		const IndexKey key(in_cell);
		if (!in_used_only || cell_map.has(key)) {
			keys.push_back(key);
		}
	});
	return keys;
}

LocalVector<GridMap::OctantKey> GridMap::get_octant_keys_in_bounds(const AABB &in_bounds_arg, bool in_used_only) const {
	LocalVector<OctantKey> keys;
	if (!in_bounds_arg.has_volume()) {
		return keys;
	}

	const CellBox box = _cells_touching(in_bounds_arg, cell_size);
	const Vector3i first = get_octant_key_from_cell_coords(box.first);
	const Vector3i last = get_octant_key_from_cell_coords(box.last);
	_for_each_in_box(first, last, [&](const Vector3i &in_octant) {
		const OctantKey key(in_octant);
		if (!in_used_only || octant_map.has(key)) {
			keys.push_back(key);
		}
	});
	return keys;
}

TypedArray<Vector3i> GridMap::_octant_coords_in_bounds(const AABB &in_bounds, bool in_used_only) const {
	const LocalVector<OctantKey> keys = get_octant_keys_in_bounds(in_bounds, in_used_only);
	TypedArray<Vector3i> coords;
	coords.resize(keys.size());
	for (uint32_t i = 0; i < keys.size(); i++) {
		coords[i] = Vector3i(keys[i]);
	}
	return coords;
}

TypedArray<Vector3i> GridMap::get_octants_in_bounds(const AABB &in_bounds_arg) const {
	return _octant_coords_in_bounds(in_bounds_arg, false);
}

TypedArray<Vector3i> GridMap::get_used_octants_in_bounds(const AABB &in_bounds_arg) const {
	return _octant_coords_in_bounds(in_bounds_arg, true);
}

Ref<Mesh> GridMap::_item_mesh(int in_item) const {
	return mesh_library->has_item(in_item) ? mesh_library->get_item_mesh(in_item) : Ref<Mesh>();
}

Array GridMap::get_meshes() const {
	if (mesh_library.is_null()) {
		return Array();
	}

	Array meshes;
	for (const KeyValue<IndexKey, Cell> &E : cell_map) {
		const int item = E.value.item;
		const Ref<Mesh> mesh = _item_mesh(item);
		if (mesh.is_null()) {
			continue;
		}
		meshes.push_back(_cell_transform(E.key, E.value) * mesh_library->get_item_mesh_transform(item));
		meshes.push_back(mesh);
	}
	return meshes;
}

void GridMap::clear_baked_meshes() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	for (int i = 0; i < baked_meshes.size(); i++) {
		RS::get_singleton()->free_rid(baked_meshes[i].instance);
	}
	baked_meshes.clear();

	_recreate_octant_data();
}

RID GridMap::_create_baked_instance(const Ref<Mesh> &in_mesh) const {
	const RID instance = RS::get_singleton()->instance_create();
	RS::get_singleton()->instance_set_base(instance, in_mesh->get_rid());
	RS::get_singleton()->instance_attach_object_instance_id(instance, get_instance_id());
	if (is_inside_stage()) {
		_place_instance(instance, get_world_3d()->get_scenario(), get_global_transform());
	}
	return instance;
}

// Adds every triangle surface of the mesh to the surface tool of its material.
static void _append_by_material(HashMap<Ref<Material>, Ref<SurfaceTool>> &r_tools, const Ref<Mesh> &in_mesh, const Transform3D &in_xform) {
	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		if (in_mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const Ref<Material> material = in_mesh->surface_get_material(i);
		if (!r_tools.has(material)) {
			Ref<SurfaceTool> tool;
			tool.instantiate();
			tool->begin(Mesh::PRIMITIVE_TRIANGLES);
			tool->set_material(material);
			r_tools[material] = tool;
		}
		r_tools[material]->append_from(in_mesh, i, in_xform);
	}
}

// Merges the items of each octant into one mesh.
void GridMap::make_baked_meshes(bool in_gen_lightmap_uv, float in_lightmap_uv_texel_size) {
	if (mesh_library.is_null()) {
		return;
	}

	HashMap<OctantKey, HashMap<Ref<Material>, Ref<SurfaceTool>>, OctantKey> octant_tools;
	for (const KeyValue<IndexKey, Cell> &E : cell_map) {
		const Ref<Mesh> mesh = _item_mesh(E.value.item);
		if (mesh.is_null()) {
			continue;
		}
		const OctantKey octant_key = get_octant_key_from_cell_coords(Vector3i(E.key));
		_append_by_material(octant_tools[octant_key], mesh, _cell_transform(E.key, E.value));
	}

	for (const KeyValue<OctantKey, HashMap<Ref<Material>, Ref<SurfaceTool>>> &E : octant_tools) {
		Ref<ArrayMesh> mesh;
		mesh.instantiate();
		for (const KeyValue<Ref<Material>, Ref<SurfaceTool>> &F : E.value) {
			F.value->commit(mesh);
		}

		BakedMesh baked;
		baked.mesh = mesh;
		baked.instance = _create_baked_instance(mesh);
		if (in_gen_lightmap_uv) {
			mesh->lightmap_unwrap(get_global_transform(), in_lightmap_uv_texel_size);
		}
		baked_meshes.push_back(baked);
	}

	_recreate_octant_data();
}

// Each baked mesh is followed by the transform it is placed at.
Array GridMap::get_bake_meshes() {
	if (baked_meshes.is_empty()) {
		make_baked_meshes(true);
	}

	Array meshes;
	for (int i = 0; i < baked_meshes.size(); i++) {
		meshes.push_back(baked_meshes[i].mesh);
		meshes.push_back(Transform3D());
	}
	return meshes;
}

RID GridMap::get_bake_mesh_instance(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, baked_meshes.size(), RID());
	return baked_meshes[in_idx_arg].instance;
}

void GridMap::_queue_octants_dirty() {
	if (awaiting_update) {
		return;
	}

	member_callable(this, &GridMap::_update_octants_callback).call_deferred();
	awaiting_update = true;
}

void GridMap::_update_octants_callback() {
	if (!awaiting_update) {
		return;
	}

	LocalVector<OctantKey> emptied;
	emptied.reserve(octant_map.size());
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		if (_octant_update(E.key)) {
			emptied.push_back(E.key);
		}
	}
	for (const OctantKey &key : emptied) {
		heap_delete(octant_map[key]);
		octant_map.erase(key);
	}

	_update_visibility();
	awaiting_update = false;

#ifdef DEBUG_ENABLED
	_debug_update_octants();
#endif
}

void GridMap::_recreate_octant_data() {
	recreating_octants = true;

	const HashMap<IndexKey, Cell, IndexKey> cells(cell_map);
	_clear_internal();
	for (const KeyValue<IndexKey, Cell> &E : cells) {
		set_cell_item(Vector3i(E.key), E.value.item, E.value.rot);
	}

	recreating_octants = false;
#ifdef DEBUG_ENABLED
	_debug_update();
#endif
}

void GridMap::_clear_internal() {
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		if (is_inside_world()) {
			_octant_exit_world(E.key);
		}

		_octant_clean_up(E.key);
		heap_delete(E.value);
	}

	octant_map.clear();
	cell_map.clear();
#ifdef DEBUG_ENABLED
	_debug_clear_octants();
	_debug_update();
#endif
}

void GridMap::clear() {
	_clear_internal();
	clear_baked_meshes();
}

void GridMap::_enter_world() {
	last_transform = get_global_transform();

	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		_octant_enter_world(E.key);
	}
	for (int i = 0; i < baked_meshes.size(); i++) {
		_place_instance(baked_meshes[i].instance, get_world_3d()->get_scenario(), get_global_transform());
	}
}

void GridMap::_apply_transform() {
	const Transform3D new_xform = get_global_transform();
	if (new_xform == last_transform) {
		return;
	}

	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		_octant_transform(E.key);
	}
	last_transform = new_xform;

	for (int i = 0; i < baked_meshes.size(); i++) {
		RS::get_singleton()->instance_set_transform(baked_meshes[i].instance, get_global_transform());
	}
#ifdef DEBUG_ENABLED
	for (const KeyValue<OctantKey, RID> &E : debug_octant_instances) {
		RS::get_singleton()->instance_set_transform(E.value, _debug_octant_transform(E.key, new_xform));
	}
#endif
}

void GridMap::_exit_world() {
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		_octant_exit_world(E.key);
	}
	for (int i = 0; i < baked_meshes.size(); i++) {
		RS::get_singleton()->instance_set_scenario(baked_meshes[i].instance, RID());
	}
}

void GridMap::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_WORLD: {
			_enter_world();
		} break;

		case NOTIFICATION_ENTER_STAGE: {
#ifdef DEBUG_ENABLED
			_debug_update();
#ifndef NAVIGATION_SPATIAL_DISABLED
			if (bake_navigation && NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
				_update_navigation_debug_edge_connections();
			}
#endif // NAVIGATION_SPATIAL_DISABLED
#endif // DEBUG_ENABLED
			_update_visibility();
		} break;

#ifdef DEBUG_ENABLED
		case NOTIFICATION_EXIT_STAGE: {
			_debug_clear_octants();
		} break;
#endif

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_apply_transform();
		} break;

		case NOTIFICATION_EXIT_WORLD: {
			_exit_world();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_visibility();
		} break;
	}
}

void GridMap::_update_visibility() {
	if (!is_inside_stage()) {
		return;
	}

	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		for (const Octant::MultimeshInstance &multimesh : E.value->multimesh_instances) {
			RS::get_singleton()->instance_set_visible(multimesh.instance, is_visible_in_stage());
		}
	}
	for (int i = 0; i < baked_meshes.size(); i++) {
		RS::get_singleton()->instance_set_visible(baked_meshes[i].instance, is_visible_in_stage());
	}
#ifdef DEBUG_ENABLED
	for (const KeyValue<OctantKey, RID> &E : debug_octant_instances) {
		RS::get_singleton()->instance_set_visible(E.value, is_visible_in_stage());
	}
#endif
}

void GridMap::register_members() {
#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "layer"), &GridMap::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &GridMap::get_collision_layer);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &GridMap::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &GridMap::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &GridMap::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &GridMap::get_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("set_collision_layer_value", "layer_number", "value"), &GridMap::set_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer_value", "layer_number"), &GridMap::get_collision_layer_value);

	ClassRegistry::bind_method(D_METHOD("set_collision_priority", "priority"), &GridMap::set_collision_priority);
	ClassRegistry::bind_method(D_METHOD("get_collision_priority"), &GridMap::get_collision_priority);

	ClassRegistry::bind_method(D_METHOD("set_collision_visibility_mode", "visibility_mode"), &GridMap::set_collision_visibility_mode);
	ClassRegistry::bind_method(D_METHOD("get_collision_visibility_mode"), &GridMap::get_collision_visibility_mode);

	ClassRegistry::bind_method(D_METHOD("set_physics_material", "material"), &GridMap::set_physics_material);
	ClassRegistry::bind_method(D_METHOD("get_physics_material"), &GridMap::get_physics_material);
#endif // PHYSICS_SPATIAL_DISABLED

	ClassRegistry::bind_method(D_METHOD("set_bake_navigation", "bake_navigation"), &GridMap::set_bake_navigation);
	ClassRegistry::bind_method(D_METHOD("is_baking_navigation"), &GridMap::is_baking_navigation);

#ifndef NAVIGATION_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_navigation_map", "navigation_map"), &GridMap::set_navigation_map);
	ClassRegistry::bind_method(D_METHOD("get_navigation_map"), &GridMap::get_navigation_map);
#endif // NAVIGATION_SPATIAL_DISABLED

	ClassRegistry::bind_method(D_METHOD("set_mesh_library", "mesh_library"), &GridMap::set_mesh_library);
	ClassRegistry::bind_method(D_METHOD("get_mesh_library"), &GridMap::get_mesh_library);

	ClassRegistry::bind_method(D_METHOD("set_cell_size", "size"), &GridMap::set_cell_size);
	ClassRegistry::bind_method(D_METHOD("get_cell_size"), &GridMap::get_cell_size);

	ClassRegistry::bind_method(D_METHOD("set_cell_scale", "scale"), &GridMap::set_cell_scale);
	ClassRegistry::bind_method(D_METHOD("get_cell_scale"), &GridMap::get_cell_scale);

	ClassRegistry::bind_method(D_METHOD("set_octant_size", "size"), &GridMap::set_octant_size);
	ClassRegistry::bind_method(D_METHOD("get_octant_size"), &GridMap::get_octant_size);

	ClassRegistry::bind_method(D_METHOD("set_cell_item", "position", "item", "orientation"), &GridMap::set_cell_item, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_cell_item", "position"), &GridMap::get_cell_item);
	ClassRegistry::bind_method(D_METHOD("get_cell_item_orientation", "position"), &GridMap::get_cell_item_orientation);
	ClassRegistry::bind_method(D_METHOD("get_cell_item_basis", "position"), &GridMap::get_cell_item_basis);
	ClassRegistry::bind_method(D_METHOD("get_basis_with_orthogonal_index", "index"), &GridMap::get_basis_with_orthogonal_index);
	ClassRegistry::bind_method(D_METHOD("get_orthogonal_index_from_basis", "basis"), &GridMap::get_orthogonal_index_from_basis);

	ClassRegistry::bind_method(D_METHOD("local_to_map", "local_position"), &GridMap::local_to_map);
	ClassRegistry::bind_method(D_METHOD("map_to_local", "map_position"), &GridMap::map_to_local);

	ClassRegistry::bind_method(D_METHOD("set_center_x", "enable"), &GridMap::set_center_x);
	ClassRegistry::bind_method(D_METHOD("get_center_x"), &GridMap::get_center_x);
	ClassRegistry::bind_method(D_METHOD("set_center_y", "enable"), &GridMap::set_center_y);
	ClassRegistry::bind_method(D_METHOD("get_center_y"), &GridMap::get_center_y);
	ClassRegistry::bind_method(D_METHOD("set_center_z", "enable"), &GridMap::set_center_z);
	ClassRegistry::bind_method(D_METHOD("get_center_z"), &GridMap::get_center_z);

	ClassRegistry::bind_method(D_METHOD("clear"), &GridMap::clear);

	ClassRegistry::bind_method(D_METHOD("get_used_cells"), &GridMap::get_used_cells);
	ClassRegistry::bind_method(D_METHOD("get_used_cells_by_item", "item"), &GridMap::get_used_cells_by_item);

	ClassRegistry::bind_method(D_METHOD("get_used_octants"), &GridMap::get_used_octants);
	ClassRegistry::bind_method(D_METHOD("get_used_octants_by_item", "item"), &GridMap::get_used_octants_by_item);

	ClassRegistry::bind_method(D_METHOD("get_used_cells_in_octant", "octant_coords"), &GridMap::get_used_cells_in_octant);
	ClassRegistry::bind_method(D_METHOD("get_used_cells_in_octant_by_item", "octant_coords", "item"), &GridMap::get_used_cells_in_octant_by_item);

	ClassRegistry::bind_method(D_METHOD("get_octants_in_bounds", "bounds"), &GridMap::get_octants_in_bounds);
	ClassRegistry::bind_method(D_METHOD("get_used_octants_in_bounds", "bounds"), &GridMap::get_used_octants_in_bounds);

	ClassRegistry::bind_method(D_METHOD("get_octant_coords_from_cell_coords", "cell_coords"), &GridMap::get_octant_coords_from_cell_coords);

	ClassRegistry::bind_method(D_METHOD("get_meshes"), &GridMap::get_meshes);
	ClassRegistry::bind_method(D_METHOD("get_bake_meshes"), &GridMap::get_bake_meshes);
	ClassRegistry::bind_method(D_METHOD("get_bake_mesh_instance", "idx"), &GridMap::get_bake_mesh_instance);

	ClassRegistry::bind_method(D_METHOD("clear_baked_meshes"), &GridMap::clear_baked_meshes);
	ClassRegistry::bind_method(D_METHOD("make_baked_meshes", "gen_lightmap_uv", "lightmap_uv_texel_size"), &GridMap::make_baked_meshes, DEFVAL(false), DEFVAL(0.1));

	ClassRegistry::bind_method(D_METHOD("set_debug_show_octants", "enable"), &GridMap::set_debug_show_octants);
	ClassRegistry::bind_method(D_METHOD("get_debug_show_octants"), &GridMap::get_debug_show_octants);

	ClassRegistry::bind_method(D_METHOD("set_debug_octant_color", "color"), &GridMap::set_debug_octant_color);
	ClassRegistry::bind_method(D_METHOD("get_debug_octant_color"), &GridMap::get_debug_octant_color);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh_library", PROPERTY_HINT_RESOURCE_TYPE, MeshLibrary::get_static_class_name()), "set_mesh_library", "get_mesh_library");
#ifndef PHYSICS_SPATIAL_DISABLED
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "physics_material", PROPERTY_HINT_RESOURCE_TYPE, PhysicsMaterial::get_static_class_name()), "set_physics_material", "get_physics_material");
#endif // PHYSICS_SPATIAL_DISABLED
	ADD_GROUP("Cell", "cell_");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "cell_size", PROPERTY_HINT_NONE, "suffix:m"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cell_octant_size", PROPERTY_HINT_RANGE, "1,1024,1"), "set_octant_size", "get_octant_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cell_center_x"), "set_center_x", "get_center_x");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cell_center_y"), "set_center_y", "get_center_y");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cell_center_z"), "set_center_z", "get_center_z");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_scale"), "set_cell_scale", "get_cell_scale");
#ifndef PHYSICS_SPATIAL_DISABLED
	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "collision_priority"), "set_collision_priority", "get_collision_priority");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_visibility_mode", PROPERTY_HINT_ENUM, "Default,Force Show,Force Hide"), "set_collision_visibility_mode", "get_collision_visibility_mode");
#endif // PHYSICS_SPATIAL_DISABLED
	ADD_GROUP("Navigation", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "bake_navigation"), "set_bake_navigation", "is_baking_navigation");
	ADD_GROUP("Debug", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "debug_show_octants"), "set_debug_show_octants", "get_debug_show_octants");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "debug_octant_color"), "set_debug_octant_color", "get_debug_octant_color");

	BIND_CONSTANT(INVALID_CELL_ITEM);

	ADD_SIGNAL(MethodInfo("cell_size_changed", PropertyInfo(Variant::VECTOR3, "cell_size")));
	ADD_SIGNAL(MethodInfo(CoreStringName(changed)));

	BIND_ENUM_VALUE(DEBUG_VISIBILITY_MODE_DEFAULT);
	BIND_ENUM_VALUE(DEBUG_VISIBILITY_MODE_FORCE_SHOW);
	BIND_ENUM_VALUE(DEBUG_VISIBILITY_MODE_FORCE_HIDE);
}

GridMap::GridMap() {
	set_notify_transform(true);
#if defined(DEBUG_ENABLED) && !defined(NAVIGATION_SPATIAL_DISABLED)
	NavigationSystem3D::get_singleton()->connect("map_changed", member_callable(this, &GridMap::_navigation_map_changed));
	NavigationSystem3D::get_singleton()->connect("navigation_debug_changed", member_callable(this, &GridMap::_update_navigation_debug_edge_connections));
#endif // defined(DEBUG_ENABLED) && !defined(NAVIGATION_SPATIAL_DISABLED)

#if defined(DEBUG_ENABLED) && !defined(PHYSICS_SPATIAL_DISABLED)
	PhysicsSystem3D::get_singleton()->connect("_debug_changed", member_callable(this, &GridMap::_recreate_octant_data));
#endif
}

GridMap::~GridMap() {
	clear();

#ifdef DEBUG_ENABLED
	_debug_clear_octants();

	if (debug_octant_line_mesh_rid.is_valid()) {
		RS::get_singleton()->free_rid(debug_octant_line_mesh_rid);
		debug_octant_line_mesh_rid = RID();
	}

#ifndef NAVIGATION_SPATIAL_DISABLED
	NavigationSystem3D::get_singleton()->disconnect("map_changed", member_callable(this, &GridMap::_navigation_map_changed));
	NavigationSystem3D::get_singleton()->disconnect("navigation_debug_changed", member_callable(this, &GridMap::_update_navigation_debug_edge_connections));
#endif // NAVIGATION_SPATIAL_DISABLED

#endif // DEBUG_ENABLED
}
