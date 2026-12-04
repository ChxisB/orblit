/**************************************************************************/
/*  tile_set.cpp                                                          */

#include "tile_set.h"

#include "tile_grid.h"

#include "core/config/engine.h"
#include "core/containers/local_vector.h"
#include "core/containers/rb_set.h"
#include "core/io/marshalls.h"
#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/mesh.h"
#include "scene/ui/control.h"
#include "systems/rendering/rendering_system.h"

// Reads the number off a name part such as "polygon_3". False for any other part.
static bool _try_parse_index(const String &in_part, const char *in_prefix, int &out_index) {
	if (!in_part.begins_with(in_prefix) || !in_part.trim_prefix(in_prefix).is_valid_int()) {
		return false;
	}
	out_index = in_part.trim_prefix(in_prefix).to_int();
	return true;
}

// Lists a property, saving it only when `in_saved` holds.
static void _push_property(List<PropertyInfo> *out_list, PropertyInfo in_info, bool in_saved) {
	if (!in_saved) {
		in_info.usage ^= PROPERTY_USAGE_STORAGE;
	}
	out_list->push_back(in_info);
}

static PropertyInfo _group_heading(const String &in_name, const String &in_prefix = String()) {
	return PropertyInfo(Variant::NIL, in_name, PROPERTY_HINT_NONE, in_prefix, PROPERTY_USAGE_GROUP);
}

// Whether a saved value fits a listed type. An object is left to its setter, which drops a wrong class.
static bool _accepts(Variant::Type in_listed, const Variant &in_value) {
	switch (in_listed) {
		case Variant::STRING:
			return in_value.is_string();
		case Variant::OBJECT:
			return true;
		default:
			return in_value.get_type() == in_listed;
	}
}

// Tile data outside a tile set grows a layer when a saved value names one. Inside a set, the set decides.
template <typename Layers>
static bool _try_reach_layer(Layers &io_layers, int in_index, const TileSet *in_tile_set) {
	if (in_index < io_layers.size()) {
		return true;
	}
	if (in_tile_set) {
		return false;
	}
	io_layers.resize(in_index + 1);
	return true;
}

// Where a mirrored or turned copy of a polygon is cached. Zero is the polygon as drawn.
static int _transform_key(bool in_flip_h, bool in_flip_v, bool in_transpose) {
	return int(in_flip_h) | int(in_flip_v) << 1 | int(in_transpose) << 2;
}

/////////////////////////////// TileMapPattern //////////////////////////////////////

// Each cell is saved as three ints that hold six 16 bit numbers, low byte first.
void TileMapPattern::_set_tile_data(const Vector<int> &in_data_arg) {
	RETURN_IF_MSG(in_data_arg.size() % 3 != 0, "Corrupted tile data.");

	clear();

	const uint8_t *bytes = reinterpret_cast<const uint8_t *>(in_data_arg.ptr());
	for (int cell = 0; cell < in_data_arg.size() / 3; cell++) {
		uint16_t numbers[6];
		for (int i = 0; i < 6; i++) {
			numbers[i] = decode_uint16(bytes + cell * 12 + i * 2);
		}
		// Only the cell position is signed.
		set_cell(Vector2i(int16_t(numbers[0]), int16_t(numbers[1])), numbers[2], Vector2i(numbers[3], numbers[4]), numbers[5]);
	}
	emit_signal(CoreStringName(changed));
}

Vector<int> TileMapPattern::_get_tile_data() const {
	Vector<int> data;
	data.resize(pattern.size() * 3);
	uint8_t *bytes = reinterpret_cast<uint8_t *>(data.ptrw());

	for (const KeyValue<Vector2i, TileMapCell> &cell : pattern) {
		const uint16_t numbers[6] = {
			uint16_t(cell.key.x),
			uint16_t(cell.key.y),
			uint16_t(cell.value.source_id),
			uint16_t(cell.value.coord_x),
			uint16_t(cell.value.coord_y),
			uint16_t(cell.value.alternative_tile),
		};
		for (const uint16_t number : numbers) {
			encode_uint16(number, bytes);
			bytes += 2;
		}
	}
	return data;
}

void TileMapPattern::set_cell(const Vector2i &in_coords, int in_source_id, const Vector2i in_atlas_coords, int in_alternative_tile) {
	RETURN_IF_MSG(in_coords.x < 0 || in_coords.y < 0, vformat("Cannot set cell with negative coords in a TileMapPattern. Wrong coords: %s", in_coords));

	size = size.max(in_coords + Vector2i(1, 1));
	pattern[in_coords] = TileMapCell(in_source_id, in_atlas_coords, in_alternative_tile);
	emit_changed();
}

bool TileMapPattern::has_cell(const Vector2i &in_coords) const {
	return pattern.has(in_coords);
}

void TileMapPattern::remove_cell(const Vector2i &in_coords, bool in_update_size) {
	RETURN_IF(!pattern.has(in_coords));

	pattern.erase(in_coords);
	if (in_update_size) {
		size = Size2i();
		for (const KeyValue<Vector2i, TileMapCell> &E : pattern) {
			size = size.max(E.key + Vector2i(1, 1));
		}
	}
	emit_changed();
}

int TileMapPattern::get_cell_source_id(const Vector2i &in_coords) const {
	RETURN_VALUE_IF(!pattern.has(in_coords), TileSet::INVALID_SOURCE);

	return pattern[in_coords].source_id;
}

Vector2i TileMapPattern::get_cell_atlas_coords(const Vector2i &in_coords) const {
	RETURN_VALUE_IF(!pattern.has(in_coords), TileSetSource::INVALID_ATLAS_COORDS);

	return pattern[in_coords].get_atlas_coords();
}

int TileMapPattern::get_cell_alternative_tile(const Vector2i &in_coords) const {
	RETURN_VALUE_IF(!pattern.has(in_coords), TileSetSource::INVALID_TILE_ALTERNATIVE);

	return pattern[in_coords].alternative_tile;
}

TypedArray<Vector2i> TileMapPattern::get_used_cells() const {
	// Returns the cells used in the tilemap.
	TypedArray<Vector2i> a;
	a.resize(pattern.size());
	int i = 0;
	for (const KeyValue<Vector2i, TileMapCell> &E : pattern) {
		Vector2i p(E.key.x, E.key.y);
		a[i++] = p;
	}

	return a;
}

Size2i TileMapPattern::get_size() const {
	return size;
}

void TileMapPattern::set_size(const Size2i &in_size_arg) {
	for (const KeyValue<Vector2i, TileMapCell> &E : pattern) {
		Vector2i coords = E.key;
		if (in_size_arg.x <= coords.x || in_size_arg.y <= coords.y) {
			RETURN_AFTER_ERROR_MSG(vformat("Cannot set pattern size to %s, it contains a tile at %s. Size can only be increased.", in_size_arg, coords));
		};
	}

	size = in_size_arg;
	emit_changed();
}

bool TileMapPattern::is_empty() const {
	return pattern.is_empty();
}

void TileMapPattern::clear() {
	size = Size2i();
	pattern.clear();
	emit_changed();
}

bool TileMapPattern::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == "tile_data") {
		if (in_value.is_array()) {
			_set_tile_data(in_value);
			return true;
		}
		return false;
	}
	return false;
}

bool TileMapPattern::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == "tile_data") {
		out_ret = _get_tile_data();
		return true;
	}
	return false;
}

void TileMapPattern::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "tile_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
}

void TileMapPattern::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_cell", "coords", "source_id", "atlas_coords", "alternative_tile"), &TileMapPattern::set_cell, DEFVAL(TileSet::INVALID_SOURCE), DEFVAL(TileSetSource::INVALID_ATLAS_COORDS), DEFVAL(TileSetSource::INVALID_TILE_ALTERNATIVE));
	ClassRegistry::bind_method(D_METHOD("has_cell", "coords"), &TileMapPattern::has_cell);
	ClassRegistry::bind_method(D_METHOD("remove_cell", "coords", "update_size"), &TileMapPattern::remove_cell);
	ClassRegistry::bind_method(D_METHOD("get_cell_source_id", "coords"), &TileMapPattern::get_cell_source_id);
	ClassRegistry::bind_method(D_METHOD("get_cell_atlas_coords", "coords"), &TileMapPattern::get_cell_atlas_coords);
	ClassRegistry::bind_method(D_METHOD("get_cell_alternative_tile", "coords"), &TileMapPattern::get_cell_alternative_tile);

	ClassRegistry::bind_method(D_METHOD("get_used_cells"), &TileMapPattern::get_used_cells);
	ClassRegistry::bind_method(D_METHOD("get_size"), &TileMapPattern::get_size);
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &TileMapPattern::set_size);
	ClassRegistry::bind_method(D_METHOD("is_empty"), &TileMapPattern::is_empty);
}

/////////////////////////////// TileSet //////////////////////////////////////

bool TileSet::TerrainsPattern::is_valid() const {
	return valid;
}

bool TileSet::TerrainsPattern::is_erase_pattern() const {
	return not_empty_terrains_count == 0;
}

bool TileSet::TerrainsPattern::operator<(const TerrainsPattern &in_terrains_pattern) const {
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		if (is_valid_bit[i] != in_terrains_pattern.is_valid_bit[i]) {
			return is_valid_bit[i] < in_terrains_pattern.is_valid_bit[i];
		}
	}
	if (terrain != in_terrains_pattern.terrain) {
		return terrain < in_terrains_pattern.terrain;
	}
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		if (is_valid_bit[i] && bits[i] != in_terrains_pattern.bits[i]) {
			return bits[i] < in_terrains_pattern.bits[i];
		}
	}
	return false;
}

bool TileSet::TerrainsPattern::operator==(const TerrainsPattern &in_terrains_pattern) const {
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		if (is_valid_bit[i] != in_terrains_pattern.is_valid_bit[i]) {
			return false;
		}
		if (is_valid_bit[i] && bits[i] != in_terrains_pattern.bits[i]) {
			return false;
		}
	}
	if (terrain != in_terrains_pattern.terrain) {
		return false;
	}
	return true;
}

void TileSet::TerrainsPattern::set_terrain(int in_terrain) {
	RETURN_IF(in_terrain < -1);

	terrain = in_terrain;
}

int TileSet::TerrainsPattern::get_terrain() const {
	return terrain;
}

void TileSet::TerrainsPattern::set_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit, int in_terrain) {
	RETURN_IF(in_peering_bit == TileSet::CELL_NEIGHBOR_MAX);
	RETURN_IF(!is_valid_bit[in_peering_bit]);
	RETURN_IF(in_terrain < -1);

	// Update the "is_erase_pattern" status.
	if (in_terrain >= 0 && bits[in_peering_bit] < 0) {
		not_empty_terrains_count++;
	} else if (in_terrain < 0 && bits[in_peering_bit] >= 0) {
		not_empty_terrains_count--;
	}

	bits[in_peering_bit] = in_terrain;
}

int TileSet::TerrainsPattern::get_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit) const {
	RETURN_VALUE_IF(in_peering_bit == TileSet::CELL_NEIGHBOR_MAX, -1);
	RETURN_VALUE_IF(!is_valid_bit[in_peering_bit], -1);
	return bits[in_peering_bit];
}

void TileSet::TerrainsPattern::from_array(Array in_terrains) {
	set_terrain(in_terrains[0]);
	int in_array_index = 1;
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		if (is_valid_bit[i]) {
			RETURN_IF_BAD_INDEX(in_array_index, in_terrains.size());
			set_terrain_peering_bit(TileSet::CellNeighbor(i), in_terrains[in_array_index]);
			in_array_index++;
		}
	}
}

Array TileSet::TerrainsPattern::as_array() const {
	Array output = { get_terrain() };
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		if (is_valid_bit[i]) {
			output.push_back(bits[i]);
		}
	}
	return output;
}

TileSet::TerrainsPattern::TerrainsPattern(const TileSet *in_tile_set, int in_terrain_set) {
	RETURN_IF(in_terrain_set < 0);
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		is_valid_bit[i] = (in_tile_set->is_valid_terrain_peering_bit(in_terrain_set, TileSet::CellNeighbor(i)));
		bits[i] = -1;
	}
	valid = true;
}

const int TileSet::INVALID_SOURCE = -1;

const char *TileSet::CELL_NEIGHBOR_ENUM_TO_TEXT[] = {
	PNAME("right_side"),
	PNAME("right_corner"),
	PNAME("bottom_right_side"),
	PNAME("bottom_right_corner"),
	PNAME("bottom_side"),
	PNAME("bottom_corner"),
	PNAME("bottom_left_side"),
	PNAME("bottom_left_corner"),
	PNAME("left_side"),
	PNAME("left_corner"),
	PNAME("top_left_side"),
	PNAME("top_left_corner"),
	PNAME("top_side"),
	PNAME("top_corner"),
	PNAME("top_right_side"),
	PNAME("top_right_corner"),
};

// -- Shape and layout --
void TileSet::set_tile_shape(TileSet::TileShape in_shape) {
	tile_shape = in_shape;

	for (KeyValue<int, Ref<TileSetSource>> &E_source : sources) {
		E_source.value->notify_tile_data_properties_should_change();
	}

	terrain_bits_meshes_dirty = true;
	tile_meshes_dirty = true;
	notify_property_list_changed();
	emit_changed();
}
TileSet::TileShape TileSet::get_tile_shape() const {
	return tile_shape;
}

void TileSet::set_tile_layout(TileSet::TileLayout in_layout) {
	tile_layout = in_layout;
	emit_changed();
}
TileSet::TileLayout TileSet::get_tile_layout() const {
	return tile_layout;
}

void TileSet::set_tile_offset_axis(TileSet::TileOffsetAxis in_alignment) {
	tile_offset_axis = in_alignment;

	for (KeyValue<int, Ref<TileSetSource>> &E_source : sources) {
		E_source.value->notify_tile_data_properties_should_change();
	}

	terrain_bits_meshes_dirty = true;
	tile_meshes_dirty = true;
	emit_changed();
}
TileSet::TileOffsetAxis TileSet::get_tile_offset_axis() const {
	return tile_offset_axis;
}

void TileSet::set_tile_size(Size2i in_size_arg) {
	RETURN_IF(in_size_arg.x < 1 || in_size_arg.y < 1);
	tile_size = in_size_arg;
	terrain_bits_meshes_dirty = true;
	tile_meshes_dirty = true;
	emit_changed();
}
Size2i TileSet::get_tile_size() const {
	return tile_size;
}

int TileSet::get_next_source_id() const {
	return next_source_id;
}

void TileSet::_update_terrains_cache() {
	if (!terrains_cache_dirty) {
		return;
	}
	per_terrain_pattern_tiles.resize(terrain_sets.size());
	for (RBMap<TerrainsPattern, RBSet<TileMapCell>> &cells : per_terrain_pattern_tiles) {
		cells.clear();
	}
	for (const KeyValue<int, Ref<TileSetSource>> &source : sources) {
		const Ref<TileSetAtlasSource> atlas = source.value;
		if (atlas.is_valid()) {
			_cache_atlas_terrains(source.key, *atlas.ptr());
		}
	}
	_cache_empty_terrains();
	terrains_cache_dirty = false;
}

void TileSet::_cache_atlas_terrains(int in_source_id, const TileSetAtlasSource &in_atlas) {
	for (int i = 0; i < in_atlas.get_tiles_count(); i++) {
		const Vector2i coords = in_atlas.get_tile_id(i);
		for (int k = 0; k < in_atlas.get_alternative_tiles_count(coords); k++) {
			const int alternative = in_atlas.get_alternative_tile_id(coords, k);
			_cache_tile_terrains(TileMapCell(in_source_id, coords, alternative), *in_atlas.get_tile_data(coords, alternative));
		}
	}
}

// Files a tile under its pattern, if it paints any terrain at all.
void TileSet::_cache_tile_terrains(const TileMapCell &in_cell, const TileData &in_data) {
	const int terrain_set = in_data.get_terrain_set();
	// Tile data can name a set the tile set no longer has.
	if (terrain_set < 0 || terrain_set >= terrain_sets.size()) {
		return;
	}
	const TerrainsPattern pattern = in_data.get_terrains_pattern();
	if (pattern.get_terrain() >= 0 || !pattern.is_erase_pattern()) {
		per_terrain_pattern_tiles[terrain_set][pattern].insert(in_cell);
	}
}

// Erasing is a pattern too: it has no terrain and its only tile is no tile.
void TileSet::_cache_empty_terrains() {
	const TileMapCell no_tile(INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);
	for (int i = 0; i < terrain_sets.size(); i++) {
		per_terrain_pattern_tiles[i][TerrainsPattern(this, i)].insert(no_tile);
	}
}

void TileSet::_compute_next_source_id() {
	while (sources.has(next_source_id)) {
		next_source_id = (next_source_id + 1) % 1073741824; // 2 ** 30
	};
}

// Sources management
int TileSet::add_source(Ref<TileSetSource> in_tile_set_source, int in_atlas_source_id_override) {
	RETURN_VALUE_IF(in_tile_set_source.is_null(), TileSet::INVALID_SOURCE);
	RETURN_VALUE_IF_MSG(in_atlas_source_id_override >= 0 && (sources.has(in_atlas_source_id_override)), TileSet::INVALID_SOURCE, vformat("Cannot create TileSet atlas source. Another atlas source exists with id %d.", in_atlas_source_id_override));
	RETURN_VALUE_IF_MSG(in_atlas_source_id_override < 0 && in_atlas_source_id_override != TileSet::INVALID_SOURCE, TileSet::INVALID_SOURCE, vformat("Provided source ID %d is not valid. Negative source IDs are not allowed.", in_atlas_source_id_override));

	int new_source_id = in_atlas_source_id_override >= 0 ? in_atlas_source_id_override : next_source_id;
	sources[new_source_id] = in_tile_set_source;
	source_ids.ordered_insert(new_source_id);
	TileSet *old_tileset = in_tile_set_source->get_tile_set();
	if (old_tileset != this && old_tileset != nullptr) {
		// If the source is already in a TileSet (might happen when duplicating), remove it from the other TileSet.
		old_tileset->remove_source_ptr(in_tile_set_source.ptr());
	}
	in_tile_set_source->set_tile_set(this);
	_compute_next_source_id();

	sources[new_source_id]->connect_changed(member_callable(this, &TileSet::_source_changed));

	terrains_cache_dirty = true;
	emit_changed();

	return new_source_id;
}

void TileSet::remove_source(int in_source_id) {
	RETURN_IF_MSG(!sources.has(in_source_id), vformat("Cannot remove TileSet atlas source. No tileset atlas source with id %d.", in_source_id));

	sources[in_source_id]->disconnect_changed(member_callable(this, &TileSet::_source_changed));

	sources[in_source_id]->set_tile_set(nullptr);
	sources.erase(in_source_id);
	source_ids.erase(in_source_id);

	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::remove_source_ptr(TileSetSource *in_tile_set_source) {
	for (const KeyValue<int, Ref<TileSetSource>> &kv : sources) {
		if (kv.value.ptr() == in_tile_set_source) {
			remove_source(kv.key);
			return;
		}
	}
	RETURN_AFTER_ERROR_MSG(vformat("Attempting to remove source from a tileset, but the tileset doesn't have it: %s", in_tile_set_source));
}

void TileSet::set_source_id(int in_source_id, int in_new_source_id) {
	RETURN_IF(in_new_source_id < 0);
	RETURN_IF_MSG(!sources.has(in_source_id), vformat("Cannot change TileSet atlas source ID. No tileset atlas source with id %d.", in_source_id));
	if (in_source_id == in_new_source_id) {
		return;
	}

	RETURN_IF_MSG(sources.has(in_new_source_id), vformat("Cannot change TileSet atlas source ID. Another atlas source exists with id %d.", in_new_source_id));

	sources[in_new_source_id] = sources[in_source_id];
	sources.erase(in_source_id);

	source_ids.erase(in_source_id);
	source_ids.ordered_insert(in_new_source_id);

	_compute_next_source_id();

	terrains_cache_dirty = true;
	emit_changed();
}

bool TileSet::has_source(int in_source_id) const {
	return sources.has(in_source_id);
}

Ref<TileSetSource> TileSet::get_source(int in_source_id) const {
	RETURN_VALUE_IF_MSG(!sources.has(in_source_id), nullptr, vformat("No TileSet atlas source with id %d.", in_source_id));

	return sources[in_source_id];
}

int TileSet::get_source_count() const {
	return source_ids.size();
}

int TileSet::get_source_id(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, source_ids.size(), TileSet::INVALID_SOURCE);
	return source_ids[in_index];
}

// Rendering
void TileSet::set_uv_clipping(bool in_uv_clipping) {
	if (uv_clipping == in_uv_clipping) {
		return;
	}
	uv_clipping = in_uv_clipping;
	emit_changed();
}

bool TileSet::is_uv_clipping() const {
	return uv_clipping;
}

int TileSet::get_occlusion_layers_count() const {
	return occlusion_layers.size();
}

void TileSet::add_occlusion_layer(int in_index) {
	if (in_index < 0) {
		in_index = occlusion_layers.size();
	}
	RETURN_IF_BAD_INDEX(in_index, occlusion_layers.size() + 1);
	occlusion_layers.insert(in_index, OcclusionLayer());

	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->add_occlusion_layer(in_index);
	}

	notify_property_list_changed();
	emit_changed();
}

void TileSet::move_occlusion_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, occlusion_layers.size());
	RETURN_IF_BAD_INDEX(in_to_pos, occlusion_layers.size() + 1);
	occlusion_layers.insert(in_to_pos, occlusion_layers[in_from_index]);
	occlusion_layers.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->move_occlusion_layer(in_from_index, in_to_pos);
	}
	notify_property_list_changed();
	emit_changed();
}

void TileSet::remove_occlusion_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, occlusion_layers.size());
	occlusion_layers.remove_at(in_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->remove_occlusion_layer(in_index);
	}
	notify_property_list_changed();
	emit_changed();
}

void TileSet::set_occlusion_layer_light_mask(int in_layer_index, int in_light_mask) {
	RETURN_IF_BAD_INDEX(in_layer_index, occlusion_layers.size());
	occlusion_layers.write[in_layer_index].light_mask = in_light_mask;
	emit_changed();
}

int TileSet::get_occlusion_layer_light_mask(int in_layer_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_index, occlusion_layers.size(), 0);
	return occlusion_layers[in_layer_index].light_mask;
}

void TileSet::set_occlusion_layer_sdf_collision(int in_layer_index, bool in_sdf_collision) {
	RETURN_IF_BAD_INDEX(in_layer_index, occlusion_layers.size());
	occlusion_layers.write[in_layer_index].sdf_collision = in_sdf_collision;
	emit_changed();
}

bool TileSet::get_occlusion_layer_sdf_collision(int in_layer_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_index, occlusion_layers.size(), false);
	return occlusion_layers[in_layer_index].sdf_collision;
}

#ifndef PHYSICS_PLANAR_DISABLED
int TileSet::get_physics_layers_count() const {
	return physics_layers.size();
}

void TileSet::add_physics_layer(int in_index) {
	if (in_index < 0) {
		in_index = physics_layers.size();
	}
	RETURN_IF_BAD_INDEX(in_index, physics_layers.size() + 1);
	physics_layers.insert(in_index, PhysicsLayer());

	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->add_physics_layer(in_index);
	}

	notify_property_list_changed();
	emit_changed();
}

void TileSet::move_physics_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, physics_layers.size());
	RETURN_IF_BAD_INDEX(in_to_pos, physics_layers.size() + 1);
	physics_layers.insert(in_to_pos, physics_layers[in_from_index]);
	physics_layers.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->move_physics_layer(in_from_index, in_to_pos);
	}
	notify_property_list_changed();
	emit_changed();
}

void TileSet::remove_physics_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, physics_layers.size());
	physics_layers.remove_at(in_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->remove_physics_layer(in_index);
	}
	notify_property_list_changed();
	emit_changed();
}

void TileSet::set_physics_layer_collision_layer(int in_layer_index, uint32_t in_layer) {
	RETURN_IF_BAD_INDEX(in_layer_index, physics_layers.size());
	physics_layers.write[in_layer_index].collision_layer = in_layer;
	emit_changed();
}

uint32_t TileSet::get_physics_layer_collision_layer(int in_layer_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_index, physics_layers.size(), 0);
	return physics_layers[in_layer_index].collision_layer;
}

void TileSet::set_physics_layer_collision_mask(int in_layer_index, uint32_t in_mask_arg) {
	RETURN_IF_BAD_INDEX(in_layer_index, physics_layers.size());
	physics_layers.write[in_layer_index].collision_mask = in_mask_arg;
	emit_changed();
}

uint32_t TileSet::get_physics_layer_collision_mask(int in_layer_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_index, physics_layers.size(), 0);
	return physics_layers[in_layer_index].collision_mask;
}

void TileSet::set_physics_layer_collision_priority(int in_layer_index, real_t in_priority) {
	RETURN_IF_BAD_INDEX(in_layer_index, physics_layers.size());
	physics_layers.write[in_layer_index].collision_priority = in_priority;
	emit_changed();
}

real_t TileSet::get_physics_layer_collision_priority(int in_layer_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_index, physics_layers.size(), 0);
	return physics_layers[in_layer_index].collision_priority;
}

void TileSet::set_physics_layer_physics_material(int in_layer_index, Ref<PhysicsMaterial> in_physics_material) {
	RETURN_IF_BAD_INDEX(in_layer_index, physics_layers.size());
	physics_layers.write[in_layer_index].physics_material = in_physics_material;
}

Ref<PhysicsMaterial> TileSet::get_physics_layer_physics_material(int in_layer_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_index, physics_layers.size(), Ref<PhysicsMaterial>());
	return physics_layers[in_layer_index].physics_material;
}
#endif // PHYSICS_PLANAR_DISABLED

// Terrains
int TileSet::get_terrain_sets_count() const {
	return terrain_sets.size();
}

void TileSet::add_terrain_set(int in_index) {
	if (in_index < 0) {
		in_index = terrain_sets.size();
	}
	RETURN_IF_BAD_INDEX(in_index, terrain_sets.size() + 1);
	terrain_sets.insert(in_index, TerrainSet());

	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->add_terrain_set(in_index);
	}

	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::move_terrain_set(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, terrain_sets.size());
	RETURN_IF_BAD_INDEX(in_to_pos, terrain_sets.size() + 1);
	terrain_sets.insert(in_to_pos, terrain_sets[in_from_index]);
	terrain_sets.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->move_terrain_set(in_from_index, in_to_pos);
	}
	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::remove_terrain_set(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, terrain_sets.size());
	terrain_sets.remove_at(in_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->remove_terrain_set(in_index);
	}
	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::set_terrain_set_mode(int in_terrain_set, TerrainMode in_terrain_mode) {
	RETURN_IF_BAD_INDEX(in_terrain_set, terrain_sets.size());
	terrain_sets.write[in_terrain_set].mode = in_terrain_mode;
	for (KeyValue<int, Ref<TileSetSource>> &E_source : sources) {
		E_source.value->notify_tile_data_properties_should_change();
	}

	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

TileSet::TerrainMode TileSet::get_terrain_set_mode(int in_terrain_set) const {
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, terrain_sets.size(), TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES);
	return terrain_sets[in_terrain_set].mode;
}

int TileSet::get_terrains_count(int in_terrain_set) const {
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, terrain_sets.size(), -1);
	return terrain_sets[in_terrain_set].terrains.size();
}

void TileSet::add_terrain(int in_terrain_set, int in_index) {
	RETURN_IF_BAD_INDEX(in_terrain_set, terrain_sets.size());
	Vector<Terrain> &terrains = terrain_sets.write[in_terrain_set].terrains;
	if (in_index < 0) {
		in_index = terrains.size();
	}
	RETURN_IF_BAD_INDEX(in_index, terrains.size() + 1);
	terrains.insert(in_index, Terrain());

	// Default name and color
	float hue_rotate = (terrains.size() % 16) / 16.0;
	Color c;
	c.set_hsv(Math::fmod(float(hue_rotate), float(1.0)), 0.5, 0.5);
	terrains.write[in_index].color = c;
	terrains.write[in_index].name = String(vformat("Terrain %d", in_index));

	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->add_terrain(in_terrain_set, in_index);
	}

	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::move_terrain(int in_terrain_set, int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_terrain_set, terrain_sets.size());
	Vector<Terrain> &terrains = terrain_sets.write[in_terrain_set].terrains;

	RETURN_IF_BAD_INDEX(in_from_index, terrains.size());
	RETURN_IF_BAD_INDEX(in_to_pos, terrains.size() + 1);
	terrains.insert(in_to_pos, terrains[in_from_index]);
	terrains.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->move_terrain(in_terrain_set, in_from_index, in_to_pos);
	}
	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::remove_terrain(int in_terrain_set, int in_index) {
	RETURN_IF_BAD_INDEX(in_terrain_set, terrain_sets.size());
	Vector<Terrain> &terrains = terrain_sets.write[in_terrain_set].terrains;

	RETURN_IF_BAD_INDEX(in_index, terrains.size());
	terrains.remove_at(in_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->remove_terrain(in_terrain_set, in_index);
	}
	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::clear_terrains(int in_terrain_set) {
	RETURN_IF_BAD_INDEX(in_terrain_set, terrain_sets.size());
	Vector<Terrain> &terrains = terrain_sets.write[in_terrain_set].terrains;

	int terrain_count = terrains.size();
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		for (int i = terrain_count - 1; i >= 0; i--) {
			source.value->remove_terrain(in_terrain_set, i);
		}
	}
	terrains.clear();
	notify_property_list_changed();
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::set_terrain_name(int in_terrain_set, int in_terrain_index, String in_name_arg) {
	RETURN_IF_BAD_INDEX(in_terrain_set, terrain_sets.size());
	RETURN_IF_BAD_INDEX(in_terrain_index, terrain_sets[in_terrain_set].terrains.size());
	terrain_sets.write[in_terrain_set].terrains.write[in_terrain_index].name = in_name_arg;
	emit_changed();
}

String TileSet::get_terrain_name(int in_terrain_set, int in_terrain_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, terrain_sets.size(), String());
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_index, terrain_sets[in_terrain_set].terrains.size(), String());
	return terrain_sets[in_terrain_set].terrains[in_terrain_index].name;
}

void TileSet::set_terrain_color(int in_terrain_set, int in_terrain_index, Color in_color) {
	RETURN_IF_BAD_INDEX(in_terrain_set, terrain_sets.size());
	RETURN_IF_BAD_INDEX(in_terrain_index, terrain_sets[in_terrain_set].terrains.size());
	if (in_color.a != 1.0) {
		PRINT_WARNING("Terrain color should have alpha == 1.0");
		in_color.a = 1.0;
	}
	terrain_sets.write[in_terrain_set].terrains.write[in_terrain_index].color = in_color;
	emit_changed();
}

Color TileSet::get_terrain_color(int in_terrain_set, int in_terrain_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, terrain_sets.size(), Color());
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_index, terrain_sets[in_terrain_set].terrains.size(), Color());
	return terrain_sets[in_terrain_set].terrains[in_terrain_index].color;
}

bool TileSet::is_valid_terrain_peering_bit_for_mode(TileSet::TerrainMode in_terrain_mode, TileSet::CellNeighbor in_peering_bit) const {
	if (tile_shape == TileSet::TILE_SHAPE_SQUARE) {
		if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_SIDES) {
			if (in_peering_bit == TileSet::CELL_NEIGHBOR_RIGHT_SIDE ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_SIDE ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_LEFT_SIDE ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_SIDE) {
				return true;
			}
		}
		if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS) {
			if (in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER) {
				return true;
			}
		}
	} else if (tile_shape == TileSet::TILE_SHAPE_ISOMETRIC) {
		if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_SIDES) {
			if (in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE) {
				return true;
			}
		}
		if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS) {
			if (in_peering_bit == TileSet::CELL_NEIGHBOR_RIGHT_CORNER ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_CORNER ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_LEFT_CORNER ||
					in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_CORNER) {
				return true;
			}
		}
	} else {
		if (get_tile_offset_axis() == TileSet::TILE_OFFSET_AXIS_HORIZONTAL) {
			if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_SIDES) {
				if (in_peering_bit == TileSet::CELL_NEIGHBOR_RIGHT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_LEFT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE) {
					return true;
				}
			}
			if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS) {
				if (in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER) {
					return true;
				}
			}
		} else {
			if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_SIDES) {
				if (in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_SIDE ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE) {
					return true;
				}
			}
			if (in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES || in_terrain_mode == TileSet::TERRAIN_MODE_MATCH_CORNERS) {
				if (in_peering_bit == TileSet::CELL_NEIGHBOR_RIGHT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_LEFT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER ||
						in_peering_bit == TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER) {
					return true;
				}
			}
		}
	}
	return false;
}

bool TileSet::is_valid_terrain_peering_bit(int in_terrain_set, TileSet::CellNeighbor in_peering_bit) const {
	if (in_terrain_set < 0 || in_terrain_set >= get_terrain_sets_count()) {
		return false;
	}

	TileSet::TerrainMode terrain_mode = get_terrain_set_mode(in_terrain_set);
	return is_valid_terrain_peering_bit_for_mode(terrain_mode, in_peering_bit);
}

#ifndef NAVIGATION_PLANAR_DISABLED
// Navigation
int TileSet::get_navigation_layers_count() const {
	return navigation_layers.size();
}

void TileSet::add_navigation_layer(int in_index) {
	if (in_index < 0) {
		in_index = navigation_layers.size();
	}
	RETURN_IF_BAD_INDEX(in_index, navigation_layers.size() + 1);
	navigation_layers.insert(in_index, NavigationLayer());

	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->add_navigation_layer(in_index);
	}

	notify_property_list_changed();
	emit_changed();
}

void TileSet::move_navigation_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, navigation_layers.size());
	RETURN_IF_BAD_INDEX(in_to_pos, navigation_layers.size() + 1);
	navigation_layers.insert(in_to_pos, navigation_layers[in_from_index]);
	navigation_layers.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->move_navigation_layer(in_from_index, in_to_pos);
	}
	notify_property_list_changed();
	emit_changed();
}

void TileSet::remove_navigation_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, navigation_layers.size());
	navigation_layers.remove_at(in_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->remove_navigation_layer(in_index);
	}
	notify_property_list_changed();
	emit_changed();
}

void TileSet::set_navigation_layer_layers(int in_layer_index, uint32_t in_layers) {
	RETURN_IF_BAD_INDEX(in_layer_index, navigation_layers.size());
	navigation_layers.write[in_layer_index].layers = in_layers;
	emit_changed();
}

uint32_t TileSet::get_navigation_layer_layers(int in_layer_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_index, navigation_layers.size(), 0);
	return navigation_layers[in_layer_index].layers;
}

void TileSet::set_navigation_layer_layer_value(int in_layer_index, int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Navigation layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Navigation layer number must be between 1 and 32 inclusive.");

	uint32_t _navigation_layers = get_navigation_layer_layers(in_layer_index);

	if (in_value) {
		_navigation_layers |= 1 << (in_layer_number - 1);
	} else {
		_navigation_layers &= ~(1 << (in_layer_number - 1));
	}

	set_navigation_layer_layers(in_layer_index, _navigation_layers);
}

bool TileSet::get_navigation_layer_layer_value(int in_layer_index, int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Navigation layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Navigation layer number must be between 1 and 32 inclusive.");

	return get_navigation_layer_layers(in_layer_index) & (1 << (in_layer_number - 1));
}
#endif // NAVIGATION_PLANAR_DISABLED

// Custom data.
int TileSet::get_custom_data_layers_count() const {
	return custom_data_layers.size();
}

void TileSet::add_custom_data_layer(int in_index) {
	if (in_index < 0) {
		in_index = custom_data_layers.size();
	}
	RETURN_IF_BAD_INDEX(in_index, custom_data_layers.size() + 1);
	custom_data_layers.insert(in_index, CustomDataLayer());

	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->add_custom_data_layer(in_index);
	}

	notify_property_list_changed();
	emit_changed();
}

void TileSet::move_custom_data_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, custom_data_layers.size());
	RETURN_IF_BAD_INDEX(in_to_pos, custom_data_layers.size() + 1);
	custom_data_layers.insert(in_to_pos, custom_data_layers[in_from_index]);
	custom_data_layers.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->move_custom_data_layer(in_from_index, in_to_pos);
	}
	notify_property_list_changed();
	emit_changed();
}

void TileSet::remove_custom_data_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, custom_data_layers.size());
	custom_data_layers.remove_at(in_index);

	String to_erase;
	for (KeyValue<String, int> &E : custom_data_layers_by_name) {
		if (E.value == in_index) {
			to_erase = E.key;
		} else if (E.value > in_index) {
			E.value--;
		}
	}
	custom_data_layers_by_name.erase(to_erase);

	for (KeyValue<int, Ref<TileSetSource>> source : sources) {
		source.value->remove_custom_data_layer(in_index);
	}
	notify_property_list_changed();
	emit_changed();
}

int TileSet::get_custom_data_layer_by_name(String in_value) const {
	if (custom_data_layers_by_name.has(in_value)) {
		return custom_data_layers_by_name[in_value];
	} else {
		return -1;
	}
}

void TileSet::set_custom_data_layer_name(int in_layer_id, String in_value) {
	RETURN_IF_BAD_INDEX(in_layer_id, custom_data_layers.size());

	// Exit if another property has the same name.
	if (!in_value.is_empty()) {
		for (int other_layer_id = 0; other_layer_id < get_custom_data_layers_count(); other_layer_id++) {
			if (other_layer_id != in_layer_id && get_custom_data_layer_name(other_layer_id) == in_value) {
				RETURN_AFTER_ERROR_MSG(vformat("There is already a custom property named %s", in_value));
			}
		}
	}

	if (in_value.is_empty() && custom_data_layers_by_name.has(in_value)) {
		custom_data_layers_by_name.erase(in_value);
	} else {
		custom_data_layers_by_name[in_value] = in_layer_id;
	}

	custom_data_layers.write[in_layer_id].name = in_value;
	emit_changed();
}

bool TileSet::has_custom_data_layer_by_name(const String &in_value) const {
	return custom_data_layers_by_name.has(in_value);
}

String TileSet::get_custom_data_layer_name(int in_layer_id) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, custom_data_layers.size(), "");
	return custom_data_layers[in_layer_id].name;
}

void TileSet::set_custom_data_layer_type(int in_layer_id, Variant::Type in_value) {
	RETURN_IF_BAD_INDEX(in_layer_id, custom_data_layers.size());
	custom_data_layers.write[in_layer_id].type = in_value;

	for (KeyValue<int, Ref<TileSetSource>> &E_source : sources) {
		E_source.value->notify_tile_data_properties_should_change();
	}

	emit_changed();
}

Variant::Type TileSet::get_custom_data_layer_type(int in_layer_id) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, custom_data_layers.size(), Variant::NIL);
	return custom_data_layers[in_layer_id].type;
}

void TileSet::set_source_level_tile_proxy(int in_source_from, int in_source_to) {
	RETURN_IF(in_source_from == TileSet::INVALID_SOURCE || in_source_to == TileSet::INVALID_SOURCE);

	source_level_proxies[in_source_from] = in_source_to;

	emit_changed();
}

int TileSet::get_source_level_tile_proxy(int in_source_from) {
	RETURN_VALUE_IF(!source_level_proxies.has(in_source_from), TileSet::INVALID_SOURCE);

	return source_level_proxies[in_source_from];
}

bool TileSet::has_source_level_tile_proxy(int in_source_from) {
	return source_level_proxies.has(in_source_from);
}

void TileSet::remove_source_level_tile_proxy(int in_source_from) {
	RETURN_IF(!source_level_proxies.has(in_source_from));

	source_level_proxies.erase(in_source_from);

	emit_changed();
}

void TileSet::set_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_source_to, Vector2i in_coords_to) {
	RETURN_IF(in_source_from == TileSet::INVALID_SOURCE || in_source_to == TileSet::INVALID_SOURCE);
	RETURN_IF(in_coords_from == TileSetSource::INVALID_ATLAS_COORDS || in_coords_to == TileSetSource::INVALID_ATLAS_COORDS);

	Array from = { in_source_from, in_coords_from };
	Array to = { in_source_to, in_coords_to };
	coords_level_proxies[from] = to;

	emit_changed();
}

Array TileSet::get_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from) {
	Array from = { in_source_from, in_coords_from };
	RETURN_VALUE_IF(!coords_level_proxies.has(from), Array());
	return coords_level_proxies[from];
}

bool TileSet::has_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from) {
	Array from = { in_source_from, in_coords_from };
	return coords_level_proxies.has(from);
}

void TileSet::remove_coords_level_tile_proxy(int in_source_from, Vector2i in_coords_from) {
	Array from = { in_source_from, in_coords_from };
	RETURN_IF(!coords_level_proxies.has(from));

	coords_level_proxies.erase(from);

	emit_changed();
}

void TileSet::set_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from, int in_source_to, Vector2i in_coords_to, int in_alternative_to) {
	RETURN_IF(in_source_from == TileSet::INVALID_SOURCE || in_source_to == TileSet::INVALID_SOURCE);
	RETURN_IF(in_coords_from == TileSetSource::INVALID_ATLAS_COORDS || in_coords_to == TileSetSource::INVALID_ATLAS_COORDS);

	Array from = { in_source_from, in_coords_from, in_alternative_from };
	Array to = { in_source_to, in_coords_to, in_alternative_to };
	alternative_level_proxies[from] = to;

	emit_changed();
}

Array TileSet::get_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from) {
	Array from = { in_source_from, in_coords_from, in_alternative_from };
	RETURN_VALUE_IF(!alternative_level_proxies.has(from), Array());

	return alternative_level_proxies[from];
}

bool TileSet::has_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from) {
	Array from = { in_source_from, in_coords_from, in_alternative_from };
	return alternative_level_proxies.has(from);
}

void TileSet::remove_alternative_level_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from) {
	Array from = { in_source_from, in_coords_from, in_alternative_from };
	RETURN_IF(!alternative_level_proxies.has(from));

	alternative_level_proxies.erase(from);

	emit_changed();
}

Array TileSet::get_source_level_tile_proxies() const {
	Array output;
	for (const KeyValue<int, int> &E : source_level_proxies) {
		Array proxy;
		proxy.push_back(E.key);
		proxy.push_back(E.value);
		output.push_back(proxy);
	}
	return output;
}

Array TileSet::get_coords_level_tile_proxies() const {
	Array output;
	for (const KeyValue<Array, Array> &E : coords_level_proxies) {
		Array proxy;
		proxy.append_array(E.key);
		proxy.append_array(E.value);
		output.push_back(proxy);
	}
	return output;
}

Array TileSet::get_alternative_level_tile_proxies() const {
	Array output;
	for (const KeyValue<Array, Array> &E : alternative_level_proxies) {
		Array proxy;
		proxy.append_array(E.key);
		proxy.append_array(E.value);
		output.push_back(proxy);
	}
	return output;
}

Array TileSet::map_tile_proxy(int in_source_from, Vector2i in_coords_from, int in_alternative_from) const {
	Array from = { in_source_from, in_coords_from, in_alternative_from };

	// Check if the tile is valid, and if so, don't map the tile and return the input.
	if (has_source(in_source_from)) {
		Ref<TileSetSource> source = get_source(in_source_from);
		if (source->has_tile(in_coords_from) && source->has_alternative_tile(in_coords_from, in_alternative_from)) {
			return from;
		}
	}

	// Source, coords and alternative match.
	if (alternative_level_proxies.has(from)) {
		return alternative_level_proxies[from].duplicate();
	}

	// Source and coords match.
	from.pop_back();
	if (coords_level_proxies.has(from)) {
		Array output = coords_level_proxies[from].duplicate();
		output.push_back(in_alternative_from);
		return output;
	}

	// Source matches.
	if (source_level_proxies.has(in_source_from)) {
		return Array{ source_level_proxies[in_source_from], in_coords_from, in_alternative_from };
	}

	return Array{ in_source_from, in_coords_from, in_alternative_from };
}

// A proxy stands in for a missing tile, so one whose original exists again is dropped.
void TileSet::cleanup_invalid_tile_proxies() {
	LocalVector<int> restored_sources;
	for (const KeyValue<int, int> &proxy : source_level_proxies) {
		if (has_source(proxy.key)) {
			restored_sources.push_back(proxy.key);
		}
	}
	for (const int source : restored_sources) {
		remove_source_level_tile_proxy(source);
	}
	for (const Array &key : _find_restored_proxies(coords_level_proxies)) {
		remove_coords_level_tile_proxy(key[0], key[1]);
	}
	for (const Array &key : _find_restored_proxies(alternative_level_proxies)) {
		remove_alternative_level_tile_proxy(key[0], key[1], key[2]);
	}
}

// A key is [source, coords] or [source, coords, alternative]. The keys are copies, safe to remove with.
LocalVector<Array> TileSet::_find_restored_proxies(const RBMap<Array, Array> &in_proxies) const {
	LocalVector<Array> restored;
	for (const KeyValue<Array, Array> &proxy : in_proxies) {
		const Array &key = proxy.key;
		if (!has_source(key[0])) {
			continue;
		}
		const Ref<TileSetSource> source = get_source(key[0]);
		if (source->has_tile(key[1]) && (key.size() < 3 || source->has_alternative_tile(key[1], key[2]))) {
			restored.push_back(key);
		}
	}
	return restored;
}

void TileSet::clear_tile_proxies() {
	source_level_proxies.clear();
	coords_level_proxies.clear();
	alternative_level_proxies.clear();

	emit_changed();
}

int TileSet::add_pattern(Ref<TileMapPattern> in_pattern, int in_index) {
	RETURN_VALUE_IF(in_pattern.is_null(), -1);
	RETURN_VALUE_IF_MSG(in_pattern->is_empty(), -1, "Cannot add an empty pattern to the TileSet.");
	for (const Ref<TileMapPattern> &pattern : patterns) {
		RETURN_VALUE_IF_MSG(pattern == in_pattern, -1, "TileSet has already this pattern.");
	}
	RETURN_VALUE_IF(in_index > (int)patterns.size(), -1);
	if (in_index < 0) {
		in_index = patterns.size();
	}
	patterns.insert(in_index, in_pattern);
	emit_changed();
	return in_index;
}

Ref<TileMapPattern> TileSet::get_pattern(int in_index) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)patterns.size(), Ref<TileMapPattern>());
	return patterns[in_index];
}

void TileSet::remove_pattern(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, (int)patterns.size());
	patterns.remove_at(in_index);
	emit_changed();
}

int TileSet::get_patterns_count() {
	return patterns.size();
}

RBSet<TileSet::TerrainsPattern> TileSet::get_terrains_pattern_set(int in_terrain_set) {
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, terrain_sets.size(), RBSet<TileSet::TerrainsPattern>());
	_update_terrains_cache();

	RBSet<TileSet::TerrainsPattern> output;
	for (KeyValue<TileSet::TerrainsPattern, RBSet<TileMapCell>> kv : per_terrain_pattern_tiles[in_terrain_set]) {
		output.insert(kv.key);
	}
	return output;
}

RBSet<TileMapCell> TileSet::get_tiles_for_terrains_pattern(int in_terrain_set, TerrainsPattern in_terrain_tile_pattern) {
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, terrain_sets.size(), RBSet<TileMapCell>());
	_update_terrains_cache();
	return RBSet<TileMapCell>(per_terrain_pattern_tiles[in_terrain_set][in_terrain_tile_pattern]);
}

TileMapCell TileSet::get_random_tile_from_terrains_pattern(int in_terrain_set, TileSet::TerrainsPattern in_terrain_tile_pattern) {
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, terrain_sets.size(), TileMapCell());
	_update_terrains_cache();

	const RBSet<TileMapCell> cells(per_terrain_pattern_tiles[in_terrain_set][in_terrain_tile_pattern]);
	double total = 0.0;
	for (const TileMapCell &cell : cells) {
		total += _get_terrain_cell_weight(cell);
	}

	const double picked = Math::random(0.0, total);
	double passed = 0.0;
	for (const TileMapCell &cell : cells) {
		passed += _get_terrain_cell_weight(cell);
		if (passed >= picked) {
			return cell;
		}
	}
	RETURN_VALUE_AFTER_ERROR(TileMapCell());
}

// How likely a cell is to be picked. A cell without tile data weighs one.
double TileSet::_get_terrain_cell_weight(const TileMapCell &in_cell) const {
	if (in_cell.source_id < 0) {
		return 1.0;
	}
	const Ref<TileSetAtlasSource> atlas = sources[in_cell.source_id];
	if (atlas.is_null()) {
		return 1.0;
	}
	return atlas->get_tile_data(in_cell.get_atlas_coords(), in_cell.alternative_tile)->get_probability();
}

// The outline of one tile in tile sizes, around its center.
Vector<Vector2> TileSet::get_tile_shape_polygon() const {
	if (tile_shape == TILE_SHAPE_SQUARE) {
		return { Vector2(-0.5, -0.5), Vector2(0.5, -0.5), Vector2(0.5, 0.5), Vector2(-0.5, 0.5) };
	}
	if (tile_shape == TILE_SHAPE_ISOMETRIC) {
		return { Vector2(0.0, -0.5), Vector2(-0.5, 0.0), Vector2(0.0, 0.5), Vector2(0.5, 0.0) };
	}
	// How far the top and bottom points reach into the next row. A half offset square has none.
	const float overlap = tile_shape == TILE_SHAPE_HEXAGON ? 0.25 : 0.0;
	Vector<Vector2> points = {
		Vector2(0.0, -0.5),
		Vector2(-0.5, overlap - 0.5),
		Vector2(-0.5, 0.5 - overlap),
		Vector2(0.0, 0.5),
		Vector2(0.5, 0.5 - overlap),
		Vector2(0.5, overlap - 0.5),
	};
	if (tile_offset_axis == TILE_OFFSET_AXIS_VERTICAL) {
		Vector2 *corners = points.ptrw();
		for (int i = 0; i < points.size(); i++) {
			SWAP(corners[i].x, corners[i].y);
		}
	}
	return points;
}

static void _set_tile_mesh(const Ref<ArrayMesh> &io_mesh, Mesh::PrimitiveType in_primitive, const Array &in_arrays) {
	io_mesh->clear_surfaces();
	io_mesh->add_surface_from_arrays(in_primitive, in_arrays, Array(), Dictionary(), Mesh::ARRAY_FLAG_USE_2D_VERTICES);
}

// The tile outline as a filled mesh with texture coordinates, and as a closed line.
void TileSet::_rebuild_tile_meshes() const {
	Vector<Vector2> outline = get_tile_shape_polygon();
	Vector<Vector2> uvs = outline;
	Vector2 *uv = uvs.ptrw();
	for (int i = 0; i < uvs.size(); i++) {
		uv[i] += Vector2(0.5, 0.5);
	}
	Vector<Color> colors;
	colors.resize(outline.size());
	colors.fill(Color(1.0, 1.0, 1.0, 1.0));

	Array filled;
	filled.resize(Mesh::ARRAY_MAX);
	filled[Mesh::ARRAY_VERTEX] = outline;
	filled[Mesh::ARRAY_TEX_UV] = uvs;
	filled[Mesh::ARRAY_COLOR] = colors;
	filled[Mesh::ARRAY_INDEX] = Geometry2D::triangulate_polygon(outline);
	_set_tile_mesh(tile_filled_mesh, Mesh::PRIMITIVE_TRIANGLES, filled);

	// A line strip closes only when the first corner is repeated.
	outline.push_back(outline[0]);
	colors.push_back(colors[0]);
	Array lines;
	lines.resize(Mesh::ARRAY_MAX);
	lines[Mesh::ARRAY_VERTEX] = outline;
	lines[Mesh::ARRAY_COLOR] = colors;
	_set_tile_mesh(tile_lines_mesh, Mesh::PRIMITIVE_LINE_STRIP, lines);

	tile_meshes_dirty = false;
}

void TileSet::draw_tile_shape(CanvasItem *in_canvas_item, Transform2D in_transform, Color in_color, bool in_filled, Ref<Texture2D> in_texture) const {
	if (tile_meshes_dirty) {
		_rebuild_tile_meshes();
	}
	if (in_filled) {
		in_canvas_item->draw_mesh(tile_filled_mesh, in_texture, in_transform, in_color);
	} else {
		in_canvas_item->draw_mesh(tile_lines_mesh, Ref<Texture2D>(), in_transform, in_color);
	}
}

TileGrid TileSet::_grid() const {
	return { tile_shape, tile_layout, tile_offset_axis, tile_size };
}

Vector2 TileSet::map_to_local(const Vector2i &in_pos_arg) const {
	return _grid().map_to_local(in_pos_arg);
}

Vector2i TileSet::local_to_map(const Vector2 &in_local_position) const {
	return _grid().local_to_map(in_local_position);
}

bool TileSet::is_existing_neighbor(TileSet::CellNeighbor in_cell_neighbor) const {
	return _grid().has_neighbor(in_cell_neighbor);
}

Vector2i TileSet::get_neighbor_cell(const Vector2i &in_coords, TileSet::CellNeighbor in_cell_neighbor) const {
	return _grid().neighbor_cell(in_coords, in_cell_neighbor);
}

TypedArray<Vector2i> TileSet::get_surrounding_cells(const Vector2i &in_coords) const {
	TypedArray<Vector2i> around;
	if (tile_shape == TileSet::TILE_SHAPE_SQUARE) {
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_RIGHT_SIDE));
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE));
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_LEFT_SIDE));
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_SIDE));
	} else if (tile_shape == TileSet::TILE_SHAPE_ISOMETRIC) {
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE));
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE));
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE));
		around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE));
	} else {
		if (tile_offset_axis == TileSet::TILE_OFFSET_AXIS_HORIZONTAL) {
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_RIGHT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_LEFT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE));
		} else {
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_SIDE));
			around.push_back(get_neighbor_cell(in_coords, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE));
		}
	}

	return around;
}

Vector2i TileSet::map_pattern(const Vector2i &in_position_in_tilemap, const Vector2i &in_coords_in_pattern, Ref<TileMapPattern> in_pattern) const {
	RETURN_VALUE_IF(in_pattern.is_null(), Vector2i());
	RETURN_VALUE_IF(!in_pattern->has_cell(in_coords_in_pattern), Vector2i());

	Vector2i output = in_position_in_tilemap + in_coords_in_pattern;
	if (tile_shape != TileSet::TILE_SHAPE_SQUARE) {
		if (tile_layout == TileSet::TILE_LAYOUT_STACKED) {
			if (tile_offset_axis == TileSet::TILE_OFFSET_AXIS_HORIZONTAL && bool(in_position_in_tilemap.y % 2) && bool(in_coords_in_pattern.y % 2)) {
				output.x += 1;
			} else if (tile_offset_axis == TileSet::TILE_OFFSET_AXIS_VERTICAL && bool(in_position_in_tilemap.x % 2) && bool(in_coords_in_pattern.x % 2)) {
				output.y += 1;
			}
		} else if (tile_layout == TileSet::TILE_LAYOUT_STACKED_OFFSET) {
			if (tile_offset_axis == TileSet::TILE_OFFSET_AXIS_HORIZONTAL && bool(in_position_in_tilemap.y % 2) && bool(in_coords_in_pattern.y % 2)) {
				output.x -= 1;
			} else if (tile_offset_axis == TileSet::TILE_OFFSET_AXIS_VERTICAL && bool(in_position_in_tilemap.x % 2) && bool(in_coords_in_pattern.x % 2)) {
				output.y -= 1;
			}
		}
	}

	return output;
}

// One edge of a tile and the neighbor behind it. The ends index get_tile_shape_polygon().
struct OutlineSide {
	TileSet::CellNeighbor neighbor;
	int from;
	int to;
};

static const OutlineSide SQUARE_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_SIDE, 1, 2 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, 2, 3 },
	{ TileSet::CELL_NEIGHBOR_LEFT_SIDE, 3, 0 },
	{ TileSet::CELL_NEIGHBOR_TOP_SIDE, 0, 1 },
};

static const OutlineSide ISOMETRIC_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 2, 3 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 1, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 0, 1 },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 3, 0 },
};

// Hexagons and half offset squares in rows.
static const OutlineSide HORIZONTAL_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 3, 4 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 2, 3 },
	{ TileSet::CELL_NEIGHBOR_LEFT_SIDE, 1, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 0, 1 },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 5, 0 },
	{ TileSet::CELL_NEIGHBOR_RIGHT_SIDE, 4, 5 },
};

// Hexagons and half offset squares in columns.
static const OutlineSide VERTICAL_SIDES[] = {
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 3, 4 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, 4, 5 },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 5, 0 },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 0, 1 },
	{ TileSet::CELL_NEIGHBOR_TOP_SIDE, 1, 2 },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 2, 3 },
};

static Span<OutlineSide> _outline_sides(TileSet::TileShape in_shape, TileSet::TileOffsetAxis in_axis) {
	if (in_shape == TileSet::TILE_SHAPE_SQUARE) {
		return SQUARE_SIDES;
	}
	if (in_shape == TileSet::TILE_SHAPE_ISOMETRIC) {
		return ISOMETRIC_SIDES;
	}
	if (in_axis == TileSet::TILE_OFFSET_AXIS_HORIZONTAL) {
		return HORIZONTAL_SIDES;
	}
	return VERTICAL_SIDES;
}

void TileSet::draw_cells_outline(CanvasItem *in_canvas_item, const RBSet<Vector2i> &in_cells, Color in_color, Transform2D in_transform) const {
	const Vector<Vector2> corners = get_tile_shape_polygon();
	const Span<OutlineSide> sides = _outline_sides(tile_shape, tile_offset_axis);
	for (const Vector2i &cell : in_cells) {
		const Vector2 center = map_to_local(cell);
		for (const OutlineSide &side : sides) {
			if (!in_cells.has(get_neighbor_cell(cell, side.neighbor))) {
				in_canvas_item->draw_line(in_transform.xform(center + corners[side.from] * tile_size), in_transform.xform(center + corners[side.to] * tile_size), in_color);
			}
		}
	}
}

Vector<Point2> TileSet::get_terrain_polygon(int in_terrain_set) {
	return _grid().terrain_polygon();
}

Vector<Point2> TileSet::get_terrain_peering_bit_polygon(int in_terrain_set, TileSet::CellNeighbor in_bit) {
	RETURN_VALUE_IF(in_terrain_set < 0 || in_terrain_set >= get_terrain_sets_count(), Vector<Point2>());
	return _grid().peering_bit_polygon(get_terrain_set_mode(in_terrain_set), in_bit);
}

// One surface with white vertex colors, so the color of the draw call tints it.
static Ref<ArrayMesh> _make_terrain_mesh(const Vector<Vector2> &in_polygon) {
	Vector<Vector2> uvs;
	uvs.resize(in_polygon.size());
	Vector<Color> colors;
	colors.resize(in_polygon.size());
	colors.fill(Color(1.0, 1.0, 1.0, 1.0));
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = in_polygon;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;
	arrays[Mesh::ARRAY_COLOR] = colors;
	arrays[Mesh::ARRAY_INDEX] = Geometry2D::triangulate_polygon(in_polygon);
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), Mesh::ARRAY_FLAG_USE_2D_VERTICES);
	return mesh;
}

void TileSet::_rebuild_terrain_meshes() {
	terrain_peering_bits_meshes.clear();
	const TileGrid grid = _grid();
	for (int mode_index = 0; mode_index < 3; mode_index++) {
		const TerrainMode mode = TerrainMode(mode_index);
		terrain_meshes[mode] = _make_terrain_mesh(grid.terrain_polygon());
		for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
			const CellNeighbor bit = CellNeighbor(i);
			if (is_valid_terrain_peering_bit_for_mode(mode, bit)) {
				terrain_peering_bits_meshes[mode][bit] = _make_terrain_mesh(grid.peering_bit_polygon(mode, bit));
			}
		}
	}
	terrain_bits_meshes_dirty = false;
}

void TileSet::draw_terrains(CanvasItem *in_canvas_item, Transform2D in_transform, const TileData *in_tile_data) {
	RETURN_IF_NULL(in_tile_data);
	if (terrain_bits_meshes_dirty) {
		_rebuild_terrain_meshes();
	}

	const int terrain_set = in_tile_data->get_terrain_set();
	if (terrain_set < 0) {
		return;
	}
	const TerrainMode mode = get_terrain_set_mode(terrain_set);

	RenderingSystem::get_singleton()->canvas_item_add_set_transform(in_canvas_item->get_canvas_item(), in_transform);
	const auto draw_terrain = [&](int p_terrain, const Ref<ArrayMesh> &p_mesh) {
		Color color = get_terrain_color(terrain_set, p_terrain);
		color.a = 0.6;
		in_canvas_item->draw_mesh(p_mesh, Ref<Texture2D>(), Transform2D(), color);
	};
	if (in_tile_data->get_terrain() >= 0) {
		draw_terrain(in_tile_data->get_terrain(), terrain_meshes[mode]);
	}
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const CellNeighbor bit = CellNeighbor(i);
		if (is_valid_terrain_peering_bit(terrain_set, bit) && in_tile_data->get_terrain_peering_bit(bit) >= 0) {
			draw_terrain(in_tile_data->get_terrain_peering_bit(bit), terrain_peering_bits_meshes[mode][bit]);
		}
	}
	RenderingSystem::get_singleton()->canvas_item_add_set_transform(in_canvas_item->get_canvas_item(), Transform2D());
}

// The tile standing for one terrain: the one showing most of it, then the likeliest.
struct TileSet::TerrainIcon {
	int score = 0;
	float probability = 0.0;
	Ref<Texture2D> texture;
	Rect2i region;
};

static void _add_score(LocalVector<int> &io_scores, int in_terrain, int in_points) {
	if (in_terrain >= int(io_scores.size())) {
		PRINT_WARNING(vformat("Invalid terrain: %d", in_terrain));
	} else if (in_terrain >= 0) {
		io_scores[in_terrain] += in_points;
	}
}

// How much of each terrain a tile shows. The center counts far more than any edge or corner.
LocalVector<int> TileSet::_score_terrains(const TileData &in_data, int in_terrain_set) const {
	LocalVector<int> scores;
	scores.resize_initialized(get_terrains_count(in_terrain_set));
	_add_score(scores, in_data.get_terrain(), 10);
	for (int i = 0; i < CELL_NEIGHBOR_MAX; i++) {
		const CellNeighbor bit = CellNeighbor(i);
		if (is_valid_terrain_peering_bit(in_terrain_set, bit)) {
			_add_score(scores, in_data.get_terrain_peering_bit(bit), 1);
		}
	}
	return scores;
}

// Lets a tile stand for each terrain it shows best so far. False when its terrain set does not exist.
bool TileSet::_try_rank_tile_icon(const TileSetAtlasSource &in_atlas, const Vector2i &in_coords, const TileData &in_data, LocalVector<LocalVector<TerrainIcon>> &io_best) const {
	const int terrain_set = in_data.get_terrain_set();
	if (terrain_set < 0) {
		return true;
	}
	RETURN_VALUE_IF_BAD_INDEX(terrain_set, get_terrain_sets_count(), false);
	const LocalVector<int> scores = _score_terrains(in_data, terrain_set);
	const float probability = in_data.get_probability();
	for (uint32_t i = 0; i < scores.size(); i++) {
		TerrainIcon &best = io_best[terrain_set][i];
		if (scores[i] > best.score || (scores[i] == best.score && probability > best.probability)) {
			best = { scores[i], probability, in_atlas.get_texture(), in_atlas.get_tile_texture_region(in_coords) };
		}
	}
	return true;
}

bool TileSet::_try_rank_atlas_icons(const TileSetAtlasSource &in_atlas, LocalVector<LocalVector<TerrainIcon>> &io_best) const {
	for (int i = 0; i < in_atlas.get_tiles_count(); i++) {
		const Vector2i coords = in_atlas.get_tile_id(i);
		for (int k = 0; k < in_atlas.get_alternative_tiles_count(coords); k++) {
			const TileData *data = in_atlas.get_tile_data(coords, in_atlas.get_alternative_tile_id(coords, k));
			if (!_try_rank_tile_icon(in_atlas, coords, *data, io_best)) {
				return false;
			}
		}
	}
	return true;
}

// The winning tile cut from its texture and scaled, or null when the texture has no image.
static Ref<Image> _crop_icon(const Ref<Texture2D> &in_texture, const Rect2i &in_region, const Size2i &in_size) {
	RETURN_VALUE_IF(in_texture.is_null(), Ref<Image>());
	const Ref<Image> source = in_texture->get_image();
	RETURN_VALUE_IF(source.is_null(), Ref<Image>());

	Ref<Image> icon;
	icon.instantiate();
	icon->initialize_data(in_region.size.x, in_region.size.y, false, source->get_format());
	icon->blit_rect(source, in_region, Point2i());
	icon->convert(Image::FORMAT_RGBA8);
	icon->resize(in_size.x, in_size.y, Image::INTERPOLATE_NEAREST);
	return icon;
}

// A terrain no tile shows gets a single pixel of its color.
static Ref<Image> _solid_icon(const Color &in_color) {
	Ref<Image> icon;
	icon.instantiate();
	icon->initialize_data(1, 1, false, Image::FORMAT_RGBA8);
	icon->set_pixel(0, 0, in_color);
	return icon;
}

// One icon per terrain of each set. Stops at the first texture that cannot be read.
Vector<Vector<Ref<Texture2D>>> TileSet::generate_terrains_icons(Size2i in_size_arg) {
	LocalVector<LocalVector<TerrainIcon>> best;
	best.resize(get_terrain_sets_count());
	Vector<Vector<Ref<Texture2D>>> icons;
	icons.resize(get_terrain_sets_count());
	for (int i = 0; i < get_terrain_sets_count(); i++) {
		best[i].resize(get_terrains_count(i));
		icons.write[i].resize(get_terrains_count(i));
	}

	for (int i = 0; i < get_source_count(); i++) {
		const Ref<TileSetAtlasSource> atlas = get_source(get_source_id(i));
		if (atlas.is_valid() && !_try_rank_atlas_icons(*atlas.ptr(), best)) {
			return Vector<Vector<Ref<Texture2D>>>();
		}
	}

	for (uint32_t terrain_set = 0; terrain_set < best.size(); terrain_set++) {
		for (uint32_t terrain = 0; terrain < best[terrain_set].size(); terrain++) {
			const TerrainIcon &winner = best[terrain_set][terrain];
			const Ref<Image> image = winner.score > 0 ? _crop_icon(winner.texture, winner.region, in_size_arg) : _solid_icon(get_terrain_color(terrain_set, terrain));
			if (image.is_null()) {
				return icons;
			}
			const Ref<ImageTexture> icon = ImageTexture::create_from_image(image);
			icon->set_size_override(in_size_arg);
			icons.write[terrain_set].write[terrain] = icon;
		}
	}
	return icons;
}

void TileSet::_source_changed() {
	terrains_cache_dirty = true;
	emit_changed();
}

void TileSet::reset_state() {
	// Rendering
	occlusion_layers.clear();
	tile_lines_mesh.instantiate();
	tile_filled_mesh.instantiate();
	tile_meshes_dirty = true;

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics
	physics_layers.clear();
#endif // PHYSICS_PLANAR_DISABLED

	// Terrains
	terrain_sets.clear();
	terrain_meshes.clear();
	terrain_peering_bits_meshes.clear();
	per_terrain_pattern_tiles.clear();
	terrains_cache_dirty = true;

	// Navigation
	navigation_layers.clear();

	custom_data_layers.clear();
	custom_data_layers_by_name.clear();

	// Proxies
	source_level_proxies.clear();
	coords_level_proxies.clear();
	alternative_level_proxies.clear();

	while (!source_ids.is_empty()) {
		remove_source(source_ids[0]);
	}

	tile_shape = TILE_SHAPE_SQUARE;
	tile_layout = TILE_LAYOUT_STACKED;
	tile_offset_axis = TILE_OFFSET_AXIS_HORIZONTAL;
	tile_size = Size2i(16, 16);
}

Vector2i TileSet::transform_coords_layout(const Vector2i &in_coords, TileSet::TileOffsetAxis in_offset_axis, TileSet::TileLayout in_from_layout, TileSet::TileLayout in_to_layout) {
	return convert_tile_layout(in_coords, in_offset_axis, in_from_layout, in_to_layout);
}

const Vector2i TileSetSource::INVALID_ATLAS_COORDS = Vector2i(-1, -1);
const int TileSetSource::INVALID_TILE_ALTERNATIVE = -1;

// One field of a numbered layer, such as "collision_mask" in "physics_layer_0/collision_mask".
struct LayerField {
	const char *name;
	Variant::Type type;
	PropertyHint hint;
	// Null when the hint needs no string.
	String (*hint_string)();
	// Null when the field is always saved.
	bool (*is_default)(const TileSet &, int);
	Variant (*read)(const TileSet &, int);
	void (*write)(TileSet &, int, const Variant &);
};

// A kind of numbered layer: its inspector heading, name prefix and fields.
struct LayerKind {
	const char *heading;
	const char *prefix;
	int (*count)(const TileSet &);
	void (*add)(TileSet &);
	Span<LayerField> fields;
};

static const LayerField OCCLUSION_FIELDS[] = {
	{ "light_mask", Variant::INT, PROPERTY_HINT_LAYERS_2D_RENDER, nullptr, nullptr,
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_occlusion_layer_light_mask(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_occlusion_layer_light_mask(in_layer, in_value); } },
	{ "sdf_collision", Variant::BOOL, PROPERTY_HINT_NONE, nullptr,
			[](const TileSet &in_set, int in_layer) { return !in_set.get_occlusion_layer_sdf_collision(in_layer); },
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_occlusion_layer_sdf_collision(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_occlusion_layer_sdf_collision(in_layer, in_value); } },
};

static const LayerKind OCCLUSION_LAYERS = {
	GNAME("Rendering", ""),
	"occlusion_layer_",
	[](const TileSet &in_set) { return in_set.get_occlusion_layers_count(); },
	[](TileSet &io_set) { io_set.add_occlusion_layer(); },
	OCCLUSION_FIELDS,
};

#ifndef PHYSICS_PLANAR_DISABLED
static const LayerField PHYSICS_FIELDS[] = {
	{ "collision_layer", Variant::INT, PROPERTY_HINT_LAYERS_2D_PHYSICS, nullptr, nullptr,
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_physics_layer_collision_layer(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_physics_layer_collision_layer(in_layer, in_value); } },
	{ "collision_mask", Variant::INT, PROPERTY_HINT_LAYERS_2D_PHYSICS, nullptr,
			[](const TileSet &in_set, int in_layer) { return in_set.get_physics_layer_collision_mask(in_layer) == 1; },
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_physics_layer_collision_mask(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_physics_layer_collision_mask(in_layer, in_value); } },
	{ "collision_priority", Variant::FLOAT, PROPERTY_HINT_NONE, nullptr,
			[](const TileSet &in_set, int in_layer) { return in_set.get_physics_layer_collision_priority(in_layer) == 1.0; },
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_physics_layer_collision_priority(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_physics_layer_collision_priority(in_layer, in_value); } },
	{ "physics_material", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE,
			[]() { return String(PhysicsMaterial::get_static_class_name()); },
			[](const TileSet &in_set, int in_layer) { return in_set.get_physics_layer_physics_material(in_layer).is_null(); },
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_physics_layer_physics_material(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_physics_layer_physics_material(in_layer, Ref<PhysicsMaterial>(in_value)); } },
};

static const LayerKind PHYSICS_LAYERS = {
	GNAME("Physics", ""),
	"physics_layer_",
	[](const TileSet &in_set) { return in_set.get_physics_layers_count(); },
	[](TileSet &io_set) { io_set.add_physics_layer(); },
	PHYSICS_FIELDS,
};
#endif // PHYSICS_PLANAR_DISABLED

#ifndef NAVIGATION_PLANAR_DISABLED
static const LayerField NAVIGATION_FIELDS[] = {
	{ "layers", Variant::INT, PROPERTY_HINT_LAYERS_2D_NAVIGATION, nullptr, nullptr,
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_navigation_layer_layers(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_navigation_layer_layers(in_layer, in_value); } },
};

static const LayerKind NAVIGATION_LAYERS = {
	GNAME("Navigation", ""),
	"navigation_layer_",
	[](const TileSet &in_set) { return in_set.get_navigation_layers_count(); },
	[](TileSet &io_set) { io_set.add_navigation_layer(); },
	NAVIGATION_FIELDS,
};
#endif // NAVIGATION_PLANAR_DISABLED

// The choices for a custom data type, in Variant::Type order. The first takes any value.
static String _custom_data_type_choices() {
	String choices = "Any";
	for (int i = 1; i < Variant::VARIANT_MAX; i++) {
		choices += "," + Variant::get_type_name(Variant::Type(i));
	}
	return choices;
}

static const LayerField CUSTOM_DATA_FIELDS[] = {
	{ "name", Variant::STRING, PROPERTY_HINT_NONE, nullptr, nullptr,
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_custom_data_layer_name(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_custom_data_layer_name(in_layer, in_value); } },
	{ "type", Variant::INT, PROPERTY_HINT_ENUM, &_custom_data_type_choices, nullptr,
			[](const TileSet &in_set, int in_layer) -> Variant { return in_set.get_custom_data_layer_type(in_layer); },
			[](TileSet &io_set, int in_layer, const Variant &in_value) { io_set.set_custom_data_layer_type(in_layer, Variant::Type(int(in_value))); } },
};

static const LayerKind CUSTOM_DATA_LAYERS = {
	GNAME("Custom Data", ""),
	"custom_data_layer_",
	[](const TileSet &in_set) { return in_set.get_custom_data_layers_count(); },
	[](TileSet &io_set) { io_set.add_custom_data_layer(); },
	CUSTOM_DATA_FIELDS,
};

static const LayerKind *const LAYER_KINDS[] = {
	&OCCLUSION_LAYERS,
#ifndef PHYSICS_PLANAR_DISABLED
	&PHYSICS_LAYERS,
#endif // PHYSICS_PLANAR_DISABLED
#ifndef NAVIGATION_PLANAR_DISABLED
	&NAVIGATION_LAYERS,
#endif // NAVIGATION_PLANAR_DISABLED
	&CUSTOM_DATA_LAYERS,
};

// The layer a property names. The field is null when the layer kind has no such field.
struct LayerRef {
	const LayerKind *kind = nullptr;
	const LayerField *field = nullptr;
	int index = 0;
};

static LayerRef _find_layer(const Vector<String> &in_path) {
	LayerRef layer;
	if (in_path.size() != 2) {
		return layer;
	}
	for (const LayerKind *kind : LAYER_KINDS) {
		if (!_try_parse_index(in_path[0], kind->prefix, layer.index)) {
			continue;
		}
		layer.kind = kind;
		for (const LayerField &field : kind->fields) {
			if (in_path[1] == field.name) {
				layer.field = &field;
			}
		}
		break;
	}
	return layer;
}

static bool _set_layer_field(TileSet &io_set, const LayerRef &in_layer, const Variant &in_value) {
	RETURN_VALUE_IF(in_layer.index < 0, false);
	if (!in_layer.field) {
		return false;
	}
	RETURN_VALUE_IF(!_accepts(in_layer.field->type, in_value), false);
	while (in_layer.index >= in_layer.kind->count(io_set)) {
		in_layer.kind->add(io_set);
	}
	in_layer.field->write(io_set, in_layer.index, in_value);
	return true;
}

static void _list_layers(const TileSet &in_set, const LayerKind &in_kind, List<PropertyInfo> *out_list) {
	out_list->push_back(_group_heading(in_kind.heading));
	for (int i = 0; i < in_kind.count(in_set); i++) {
		for (const LayerField &field : in_kind.fields) {
			const String name = String(in_kind.prefix) + itos(i) + "/" + field.name;
			const PropertyInfo info(field.type, name, field.hint, field.hint_string ? field.hint_string() : String());
			_push_property(out_list, info, !field.is_default || !field.is_default(in_set, i));
		}
	}
}

// One field of a terrain, such as "color" in "terrain_set_0/terrain_1/color".
struct TerrainField {
	const char *name;
	Variant::Type type;
	Variant (*read)(const TileSet &, int, int);
	void (*write)(TileSet &, int, int, const Variant &);
};

static const TerrainField TERRAIN_FIELDS[] = {
	{ "name", Variant::STRING,
			[](const TileSet &in_set, int in_terrain_set, int in_terrain) -> Variant { return in_set.get_terrain_name(in_terrain_set, in_terrain); },
			[](TileSet &io_set, int in_terrain_set, int in_terrain, const Variant &in_value) { io_set.set_terrain_name(in_terrain_set, in_terrain, in_value); } },
	{ "color", Variant::COLOR,
			[](const TileSet &in_set, int in_terrain_set, int in_terrain) -> Variant { return in_set.get_terrain_color(in_terrain_set, in_terrain); },
			[](TileSet &io_set, int in_terrain_set, int in_terrain, const Variant &in_value) { io_set.set_terrain_color(in_terrain_set, in_terrain, in_value); } },
};

static void _add_terrain_sets_through(TileSet &io_set, int in_terrain_set) {
	while (in_terrain_set >= io_set.get_terrain_sets_count()) {
		io_set.add_terrain_set();
	}
}

// "terrain_set_N/mode" and "terrain_set_N/terrain_M/field". Missing sets and terrains are added.
static bool _set_terrain_property(TileSet &io_set, int in_terrain_set, const Vector<String> &in_path, const Variant &in_value) {
	RETURN_VALUE_IF(in_terrain_set < 0, false);
	if (in_path[1] == "mode") {
		RETURN_VALUE_IF(in_value.get_type() != Variant::INT, false);
		_add_terrain_sets_through(io_set, in_terrain_set);
		io_set.set_terrain_set_mode(in_terrain_set, TileSet::TerrainMode(int(in_value)));
		return true;
	}
	int terrain = 0;
	if (in_path.size() < 3 || !_try_parse_index(in_path[1], "terrain_", terrain)) {
		return false;
	}
	RETURN_VALUE_IF(terrain < 0, false);
	for (const TerrainField &field : TERRAIN_FIELDS) {
		if (in_path[2] != field.name) {
			continue;
		}
		RETURN_VALUE_IF(!_accepts(field.type, in_value), false);
		_add_terrain_sets_through(io_set, in_terrain_set);
		while (terrain >= io_set.get_terrains_count(in_terrain_set)) {
			io_set.add_terrain(in_terrain_set);
		}
		field.write(io_set, in_terrain_set, terrain, in_value);
		return true;
	}
	return false;
}

static bool _get_terrain_property(const TileSet &in_set, int in_terrain_set, const Vector<String> &in_path, Variant &out_ret) {
	if (in_terrain_set < 0 || in_terrain_set >= in_set.get_terrain_sets_count()) {
		return false;
	}
	if (in_path[1] == "mode") {
		out_ret = in_set.get_terrain_set_mode(in_terrain_set);
		return true;
	}
	int terrain = 0;
	if (in_path.size() < 3 || !_try_parse_index(in_path[1], "terrain_", terrain)) {
		return false;
	}
	if (terrain < 0 || terrain >= in_set.get_terrains_count(in_terrain_set)) {
		return false;
	}
	for (const TerrainField &field : TERRAIN_FIELDS) {
		if (in_path[2] == field.name) {
			out_ret = field.read(in_set, in_terrain_set, terrain);
			return true;
		}
	}
	return false;
}

static void _list_terrains(const TileSet &in_set, List<PropertyInfo> *out_list) {
	out_list->push_back(_group_heading(GNAME("Terrains", "")));
	for (int i = 0; i < in_set.get_terrain_sets_count(); i++) {
		const String prefix = vformat("terrain_set_%d/", i);
		out_list->push_back(PropertyInfo(Variant::INT, prefix + "mode", PROPERTY_HINT_ENUM, "Match Corners and Sides,Match Corners,Match Sides"));
		out_list->push_back(PropertyInfo(Variant::NIL, prefix + "terrains", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_ARRAY, prefix + "terrain_"));
		for (int terrain = 0; terrain < in_set.get_terrains_count(i); terrain++) {
			for (const TerrainField &field : TERRAIN_FIELDS) {
				out_list->push_back(PropertyInfo(field.type, prefix + vformat("terrain_%d/", terrain) + field.name));
			}
		}
	}
}

// One kind of tile proxy. It is saved as originals and stand ins in turn.
struct ProxyLevel {
	const char *name;
	void (*add)(TileSet &, const Variant &, const Variant &);
};

static const ProxyLevel PROXY_LEVELS[] = {
	{ "source_level", [](TileSet &io_set, const Variant &in_from, const Variant &in_to) { io_set.set_source_level_tile_proxy(in_from, in_to); } },
	{ "coords_level", [](TileSet &io_set, const Variant &in_from, const Variant &in_to) {
		 const Array from = in_from;
		 const Array to = in_to;
		 RETURN_IF(from.size() < 2 || to.size() < 2);
		 io_set.set_coords_level_tile_proxy(from[0], from[1], to[0], to[1]);
	 } },
	{ "alternative_level", [](TileSet &io_set, const Variant &in_from, const Variant &in_to) {
		 const Array from = in_from;
		 const Array to = in_to;
		 RETURN_IF(from.size() < 3 || to.size() < 3);
		 io_set.set_alternative_level_tile_proxy(from[0], from[1], from[2], to[0], to[1], to[2]);
	 } },
};

static bool _set_tile_proxies(TileSet &io_set, const String &in_level, const Variant &in_value) {
	RETURN_VALUE_IF(in_value.get_type() != Variant::ARRAY, false);
	const Array pairs = in_value;
	RETURN_VALUE_IF(pairs.size() % 2 != 0, false);
	for (const ProxyLevel &level : PROXY_LEVELS) {
		if (in_level == level.name) {
			for (int i = 0; i < pairs.size(); i += 2) {
				level.add(io_set, pairs[i], pairs[i + 1]);
			}
			return true;
		}
	}
	return false;
}

// Originals and stand ins in turn.
template <typename Proxies>
static Array _flatten_proxies(const Proxies &in_proxies) {
	Array flat;
	for (const auto &proxy : in_proxies) {
		flat.push_back(proxy.key);
		flat.push_back(proxy.value);
	}
	return flat;
}

bool TileSet::_get_tile_proxies(const String &in_level, Variant &out_ret) const {
	if (in_level == "source_level") {
		out_ret = _flatten_proxies(source_level_proxies);
	} else if (in_level == "coords_level") {
		out_ret = _flatten_proxies(coords_level_proxies);
	} else if (in_level == "alternative_level") {
		out_ret = _flatten_proxies(alternative_level_proxies);
	} else {
		return false;
	}
	return true;
}

bool TileSet::_set(const StringName &in_name_arg, const Variant &in_value) {
	const Vector<String> path = String(in_name_arg).split("/", true, 2);
	const LayerRef layer = _find_layer(path);
	if (layer.kind) {
		return _set_layer_field(*this, layer, in_value);
	}
	int number = 0;
	if (path.size() >= 2 && _try_parse_index(path[0], "terrain_set_", number)) {
		return _set_terrain_property(*this, number, path, in_value);
	}
	if (path.size() == 2 && path[0] == "sources" && path[1].is_valid_int()) {
		const int source_id = path[1].to_int();
		if (has_source(source_id)) {
			remove_source(source_id);
		}
		add_source(in_value, source_id);
		return true;
	}
	if (path.size() == 2 && path[0] == "tile_proxies") {
		return _set_tile_proxies(*this, path[1], in_value);
	}
	if (path.size() == 1 && _try_parse_index(path[0], "pattern_", number)) {
		for (int i = patterns.size(); i <= number; i++) {
			add_pattern(in_value);
		}
		return true;
	}
	return false;
}

bool TileSet::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const Vector<String> path = String(in_name_arg).split("/", true, 2);
	const LayerRef layer = _find_layer(path);
	if (layer.kind) {
		if (!layer.field || layer.index < 0 || layer.index >= layer.kind->count(*this)) {
			return false;
		}
		out_ret = layer.field->read(*this, layer.index);
		return true;
	}
	int number = 0;
	if (path.size() >= 2 && _try_parse_index(path[0], "terrain_set_", number)) {
		return _get_terrain_property(*this, number, path, out_ret);
	}
	if (path.size() == 2 && path[0] == "sources" && path[1].is_valid_int()) {
		const int source_id = path[1].to_int();
		if (!has_source(source_id)) {
			return false;
		}
		out_ret = get_source(source_id);
		return true;
	}
	if (path.size() == 2 && path[0] == "tile_proxies") {
		return _get_tile_proxies(path[1], out_ret);
	}
	if (path.size() == 1 && _try_parse_index(path[0], "pattern_", number)) {
		if (number < 0 || number >= int(patterns.size())) {
			return false;
		}
		out_ret = patterns[number];
		return true;
	}
	return false;
}

// Tile data reads the layers and terrains while it loads, so sources come after them.
// Proxies name tiles, so they come after the sources.
void TileSet::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	_list_layers(*this, OCCLUSION_LAYERS, in_list_arg);
#ifndef PHYSICS_PLANAR_DISABLED
	_list_layers(*this, PHYSICS_LAYERS, in_list_arg);
#endif // PHYSICS_PLANAR_DISABLED
	_list_terrains(*this, in_list_arg);
#ifndef NAVIGATION_PLANAR_DISABLED
	_list_layers(*this, NAVIGATION_LAYERS, in_list_arg);
#else
	in_list_arg->push_back(_group_heading(GNAME("Navigation", "")));
#endif // NAVIGATION_PLANAR_DISABLED
	_list_layers(*this, CUSTOM_DATA_LAYERS, in_list_arg);

	for (const KeyValue<int, Ref<TileSetSource>> &source : sources) {
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, vformat("sources/%d", source.key), PROPERTY_HINT_RESOURCE_TYPE, TileSetAtlasSource::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_ALWAYS_DUPLICATE));
	}

	in_list_arg->push_back(_group_heading("Tile Proxies"));
	for (const ProxyLevel &level : PROXY_LEVELS) {
		in_list_arg->push_back(PropertyInfo(Variant::ARRAY, String("tile_proxies/") + level.name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
	}

	for (uint32_t i = 0; i < patterns.size(); i++) {
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, vformat("pattern_%d", i), PROPERTY_HINT_RESOURCE_TYPE, TileMapPattern::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR));
	}
}

void TileSet::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "tile_layout") {
		if (tile_shape == TILE_SHAPE_SQUARE) {
			in_property.usage ^= PROPERTY_USAGE_READ_ONLY;
		}
	} else if (in_property.name == "tile_offset_axis") {
		if (tile_shape == TILE_SHAPE_SQUARE) {
			in_property.usage ^= PROPERTY_USAGE_READ_ONLY;
		}
	}
}

void TileSet::register_members() {
	// Sources management.
	ClassRegistry::bind_method(D_METHOD("get_next_source_id"), &TileSet::get_next_source_id);
	ClassRegistry::bind_method(D_METHOD("add_source", "source", "atlas_source_id_override"), &TileSet::add_source, DEFVAL(TileSet::INVALID_SOURCE));
	ClassRegistry::bind_method(D_METHOD("remove_source", "source_id"), &TileSet::remove_source);
	ClassRegistry::bind_method(D_METHOD("set_source_id", "source_id", "new_source_id"), &TileSet::set_source_id);
	ClassRegistry::bind_method(D_METHOD("get_source_count"), &TileSet::get_source_count);
	ClassRegistry::bind_method(D_METHOD("get_source_id", "index"), &TileSet::get_source_id);
	ClassRegistry::bind_method(D_METHOD("has_source", "source_id"), &TileSet::has_source);
	ClassRegistry::bind_method(D_METHOD("get_source", "source_id"), &TileSet::get_source);

	// Shape and layout.
	ClassRegistry::bind_method(D_METHOD("set_tile_shape", "shape"), &TileSet::set_tile_shape);
	ClassRegistry::bind_method(D_METHOD("get_tile_shape"), &TileSet::get_tile_shape);
	ClassRegistry::bind_method(D_METHOD("set_tile_layout", "layout"), &TileSet::set_tile_layout);
	ClassRegistry::bind_method(D_METHOD("get_tile_layout"), &TileSet::get_tile_layout);
	ClassRegistry::bind_method(D_METHOD("set_tile_offset_axis", "alignment"), &TileSet::set_tile_offset_axis);
	ClassRegistry::bind_method(D_METHOD("get_tile_offset_axis"), &TileSet::get_tile_offset_axis);
	ClassRegistry::bind_method(D_METHOD("set_tile_size", "size"), &TileSet::set_tile_size);
	ClassRegistry::bind_method(D_METHOD("get_tile_size"), &TileSet::get_tile_size);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "tile_shape", PROPERTY_HINT_ENUM, "Square,Isometric,Half-Offset Square,Hexagon"), "set_tile_shape", "get_tile_shape");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tile_layout", PROPERTY_HINT_ENUM, "Stacked,Stacked Offset,Stairs Right,Stairs Down,Diamond Right,Diamond Down"), "set_tile_layout", "get_tile_layout");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tile_offset_axis", PROPERTY_HINT_ENUM, "Horizontal Offset,Vertical Offset"), "set_tile_offset_axis", "get_tile_offset_axis");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "tile_size", PROPERTY_HINT_NONE, "suffix:px"), "set_tile_size", "get_tile_size");

	// Rendering.
	ClassRegistry::bind_method(D_METHOD("set_uv_clipping", "uv_clipping"), &TileSet::set_uv_clipping);
	ClassRegistry::bind_method(D_METHOD("is_uv_clipping"), &TileSet::is_uv_clipping);

	ClassRegistry::bind_method(D_METHOD("get_occlusion_layers_count"), &TileSet::get_occlusion_layers_count);
	ClassRegistry::bind_method(D_METHOD("add_occlusion_layer", "to_position"), &TileSet::add_occlusion_layer, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_occlusion_layer", "layer_index", "to_position"), &TileSet::move_occlusion_layer);
	ClassRegistry::bind_method(D_METHOD("remove_occlusion_layer", "layer_index"), &TileSet::remove_occlusion_layer);
	ClassRegistry::bind_method(D_METHOD("set_occlusion_layer_light_mask", "layer_index", "light_mask"), &TileSet::set_occlusion_layer_light_mask);
	ClassRegistry::bind_method(D_METHOD("get_occlusion_layer_light_mask", "layer_index"), &TileSet::get_occlusion_layer_light_mask);
	ClassRegistry::bind_method(D_METHOD("set_occlusion_layer_sdf_collision", "layer_index", "sdf_collision"), &TileSet::set_occlusion_layer_sdf_collision);
	ClassRegistry::bind_method(D_METHOD("get_occlusion_layer_sdf_collision", "layer_index"), &TileSet::get_occlusion_layer_sdf_collision);

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics
	ClassRegistry::bind_method(D_METHOD("get_physics_layers_count"), &TileSet::get_physics_layers_count);
	ClassRegistry::bind_method(D_METHOD("add_physics_layer", "to_position"), &TileSet::add_physics_layer, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_physics_layer", "layer_index", "to_position"), &TileSet::move_physics_layer);
	ClassRegistry::bind_method(D_METHOD("remove_physics_layer", "layer_index"), &TileSet::remove_physics_layer);
	ClassRegistry::bind_method(D_METHOD("set_physics_layer_collision_layer", "layer_index", "layer"), &TileSet::set_physics_layer_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_physics_layer_collision_layer", "layer_index"), &TileSet::get_physics_layer_collision_layer);
	ClassRegistry::bind_method(D_METHOD("set_physics_layer_collision_mask", "layer_index", "mask"), &TileSet::set_physics_layer_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_physics_layer_collision_mask", "layer_index"), &TileSet::get_physics_layer_collision_mask);
	ClassRegistry::bind_method(D_METHOD("set_physics_layer_collision_priority", "layer_index", "priority"), &TileSet::set_physics_layer_collision_priority);
	ClassRegistry::bind_method(D_METHOD("get_physics_layer_collision_priority", "layer_index"), &TileSet::get_physics_layer_collision_priority);
	ClassRegistry::bind_method(D_METHOD("set_physics_layer_physics_material", "layer_index", "physics_material"), &TileSet::set_physics_layer_physics_material);
	ClassRegistry::bind_method(D_METHOD("get_physics_layer_physics_material", "layer_index"), &TileSet::get_physics_layer_physics_material);
#endif // PHYSICS_PLANAR_DISABLED

	// Terrains
	ClassRegistry::bind_method(D_METHOD("get_terrain_sets_count"), &TileSet::get_terrain_sets_count);
	ClassRegistry::bind_method(D_METHOD("add_terrain_set", "to_position"), &TileSet::add_terrain_set, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_terrain_set", "terrain_set", "to_position"), &TileSet::move_terrain_set);
	ClassRegistry::bind_method(D_METHOD("remove_terrain_set", "terrain_set"), &TileSet::remove_terrain_set);
	ClassRegistry::bind_method(D_METHOD("set_terrain_set_mode", "terrain_set", "mode"), &TileSet::set_terrain_set_mode);
	ClassRegistry::bind_method(D_METHOD("get_terrain_set_mode", "terrain_set"), &TileSet::get_terrain_set_mode);

	ClassRegistry::bind_method(D_METHOD("get_terrains_count", "terrain_set"), &TileSet::get_terrains_count);
	ClassRegistry::bind_method(D_METHOD("add_terrain", "terrain_set", "to_position"), &TileSet::add_terrain, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_terrain", "terrain_set", "terrain_index", "to_position"), &TileSet::move_terrain);
	ClassRegistry::bind_method(D_METHOD("remove_terrain", "terrain_set", "terrain_index"), &TileSet::remove_terrain);
	ClassRegistry::bind_method(D_METHOD("clear_terrains", "terrain_set"), &TileSet::clear_terrains);
	ClassRegistry::bind_method(D_METHOD("set_terrain_name", "terrain_set", "terrain_index", "name"), &TileSet::set_terrain_name);
	ClassRegistry::bind_method(D_METHOD("get_terrain_name", "terrain_set", "terrain_index"), &TileSet::get_terrain_name);
	ClassRegistry::bind_method(D_METHOD("set_terrain_color", "terrain_set", "terrain_index", "color"), &TileSet::set_terrain_color);
	ClassRegistry::bind_method(D_METHOD("get_terrain_color", "terrain_set", "terrain_index"), &TileSet::get_terrain_color);

#ifndef NAVIGATION_PLANAR_DISABLED
	// Navigation
	ClassRegistry::bind_method(D_METHOD("get_navigation_layers_count"), &TileSet::get_navigation_layers_count);
	ClassRegistry::bind_method(D_METHOD("add_navigation_layer", "to_position"), &TileSet::add_navigation_layer, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_navigation_layer", "layer_index", "to_position"), &TileSet::move_navigation_layer);
	ClassRegistry::bind_method(D_METHOD("remove_navigation_layer", "layer_index"), &TileSet::remove_navigation_layer);
	ClassRegistry::bind_method(D_METHOD("set_navigation_layer_layers", "layer_index", "layers"), &TileSet::set_navigation_layer_layers);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layer_layers", "layer_index"), &TileSet::get_navigation_layer_layers);
	ClassRegistry::bind_method(D_METHOD("set_navigation_layer_layer_value", "layer_index", "layer_number", "value"), &TileSet::set_navigation_layer_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layer_layer_value", "layer_index", "layer_number"), &TileSet::get_navigation_layer_layer_value);
#endif // NAVIGATION_PLANAR_DISABLED

	// Custom data
	ClassRegistry::bind_method(D_METHOD("get_custom_data_layers_count"), &TileSet::get_custom_data_layers_count);
	ClassRegistry::bind_method(D_METHOD("add_custom_data_layer", "to_position"), &TileSet::add_custom_data_layer, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_custom_data_layer", "layer_index", "to_position"), &TileSet::move_custom_data_layer);
	ClassRegistry::bind_method(D_METHOD("remove_custom_data_layer", "layer_index"), &TileSet::remove_custom_data_layer);
	ClassRegistry::bind_method(D_METHOD("get_custom_data_layer_by_name", "layer_name"), &TileSet::get_custom_data_layer_by_name);
	ClassRegistry::bind_method(D_METHOD("set_custom_data_layer_name", "layer_index", "layer_name"), &TileSet::set_custom_data_layer_name);
	ClassRegistry::bind_method(D_METHOD("has_custom_data_layer_by_name", "layer_name"), &TileSet::has_custom_data_layer_by_name);
	ClassRegistry::bind_method(D_METHOD("get_custom_data_layer_name", "layer_index"), &TileSet::get_custom_data_layer_name);
	ClassRegistry::bind_method(D_METHOD("set_custom_data_layer_type", "layer_index", "layer_type"), &TileSet::set_custom_data_layer_type);
	ClassRegistry::bind_method(D_METHOD("get_custom_data_layer_type", "layer_index"), &TileSet::get_custom_data_layer_type);

	// Tile proxies
	ClassRegistry::bind_method(D_METHOD("set_source_level_tile_proxy", "source_from", "source_to"), &TileSet::set_source_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("get_source_level_tile_proxy", "source_from"), &TileSet::get_source_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("has_source_level_tile_proxy", "source_from"), &TileSet::has_source_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("remove_source_level_tile_proxy", "source_from"), &TileSet::remove_source_level_tile_proxy);

	ClassRegistry::bind_method(D_METHOD("set_coords_level_tile_proxy", "source_from", "coords_from", "source_to", "coords_to"), &TileSet::set_coords_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("get_coords_level_tile_proxy", "source_from", "coords_from"), &TileSet::get_coords_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("has_coords_level_tile_proxy", "source_from", "coords_from"), &TileSet::has_coords_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("remove_coords_level_tile_proxy", "source_from", "coords_from"), &TileSet::remove_coords_level_tile_proxy);

	ClassRegistry::bind_method(D_METHOD("set_alternative_level_tile_proxy", "source_from", "coords_from", "alternative_from", "source_to", "coords_to", "alternative_to"), &TileSet::set_alternative_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("get_alternative_level_tile_proxy", "source_from", "coords_from", "alternative_from"), &TileSet::get_alternative_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("has_alternative_level_tile_proxy", "source_from", "coords_from", "alternative_from"), &TileSet::has_alternative_level_tile_proxy);
	ClassRegistry::bind_method(D_METHOD("remove_alternative_level_tile_proxy", "source_from", "coords_from", "alternative_from"), &TileSet::remove_alternative_level_tile_proxy);

	ClassRegistry::bind_method(D_METHOD("map_tile_proxy", "source_from", "coords_from", "alternative_from"), &TileSet::map_tile_proxy);

	ClassRegistry::bind_method(D_METHOD("cleanup_invalid_tile_proxies"), &TileSet::cleanup_invalid_tile_proxies);
	ClassRegistry::bind_method(D_METHOD("clear_tile_proxies"), &TileSet::clear_tile_proxies);

	// Patterns
	ClassRegistry::bind_method(D_METHOD("add_pattern", "pattern", "index"), &TileSet::add_pattern, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_pattern", "index"), &TileSet::get_pattern, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("remove_pattern", "index"), &TileSet::remove_pattern);
	ClassRegistry::bind_method(D_METHOD("get_patterns_count"), &TileSet::get_patterns_count);

	ADD_GROUP("Rendering", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "uv_clipping"), "set_uv_clipping", "is_uv_clipping");
	ADD_ARRAY("occlusion_layers", "occlusion_layer_");

	ADD_GROUP("", "");
	ADD_ARRAY("physics_layers", "physics_layer_");
	ADD_ARRAY("terrain_sets", "terrain_set_");
#ifndef NAVIGATION_PLANAR_DISABLED
	ADD_ARRAY("navigation_layers", "navigation_layer_");
#endif // NAVIGATION_PLANAR_DISABLED
	ADD_ARRAY("custom_data_layers", "custom_data_layer_");

	// -- Enum binding --
	BIND_ENUM_VALUE(TILE_SHAPE_SQUARE);
	BIND_ENUM_VALUE(TILE_SHAPE_ISOMETRIC);
	BIND_ENUM_VALUE(TILE_SHAPE_HALF_OFFSET_SQUARE);
	BIND_ENUM_VALUE(TILE_SHAPE_HEXAGON);

	BIND_ENUM_VALUE(TILE_LAYOUT_STACKED);
	BIND_ENUM_VALUE(TILE_LAYOUT_STACKED_OFFSET);
	BIND_ENUM_VALUE(TILE_LAYOUT_STAIRS_RIGHT);
	BIND_ENUM_VALUE(TILE_LAYOUT_STAIRS_DOWN);
	BIND_ENUM_VALUE(TILE_LAYOUT_DIAMOND_RIGHT);
	BIND_ENUM_VALUE(TILE_LAYOUT_DIAMOND_DOWN);

	BIND_ENUM_VALUE(TILE_OFFSET_AXIS_HORIZONTAL);
	BIND_ENUM_VALUE(TILE_OFFSET_AXIS_VERTICAL);

	BIND_ENUM_VALUE(CELL_NEIGHBOR_RIGHT_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_RIGHT_CORNER);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_BOTTOM_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_BOTTOM_CORNER);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_BOTTOM_LEFT_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_BOTTOM_LEFT_CORNER);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_LEFT_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_LEFT_CORNER);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_TOP_LEFT_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_TOP_LEFT_CORNER);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_TOP_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_TOP_CORNER);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_TOP_RIGHT_SIDE);
	BIND_ENUM_VALUE(CELL_NEIGHBOR_TOP_RIGHT_CORNER);

	BIND_ENUM_VALUE(TERRAIN_MODE_MATCH_CORNERS_AND_SIDES);
	BIND_ENUM_VALUE(TERRAIN_MODE_MATCH_CORNERS);
	BIND_ENUM_VALUE(TERRAIN_MODE_MATCH_SIDES);
}

TileSet::TileSet() {
	// Instantiate the tile meshes.
	tile_lines_mesh.instantiate();
	tile_filled_mesh.instantiate();
}

TileSet::~TileSet() {
	while (!source_ids.is_empty()) {
		remove_source(source_ids[0]);
	}
}

/////////////////////////////// TileSetSource //////////////////////////////////////

void TileSetSource::set_tile_set(const TileSet *in_tile_set) {
	tile_set = in_tile_set;
}

TileSet *TileSetSource::get_tile_set() const {
	return (TileSet *)tile_set;
}

void TileSetSource::reset_state() {
	tile_set = nullptr;
}

void TileSetSource::register_members() {
	// Base tiles
	ClassRegistry::bind_method(D_METHOD("get_tiles_count"), &TileSetSource::get_tiles_count);
	ClassRegistry::bind_method(D_METHOD("get_tile_id", "index"), &TileSetSource::get_tile_id);
	ClassRegistry::bind_method(D_METHOD("has_tile", "atlas_coords"), &TileSetSource::has_tile);

	// Alternative tiles
	ClassRegistry::bind_method(D_METHOD("get_alternative_tiles_count", "atlas_coords"), &TileSetSource::get_alternative_tiles_count);
	ClassRegistry::bind_method(D_METHOD("get_alternative_tile_id", "atlas_coords", "index"), &TileSetSource::get_alternative_tile_id);
	ClassRegistry::bind_method(D_METHOD("has_alternative_tile", "atlas_coords", "alternative_tile"), &TileSetSource::has_alternative_tile);
}

/////////////////////////////// TileSetAtlasSource //////////////////////////////////////

void TileSetAtlasSource::set_tile_set(const TileSet *in_tile_set) {
	tile_set = in_tile_set;

	// Set the TileSet on all TileData.
	for (KeyValue<Vector2i, TileAlternativesData> &E_tile : tiles) {
		for (KeyValue<int, TileData *> &E_alternative : E_tile.value.alternatives) {
			E_alternative.value->set_tile_set(tile_set);
		}
	}
}

const TileSet *TileSetAtlasSource::get_tile_set() const {
	return tile_set;
}

void TileSetAtlasSource::notify_tile_data_properties_should_change() {
	// Set the TileSet on all TileData.
	for (KeyValue<Vector2i, TileAlternativesData> &E_tile : tiles) {
		for (KeyValue<int, TileData *> &E_alternative : E_tile.value.alternatives) {
			E_alternative.value->notify_tile_data_properties_should_change();
		}
	}
}

void TileSetAtlasSource::add_occlusion_layer(int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->add_occlusion_layer(in_to_pos);
		}
	}
}

void TileSetAtlasSource::move_occlusion_layer(int in_from_index, int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->move_occlusion_layer(in_from_index, in_to_pos);
		}
	}
}

void TileSetAtlasSource::remove_occlusion_layer(int in_index) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->remove_occlusion_layer(in_index);
		}
	}
}

#ifndef PHYSICS_PLANAR_DISABLED
void TileSetAtlasSource::add_physics_layer(int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->add_physics_layer(in_to_pos);
		}
	}
}

void TileSetAtlasSource::move_physics_layer(int in_from_index, int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->move_physics_layer(in_from_index, in_to_pos);
		}
	}
}

void TileSetAtlasSource::remove_physics_layer(int in_index) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->remove_physics_layer(in_index);
		}
	}
}
#endif // PHYSICS_PLANAR_DISABLED

void TileSetAtlasSource::add_terrain_set(int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->add_terrain_set(in_to_pos);
		}
	}
}

void TileSetAtlasSource::move_terrain_set(int in_from_index, int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->move_terrain_set(in_from_index, in_to_pos);
		}
	}
}

void TileSetAtlasSource::remove_terrain_set(int in_index) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->remove_terrain_set(in_index);
		}
	}
}

void TileSetAtlasSource::add_terrain(int in_terrain_set, int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->add_terrain(in_terrain_set, in_to_pos);
		}
	}
}

void TileSetAtlasSource::move_terrain(int in_terrain_set, int in_from_index, int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->move_terrain(in_terrain_set, in_from_index, in_to_pos);
		}
	}
}

void TileSetAtlasSource::remove_terrain(int in_terrain_set, int in_index) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->remove_terrain(in_terrain_set, in_index);
		}
	}
}

#ifndef NAVIGATION_PLANAR_DISABLED
void TileSetAtlasSource::add_navigation_layer(int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->add_navigation_layer(in_to_pos);
		}
	}
}

void TileSetAtlasSource::move_navigation_layer(int in_from_index, int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->move_navigation_layer(in_from_index, in_to_pos);
		}
	}
}

void TileSetAtlasSource::remove_navigation_layer(int in_index) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->remove_navigation_layer(in_index);
		}
	}
}
#endif // NAVIGATION_PLANAR_DISABLED

void TileSetAtlasSource::add_custom_data_layer(int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->add_custom_data_layer(in_to_pos);
		}
	}
}

void TileSetAtlasSource::move_custom_data_layer(int in_from_index, int in_to_pos) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->move_custom_data_layer(in_from_index, in_to_pos);
		}
	}
}

void TileSetAtlasSource::remove_custom_data_layer(int in_index) {
	for (KeyValue<Vector2i, TileAlternativesData> E_tile : tiles) {
		for (KeyValue<int, TileData *> E_alternative : E_tile.value.alternatives) {
			E_alternative.value->remove_custom_data_layer(in_index);
		}
	}
}

void TileSetAtlasSource::reset_state() {
	tile_set = nullptr;

	for (KeyValue<Vector2i, TileAlternativesData> &E_tile : tiles) {
		for (const KeyValue<int, TileData *> &E_tile_data : E_tile.value.alternatives) {
			heap_delete(E_tile_data.value);
		}
	}
	_coords_mapping_cache.clear();
	tiles.clear();
	tiles_ids.clear();
	_queue_update_padded_texture();
}

void TileSetAtlasSource::set_texture(Ref<Texture2D> in_texture) {
	if (texture.is_valid()) {
		texture->disconnect_changed(member_callable(this, &TileSetAtlasSource::_queue_update_padded_texture));
	}

	texture = in_texture;

	if (texture.is_valid()) {
		texture->connect_changed(member_callable(this, &TileSetAtlasSource::_queue_update_padded_texture));
	}

	_queue_update_padded_texture();
	emit_changed();
}

Ref<Texture2D> TileSetAtlasSource::get_texture() const {
	return texture;
}

void TileSetAtlasSource::set_margins(Vector2i in_margins) {
	if (in_margins.x < 0 || in_margins.y < 0) {
		PRINT_WARNING("Atlas source margins should be positive.");
		margins = in_margins.maxi(0);
	} else {
		margins = in_margins;
	}

	_queue_update_padded_texture();
	emit_changed();
}

Vector2i TileSetAtlasSource::get_margins() const {
	return margins;
}

void TileSetAtlasSource::set_separation(Vector2i in_separation) {
	if (in_separation.x < 0 || in_separation.y < 0) {
		PRINT_WARNING("Atlas source separation should be positive.");
		separation = in_separation.maxi(0);
	} else {
		separation = in_separation;
	}

	_queue_update_padded_texture();
	emit_changed();
}

Vector2i TileSetAtlasSource::get_separation() const {
	return separation;
}

void TileSetAtlasSource::set_texture_region_size(Vector2i in_tile_size) {
	if (in_tile_size.x <= 0 || in_tile_size.y <= 0) {
		PRINT_WARNING("Atlas source tile_size should be strictly positive.");
		texture_region_size = in_tile_size.maxi(1);
	} else {
		texture_region_size = in_tile_size;
	}

	_queue_update_padded_texture();
	emit_changed();
}

Vector2i TileSetAtlasSource::get_texture_region_size() const {
	return texture_region_size;
}

void TileSetAtlasSource::set_use_texture_padding(bool in_use_padding) {
	if (use_texture_padding == in_use_padding) {
		return;
	}
	use_texture_padding = in_use_padding;
	_queue_update_padded_texture();
	emit_changed();
}

bool TileSetAtlasSource::get_use_texture_padding() const {
	return use_texture_padding;
}

Vector2i TileSetAtlasSource::get_atlas_grid_size() const {
	Ref<Texture2D> txt = get_texture();
	if (txt.is_null()) {
		return Vector2i();
	}

	RETURN_VALUE_IF(texture_region_size.x <= 0 || texture_region_size.y <= 0, Vector2i());

	Size2i valid_area = txt->get_size() - margins;

	// Compute the number of valid tiles in the tiles atlas
	Size2i grid_size;
	if (valid_area.x >= texture_region_size.x && valid_area.y >= texture_region_size.y) {
		valid_area -= texture_region_size;
		grid_size = Size2i(1, 1) + valid_area / (texture_region_size + separation);
	}
	return grid_size;
}

// One saved property of a tile, such as "animation_speed" in "2:3/animation_speed".
struct TileSetAtlasSource::TileField {
	const char *name;
	// The listed type. The separation is a Vector2i that has always been listed as an INT.
	Variant::Type type;
	uint32_t usage;
	// The property is not saved while the tile holds this value.
	Variant unsaved;
	Variant (*read)(const TileSetAtlasSource &, const Vector2i &);
	void (*write)(TileSetAtlasSource &, const Vector2i &, const Variant &);
};

Span<TileSetAtlasSource::TileField> TileSetAtlasSource::_tile_fields() {
	static const TileField FIELDS[] = {
		{ "size_in_atlas", Variant::VECTOR2I, PROPERTY_USAGE_NO_EDITOR, Vector2i(1, 1),
				[](const TileSetAtlasSource &in_source, const Vector2i &in_coords) -> Variant { return in_source.get_tile_size_in_atlas(in_coords); },
				[](TileSetAtlasSource &io_source, const Vector2i &in_coords, const Variant &in_value) { io_source.move_tile_in_atlas(in_coords, in_coords, in_value); } },
		{ "next_alternative_id", Variant::INT, PROPERTY_USAGE_NO_EDITOR, 1,
				[](const TileSetAtlasSource &in_source, const Vector2i &in_coords) -> Variant { return in_source.tiles[in_coords].next_alternative_id; },
				[](TileSetAtlasSource &io_source, const Vector2i &in_coords, const Variant &in_value) { io_source.tiles[in_coords].next_alternative_id = in_value; } },
		{ "animation_columns", Variant::INT, PROPERTY_USAGE_NO_EDITOR, 0,
				[](const TileSetAtlasSource &in_source, const Vector2i &in_coords) -> Variant { return in_source.get_tile_animation_columns(in_coords); },
				[](TileSetAtlasSource &io_source, const Vector2i &in_coords, const Variant &in_value) { io_source.set_tile_animation_columns(in_coords, in_value); } },
		{ "animation_separation", Variant::INT, PROPERTY_USAGE_NO_EDITOR, Vector2i(),
				[](const TileSetAtlasSource &in_source, const Vector2i &in_coords) -> Variant { return in_source.get_tile_animation_separation(in_coords); },
				[](TileSetAtlasSource &io_source, const Vector2i &in_coords, const Variant &in_value) { io_source.set_tile_animation_separation(in_coords, in_value); } },
		{ "animation_speed", Variant::FLOAT, PROPERTY_USAGE_NO_EDITOR, 1.0,
				[](const TileSetAtlasSource &in_source, const Vector2i &in_coords) -> Variant { return in_source.get_tile_animation_speed(in_coords); },
				[](TileSetAtlasSource &io_source, const Vector2i &in_coords, const Variant &in_value) { io_source.set_tile_animation_speed(in_coords, in_value); } },
		{ "animation_mode", Variant::INT, PROPERTY_USAGE_NO_EDITOR, int(TILE_ANIMATION_MODE_DEFAULT),
				[](const TileSetAtlasSource &in_source, const Vector2i &in_coords) -> Variant { return int(in_source.get_tile_animation_mode(in_coords)); },
				[](TileSetAtlasSource &io_source, const Vector2i &in_coords, const Variant &in_value) { io_source.set_tile_animation_mode(in_coords, VariantCaster<TileAnimationMode>::cast(in_value)); } },
		{ "animation_frames_count", Variant::INT, PROPERTY_USAGE_NONE, Variant(),
				[](const TileSetAtlasSource &in_source, const Vector2i &in_coords) -> Variant { return in_source.get_tile_animation_frames_count(in_coords); },
				[](TileSetAtlasSource &io_source, const Vector2i &in_coords, const Variant &in_value) { io_source.set_tile_animation_frames_count(in_coords, in_value); } },
	};
	return FIELDS;
}

// The coordinates a name such as "2:3" holds, or INVALID_ATLAS_COORDS.
static Vector2i _parse_tile_coords(const String &in_part) {
	const Vector<String> numbers = in_part.split(":");
	if (numbers.size() != 2 || !numbers[0].is_valid_int() || !numbers[1].is_valid_int()) {
		return TileSetSource::INVALID_ATLAS_COORDS;
	}
	return Vector2i(numbers[0].to_int(), numbers[1].to_int());
}

// "x:y/animation_frame_N/duration". A frame past the end grows the animation.
bool TileSetAtlasSource::_set_tile_frame(const Vector2i &in_coords, const Vector<String> &in_path, const Variant &in_value) {
	int frame = 0;
	if (!_try_parse_index(in_path[1], "animation_frame_", frame) || in_path[2] != "duration") {
		return false;
	}
	if (frame >= get_tile_animation_frames_count(in_coords)) {
		set_tile_animation_frames_count(in_coords, frame + 1);
	}
	set_tile_animation_frame_duration(in_coords, frame, in_value);
	return true;
}

// "x:y/ID" adds an alternative tile. "x:y/ID/name" also sets one of its properties.
bool TileSetAtlasSource::_set_alternative_property(const Vector2i &in_coords, const Vector<String> &in_path, const Variant &in_value) {
	const int alternative_id = in_path[1].to_int();
	// An ID holding transform flags can never be looked up, so readers would get no data for it.
	if (alternative_id < 0 || alternative_id != alternative_no_transform(alternative_id)) {
		return false;
	}
	if (!has_alternative_tile(in_coords, alternative_id)) {
		create_alternative_tile(in_coords, alternative_id);
	}
	if (in_path.size() < 3) {
		return true;
	}
	bool valid = false;
	tiles[in_coords].alternatives[alternative_id]->set(in_path[2], in_value, &valid);
	return valid;
}

bool TileSetAtlasSource::_set(const StringName &in_name_arg, const Variant &in_value) {
	const Vector<String> path = String(in_name_arg).split("/", true, 2);
	const Vector2i coords = _parse_tile_coords(path[0]);
	if (coords == INVALID_ATLAS_COORDS) {
		return false;
	}
	if (!has_tile(coords)) {
		create_tile(coords);
	}
	// A tile saved for a larger texture has no room now. Writing its properties would add a tile with no alternatives.
	if (!has_tile(coords) || path.size() < 2) {
		return false;
	}
	for (const TileField &field : _tile_fields()) {
		if (path[1] == field.name) {
			field.write(*this, coords, in_value);
			return true;
		}
	}
	if (path.size() >= 3 && path[1].begins_with("animation_frame_")) {
		return _set_tile_frame(coords, path, in_value);
	}
	return path[1].is_valid_int() && _set_alternative_property(coords, path, in_value);
}

bool TileSetAtlasSource::_get_tile_frame(const Vector2i &in_coords, const Vector<String> &in_path, Variant &out_ret) const {
	int frame = 0;
	if (!_try_parse_index(in_path[1], "animation_frame_", frame) || in_path[2] != "duration") {
		return false;
	}
	if (frame < 0 || frame >= get_tile_animation_frames_count(in_coords)) {
		return false;
	}
	out_ret = get_tile_animation_frame_duration(in_coords, frame);
	return true;
}

bool TileSetAtlasSource::_get_alternative_property(const Vector2i &in_coords, const Vector<String> &in_path, Variant &out_ret) const {
	const int alternative_id = in_path[1].to_int();
	if (alternative_id == INVALID_TILE_ALTERNATIVE || !tiles[in_coords].alternatives.has(alternative_id)) {
		return false;
	}
	// The bare ID only tells that the alternative exists.
	if (in_path.size() < 3) {
		out_ret = alternative_id;
		return true;
	}
	bool valid = false;
	out_ret = tiles[in_coords].alternatives[alternative_id]->get(in_path[2], &valid);
	return valid;
}

bool TileSetAtlasSource::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const Vector<String> path = String(in_name_arg).split("/", true, 2);
	const Vector2i coords = _parse_tile_coords(path[0]);
	if (!tiles.has(coords) || path.size() < 2) {
		return false;
	}
	for (const TileField &field : _tile_fields()) {
		if (path[1] == field.name) {
			out_ret = field.read(*this, coords);
			return true;
		}
	}
	if (path.size() >= 3 && path[1].begins_with("animation_frame_")) {
		return _get_tile_frame(coords, path, out_ret);
	}
	return path[1].is_valid_int() && _get_alternative_property(coords, path, out_ret);
}

void TileSetAtlasSource::_list_tile_fields(const Vector2i &in_coords, List<PropertyInfo> *out_list) const {
	for (const TileField &field : _tile_fields()) {
		const PropertyInfo info(field.type, field.name, PROPERTY_HINT_NONE, "", field.usage);
		_push_property(out_list, info, field.read(*this, in_coords) != field.unsaved);
	}
	// Durations are saved only for an animation of two frames or more.
	const int frames = get_tile_animation_frames_count(in_coords);
	for (int i = 0; i < frames; i++) {
		const PropertyInfo info(Variant::FLOAT, vformat("animation_frame_%d/duration", i), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);
		_push_property(out_list, info, frames >= 2);
	}
}

// The alternative's own properties, under its ID. Values at their class default are not saved.
static void _list_alternative(int in_alternative_id, const TileData &in_data, List<PropertyInfo> *out_list) {
	const String id = itos(in_alternative_id);
	// An empty entry, so an alternative with only default values still loads.
	out_list->push_back(PropertyInfo(Variant::INT, id, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));

	List<PropertyInfo> properties;
	in_data.get_property_list(&properties);
	for (PropertyInfo &property : properties) {
		const Variant unsaved = ClassRegistry::class_get_default_property_value("TileData", property.name);
		const bool is_default = unsaved.get_type() != Variant::NIL && bool(Variant::evaluate(Variant::OP_EQUAL, in_data.get(property.name), unsaved));
		property.name = id + "/" + property.name;
		_push_property(out_list, property, !is_default);
	}
}

void TileSetAtlasSource::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const KeyValue<Vector2i, TileAlternativesData> &tile : tiles) {
		List<PropertyInfo> properties;
		_list_tile_fields(tile.key, &properties);
		for (const KeyValue<int, TileData *> &alternative : tile.value.alternatives) {
			_list_alternative(alternative.key, *alternative.value, &properties);
		}

		const String prefix = vformat("%d:%d/", tile.key.x, tile.key.y);
		for (PropertyInfo &property : properties) {
			property.name = prefix + property.name;
			in_list_arg->push_back(property);
		}
	}
}

void TileSetAtlasSource::create_tile(const Vector2i in_atlas_coords, const Vector2i in_size_arg) {
	// Create a tile if it does not exists.
	RETURN_IF(in_atlas_coords.x < 0 || in_atlas_coords.y < 0);
	RETURN_IF(in_size_arg.x <= 0 || in_size_arg.y <= 0);

	bool room_for_tile = has_room_for_tile(in_atlas_coords, in_size_arg, 1, Vector2i(), 1);
	RETURN_IF_MSG(!room_for_tile, "Cannot create tile. The tile is outside the texture or tiles are already present in the space the tile would cover.");

	// Initialize the tile data.
	TileAlternativesData tad;
	tad.size_in_atlas = in_size_arg;
	tad.animation_frames_durations.push_back(1.0);
	tad.alternatives[0] = heap_new(TileData);
	tad.alternatives[0]->set_tile_set(tile_set);
	tad.alternatives[0]->set_allow_transform(false);
	tad.alternatives[0]->connect(CoreStringName(changed), member_callable((Resource *)this, &TileSetAtlasSource::emit_changed));
	tad.alternatives[0]->notify_property_list_changed();
	tad.alternatives_ids.push_back(0);

	// Create and resize the tile.
	tiles.insert(in_atlas_coords, tad);
	tiles_ids.ordered_insert(in_atlas_coords);

	_create_coords_mapping_cache(in_atlas_coords);
	_queue_update_padded_texture();

	_try_emit_changed();
}

void TileSetAtlasSource::remove_tile(Vector2i in_atlas_coords) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));

	// Remove all covered positions from the mapping cache
	_clear_coords_mapping_cache(in_atlas_coords);

	// Free tile data.
	for (const KeyValue<int, TileData *> &E_tile_data : tiles[in_atlas_coords].alternatives) {
		heap_delete(E_tile_data.value);
	}

	// Delete the tile
	tiles.erase(in_atlas_coords);
	tiles_ids.erase(in_atlas_coords);

	_queue_update_padded_texture();

	_try_emit_changed();
}

bool TileSetAtlasSource::has_tile(Vector2i in_atlas_coords) const {
	return tiles.has(in_atlas_coords);
}

Vector2i TileSetAtlasSource::get_tile_at_coords(Vector2i in_atlas_coords) const {
	if (!_coords_mapping_cache.has(in_atlas_coords)) {
		return INVALID_ATLAS_COORDS;
	}

	return _coords_mapping_cache[in_atlas_coords];
}

void TileSetAtlasSource::set_tile_animation_columns(const Vector2i in_atlas_coords, int in_frame_columns) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	RETURN_IF(in_frame_columns < 0);

	TileAlternativesData &tad = tiles[in_atlas_coords];
	bool room_for_tile = has_room_for_tile(in_atlas_coords, tad.size_in_atlas, in_frame_columns, tad.animation_separation, tad.animation_frames_durations.size(), in_atlas_coords);
	RETURN_IF_MSG(!room_for_tile, "Cannot set animation columns count, tiles are already present in the space the tile would cover.");

	_clear_coords_mapping_cache(in_atlas_coords);

	tiles[in_atlas_coords].animation_columns = in_frame_columns;

	_create_coords_mapping_cache(in_atlas_coords);
	_queue_update_padded_texture();

	_try_emit_changed();
}

int TileSetAtlasSource::get_tile_animation_columns(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), 1, vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	return tiles[in_atlas_coords].animation_columns;
}

void TileSetAtlasSource::set_tile_animation_separation(const Vector2i in_atlas_coords, const Vector2i in_separation) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	RETURN_IF(in_separation.x < 0 || in_separation.y < 0);

	TileAlternativesData &tad = tiles[in_atlas_coords];
	bool room_for_tile = has_room_for_tile(in_atlas_coords, tad.size_in_atlas, tad.animation_columns, in_separation, tad.animation_frames_durations.size(), in_atlas_coords);
	RETURN_IF_MSG(!room_for_tile, "Cannot set animation columns count, tiles are already present in the space the tile would cover.");

	_clear_coords_mapping_cache(in_atlas_coords);

	tiles[in_atlas_coords].animation_separation = in_separation;

	_create_coords_mapping_cache(in_atlas_coords);
	_queue_update_padded_texture();

	_try_emit_changed();
}

Vector2i TileSetAtlasSource::get_tile_animation_separation(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), Vector2i(), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	return tiles[in_atlas_coords].animation_separation;
}

void TileSetAtlasSource::set_tile_animation_speed(const Vector2i in_atlas_coords, real_t in_speed) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	RETURN_IF(in_speed <= 0);

	tiles[in_atlas_coords].animation_speed = in_speed;

	_try_emit_changed();
}

real_t TileSetAtlasSource::get_tile_animation_speed(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), 1.0, vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	return tiles[in_atlas_coords].animation_speed;
}

void TileSetAtlasSource::set_tile_animation_mode(const Vector2i in_atlas_coords, TileSetAtlasSource::TileAnimationMode in_mode) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));

	tiles[in_atlas_coords].animation_mode = in_mode;

	_try_emit_changed();
}

TileSetAtlasSource::TileAnimationMode TileSetAtlasSource::get_tile_animation_mode(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), TILE_ANIMATION_MODE_DEFAULT, vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));

	return tiles[in_atlas_coords].animation_mode;
}

void TileSetAtlasSource::set_tile_animation_frames_count(const Vector2i in_atlas_coords, int in_frames_count) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	RETURN_IF(in_frames_count < 1);

	int old_size = tiles[in_atlas_coords].animation_frames_durations.size();
	if (in_frames_count == old_size) {
		return;
	}

	TileAlternativesData &tad = tiles[in_atlas_coords];
	bool room_for_tile = has_room_for_tile(in_atlas_coords, tad.size_in_atlas, tad.animation_columns, tad.animation_separation, in_frames_count, in_atlas_coords);
	RETURN_IF_MSG(!room_for_tile, "Cannot set animation columns count, tiles are already present in the space the tile would cover.");

	_clear_coords_mapping_cache(in_atlas_coords);

	tiles[in_atlas_coords].animation_frames_durations.resize(in_frames_count);
	for (int i = old_size; i < in_frames_count; i++) {
		tiles[in_atlas_coords].animation_frames_durations[i] = 1.0;
	}

	_create_coords_mapping_cache(in_atlas_coords);
	_queue_update_padded_texture();

	notify_property_list_changed();

	_try_emit_changed();
}

int TileSetAtlasSource::get_tile_animation_frames_count(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), 1, vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	return tiles[in_atlas_coords].animation_frames_durations.size();
}

void TileSetAtlasSource::set_tile_animation_frame_duration(const Vector2i in_atlas_coords, int in_frame_index, real_t in_duration) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	RETURN_IF_BAD_INDEX(in_frame_index, (int)tiles[in_atlas_coords].animation_frames_durations.size());
	RETURN_IF(in_duration <= 0.0);

	tiles[in_atlas_coords].animation_frames_durations[in_frame_index] = in_duration;

	_try_emit_changed();
}

real_t TileSetAtlasSource::get_tile_animation_frame_duration(const Vector2i in_atlas_coords, int in_frame_index) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), 1, vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	RETURN_VALUE_IF_BAD_INDEX(in_frame_index, (int)tiles[in_atlas_coords].animation_frames_durations.size(), 0.0);
	return tiles[in_atlas_coords].animation_frames_durations[in_frame_index];
}

real_t TileSetAtlasSource::get_tile_animation_total_duration(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), 1, vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));

	real_t sum = 0.0;
	for (const real_t &duration : tiles[in_atlas_coords].animation_frames_durations) {
		sum += duration;
	}
	return sum;
}

Vector2i TileSetAtlasSource::get_tile_size_in_atlas(Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), Vector2i(-1, -1), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));

	return tiles[in_atlas_coords].size_in_atlas;
}

int TileSetAtlasSource::get_tiles_count() const {
	return tiles_ids.size();
}

Vector2i TileSetAtlasSource::get_tile_id(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, tiles_ids.size(), TileSetSource::INVALID_ATLAS_COORDS);
	return tiles_ids[in_index];
}

bool TileSetAtlasSource::has_room_for_tile(Vector2i in_atlas_coords, Vector2i in_size_arg, int in_animation_columns, Vector2i in_animation_separation, int in_frames_count, Vector2i in_ignored_tile) const {
	if (in_atlas_coords.x < 0 || in_atlas_coords.y < 0) {
		return false;
	}
	if (in_size_arg.x <= 0 || in_size_arg.y <= 0) {
		return false;
	}
	if (in_frames_count <= 0) {
		return false;
	}
	Size2i atlas_grid_size = get_atlas_grid_size();
	for (int frame = 0; frame < in_frames_count; frame++) {
		Vector2i frame_coords = in_atlas_coords + (in_size_arg + in_animation_separation) * ((in_animation_columns > 0) ? Vector2i(frame % in_animation_columns, frame / in_animation_columns) : Vector2i(frame, 0));
		for (int x = 0; x < in_size_arg.x; x++) {
			for (int y = 0; y < in_size_arg.y; y++) {
				Vector2i coords = frame_coords + Vector2i(x, y);
				if (_coords_mapping_cache.has(coords) && _coords_mapping_cache[coords] != in_ignored_tile) {
					return false;
				}
				if (coords.x >= atlas_grid_size.x || coords.y >= atlas_grid_size.y) {
					return false;
				}
			}
		}
	}
	return true;
}

bool TileSetAtlasSource::has_tiles_outside_texture() const {
	for (const KeyValue<Vector2i, TileSetAtlasSource::TileAlternativesData> &E : tiles) {
		if (!has_room_for_tile(E.key, E.value.size_in_atlas, E.value.animation_columns, E.value.animation_separation, E.value.animation_frames_durations.size(), E.key)) {
			return true;
		}
	}
	return false;
}

Vector<Vector2i> TileSetAtlasSource::get_tiles_outside_texture() const {
	Vector<Vector2i> to_return;

	for (const KeyValue<Vector2i, TileSetAtlasSource::TileAlternativesData> &E : tiles) {
		if (!has_room_for_tile(E.key, E.value.size_in_atlas, E.value.animation_columns, E.value.animation_separation, E.value.animation_frames_durations.size(), E.key)) {
			to_return.push_back(E.key);
		}
	}
	return to_return;
}

void TileSetAtlasSource::clear_tiles_outside_texture() {
	LocalVector<Vector2i> to_remove;

	for (const KeyValue<Vector2i, TileSetAtlasSource::TileAlternativesData> &E : tiles) {
		if (!has_room_for_tile(E.key, E.value.size_in_atlas, E.value.animation_columns, E.value.animation_separation, E.value.animation_frames_durations.size(), E.key)) {
			to_remove.push_back(E.key);
		}
	}

	for (const Vector2i &v : to_remove) {
		remove_tile(v);
	}
}

PackedVector2Array TileSetAtlasSource::get_tiles_to_be_removed_on_change(Ref<Texture2D> in_texture, Vector2i in_margins, Vector2i in_separation, Vector2i in_texture_region_size) {
	RETURN_VALUE_IF(in_margins.x < 0 || in_margins.y < 0, PackedVector2Array());
	RETURN_VALUE_IF(in_separation.x < 0 || in_separation.y < 0, PackedVector2Array());
	RETURN_VALUE_IF(in_texture_region_size.x <= 0 || in_texture_region_size.y <= 0, PackedVector2Array());

	// Compute the new atlas grid size.
	Size2 new_grid_size;
	if (in_texture.is_valid()) {
		Size2i valid_area = in_texture->get_size() - in_margins;

		// Compute the number of valid tiles in the tiles atlas
		if (valid_area.x >= in_texture_region_size.x && valid_area.y >= in_texture_region_size.y) {
			valid_area -= in_texture_region_size;
			new_grid_size = Size2i(1, 1) + valid_area / (in_texture_region_size + in_separation);
		}
	}

	Vector<Vector2> output;
	for (KeyValue<Vector2i, TileAlternativesData> &E : tiles) {
		for (unsigned int frame = 0; frame < E.value.animation_frames_durations.size(); frame++) {
			Vector2i frame_coords = E.key + (E.value.size_in_atlas + E.value.animation_separation) * ((E.value.animation_columns > 0) ? Vector2i(frame % E.value.animation_columns, frame / E.value.animation_columns) : Vector2i(frame, 0));
			frame_coords += E.value.size_in_atlas;
			if (frame_coords.x > new_grid_size.x || frame_coords.y > new_grid_size.y) {
				output.push_back(E.key);
				break;
			}
		}
	}
	return output;
}

Rect2i TileSetAtlasSource::get_tile_texture_region(Vector2i in_atlas_coords, int in_frame_arg) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), Rect2i(), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));
	RETURN_VALUE_IF_BAD_INDEX(in_frame_arg, (int)tiles[in_atlas_coords].animation_frames_durations.size(), Rect2i());

	const TileAlternativesData &tad = tiles[in_atlas_coords];

	Vector2i size_in_atlas = tad.size_in_atlas;
	Vector2 region_size = texture_region_size * size_in_atlas + separation * (size_in_atlas - Vector2i(1, 1));

	Vector2i frame_coords = in_atlas_coords + (size_in_atlas + tad.animation_separation) * ((tad.animation_columns > 0) ? Vector2i(in_frame_arg % tad.animation_columns, in_frame_arg / tad.animation_columns) : Vector2i(in_frame_arg, 0));
	Vector2 origin = margins + (frame_coords * (texture_region_size + separation));

	return Rect2(origin, region_size);
}

bool TileSetAtlasSource::is_position_in_tile_texture_region(const Vector2i in_atlas_coords, int in_alternative_tile, Vector2 in_position) const {
	Size2 size = get_tile_texture_region(in_atlas_coords).size;
	TileData *tile_data = get_tile_data(in_atlas_coords, in_alternative_tile);
	if (tile_data->get_transpose()) {
		size = Size2(size.y, size.x);
	}
	Rect2 rect = Rect2(-size / 2 - tile_data->get_texture_origin(), size);

	return rect.has_point(in_position);
}

bool TileSetAtlasSource::is_rect_in_tile_texture_region(const Vector2i in_atlas_coords, int in_alternative_tile, Rect2 in_rect_arg) const {
	Size2 size = get_tile_texture_region(in_atlas_coords).size;
	TileData *tile_data = get_tile_data(in_atlas_coords, in_alternative_tile);
	if (tile_data->get_transpose()) {
		size = Size2(size.y, size.x);
	}
	Rect2 rect = Rect2(-size / 2 - tile_data->get_texture_origin(), size);

	return in_rect_arg.intersection(rect) == in_rect_arg;
}

int TileSetAtlasSource::alternative_no_transform(int in_alternative_id) {
	return in_alternative_id & ~(TRANSFORM_FLIP_H | TRANSFORM_FLIP_V | TRANSFORM_TRANSPOSE);
}

// Getters for texture and tile region (padded or not)
Ref<Texture2D> TileSetAtlasSource::get_runtime_texture() const {
	if (use_texture_padding) {
		return padded_texture;
	} else {
		return texture;
	}
}

Rect2i TileSetAtlasSource::get_runtime_tile_texture_region(Vector2i in_atlas_coords, int in_frame_arg) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), Rect2i(), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));
	RETURN_VALUE_IF_BAD_INDEX(in_frame_arg, (int)tiles[in_atlas_coords].animation_frames_durations.size(), Rect2i());

	Rect2i src_rect = get_tile_texture_region(in_atlas_coords, in_frame_arg);
	if (use_texture_padding) {
		const TileAlternativesData &tad = tiles[in_atlas_coords];
		Vector2i frame_coords = in_atlas_coords + (tad.size_in_atlas + tad.animation_separation) * ((tad.animation_columns > 0) ? Vector2i(in_frame_arg % tad.animation_columns, in_frame_arg / tad.animation_columns) : Vector2i(in_frame_arg, 0));
		Vector2i base_pos = frame_coords * (texture_region_size + Vector2i(2, 2)) + Vector2i(1, 1);

		return Rect2i(base_pos, src_rect.size);
	} else {
		return src_rect;
	}
}

void TileSetAtlasSource::move_tile_in_atlas(Vector2i in_atlas_coords, Vector2i in_new_atlas_coords, Vector2i in_new_size) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));

	TileAlternativesData &tad = tiles[in_atlas_coords];

	// Compute the actual new rect from arguments.
	Vector2i new_atlas_coords = (in_new_atlas_coords != INVALID_ATLAS_COORDS) ? in_new_atlas_coords : in_atlas_coords;
	Vector2i new_size = (in_new_size != Vector2i(-1, -1)) ? in_new_size : tad.size_in_atlas;

	if (new_atlas_coords == in_atlas_coords && new_size == tad.size_in_atlas) {
		return;
	}

	bool room_for_tile = has_room_for_tile(new_atlas_coords, new_size, tad.animation_columns, tad.animation_separation, tad.animation_frames_durations.size(), in_atlas_coords);
	RETURN_IF_MSG(!room_for_tile, vformat("Cannot move tile at position %s with size %s. Tile already present.", new_atlas_coords, new_size));

	_clear_coords_mapping_cache(in_atlas_coords);

	// Move the tile and update its size.
	if (new_atlas_coords != in_atlas_coords) {
		tiles[new_atlas_coords] = tiles[in_atlas_coords];
		tiles.erase(in_atlas_coords);

		tiles_ids.erase(in_atlas_coords);
		tiles_ids.ordered_insert(new_atlas_coords);
	}
	tiles[new_atlas_coords].size_in_atlas = new_size;

	_create_coords_mapping_cache(new_atlas_coords);
	_queue_update_padded_texture();

	_try_emit_changed();
}

int TileSetAtlasSource::create_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_id_override) {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), TileSetSource::INVALID_TILE_ALTERNATIVE, vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));
	RETURN_VALUE_IF_MSG(in_alternative_id_override >= 0 && tiles[in_atlas_coords].alternatives.has(in_alternative_id_override), TileSetSource::INVALID_TILE_ALTERNATIVE, vformat("Cannot create alternative tile. Another alternative exists with id %d.", in_alternative_id_override));

	RETURN_VALUE_IF_MSG(in_alternative_id_override >= 0 && in_alternative_id_override != alternative_no_transform(in_alternative_id_override), TileSetSource::INVALID_TILE_ALTERNATIVE, vformat("Cannot create alternative tile. The id %d holds transform flags.", in_alternative_id_override));

	int new_alternative_id = in_alternative_id_override >= 0 ? in_alternative_id_override : tiles[in_atlas_coords].next_alternative_id;

	tiles[in_atlas_coords].alternatives[new_alternative_id] = heap_new(TileData);
	tiles[in_atlas_coords].alternatives[new_alternative_id]->set_tile_set(tile_set);
	tiles[in_atlas_coords].alternatives[new_alternative_id]->set_allow_transform(true);
	tiles[in_atlas_coords].alternatives[new_alternative_id]->connect(CoreStringName(changed), member_callable((Resource *)this, &TileSetAtlasSource::emit_changed));
	tiles[in_atlas_coords].alternatives[new_alternative_id]->notify_property_list_changed();
	tiles[in_atlas_coords].alternatives_ids.ordered_insert(new_alternative_id);
	_compute_next_alternative_id(in_atlas_coords);

	_try_emit_changed();

	return new_alternative_id;
}

void TileSetAtlasSource::remove_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_tile) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));
	RETURN_IF_MSG(!tiles[in_atlas_coords].alternatives.has(in_alternative_tile), vformat("TileSetAtlasSource has no alternative with id %d for tile coords %s.", in_alternative_tile, String(in_atlas_coords)));
	in_alternative_tile = alternative_no_transform(in_alternative_tile);
	RETURN_IF_MSG(in_alternative_tile == 0, "Cannot remove the alternative with id 0, the base tile alternative cannot be removed.");

	heap_delete(tiles[in_atlas_coords].alternatives[in_alternative_tile]);
	tiles[in_atlas_coords].alternatives.erase(in_alternative_tile);
	tiles[in_atlas_coords].alternatives_ids.erase(in_alternative_tile);

	_try_emit_changed();
}

void TileSetAtlasSource::set_alternative_tile_id(const Vector2i in_atlas_coords, int in_alternative_tile, int in_new_id) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));
	RETURN_IF_MSG(!tiles[in_atlas_coords].alternatives.has(in_alternative_tile), vformat("TileSetAtlasSource has no alternative with id %d for tile coords %s.", in_alternative_tile, String(in_atlas_coords)));
	in_alternative_tile = alternative_no_transform(in_alternative_tile);
	RETURN_IF_MSG(in_alternative_tile == 0, "Cannot change the alternative with id 0, the base tile alternative cannot be modified.");

	RETURN_IF_MSG(in_new_id != alternative_no_transform(in_new_id), vformat("The id %d holds transform flags.", in_new_id));
	RETURN_IF_MSG(tiles[in_atlas_coords].alternatives.has(in_new_id), vformat("TileSetAtlasSource has already an alternative with id %d at %s.", in_new_id, String(in_atlas_coords)));

	tiles[in_atlas_coords].alternatives[in_new_id] = tiles[in_atlas_coords].alternatives[in_alternative_tile];
	tiles[in_atlas_coords].alternatives_ids.ordered_insert(in_new_id);

	tiles[in_atlas_coords].alternatives.erase(in_alternative_tile);
	tiles[in_atlas_coords].alternatives_ids.erase(in_alternative_tile);

	_try_emit_changed();
}

bool TileSetAtlasSource::has_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_tile) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), false, vformat("The TileSetAtlasSource atlas has no tile at %s.", String(in_atlas_coords)));
	return tiles[in_atlas_coords].alternatives.has(alternative_no_transform(in_alternative_tile));
}

int TileSetAtlasSource::get_next_alternative_tile_id(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), TileSetSource::INVALID_TILE_ALTERNATIVE, vformat("The TileSetAtlasSource atlas has no tile at %s.", String(in_atlas_coords)));
	return tiles[in_atlas_coords].next_alternative_id;
}

int TileSetAtlasSource::get_alternative_tiles_count(const Vector2i in_atlas_coords) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), -1, vformat("The TileSetAtlasSource atlas has no tile at %s.", String(in_atlas_coords)));
	return tiles[in_atlas_coords].alternatives_ids.size();
}

int TileSetAtlasSource::get_alternative_tile_id(const Vector2i in_atlas_coords, int in_index) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), TileSetSource::INVALID_TILE_ALTERNATIVE, vformat("The TileSetAtlasSource atlas has no tile at %s.", String(in_atlas_coords)));
	in_index = alternative_no_transform(in_index);
	RETURN_VALUE_IF_BAD_INDEX(in_index, tiles[in_atlas_coords].alternatives_ids.size(), TileSetSource::INVALID_TILE_ALTERNATIVE);

	return tiles[in_atlas_coords].alternatives_ids[in_index];
}

TileData *TileSetAtlasSource::get_tile_data(const Vector2i in_atlas_coords, int in_alternative_tile) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), nullptr, vformat("The TileSetAtlasSource atlas has no tile at %s.", String(in_atlas_coords)));
	in_alternative_tile = alternative_no_transform(in_alternative_tile);
	RETURN_VALUE_IF_MSG(!tiles[in_atlas_coords].alternatives.has(in_alternative_tile), nullptr, vformat("TileSetAtlasSource has no alternative with id %d for tile coords %s.", in_alternative_tile, String(in_atlas_coords)));

	return tiles[in_atlas_coords].alternatives[in_alternative_tile];
}

void TileSetAtlasSource::_notification(int in_notification) {
	if (in_notification == NOTIFICATION_POSTINITIALIZE) {
		initializing = false;
	}
}

void TileSetAtlasSource::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &TileSetAtlasSource::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &TileSetAtlasSource::get_texture);
	ClassRegistry::bind_method(D_METHOD("set_margins", "margins"), &TileSetAtlasSource::set_margins);
	ClassRegistry::bind_method(D_METHOD("get_margins"), &TileSetAtlasSource::get_margins);
	ClassRegistry::bind_method(D_METHOD("set_separation", "separation"), &TileSetAtlasSource::set_separation);
	ClassRegistry::bind_method(D_METHOD("get_separation"), &TileSetAtlasSource::get_separation);
	ClassRegistry::bind_method(D_METHOD("set_texture_region_size", "texture_region_size"), &TileSetAtlasSource::set_texture_region_size);
	ClassRegistry::bind_method(D_METHOD("get_texture_region_size"), &TileSetAtlasSource::get_texture_region_size);
	ClassRegistry::bind_method(D_METHOD("set_use_texture_padding", "use_texture_padding"), &TileSetAtlasSource::set_use_texture_padding);
	ClassRegistry::bind_method(D_METHOD("get_use_texture_padding"), &TileSetAtlasSource::get_use_texture_padding);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR), "set_texture", "get_texture");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "margins", PROPERTY_HINT_NONE, "suffix:px", PROPERTY_USAGE_NO_EDITOR), "set_margins", "get_margins");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "separation", PROPERTY_HINT_NONE, "suffix:px", PROPERTY_USAGE_NO_EDITOR), "set_separation", "get_separation");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "texture_region_size", PROPERTY_HINT_NONE, "suffix:px", PROPERTY_USAGE_NO_EDITOR), "set_texture_region_size", "get_texture_region_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_texture_padding", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_use_texture_padding", "get_use_texture_padding");

	// Base tiles
	ClassRegistry::bind_method(D_METHOD("create_tile", "atlas_coords", "size"), &TileSetAtlasSource::create_tile, DEFVAL(Vector2i(1, 1)));
	ClassRegistry::bind_method(D_METHOD("remove_tile", "atlas_coords"), &TileSetAtlasSource::remove_tile); // Remove a tile. If in_tile_key.alternative_tile if different from 0, remove the alternative
	ClassRegistry::bind_method(D_METHOD("move_tile_in_atlas", "atlas_coords", "new_atlas_coords", "new_size"), &TileSetAtlasSource::move_tile_in_atlas, DEFVAL(INVALID_ATLAS_COORDS), DEFVAL(Vector2i(-1, -1)));
	ClassRegistry::bind_method(D_METHOD("get_tile_size_in_atlas", "atlas_coords"), &TileSetAtlasSource::get_tile_size_in_atlas);

	ClassRegistry::bind_method(D_METHOD("has_room_for_tile", "atlas_coords", "size", "animation_columns", "animation_separation", "frames_count", "ignored_tile"), &TileSetAtlasSource::has_room_for_tile, DEFVAL(INVALID_ATLAS_COORDS));
	ClassRegistry::bind_method(D_METHOD("get_tiles_to_be_removed_on_change", "texture", "margins", "separation", "texture_region_size"), &TileSetAtlasSource::get_tiles_to_be_removed_on_change);
	ClassRegistry::bind_method(D_METHOD("get_tile_at_coords", "atlas_coords"), &TileSetAtlasSource::get_tile_at_coords);

	ClassRegistry::bind_method(D_METHOD("has_tiles_outside_texture"), &TileSetAtlasSource::has_tiles_outside_texture);
	ClassRegistry::bind_method(D_METHOD("clear_tiles_outside_texture"), &TileSetAtlasSource::clear_tiles_outside_texture);

	ClassRegistry::bind_method(D_METHOD("set_tile_animation_columns", "atlas_coords", "frame_columns"), &TileSetAtlasSource::set_tile_animation_columns);
	ClassRegistry::bind_method(D_METHOD("get_tile_animation_columns", "atlas_coords"), &TileSetAtlasSource::get_tile_animation_columns);
	ClassRegistry::bind_method(D_METHOD("set_tile_animation_separation", "atlas_coords", "separation"), &TileSetAtlasSource::set_tile_animation_separation);
	ClassRegistry::bind_method(D_METHOD("get_tile_animation_separation", "atlas_coords"), &TileSetAtlasSource::get_tile_animation_separation);
	ClassRegistry::bind_method(D_METHOD("set_tile_animation_speed", "atlas_coords", "speed"), &TileSetAtlasSource::set_tile_animation_speed);
	ClassRegistry::bind_method(D_METHOD("get_tile_animation_speed", "atlas_coords"), &TileSetAtlasSource::get_tile_animation_speed);
	ClassRegistry::bind_method(D_METHOD("set_tile_animation_mode", "atlas_coords", "mode"), &TileSetAtlasSource::set_tile_animation_mode);
	ClassRegistry::bind_method(D_METHOD("get_tile_animation_mode", "atlas_coords"), &TileSetAtlasSource::get_tile_animation_mode);
	ClassRegistry::bind_method(D_METHOD("set_tile_animation_frames_count", "atlas_coords", "frames_count"), &TileSetAtlasSource::set_tile_animation_frames_count);
	ClassRegistry::bind_method(D_METHOD("get_tile_animation_frames_count", "atlas_coords"), &TileSetAtlasSource::get_tile_animation_frames_count);
	ClassRegistry::bind_method(D_METHOD("set_tile_animation_frame_duration", "atlas_coords", "frame_index", "duration"), &TileSetAtlasSource::set_tile_animation_frame_duration);
	ClassRegistry::bind_method(D_METHOD("get_tile_animation_frame_duration", "atlas_coords", "frame_index"), &TileSetAtlasSource::get_tile_animation_frame_duration);
	ClassRegistry::bind_method(D_METHOD("get_tile_animation_total_duration", "atlas_coords"), &TileSetAtlasSource::get_tile_animation_total_duration);

	// Alternative tiles
	ClassRegistry::bind_method(D_METHOD("create_alternative_tile", "atlas_coords", "alternative_id_override"), &TileSetAtlasSource::create_alternative_tile, DEFVAL(INVALID_TILE_ALTERNATIVE));
	ClassRegistry::bind_method(D_METHOD("remove_alternative_tile", "atlas_coords", "alternative_tile"), &TileSetAtlasSource::remove_alternative_tile);
	ClassRegistry::bind_method(D_METHOD("set_alternative_tile_id", "atlas_coords", "alternative_tile", "new_id"), &TileSetAtlasSource::set_alternative_tile_id);
	ClassRegistry::bind_method(D_METHOD("get_next_alternative_tile_id", "atlas_coords"), &TileSetAtlasSource::get_next_alternative_tile_id);

	ClassRegistry::bind_method(D_METHOD("get_tile_data", "atlas_coords", "alternative_tile"), &TileSetAtlasSource::get_tile_data);

	// Helpers.
	ClassRegistry::bind_method(D_METHOD("get_atlas_grid_size"), &TileSetAtlasSource::get_atlas_grid_size);
	ClassRegistry::bind_method(D_METHOD("get_tile_texture_region", "atlas_coords", "frame"), &TileSetAtlasSource::get_tile_texture_region, DEFVAL(0));

	// Getters for texture and tile region (padded or not)
	ClassRegistry::bind_method(D_METHOD("get_runtime_texture"), &TileSetAtlasSource::get_runtime_texture);
	ClassRegistry::bind_method(D_METHOD("get_runtime_tile_texture_region", "atlas_coords", "frame"), &TileSetAtlasSource::get_runtime_tile_texture_region);

	BIND_ENUM_VALUE(TILE_ANIMATION_MODE_DEFAULT)
	BIND_ENUM_VALUE(TILE_ANIMATION_MODE_RANDOM_START_TIMES)
	BIND_ENUM_VALUE(TILE_ANIMATION_MODE_MAX)

	BIND_CONSTANT(TRANSFORM_FLIP_H)
	BIND_CONSTANT(TRANSFORM_FLIP_V)
	BIND_CONSTANT(TRANSFORM_TRANSPOSE)
}

TileSetAtlasSource::~TileSetAtlasSource() {
	// Free everything needed.
	for (KeyValue<Vector2i, TileAlternativesData> &E_alternatives : tiles) {
		for (KeyValue<int, TileData *> &E_tile_data : E_alternatives.value.alternatives) {
			heap_delete(E_tile_data.value);
		}
	}
}

TileData *TileSetAtlasSource::_get_atlas_tile_data(Vector2i in_atlas_coords, int in_alternative_tile) {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), nullptr, vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));
	in_alternative_tile = alternative_no_transform(in_alternative_tile);
	RETURN_VALUE_IF_MSG(!tiles[in_atlas_coords].alternatives.has(in_alternative_tile), nullptr, vformat("TileSetAtlasSource has no alternative with id %d for tile coords %s.", in_alternative_tile, String(in_atlas_coords)));

	return tiles[in_atlas_coords].alternatives[in_alternative_tile];
}

const TileData *TileSetAtlasSource::_get_atlas_tile_data(Vector2i in_atlas_coords, int in_alternative_tile) const {
	RETURN_VALUE_IF_MSG(!tiles.has(in_atlas_coords), nullptr, vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));
	RETURN_VALUE_IF_MSG(!tiles[in_atlas_coords].alternatives.has(in_alternative_tile), nullptr, vformat("TileSetAtlasSource has no alternative with id %d for tile coords %s.", in_alternative_tile, String(in_atlas_coords)));

	return tiles[in_atlas_coords].alternatives[in_alternative_tile];
}

void TileSetAtlasSource::_compute_next_alternative_id(const Vector2i in_atlas_coords) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", String(in_atlas_coords)));

	while (tiles[in_atlas_coords].alternatives.has(tiles[in_atlas_coords].next_alternative_id)) {
		tiles[in_atlas_coords].next_alternative_id = (tiles[in_atlas_coords].next_alternative_id % 1073741823) + 1; // 2 ** 30
	};
}

void TileSetAtlasSource::_clear_coords_mapping_cache(Vector2i in_atlas_coords) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));
	TileAlternativesData &tad = tiles[in_atlas_coords];
	for (int frame = 0; frame < (int)tad.animation_frames_durations.size(); frame++) {
		Vector2i frame_coords = in_atlas_coords + (tad.size_in_atlas + tad.animation_separation) * ((tad.animation_columns > 0) ? Vector2i(frame % tad.animation_columns, frame / tad.animation_columns) : Vector2i(frame, 0));
		for (int x = 0; x < tad.size_in_atlas.x; x++) {
			for (int y = 0; y < tad.size_in_atlas.y; y++) {
				Vector2i coords = frame_coords + Vector2i(x, y);
				if (!_coords_mapping_cache.has(coords)) {
					PRINT_WARNING(vformat("TileSetAtlasSource has no cached tile at position %s, the position cache might be corrupted.", coords));
				} else {
					if (_coords_mapping_cache[coords] != in_atlas_coords) {
						PRINT_WARNING(vformat("The position cache at position %s is pointing to a wrong tile, the position cache might be corrupted.", coords));
					}
					_coords_mapping_cache.erase(coords);
				}
			}
		}
	}
}

void TileSetAtlasSource::_create_coords_mapping_cache(Vector2i in_atlas_coords) {
	RETURN_IF_MSG(!tiles.has(in_atlas_coords), vformat("TileSetAtlasSource has no tile at %s.", Vector2i(in_atlas_coords)));

	TileAlternativesData &tad = tiles[in_atlas_coords];
	for (int frame = 0; frame < (int)tad.animation_frames_durations.size(); frame++) {
		Vector2i frame_coords = in_atlas_coords + (tad.size_in_atlas + tad.animation_separation) * ((tad.animation_columns > 0) ? Vector2i(frame % tad.animation_columns, frame / tad.animation_columns) : Vector2i(frame, 0));
		for (int x = 0; x < tad.size_in_atlas.x; x++) {
			for (int y = 0; y < tad.size_in_atlas.y; y++) {
				Vector2i coords = frame_coords + Vector2i(x, y);
				if (_coords_mapping_cache.has(coords)) {
					PRINT_WARNING(vformat("The cache already has a tile for position %s, the position cache might be corrupted.", coords));
				}
				_coords_mapping_cache[coords] = in_atlas_coords;
			}
		}
	}
}

void TileSetAtlasSource::_queue_update_padded_texture() {
	if (padded_texture_needs_update) {
		return;
	}
	padded_texture_needs_update = true;
	member_callable(this, &TileSetAtlasSource::_update_padded_texture).call_deferred();
}

// Copies a tile and repeats its outermost pixels once on every side, so filtering stays inside it.
static void _blit_with_border(const Ref<Image> &io_image, const Ref<Image> &in_source, const Rect2i &in_rect, const Point2i &in_to) {
	io_image->blit_rect(in_source, in_rect, in_to);

	// Each side is -1 before the tile, 0 alongside it and 1 after it.
	static const Vector2i SIDES[] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
	for (const Vector2i &side : SIDES) {
		const Point2i from = in_rect.position + Vector2i(side.x > 0 ? in_rect.size.x - 1 : 0, side.y > 0 ? in_rect.size.y - 1 : 0);
		const Size2i size(side.x == 0 ? in_rect.size.x : 1, side.y == 0 ? in_rect.size.y : 1);
		const Point2i to = in_to + Vector2i(side.x < 0 ? -1 : side.x * in_rect.size.x, side.y < 0 ? -1 : side.y * in_rect.size.y);
		io_image->blit_rect(in_source, Rect2i(from, size), to);
	}
}

Ref<ImageTexture> TileSetAtlasSource::_create_padded_image_texture(const Ref<Texture2D> &in_source) {
	RETURN_VALUE_IF(in_source.is_null(), Ref<ImageTexture>());

	Ref<Image> source = in_source->get_image();
	if (source.is_null()) {
		Ref<ImageTexture> empty;
		empty.instantiate();
		return empty;
	}
	if (source->is_compressed()) {
		source = source->duplicate();
		RETURN_VALUE_IF_MSG(source->decompress() != OK, Ref<ImageTexture>(), "Unable to decompress image.");
	}

	// Each tile gets one extra pixel on every side.
	const Vector2i cell = texture_region_size + Vector2i(2, 2);
	const Size2i size = get_atlas_grid_size() * cell;
	const Ref<Image> padded = Image::create_empty(size.x, size.y, false, source->get_format());

	for (const KeyValue<Vector2i, TileAlternativesData> &tile : tiles) {
		const Vector2i step = tile.value.size_in_atlas + tile.value.animation_separation;
		const int columns = tile.value.animation_columns;
		for (int frame = 0; frame < int(tile.value.animation_frames_durations.size()); frame++) {
			const Vector2i at = columns > 0 ? Vector2i(frame % columns, frame / columns) : Vector2i(frame, 0);
			_blit_with_border(padded, source, get_tile_texture_region(tile.key, frame), (tile.key + step * at) * cell + Vector2i(1, 1));
		}
	}
	return ImageTexture::create_from_image(padded);
}

// Pads every texture of a layered one and keeps its other settings.
void TileSetAtlasSource::_pad_canvas_texture(const CanvasTexture &in_layered) {
	if (in_layered.get_diffuse_texture().is_valid()) {
		padded_texture->set_diffuse_texture(_create_padded_image_texture(in_layered.get_diffuse_texture()));
	}
	if (in_layered.get_normal_texture().is_valid()) {
		padded_texture->set_normal_texture(_create_padded_image_texture(in_layered.get_normal_texture()));
	}
	if (in_layered.get_specular_texture().is_valid()) {
		padded_texture->set_specular_texture(_create_padded_image_texture(in_layered.get_specular_texture()));
	}
	padded_texture->set_specular_color(in_layered.get_specular_color());
	padded_texture->set_specular_shininess(in_layered.get_specular_shininess());
	padded_texture->set_texture_filter(in_layered.get_texture_filter());
	padded_texture->set_texture_repeat(in_layered.get_texture_repeat());
}

void TileSetAtlasSource::_update_padded_texture() {
	if (!padded_texture_needs_update) {
		return;
	}
	padded_texture_needs_update = false;

	if (padded_texture.is_valid()) {
		padded_texture->disconnect_changed(member_callable(this, &TileSetAtlasSource::_queue_update_padded_texture));
	}
	padded_texture = Ref<CanvasTexture>();
	if (texture.is_null() || !use_texture_padding) {
		return;
	}

	padded_texture.instantiate();
	const Ref<CanvasTexture> layered = texture;
	if (layered.is_valid()) {
		_pad_canvas_texture(*layered.ptr());
	} else {
		padded_texture->set_diffuse_texture(_create_padded_image_texture(texture));
	}
	padded_texture->connect_changed(member_callable(this, &TileSetAtlasSource::_queue_update_padded_texture));
	emit_changed();
}

void TileSetAtlasSource::_try_emit_changed() {
	if (!initializing) {
		emit_changed();
	}
}

/////////////////////////////// TileSetScenesCollectionSource //////////////////////////////////////

void TileSetScenesCollectionSource::_compute_next_alternative_id() {
	while (scenes.has(next_scene_id)) {
		next_scene_id = (next_scene_id % 1073741823) + 1; // 2 ** 30
	};
}

void TileSetScenesCollectionSource::_try_emit_changed() {
	if (!initializing) {
		emit_changed();
	}
}

int TileSetScenesCollectionSource::get_tiles_count() const {
	return 1;
}

Vector2i TileSetScenesCollectionSource::get_tile_id(int in_tile_index) const {
	RETURN_VALUE_IF(in_tile_index != 0, TileSetSource::INVALID_ATLAS_COORDS);
	return Vector2i();
}

bool TileSetScenesCollectionSource::has_tile(Vector2i in_atlas_coords) const {
	return in_atlas_coords == Vector2i();
}

int TileSetScenesCollectionSource::get_alternative_tiles_count(const Vector2i in_atlas_coords) const {
	return scenes_ids.size();
}

int TileSetScenesCollectionSource::get_alternative_tile_id(const Vector2i in_atlas_coords, int in_index) const {
	RETURN_VALUE_IF(in_atlas_coords != Vector2i(), TileSetSource::INVALID_TILE_ALTERNATIVE);
	RETURN_VALUE_IF_BAD_INDEX(in_index, scenes_ids.size(), TileSetSource::INVALID_TILE_ALTERNATIVE);

	return scenes_ids[in_index];
}

bool TileSetScenesCollectionSource::has_alternative_tile(const Vector2i in_atlas_coords, int in_alternative_tile) const {
	RETURN_VALUE_IF(in_atlas_coords != Vector2i(), false);
	return scenes.has(TileSetAtlasSource::alternative_no_transform(in_alternative_tile));
}

int TileSetScenesCollectionSource::create_scene_tile(Ref<Prefab> in_prefab, int in_id_override) {
	RETURN_VALUE_IF_MSG(in_id_override >= 0 && scenes.has(in_id_override), INVALID_TILE_ALTERNATIVE, vformat("Cannot create scene tile. Another scene tile exists with id %d.", in_id_override));

	int new_scene_id = in_id_override >= 0 ? in_id_override : next_scene_id;

	scenes[new_scene_id] = SceneData();
	scenes_ids.ordered_insert(new_scene_id);
	set_scene_tile_scene(new_scene_id, in_prefab);
	_compute_next_alternative_id();

	_try_emit_changed();

	return new_scene_id;
}

void TileSetScenesCollectionSource::set_scene_tile_id(int in_id_arg, int in_new_id) {
	RETURN_IF(in_new_id < 0);
	RETURN_IF(!has_scene_tile_id(in_id_arg));
	RETURN_IF(has_scene_tile_id(in_new_id));

	scenes[in_new_id] = SceneData();
	scenes[in_new_id] = scenes[in_id_arg];
	scenes_ids.ordered_insert(in_new_id);

	_compute_next_alternative_id();

	scenes.erase(in_id_arg);
	scenes_ids.erase(in_id_arg);

	_try_emit_changed();
}

void TileSetScenesCollectionSource::set_scene_tile_scene(int in_id_arg, Ref<Prefab> in_prefab) {
	RETURN_IF(!scenes.has(in_id_arg));
	if (in_prefab.is_valid()) {
		// Check if it extends CanvasItem.
		Ref<SceneState> scene_state = in_prefab->get_state();
		String type;
		while (scene_state.is_valid() && type.is_empty()) {
			// Make sure we have a root node. Supposed to be at 0 index because find_node_by_path() does not seem to work.
			RETURN_IF(scene_state->get_entity_count() < 1);

			type = scene_state->get_entity_type(0);
			scene_state = scene_state->get_base_scene_state();
		}
		RETURN_IF_EDITOR_MSG(type.is_empty(), vformat("Invalid Prefab for TileSetScenesCollectionSource: %s. Could not get the type of the root node.", in_prefab->get_path()));
		bool extends_correct_class = ClassRegistry::is_parent_class(type, "CanvasItem");
		RETURN_IF_EDITOR_MSG(!extends_correct_class, vformat("Invalid Prefab for TileSetScenesCollectionSource: %s. Root node should extend CanvasItem. Found %s instead.", in_prefab->get_path(), type));

		scenes[in_id_arg].scene = in_prefab;
	} else {
		scenes[in_id_arg].scene = Ref<Prefab>();
	}
	_try_emit_changed();
}

Ref<Prefab> TileSetScenesCollectionSource::get_scene_tile_scene(int in_id_arg) const {
	int scene_tile = TileSetAtlasSource::alternative_no_transform(in_id_arg);
	RETURN_VALUE_IF(!scenes.has(scene_tile), Ref<Prefab>());
	return scenes[scene_tile].scene;
}

void TileSetScenesCollectionSource::set_scene_tile_display_placeholder(int in_id_arg, bool in_display_placeholder) {
	RETURN_IF(!scenes.has(in_id_arg));

	scenes[in_id_arg].display_placeholder = in_display_placeholder;

	_try_emit_changed();
}

bool TileSetScenesCollectionSource::get_scene_tile_display_placeholder(int in_id_arg) const {
	in_id_arg = TileSetAtlasSource::alternative_no_transform(in_id_arg);
	RETURN_VALUE_IF(!scenes.has(in_id_arg), false);
	return scenes[in_id_arg].display_placeholder;
}

void TileSetScenesCollectionSource::remove_scene_tile(int in_id_arg) {
	RETURN_IF(!scenes.has(in_id_arg));

	scenes.erase(in_id_arg);
	scenes_ids.erase(in_id_arg);
	_try_emit_changed();
}

int TileSetScenesCollectionSource::get_next_scene_tile_id() const {
	return next_scene_id;
}

bool TileSetScenesCollectionSource::_set(const StringName &in_name_arg, const Variant &in_value) {
	Vector<String> components = String(in_name_arg).split("/", true, 2);

	if (components.size() >= 2 && components[0] == "scenes" && components[1].is_valid_int()) {
		int scene_id = components[1].to_int();
		if (components.size() >= 3 && components[2] == "scene") {
			if (has_scene_tile_id(scene_id)) {
				set_scene_tile_scene(scene_id, in_value);
			} else {
				create_scene_tile(in_value, scene_id);
			}
			return true;
		} else if (components.size() >= 3 && components[2] == "display_placeholder") {
			if (!has_scene_tile_id(scene_id)) {
				create_scene_tile(Ref<Prefab>(), scene_id);
			}
			set_scene_tile_display_placeholder(scene_id, in_value);

			return true;
		}
	}

	return false;
}

bool TileSetScenesCollectionSource::_get(const StringName &in_name_arg, Variant &out_ret) const {
	Vector<String> components = String(in_name_arg).split("/", true, 2);

	if (components.size() >= 2 && components[0] == "scenes" && components[1].is_valid_int() && scenes.has(components[1].to_int())) {
		if (components.size() >= 3 && components[2] == "scene") {
			out_ret = scenes[components[1].to_int()].scene;
			return true;
		} else if (components.size() >= 3 && components[2] == "display_placeholder") {
			out_ret = scenes[components[1].to_int()].display_placeholder;
			return true;
		}
	}

	return false;
}

void TileSetScenesCollectionSource::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (int i = 0; i < scenes_ids.size(); i++) {
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, vformat("%s/%d/%s", PNAME("scenes"), scenes_ids[i], PNAME("scene")), PROPERTY_HINT_RESOURCE_TYPE, TileSetScenesCollectionSource::get_static_class_name()));

		PropertyInfo property_info = PropertyInfo(Variant::BOOL, vformat("%s/%d/%s", PNAME("scenes"), scenes_ids[i], PNAME("display_placeholder")));
		if (scenes[scenes_ids[i]].display_placeholder == false) {
			property_info.usage ^= PROPERTY_USAGE_STORAGE;
		}
		in_list_arg->push_back(property_info);
	}
}

void TileSetScenesCollectionSource::_notification(int in_notification) {
	if (in_notification == NOTIFICATION_POSTINITIALIZE) {
		initializing = false;
	}
}

void TileSetScenesCollectionSource::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_scene_tiles_count"), &TileSetScenesCollectionSource::get_scene_tiles_count);
	ClassRegistry::bind_method(D_METHOD("get_scene_tile_id", "index"), &TileSetScenesCollectionSource::get_scene_tile_id);
	ClassRegistry::bind_method(D_METHOD("has_scene_tile_id", "id"), &TileSetScenesCollectionSource::has_scene_tile_id);
	ClassRegistry::bind_method(D_METHOD("create_scene_tile", "prefab", "id_override"), &TileSetScenesCollectionSource::create_scene_tile, DEFVAL(INVALID_TILE_ALTERNATIVE));
	ClassRegistry::bind_method(D_METHOD("set_scene_tile_id", "id", "new_id"), &TileSetScenesCollectionSource::set_scene_tile_id);
	ClassRegistry::bind_method(D_METHOD("set_scene_tile_scene", "id", "prefab"), &TileSetScenesCollectionSource::set_scene_tile_scene);
	ClassRegistry::bind_method(D_METHOD("get_scene_tile_scene", "id"), &TileSetScenesCollectionSource::get_scene_tile_scene);
	ClassRegistry::bind_method(D_METHOD("set_scene_tile_display_placeholder", "id", "display_placeholder"), &TileSetScenesCollectionSource::set_scene_tile_display_placeholder);
	ClassRegistry::bind_method(D_METHOD("get_scene_tile_display_placeholder", "id"), &TileSetScenesCollectionSource::get_scene_tile_display_placeholder);
	ClassRegistry::bind_method(D_METHOD("remove_scene_tile", "id"), &TileSetScenesCollectionSource::remove_scene_tile);
	ClassRegistry::bind_method(D_METHOD("get_next_scene_tile_id"), &TileSetScenesCollectionSource::get_next_scene_tile_id);
}

/////////////////////////////// TileData //////////////////////////////////////

void TileData::set_tile_set(const TileSet *in_tile_set) {
	tile_set = in_tile_set;
	notify_tile_data_properties_should_change();
}

// A value for a layer whose type changed: converted when it can be, else the new type's default.
static Variant _converted_to(const Variant &in_value, Variant::Type in_type) {
	Variant converted;
	Callable::CallError error;
	const Variant *args[] = { &in_value };
	Variant::construct(in_type, converted, args, Variant::can_convert(in_value.get_type(), in_type) ? 1 : 0, error);
	return converted;
}

// Fits the layers, terrains and custom data to the tile set.
void TileData::notify_tile_data_properties_should_change() {
	if (!tile_set) {
		return;
	}

	occluders.resize(tile_set->get_occlusion_layers_count());
#ifndef PHYSICS_PLANAR_DISABLED
	physics.resize(tile_set->get_physics_layers_count());
#endif // PHYSICS_PLANAR_DISABLED
#ifndef NAVIGATION_PLANAR_DISABLED
	navigation.resize(tile_set->get_navigation_layers_count());
#endif // NAVIGATION_PLANAR_DISABLED

	for (int &bit : terrain_peering_bits) {
		if (terrain_set < 0 || bit >= tile_set->get_terrains_count(terrain_set)) {
			bit = -1;
		}
	}

	custom_data.resize(tile_set->get_custom_data_layers_count());
	for (int i = 0; i < custom_data.size(); i++) {
		const Variant::Type type = tile_set->get_custom_data_layer_type(i);
		if (custom_data[i].get_type() != type) {
			custom_data.write[i] = _converted_to(custom_data[i], type);
		}
	}

	notify_property_list_changed();
	emit_signal(CoreStringName(changed));
}

void TileData::add_occlusion_layer(int in_to_pos) {
	if (in_to_pos < 0) {
		in_to_pos = occluders.size();
	}
	RETURN_IF_BAD_INDEX(in_to_pos, occluders.size() + 1);
	occluders.insert(in_to_pos, OcclusionLayerTileData());
}

void TileData::move_occlusion_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, occluders.size());
	RETURN_IF_BAD_INDEX(in_to_pos, occluders.size() + 1);
	occluders.insert(in_to_pos, occluders[in_from_index]);
	occluders.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
}

void TileData::remove_occlusion_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, occluders.size());
	occluders.remove_at(in_index);
}

#ifndef PHYSICS_PLANAR_DISABLED
void TileData::add_physics_layer(int in_to_pos) {
	if (in_to_pos < 0) {
		in_to_pos = physics.size();
	}
	RETURN_IF_BAD_INDEX(in_to_pos, physics.size() + 1);
	physics.insert(in_to_pos, PhysicsLayerTileData());
}

void TileData::move_physics_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, physics.size());
	RETURN_IF_BAD_INDEX(in_to_pos, physics.size() + 1);
	physics.insert(in_to_pos, physics[in_from_index]);
	physics.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
}

void TileData::remove_physics_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, physics.size());
	physics.remove_at(in_index);
}
#endif // PHYSICS_PLANAR_DISABLED

void TileData::add_terrain_set(int in_to_pos) {
	if (in_to_pos >= 0 && in_to_pos <= terrain_set) {
		terrain_set += 1;
	}
}

void TileData::move_terrain_set(int in_from_index, int in_to_pos) {
	if (in_from_index == terrain_set) {
		terrain_set = (in_from_index < in_to_pos) ? in_to_pos - 1 : in_to_pos;
	} else {
		if (in_from_index < terrain_set) {
			terrain_set -= 1;
		}
		if (in_to_pos <= terrain_set) {
			terrain_set += 1;
		}
	}
}

void TileData::remove_terrain_set(int in_index) {
	if (in_index == terrain_set) {
		terrain_set = -1;
		for (int i = 0; i < 16; i++) {
			terrain_peering_bits[i] = -1;
		}
	} else if (terrain_set > in_index) {
		terrain_set -= 1;
	}
}

void TileData::add_terrain(int in_terrain_set, int in_to_pos) {
	if (terrain_set == in_terrain_set) {
		for (int i = 0; i < 16; i++) {
			if (in_to_pos >= 0 && in_to_pos <= terrain_peering_bits[i]) {
				terrain_peering_bits[i] += 1;
			}
		}
	}
}

void TileData::move_terrain(int in_terrain_set, int in_from_index, int in_to_pos) {
	if (terrain_set == in_terrain_set) {
		for (int i = 0; i < 16; i++) {
			if (in_from_index == terrain_peering_bits[i]) {
				terrain_peering_bits[i] = (in_from_index < in_to_pos) ? in_to_pos - 1 : in_to_pos;
			} else {
				if (in_from_index < terrain_peering_bits[i]) {
					terrain_peering_bits[i] -= 1;
				}
				if (in_to_pos <= terrain_peering_bits[i]) {
					terrain_peering_bits[i] += 1;
				}
			}
		}
	}
}

void TileData::remove_terrain(int in_terrain_set, int in_index) {
	if (terrain_set == in_terrain_set) {
		if (terrain == in_index) {
			terrain = -1;
		} else if (terrain > in_index) {
			terrain -= 1;
		}

		for (int i = 0; i < 16; i++) {
			if (terrain_peering_bits[i] == in_index) {
				terrain_peering_bits[i] = -1;
			} else if (terrain_peering_bits[i] > in_index) {
				terrain_peering_bits[i] -= 1;
			}
		}
	}
}

#ifndef NAVIGATION_PLANAR_DISABLED
void TileData::add_navigation_layer(int in_to_pos) {
	if (in_to_pos < 0) {
		in_to_pos = navigation.size();
	}
	RETURN_IF_BAD_INDEX(in_to_pos, navigation.size() + 1);
	navigation.insert(in_to_pos, NavigationLayerTileData());
}

void TileData::move_navigation_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, navigation.size());
	RETURN_IF_BAD_INDEX(in_to_pos, navigation.size() + 1);
	navigation.insert(in_to_pos, navigation[in_from_index]);
	navigation.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
}

void TileData::remove_navigation_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, navigation.size());
	navigation.remove_at(in_index);
}
#endif // NAVIGATION_PLANAR_DISABLED

void TileData::add_custom_data_layer(int in_to_pos) {
	if (in_to_pos < 0) {
		in_to_pos = custom_data.size();
	}
	RETURN_IF_BAD_INDEX(in_to_pos, custom_data.size() + 1);
	custom_data.insert(in_to_pos, Variant());
}

void TileData::move_custom_data_layer(int in_from_index, int in_to_pos) {
	RETURN_IF_BAD_INDEX(in_from_index, custom_data.size());
	RETURN_IF_BAD_INDEX(in_to_pos, custom_data.size() + 1);
	custom_data.insert(in_to_pos, custom_data[in_from_index]);
	custom_data.remove_at(in_to_pos < in_from_index ? in_from_index + 1 : in_from_index);
}

void TileData::remove_custom_data_layer(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, custom_data.size());
	custom_data.remove_at(in_index);
}

void TileData::set_allow_transform(bool in_allow_transform) {
	allow_transform = in_allow_transform;
}

bool TileData::is_allowing_transform() const {
	return allow_transform;
}

TileData *TileData::duplicate() {
	TileData *output = heap_new(TileData);
	output->tile_set = tile_set;

	output->allow_transform = allow_transform;

	// Rendering
	output->flip_h = flip_h;
	output->flip_v = flip_v;
	output->transpose = transpose;
	output->texture_origin = texture_origin;
	output->material = material;
	output->modulate = modulate;
	output->z_index = z_index;
	output->y_sort_origin = y_sort_origin;
	output->occluders = occluders;
#ifndef PHYSICS_PLANAR_DISABLED
	// Physics
	output->physics = physics;
#endif // PHYSICS_PLANAR_DISABLED
	// Terrain
	output->terrain_set = -1;
	memcpy(output->terrain_peering_bits, terrain_peering_bits, 16 * sizeof(int));
#ifndef NAVIGATION_PLANAR_DISABLED
	// Navigation
	output->navigation = navigation;
#endif // NAVIGATION_PLANAR_DISABLED
	// Misc
	output->probability = probability;
	// Custom data
	output->custom_data = custom_data;

	return output;
}

// Rendering
void TileData::set_flip_h(bool in_flip_h) {
	RETURN_IF_MSG(!allow_transform && in_flip_h, "Transform is only allowed for alternative tiles (with its alternative_id != 0)");
	flip_h = in_flip_h;
	emit_signal(CoreStringName(changed));
}
bool TileData::get_flip_h() const {
	return flip_h;
}

void TileData::set_flip_v(bool in_flip_v) {
	RETURN_IF_MSG(!allow_transform && in_flip_v, "Transform is only allowed for alternative tiles (with its alternative_id != 0)");
	flip_v = in_flip_v;
	emit_signal(CoreStringName(changed));
}

bool TileData::get_flip_v() const {
	return flip_v;
}

void TileData::set_transpose(bool in_transpose) {
	RETURN_IF_MSG(!allow_transform && in_transpose, "Transform is only allowed for alternative tiles (with its alternative_id != 0)");
	transpose = in_transpose;
	emit_signal(CoreStringName(changed));
}
bool TileData::get_transpose() const {
	return transpose;
}

void TileData::set_texture_origin(Vector2i in_texture_origin) {
	texture_origin = in_texture_origin;
	emit_signal(CoreStringName(changed));
}

Vector2i TileData::get_texture_origin() const {
	return texture_origin;
}

void TileData::set_material(Ref<Material> in_material) {
	material = in_material;
	emit_signal(CoreStringName(changed));
}
Ref<Material> TileData::get_material() const {
	return material;
}

void TileData::set_modulate(Color in_modulate) {
	modulate = in_modulate;
	emit_signal(CoreStringName(changed));
}
Color TileData::get_modulate() const {
	return modulate;
}

void TileData::set_z_index(int in_z_index) {
	z_index = in_z_index;
	emit_signal(CoreStringName(changed));
}
int TileData::get_z_index() const {
	return z_index;
}

void TileData::set_y_sort_origin(int in_y_sort_origin) {
	y_sort_origin = in_y_sort_origin;
	emit_signal(CoreStringName(changed));
}
int TileData::get_y_sort_origin() const {
	return y_sort_origin;
}

void TileData::set_occluder_polygons_count(int in_layer_id, int in_polygons_count) {
	RETURN_IF_BAD_INDEX(in_layer_id, occluders.size());
	RETURN_IF(in_polygons_count < 0);
	if (in_polygons_count == occluders.write[in_layer_id].polygons.size()) {
		return;
	}
	occluders.write[in_layer_id].polygons.resize(in_polygons_count);
	notify_property_list_changed();
	emit_signal(CoreStringName(changed));
}

int TileData::get_occluder_polygons_count(int in_layer_id) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, occluders.size(), 0);
	return occluders[in_layer_id].polygons.size();
}

void TileData::add_occluder_polygon(int in_layer_id) {
	RETURN_IF_BAD_INDEX(in_layer_id, occluders.size());
	occluders.write[in_layer_id].polygons.push_back(OcclusionLayerTileData::PolygonOccluderTileData());
	emit_signal(CoreStringName(changed));
}

void TileData::remove_occluder_polygon(int in_layer_id, int in_polygon_index) {
	RETURN_IF_BAD_INDEX(in_layer_id, occluders.size());
	RETURN_IF_BAD_INDEX(in_polygon_index, occluders[in_layer_id].polygons.size());
	occluders.write[in_layer_id].polygons.remove_at(in_polygon_index);
	emit_signal(CoreStringName(changed));
}

void TileData::set_occluder_polygon(int in_layer_id, int in_polygon_index, const Ref<OccluderPolygon2D> &in_occluder_polygon) {
	RETURN_IF_BAD_INDEX(in_layer_id, occluders.size());
	RETURN_IF_BAD_INDEX(in_polygon_index, occluders[in_layer_id].polygons.size());

	OcclusionLayerTileData::PolygonOccluderTileData &polygon_occluder_tile_data = occluders.write[in_layer_id].polygons.write[in_polygon_index];
	polygon_occluder_tile_data.occluder_polygon = in_occluder_polygon;
	polygon_occluder_tile_data.transformed_polygon_occluders.clear();
	emit_signal(CoreStringName(changed));
}

Ref<OccluderPolygon2D> TileData::get_occluder_polygon(int in_layer_id, int in_polygon_index, bool in_flip_h, bool in_flip_v, bool in_transpose) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, occluders.size(), Ref<OccluderPolygon2D>());
	RETURN_VALUE_IF_BAD_INDEX(in_polygon_index, occluders[in_layer_id].polygons.size(), Ref<OccluderPolygon2D>());

	const OcclusionLayerTileData &layer_tile_data = occluders[in_layer_id];
	const Ref<OccluderPolygon2D> &occluder_polygon = layer_tile_data.polygons[in_polygon_index].occluder_polygon;

	const int key = _transform_key(in_flip_h, in_flip_v, in_transpose);
	if (key == 0) {
		return occluder_polygon;
	}

	if (occluder_polygon.is_null()) {
		return Ref<OccluderPolygon2D>();
	}

	HashMap<int, Ref<OccluderPolygon2D>>::Iterator I = layer_tile_data.polygons[in_polygon_index].transformed_polygon_occluders.find(key);
	if (!I) {
		Ref<OccluderPolygon2D> transformed_polygon;
		transformed_polygon.instantiate();
		transformed_polygon->set_polygon(get_transformed_vertices(occluder_polygon->get_polygon(), in_flip_h, in_flip_v, in_transpose));
		layer_tile_data.polygons[in_polygon_index].transformed_polygon_occluders[key] = transformed_polygon;
		return transformed_polygon;
	} else {
		return I->value;
	}
}

#ifndef PHYSICS_PLANAR_DISABLED
// Physics
void TileData::set_constant_linear_velocity(int in_layer_id, const Vector2 &in_velocity) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	physics.write[in_layer_id].linear_velocity = in_velocity;
	emit_signal(CoreStringName(changed));
}

Vector2 TileData::get_constant_linear_velocity(int in_layer_id) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), Vector2());
	return physics[in_layer_id].linear_velocity;
}

void TileData::set_constant_angular_velocity(int in_layer_id, real_t in_velocity) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	physics.write[in_layer_id].angular_velocity = in_velocity;
	emit_signal(CoreStringName(changed));
}

real_t TileData::get_constant_angular_velocity(int in_layer_id) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), 0.0);
	return physics[in_layer_id].angular_velocity;
}

void TileData::set_collision_polygons_count(int in_layer_id, int in_polygons_count) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	RETURN_IF(in_polygons_count < 0);
	if (in_polygons_count == physics.write[in_layer_id].polygons.size()) {
		return;
	}
	physics.write[in_layer_id].polygons.resize(in_polygons_count);
	notify_property_list_changed();
	emit_signal(CoreStringName(changed));
}

int TileData::get_collision_polygons_count(int in_layer_id) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), 0);
	return physics[in_layer_id].polygons.size();
}

void TileData::add_collision_polygon(int in_layer_id) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	physics.write[in_layer_id].polygons.push_back(PhysicsLayerTileData::PolygonShapeTileData());
	emit_signal(CoreStringName(changed));
}

void TileData::remove_collision_polygon(int in_layer_id, int in_polygon_index) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	RETURN_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size());
	physics.write[in_layer_id].polygons.remove_at(in_polygon_index);
	emit_signal(CoreStringName(changed));
}

void TileData::set_collision_polygon_points(int in_layer_id, int in_polygon_index, Vector<Vector2> in_polygon) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	RETURN_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size());
	RETURN_IF_MSG(in_polygon.size() != 0 && in_polygon.size() < 3, "Invalid polygon. Needs either 0 or at least 3 points.");

	TileData::PhysicsLayerTileData::PolygonShapeTileData &polygon_shape_tile_data = physics.write[in_layer_id].polygons.write[in_polygon_index];

	if (in_polygon.is_empty()) {
		polygon_shape_tile_data.shapes.clear();
	} else {
		// Decompose into convex shapes.
		Vector<Vector<Vector2>> decomp = Geometry2D::decompose_polygon_in_convex(in_polygon);
		RETURN_IF_MSG(decomp.is_empty(), "Could not decompose the polygon into convex shapes.");

		polygon_shape_tile_data.shapes.resize(decomp.size());
		for (int i = 0; i < decomp.size(); i++) {
			Ref<ConvexPolygonShape2D> shape;
			shape.instantiate();
			shape->set_points(decomp[i]);
			polygon_shape_tile_data.shapes[i] = shape;
		}
	}
	polygon_shape_tile_data.transformed_shapes.clear();
	polygon_shape_tile_data.polygon = in_polygon;
	emit_signal(CoreStringName(changed));
}

Vector<Vector2> TileData::get_collision_polygon_points(int in_layer_id, int in_polygon_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), Vector<Vector2>());
	RETURN_VALUE_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size(), Vector<Vector2>());
	return Vector<Vector2>(physics[in_layer_id].polygons[in_polygon_index].polygon);
}

void TileData::set_collision_polygon_one_way(int in_layer_id, int in_polygon_index, bool in_one_way) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	RETURN_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size());
	physics.write[in_layer_id].polygons.write[in_polygon_index].one_way = in_one_way;
	emit_signal(CoreStringName(changed));
}

bool TileData::is_collision_polygon_one_way(int in_layer_id, int in_polygon_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), false);
	RETURN_VALUE_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size(), false);
	return physics[in_layer_id].polygons[in_polygon_index].one_way;
}

void TileData::set_collision_polygon_one_way_margin(int in_layer_id, int in_polygon_index, float in_one_way_margin) {
	RETURN_IF_BAD_INDEX(in_layer_id, physics.size());
	RETURN_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size());
	physics.write[in_layer_id].polygons.write[in_polygon_index].one_way_margin = in_one_way_margin;
	emit_signal(CoreStringName(changed));
}

float TileData::get_collision_polygon_one_way_margin(int in_layer_id, int in_polygon_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), 0.0);
	RETURN_VALUE_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size(), 0.0);
	return physics[in_layer_id].polygons[in_polygon_index].one_way_margin;
}

int TileData::get_collision_polygon_shapes_count(int in_layer_id, int in_polygon_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), 0);
	RETURN_VALUE_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size(), 0);
	return physics[in_layer_id].polygons[in_polygon_index].shapes.size();
}

Ref<ConvexPolygonShape2D> TileData::get_collision_polygon_shape(int in_layer_id, int in_polygon_index, int shape_index, bool in_flip_h, bool in_flip_v, bool in_transpose) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, physics.size(), Ref<ConvexPolygonShape2D>());
	RETURN_VALUE_IF_BAD_INDEX(in_polygon_index, physics[in_layer_id].polygons.size(), Ref<ConvexPolygonShape2D>());
	const PhysicsLayerTileData::PolygonShapeTileData &polygon = physics[in_layer_id].polygons[in_polygon_index];
	RETURN_VALUE_IF_BAD_INDEX(shape_index, int(polygon.shapes.size()), Ref<ConvexPolygonShape2D>());

	const int key = _transform_key(in_flip_h, in_flip_v, in_transpose);
	if (key == 0 || polygon.shapes[shape_index].is_null()) {
		return polygon.shapes[shape_index];
	}
	// The first request for a form turns every shape of the polygon.
	if (!polygon.transformed_shapes.has(key)) {
		LocalVector<Ref<ConvexPolygonShape2D>> &turned = polygon.transformed_shapes[key];
		turned.resize(polygon.shapes.size());
		for (uint32_t i = 0; i < turned.size(); i++) {
			turned[i].instantiate();
			turned[i]->set_points(get_transformed_vertices(polygon.shapes[i]->get_points(), in_flip_h, in_flip_v, in_transpose));
		}
	}
	return polygon.transformed_shapes[key][shape_index];
}
#endif // PHYSICS_PLANAR_DISABLED

// Terrain
void TileData::set_terrain_set(int in_terrain_set) {
	RETURN_IF(in_terrain_set < -1);
	if (in_terrain_set == terrain_set) {
		return;
	}
	if (tile_set) {
		RETURN_IF(in_terrain_set >= tile_set->get_terrain_sets_count());
		terrain = -1;
		for (int i = 0; i < 16; i++) {
			terrain_peering_bits[i] = -1;
		}
	}
	terrain_set = in_terrain_set;
	notify_property_list_changed();
	emit_signal(CoreStringName(changed));
}

int TileData::get_terrain_set() const {
	return terrain_set;
}

void TileData::set_terrain(int in_terrain) {
	RETURN_IF(in_terrain < -1);
	RETURN_IF(terrain_set < 0 && in_terrain != -1);
	if (tile_set && terrain_set >= 0) {
		RETURN_IF(in_terrain >= tile_set->get_terrains_count(terrain_set));
	}
	terrain = in_terrain;
	emit_signal(CoreStringName(changed));
}

int TileData::get_terrain() const {
	return terrain;
}

void TileData::set_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit, int in_terrain_index) {
	RETURN_IF_BAD_INDEX(in_peering_bit, TileSet::CellNeighbor::CELL_NEIGHBOR_MAX);
	RETURN_IF(in_terrain_index < -1);
	RETURN_IF(terrain_set < 0 && in_terrain_index != -1);
	if (tile_set && terrain_set >= 0) {
		RETURN_IF(in_terrain_index >= tile_set->get_terrains_count(terrain_set));
		RETURN_IF(!is_valid_terrain_peering_bit(in_peering_bit));
	}
	terrain_peering_bits[in_peering_bit] = in_terrain_index;
	emit_signal(CoreStringName(changed));
}

int TileData::get_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit) const {
	RETURN_VALUE_IF(!is_valid_terrain_peering_bit(in_peering_bit), -1);
	return terrain_peering_bits[in_peering_bit];
}

bool TileData::is_valid_terrain_peering_bit(TileSet::CellNeighbor in_peering_bit) const {
	RETURN_VALUE_IF_NULL(tile_set, false);

	return tile_set->is_valid_terrain_peering_bit(terrain_set, in_peering_bit);
}

TileSet::TerrainsPattern TileData::get_terrains_pattern() const {
	RETURN_VALUE_IF_NULL(tile_set, TileSet::TerrainsPattern());

	TileSet::TerrainsPattern output(tile_set, terrain_set);
	output.set_terrain(terrain);
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		if (tile_set->is_valid_terrain_peering_bit(terrain_set, TileSet::CellNeighbor(i))) {
			output.set_terrain_peering_bit(TileSet::CellNeighbor(i), get_terrain_peering_bit(TileSet::CellNeighbor(i)));
		}
	}
	return output;
}

#ifndef NAVIGATION_PLANAR_DISABLED
// Navigation
void TileData::set_navigation_polygon(int in_layer_id, Ref<NavigationPolygon> in_navigation_polygon) {
	RETURN_IF_BAD_INDEX(in_layer_id, navigation.size());
	navigation.write[in_layer_id].navigation_polygon = in_navigation_polygon;
	navigation.write[in_layer_id].transformed_navigation_polygon.clear();
	emit_signal(CoreStringName(changed));
}

// Mirroring reverses the winding. Outlines keep theirs. Polygons are reversed one by one,
// so the vertices stay in order and the indices still match. Without polygons the
// vertices keep the winding themselves.
static Ref<NavigationPolygon> _transform_navigation_polygon(const NavigationPolygon &in_source, bool in_flip_h, bool in_flip_v, bool in_transpose) {
	Vector<Vector<int>> polygons = in_source.get_polygons();
	if ((in_flip_h != in_flip_v) != in_transpose) {
		for (Vector<int> &polygon : polygons) {
			polygon.reverse();
		}
	}
	const PackedVector2Array vertices = TileData::get_transformed_vertices(in_source.get_vertices(), in_flip_h, in_flip_v, in_transpose, polygons.is_empty());

	Vector<Vector<Vector2>> outlines = in_source.get_outlines();
	for (Vector<Vector2> &outline : outlines) {
		outline = TileData::get_transformed_vertices(outline, in_flip_h, in_flip_v, in_transpose, true);
	}

	Ref<NavigationPolygon> turned;
	turned.instantiate();
	turned->set_data(vertices, polygons, outlines);
	return turned;
}

Ref<NavigationPolygon> TileData::get_navigation_polygon(int in_layer_id, bool in_flip_h, bool in_flip_v, bool in_transpose) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, navigation.size(), Ref<NavigationPolygon>());
	const NavigationLayerTileData &layer = navigation[in_layer_id];

	const int key = _transform_key(in_flip_h, in_flip_v, in_transpose);
	if (key == 0 || layer.navigation_polygon.is_null()) {
		return layer.navigation_polygon;
	}
	if (!layer.transformed_navigation_polygon.has(key)) {
		layer.transformed_navigation_polygon[key] = _transform_navigation_polygon(*layer.navigation_polygon.ptr(), in_flip_h, in_flip_v, in_transpose);
	}
	return layer.transformed_navigation_polygon[key];
}
#endif // NAVIGATION_PLANAR_DISABLED

// Misc
void TileData::set_probability(float in_probability) {
	RETURN_IF(in_probability < 0.0);
	probability = in_probability;
	emit_signal(CoreStringName(changed));
}
float TileData::get_probability() const {
	return probability;
}

// Custom data
void TileData::set_custom_data(String in_layer_name, Variant in_value) {
	RETURN_IF_NULL(tile_set);
	int in_layer_id = tile_set->get_custom_data_layer_by_name(in_layer_name);
	RETURN_IF_MSG(in_layer_id < 0, vformat("TileSet has no layer with name: %s", in_layer_name));
	set_custom_data_by_layer_id(in_layer_id, in_value);
}

Variant TileData::get_custom_data(String in_layer_name) const {
	RETURN_VALUE_IF_NULL(tile_set, Variant());
	int in_layer_id = tile_set->get_custom_data_layer_by_name(in_layer_name);
	RETURN_VALUE_IF_MSG(in_layer_id < 0, Variant(), vformat("TileSet has no layer with name: %s", in_layer_name));
	return get_custom_data_by_layer_id(in_layer_id);
}

bool TileData::has_custom_data(const String &in_layer_name) const {
	RETURN_VALUE_IF_NULL(tile_set, false);
	return tile_set->has_custom_data_layer_by_name(in_layer_name);
}

void TileData::set_custom_data_by_layer_id(int in_layer_id, Variant in_value) {
	RETURN_IF_BAD_INDEX(in_layer_id, custom_data.size());
	custom_data.write[in_layer_id] = in_value;
	emit_signal(CoreStringName(changed));
}

Variant TileData::get_custom_data_by_layer_id(int in_layer_id) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer_id, custom_data.size(), Variant());
	return custom_data[in_layer_id];
}

PackedVector2Array TileData::get_transformed_vertices(const PackedVector2Array &in_vertices, bool in_flip_h, bool in_flip_v, bool in_transpose, bool in_preserve_winding_order) {
	const Vector2 *r = in_vertices.ptr();
	int size = in_vertices.size();

	PackedVector2Array new_points;
	new_points.resize_uninitialized(size);
	Vector2 *w = new_points.ptrw();

	bool reverse_vertex_order = in_preserve_winding_order && ((in_flip_h != in_flip_v) != in_transpose);
	for (int i = 0; i < size; i++) {
		Vector2 v;
		if (in_transpose) {
			v = Vector2(r[i].y, r[i].x);
		} else {
			v = r[i];
		}

		if (in_flip_h) {
			v.x *= -1;
		}
		if (in_flip_v) {
			v.y *= -1;
		}
		w[reverse_vertex_order ? (size - 1 - i) : i] = v;
	}
	return new_points;
}

#ifndef PHYSICS_PLANAR_DISABLED
// One value of a physics layer, such as "physics_layer_0/linear_velocity".
struct PhysicsLayerValue {
	const char *name;
	Variant::Type type;
	uint32_t usage;
	// Null when the value is always saved.
	bool (*is_default)(const TileData &, int);
	Variant (*read)(const TileData &, int);
	bool (*try_write)(TileData &, int, const Variant &);
};

static const PhysicsLayerValue PHYSICS_LAYER_VALUES[] = {
	{ PNAME("linear_velocity"), Variant::VECTOR2, PROPERTY_USAGE_DEFAULT,
			[](const TileData &in_data, int in_layer) { return in_data.get_constant_linear_velocity(in_layer) == Vector2(); },
			[](const TileData &in_data, int in_layer) -> Variant { return in_data.get_constant_linear_velocity(in_layer); },
			[](TileData &io_data, int in_layer, const Variant &in_value) {
				io_data.set_constant_linear_velocity(in_layer, in_value);
				return true;
			} },
	{ PNAME("angular_velocity"), Variant::FLOAT, PROPERTY_USAGE_DEFAULT,
			[](const TileData &in_data, int in_layer) { return in_data.get_constant_angular_velocity(in_layer) == 0.0; },
			[](const TileData &in_data, int in_layer) -> Variant { return in_data.get_constant_angular_velocity(in_layer); },
			[](TileData &io_data, int in_layer, const Variant &in_value) {
				io_data.set_constant_angular_velocity(in_layer, in_value);
				return true;
			} },
	{ PNAME("polygons_count"), Variant::INT, PROPERTY_USAGE_EDITOR, nullptr,
			[](const TileData &in_data, int in_layer) -> Variant { return in_data.get_collision_polygons_count(in_layer); },
			[](TileData &io_data, int in_layer, const Variant &in_value) {
				if (in_value.get_type() != Variant::INT) {
					return false;
				}
				io_data.set_collision_polygons_count(in_layer, in_value);
				return true;
			} },
};

// One value of a collision polygon, such as "physics_layer_0/polygon_1/one_way".
struct PhysicsPolygonValue {
	const char *name;
	Variant::Type type;
	PropertyHint hint;
	const char *hint_string;
	bool (*is_default)(const TileData &, int, int);
	Variant (*read)(const TileData &, int, int);
	void (*write)(TileData &, int, int, const Variant &);
};

static const PhysicsPolygonValue PHYSICS_POLYGON_VALUES[] = {
	{ PNAME("points"), Variant::ARRAY, PROPERTY_HINT_ARRAY_TYPE, "Vector2",
			[](const TileData &in_data, int in_layer, int in_polygon) { return in_data.get_collision_polygon_points(in_layer, in_polygon).is_empty(); },
			[](const TileData &in_data, int in_layer, int in_polygon) -> Variant { return in_data.get_collision_polygon_points(in_layer, in_polygon); },
			[](TileData &io_data, int in_layer, int in_polygon, const Variant &in_value) { io_data.set_collision_polygon_points(in_layer, in_polygon, in_value); } },
	{ PNAME("one_way"), Variant::BOOL, PROPERTY_HINT_NONE, "",
			[](const TileData &in_data, int in_layer, int in_polygon) { return !in_data.is_collision_polygon_one_way(in_layer, in_polygon); },
			[](const TileData &in_data, int in_layer, int in_polygon) -> Variant { return in_data.is_collision_polygon_one_way(in_layer, in_polygon); },
			[](TileData &io_data, int in_layer, int in_polygon, const Variant &in_value) { io_data.set_collision_polygon_one_way(in_layer, in_polygon, in_value); } },
	{ PNAME("one_way_margin"), Variant::FLOAT, PROPERTY_HINT_NONE, "",
			[](const TileData &in_data, int in_layer, int in_polygon) { return in_data.get_collision_polygon_one_way_margin(in_layer, in_polygon) == 1.0; },
			[](const TileData &in_data, int in_layer, int in_polygon) -> Variant { return in_data.get_collision_polygon_one_way_margin(in_layer, in_polygon); },
			[](TileData &io_data, int in_layer, int in_polygon, const Variant &in_value) { io_data.set_collision_polygon_one_way_margin(in_layer, in_polygon, in_value); } },
};
#endif // PHYSICS_PLANAR_DISABLED

// The neighbor a saved peering bit name refers to, or CELL_NEIGHBOR_MAX.
static TileSet::CellNeighbor _find_cell_neighbor(const String &in_name) {
	int i = 0;
	while (i < TileSet::CELL_NEIGHBOR_MAX && in_name != TileSet::CELL_NEIGHBOR_ENUM_TO_TEXT[i]) {
		i++;
	}
	return TileSet::CellNeighbor(i);
}

bool TileData::_set_occlusion_layer_value(int in_layer, const String &in_field, const Variant &in_value) {
	if (in_field == "polygons_count") {
		if (in_value.get_type() != Variant::INT) {
			return false;
		}
		set_occluder_polygons_count(in_layer, in_value);
		return true;
	}
	// "polygon" is how older scenes saved the one occluder of a layer.
	if (in_field != "polygon" || !_try_reach_layer(occluders, in_layer, tile_set)) {
		return false;
	}
	if (get_occluder_polygons_count(in_layer) == 0) {
		add_occluder_polygon(in_layer);
	}
	set_occluder_polygon(in_layer, 0, Ref<OccluderPolygon2D>(in_value));
	return true;
}

bool TileData::_set_occlusion_property(int in_layer, const Vector<String> &in_path, const Variant &in_value) {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (in_path.size() == 2) {
		return _set_occlusion_layer_value(in_layer, in_path[1], in_value);
	}
	int polygon = 0;
	if (!_try_parse_index(in_path[1], "polygon_", polygon)) {
		return false;
	}
	RETURN_VALUE_IF(polygon < 0, false);
	if (!_try_reach_layer(occluders, in_layer, tile_set)) {
		return false;
	}
	if (polygon >= occluders[in_layer].polygons.size()) {
		occluders.write[in_layer].polygons.resize(polygon + 1);
	}
	if (in_path[2] != "polygon") {
		return false;
	}
	set_occluder_polygon(in_layer, polygon, Ref<OccluderPolygon2D>(in_value));
	return true;
}

#ifndef PHYSICS_PLANAR_DISABLED
bool TileData::_set_physics_property(int in_layer, const Vector<String> &in_path, const Variant &in_value) {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (in_path.size() == 2) {
		// The layer is reached whatever the field is called.
		if (!_try_reach_layer(physics, in_layer, tile_set)) {
			return false;
		}
		for (const PhysicsLayerValue &value : PHYSICS_LAYER_VALUES) {
			if (in_path[1] == value.name) {
				return value.try_write(*this, in_layer, in_value);
			}
		}
		return false;
	}
	int polygon = 0;
	if (!_try_parse_index(in_path[1], "polygon_", polygon)) {
		return false;
	}
	RETURN_VALUE_IF(polygon < 0, false);
	return _set_collision_polygon_value(Vector2i(in_layer, polygon), in_path[2], in_value);
}

// `in_at` holds the layer in x and the polygon in y.
bool TileData::_set_collision_polygon_value(const Vector2i &in_at, const String &in_field, const Variant &in_value) {
	for (const PhysicsPolygonValue &value : PHYSICS_POLYGON_VALUES) {
		if (in_field != value.name) {
			continue;
		}
		if (!_try_reach_layer(physics, in_at.x, tile_set)) {
			return false;
		}
		if (in_at.y >= physics[in_at.x].polygons.size()) {
			physics.write[in_at.x].polygons.resize(in_at.y + 1);
		}
		value.write(*this, in_at.x, in_at.y, in_value);
		return true;
	}
	return false;
}
#endif // PHYSICS_PLANAR_DISABLED

#ifndef NAVIGATION_PLANAR_DISABLED
bool TileData::_set_navigation_property(int in_layer, const String &in_field, const Variant &in_value) {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (in_field != "polygon" || !_try_reach_layer(navigation, in_layer, tile_set)) {
		return false;
	}
	set_navigation_polygon(in_layer, Ref<NavigationPolygon>(in_value));
	return true;
}
#endif // NAVIGATION_PLANAR_DISABLED

bool TileData::_set_custom_data_property(int in_layer, const Variant &in_value) {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (!_try_reach_layer(custom_data, in_layer, tile_set)) {
		return false;
	}
	set_custom_data_by_layer_id(in_layer, in_value);
	return true;
}

bool TileData::_set(const StringName &in_name_arg, const Variant &in_value) {
	const Vector<String> path = String(in_name_arg).split("/", true, 2);
	int layer = 0;
	if (path.size() >= 2 && _try_parse_index(path[0], "occlusion_layer_", layer)) {
		return _set_occlusion_property(layer, path, in_value);
	}
#ifndef PHYSICS_PLANAR_DISABLED
	if (path.size() >= 2 && _try_parse_index(path[0], "physics_layer_", layer)) {
		return _set_physics_property(layer, path, in_value);
	}
#endif // PHYSICS_PLANAR_DISABLED
#ifndef NAVIGATION_PLANAR_DISABLED
	if (path.size() == 2 && _try_parse_index(path[0], "navigation_layer_", layer)) {
		return _set_navigation_property(layer, path[1], in_value);
	}
#endif // NAVIGATION_PLANAR_DISABLED
	if (path.size() == 2 && path[0] == "terrains_peering_bit") {
		const TileSet::CellNeighbor bit = _find_cell_neighbor(path[1]);
		if (bit == TileSet::CELL_NEIGHBOR_MAX) {
			return false;
		}
		set_terrain_peering_bit(bit, in_value);
		return true;
	}
	if (path.size() == 1 && _try_parse_index(path[0], "custom_data_", layer)) {
		return _set_custom_data_property(layer, in_value);
	}
	return false;
}

bool TileData::_get_occlusion_property(int in_layer, const Vector<String> &in_path, Variant &out_ret) const {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (in_layer >= occluders.size()) {
		return false;
	}
	if (in_path.size() == 2 && in_path[1] == "polygons_count") {
		out_ret = get_occluder_polygons_count(in_layer);
		return true;
	}
	// "polygon" alone reads the first occluder, as older scenes saved it.
	if (in_path.size() == 2) {
		if (in_path[1] != "polygon" || occluders[in_layer].polygons.is_empty()) {
			return false;
		}
		out_ret = get_occluder_polygon(in_layer, 0);
		return true;
	}
	int polygon = 0;
	if (!_try_parse_index(in_path[1], "polygon_", polygon)) {
		return false;
	}
	RETURN_VALUE_IF(polygon < 0, false);
	if (polygon >= occluders[in_layer].polygons.size() || in_path[2] != "polygon") {
		return false;
	}
	out_ret = get_occluder_polygon(in_layer, polygon);
	return true;
}

#ifndef PHYSICS_PLANAR_DISABLED
bool TileData::_get_physics_property(int in_layer, const Vector<String> &in_path, Variant &out_ret) const {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (in_layer >= physics.size()) {
		return false;
	}
	if (in_path.size() == 2) {
		for (const PhysicsLayerValue &value : PHYSICS_LAYER_VALUES) {
			if (in_path[1] == value.name) {
				out_ret = value.read(*this, in_layer);
				return true;
			}
		}
		return false;
	}
	int polygon = 0;
	if (!_try_parse_index(in_path[1], "polygon_", polygon)) {
		return false;
	}
	RETURN_VALUE_IF(polygon < 0, false);
	if (polygon >= physics[in_layer].polygons.size()) {
		return false;
	}
	for (const PhysicsPolygonValue &value : PHYSICS_POLYGON_VALUES) {
		if (in_path[2] == value.name) {
			out_ret = value.read(*this, in_layer, polygon);
			return true;
		}
	}
	return false;
}
#endif // PHYSICS_PLANAR_DISABLED

#ifndef NAVIGATION_PLANAR_DISABLED
bool TileData::_get_navigation_property(int in_layer, const String &in_field, Variant &out_ret) const {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (in_layer >= navigation.size() || in_field != "polygon") {
		return false;
	}
	out_ret = get_navigation_polygon(in_layer);
	return true;
}
#endif // NAVIGATION_PLANAR_DISABLED

bool TileData::_get_custom_data_property(int in_layer, Variant &out_ret) const {
	RETURN_VALUE_IF(in_layer < 0, false);
	if (in_layer >= custom_data.size()) {
		return false;
	}
	out_ret = get_custom_data_by_layer_id(in_layer);
	return true;
}

// Nothing reads back outside a tile set, where the layers are not known.
bool TileData::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (!tile_set) {
		return false;
	}
	const Vector<String> path = String(in_name_arg).split("/", true, 2);
	int layer = 0;
	if (path.size() >= 2 && _try_parse_index(path[0], "occlusion_layer_", layer)) {
		return _get_occlusion_property(layer, path, out_ret);
	}
#ifndef PHYSICS_PLANAR_DISABLED
	if (path.size() >= 2 && _try_parse_index(path[0], "physics_layer_", layer)) {
		return _get_physics_property(layer, path, out_ret);
	}
#endif // PHYSICS_PLANAR_DISABLED
	if (path.size() == 2 && path[0] == "terrains_peering_bit") {
		const TileSet::CellNeighbor bit = _find_cell_neighbor(path[1]);
		if (bit == TileSet::CELL_NEIGHBOR_MAX) {
			return false;
		}
		out_ret = terrain_peering_bits[bit];
		return true;
	}
#ifndef NAVIGATION_PLANAR_DISABLED
	if (path.size() == 2 && _try_parse_index(path[0], "navigation_layer_", layer)) {
		return _get_navigation_property(layer, path[1], out_ret);
	}
#endif // NAVIGATION_PLANAR_DISABLED
	if (path.size() == 1 && _try_parse_index(path[0], "custom_data_", layer)) {
		return _get_custom_data_property(layer, out_ret);
	}
	return false;
}

void TileData::_list_occlusion(List<PropertyInfo> *out_list) const {
	out_list->push_back(_group_heading(GNAME("Rendering", "")));
	for (int i = 0; i < occluders.size(); i++) {
		out_list->push_back(PropertyInfo(Variant::INT, vformat("occlusion_layer_%d/%s", i, PNAME("polygons_count")), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR));
		for (int j = 0; j < occluders[i].polygons.size(); j++) {
			const PropertyInfo info(Variant::OBJECT, vformat("occlusion_layer_%d/polygon_%d/%s", i, j, PNAME("polygon")), PROPERTY_HINT_RESOURCE_TYPE, OccluderPolygon2D::get_static_class_name(), PROPERTY_USAGE_DEFAULT);
			_push_property(out_list, info, occluders[i].polygons[j].occluder_polygon.is_valid());
		}
	}
}

#ifndef PHYSICS_PLANAR_DISABLED
void TileData::_list_physics(List<PropertyInfo> *out_list) const {
	out_list->push_back(_group_heading(GNAME("Physics", "")));
	for (int i = 0; i < physics.size(); i++) {
		const String prefix = vformat("physics_layer_%d/", i);
		for (const PhysicsLayerValue &value : PHYSICS_LAYER_VALUES) {
			const PropertyInfo info(value.type, prefix + value.name, PROPERTY_HINT_NONE, "", value.usage);
			_push_property(out_list, info, !value.is_default || !value.is_default(*this, i));
		}
		for (int j = 0; j < physics[i].polygons.size(); j++) {
			const String polygon_prefix = prefix + vformat("polygon_%d/", j);
			for (const PhysicsPolygonValue &value : PHYSICS_POLYGON_VALUES) {
				const PropertyInfo info(value.type, polygon_prefix + value.name, value.hint, value.hint_string);
				_push_property(out_list, info, !value.is_default(*this, i, j));
			}
		}
	}
}
#endif // PHYSICS_PLANAR_DISABLED

void TileData::_list_peering_bits(List<PropertyInfo> *out_list) const {
	out_list->push_back(_group_heading(GNAME("Terrains", "")));
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
		if (is_valid_terrain_peering_bit(bit)) {
			const PropertyInfo info(Variant::INT, vformat("%s/%s", PNAME("terrains_peering_bit"), TileSet::CELL_NEIGHBOR_ENUM_TO_TEXT[i]));
			_push_property(out_list, info, get_terrain_peering_bit(bit) != -1);
		}
	}
}

#ifndef NAVIGATION_PLANAR_DISABLED
void TileData::_list_navigation(List<PropertyInfo> *out_list) const {
	out_list->push_back(_group_heading(GNAME("Navigation", "")));
	for (int i = 0; i < navigation.size(); i++) {
		const PropertyInfo info(Variant::OBJECT, vformat("navigation_layer_%d/%s", i, PNAME("polygon")), PROPERTY_HINT_RESOURCE_TYPE, NavigationPolygon::get_static_class_name(), PROPERTY_USAGE_DEFAULT);
		_push_property(out_list, info, navigation[i].navigation_polygon.is_valid());
	}
}
#endif // NAVIGATION_PLANAR_DISABLED

void TileData::_list_custom_data(List<PropertyInfo> *out_list) const {
	out_list->push_back(_group_heading(GNAME("Custom Data", "custom_data_"), "custom_data_"));
	for (int i = 0; i < custom_data.size(); i++) {
		Variant empty;
		Callable::CallError error;
		Variant::construct(custom_data[i].get_type(), empty, nullptr, 0, error);
		const PropertyInfo info(tile_set->get_custom_data_layer_type(i), vformat("custom_data_%d", i), PROPERTY_HINT_NONE, String(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT);
		_push_property(out_list, info, custom_data[i] != empty);
	}
}

// The layers come from the tile set, so tile data outside one lists none of them.
void TileData::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (!tile_set) {
		return;
	}
	_list_occlusion(in_list_arg);
#ifndef PHYSICS_PLANAR_DISABLED
	_list_physics(in_list_arg);
#endif // PHYSICS_PLANAR_DISABLED
	if (terrain_set >= 0) {
		_list_peering_bits(in_list_arg);
	}
#ifndef NAVIGATION_PLANAR_DISABLED
	_list_navigation(in_list_arg);
#endif // NAVIGATION_PLANAR_DISABLED
	_list_custom_data(in_list_arg);
}

void TileData::register_members() {
	// Rendering.
	ClassRegistry::bind_method(D_METHOD("set_flip_h", "flip_h"), &TileData::set_flip_h);
	ClassRegistry::bind_method(D_METHOD("get_flip_h"), &TileData::get_flip_h);
	ClassRegistry::bind_method(D_METHOD("set_flip_v", "flip_v"), &TileData::set_flip_v);
	ClassRegistry::bind_method(D_METHOD("get_flip_v"), &TileData::get_flip_v);
	ClassRegistry::bind_method(D_METHOD("set_transpose", "transpose"), &TileData::set_transpose);
	ClassRegistry::bind_method(D_METHOD("get_transpose"), &TileData::get_transpose);
	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &TileData::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &TileData::get_material);
	ClassRegistry::bind_method(D_METHOD("set_texture_origin", "texture_origin"), &TileData::set_texture_origin);
	ClassRegistry::bind_method(D_METHOD("get_texture_origin"), &TileData::get_texture_origin);
	ClassRegistry::bind_method(D_METHOD("set_modulate", "modulate"), &TileData::set_modulate);
	ClassRegistry::bind_method(D_METHOD("get_modulate"), &TileData::get_modulate);
	ClassRegistry::bind_method(D_METHOD("set_z_index", "z_index"), &TileData::set_z_index);
	ClassRegistry::bind_method(D_METHOD("get_z_index"), &TileData::get_z_index);
	ClassRegistry::bind_method(D_METHOD("set_y_sort_origin", "y_sort_origin"), &TileData::set_y_sort_origin);
	ClassRegistry::bind_method(D_METHOD("get_y_sort_origin"), &TileData::get_y_sort_origin);

	ClassRegistry::bind_method(D_METHOD("set_occluder_polygons_count", "layer_id", "polygons_count"), &TileData::set_occluder_polygons_count);
	ClassRegistry::bind_method(D_METHOD("get_occluder_polygons_count", "layer_id"), &TileData::get_occluder_polygons_count);
	ClassRegistry::bind_method(D_METHOD("add_occluder_polygon", "layer_id"), &TileData::add_occluder_polygon);
	ClassRegistry::bind_method(D_METHOD("remove_occluder_polygon", "layer_id", "polygon_index"), &TileData::remove_occluder_polygon);
	ClassRegistry::bind_method(D_METHOD("set_occluder_polygon", "layer_id", "polygon_index", "polygon"), &TileData::set_occluder_polygon);
	ClassRegistry::bind_method(D_METHOD("get_occluder_polygon", "layer_id", "polygon_index", "flip_h", "flip_v", "transpose"), &TileData::get_occluder_polygon, DEFVAL(false), DEFVAL(false), DEFVAL(false));

#ifndef PHYSICS_PLANAR_DISABLED
	// Physics.
	ClassRegistry::bind_method(D_METHOD("set_constant_linear_velocity", "layer_id", "velocity"), &TileData::set_constant_linear_velocity);
	ClassRegistry::bind_method(D_METHOD("get_constant_linear_velocity", "layer_id"), &TileData::get_constant_linear_velocity);
	ClassRegistry::bind_method(D_METHOD("set_constant_angular_velocity", "layer_id", "velocity"), &TileData::set_constant_angular_velocity);
	ClassRegistry::bind_method(D_METHOD("get_constant_angular_velocity", "layer_id"), &TileData::get_constant_angular_velocity);
	ClassRegistry::bind_method(D_METHOD("set_collision_polygons_count", "layer_id", "polygons_count"), &TileData::set_collision_polygons_count);
	ClassRegistry::bind_method(D_METHOD("get_collision_polygons_count", "layer_id"), &TileData::get_collision_polygons_count);
	ClassRegistry::bind_method(D_METHOD("add_collision_polygon", "layer_id"), &TileData::add_collision_polygon);
	ClassRegistry::bind_method(D_METHOD("remove_collision_polygon", "layer_id", "polygon_index"), &TileData::remove_collision_polygon);
	ClassRegistry::bind_method(D_METHOD("set_collision_polygon_points", "layer_id", "polygon_index", "polygon"), &TileData::set_collision_polygon_points);
	ClassRegistry::bind_method(D_METHOD("get_collision_polygon_points", "layer_id", "polygon_index"), &TileData::get_collision_polygon_points);
	ClassRegistry::bind_method(D_METHOD("set_collision_polygon_one_way", "layer_id", "polygon_index", "one_way"), &TileData::set_collision_polygon_one_way);
	ClassRegistry::bind_method(D_METHOD("is_collision_polygon_one_way", "layer_id", "polygon_index"), &TileData::is_collision_polygon_one_way);
	ClassRegistry::bind_method(D_METHOD("set_collision_polygon_one_way_margin", "layer_id", "polygon_index", "one_way_margin"), &TileData::set_collision_polygon_one_way_margin);
	ClassRegistry::bind_method(D_METHOD("get_collision_polygon_one_way_margin", "layer_id", "polygon_index"), &TileData::get_collision_polygon_one_way_margin);
#endif // PHYSICS_PLANAR_DISABLED

	// Terrain
	ClassRegistry::bind_method(D_METHOD("set_terrain_set", "terrain_set"), &TileData::set_terrain_set);
	ClassRegistry::bind_method(D_METHOD("get_terrain_set"), &TileData::get_terrain_set);
	ClassRegistry::bind_method(D_METHOD("set_terrain", "terrain"), &TileData::set_terrain);
	ClassRegistry::bind_method(D_METHOD("get_terrain"), &TileData::get_terrain);
	ClassRegistry::bind_method(D_METHOD("set_terrain_peering_bit", "peering_bit", "terrain"), &TileData::set_terrain_peering_bit);
	ClassRegistry::bind_method(D_METHOD("get_terrain_peering_bit", "peering_bit"), &TileData::get_terrain_peering_bit);
	ClassRegistry::bind_method(D_METHOD("is_valid_terrain_peering_bit", "peering_bit"), &TileData::is_valid_terrain_peering_bit);

#ifndef NAVIGATION_PLANAR_DISABLED
	// Navigation
	ClassRegistry::bind_method(D_METHOD("set_navigation_polygon", "layer_id", "navigation_polygon"), &TileData::set_navigation_polygon);
	ClassRegistry::bind_method(D_METHOD("get_navigation_polygon", "layer_id", "flip_h", "flip_v", "transpose"), &TileData::get_navigation_polygon, DEFVAL(false), DEFVAL(false), DEFVAL(false));
#endif // NAVIGATION_PLANAR_DISABLED

	// Misc.
	ClassRegistry::bind_method(D_METHOD("set_probability", "probability"), &TileData::set_probability);
	ClassRegistry::bind_method(D_METHOD("get_probability"), &TileData::get_probability);

	// Custom data.
	ClassRegistry::bind_method(D_METHOD("set_custom_data", "layer_name", "value"), &TileData::set_custom_data);
	ClassRegistry::bind_method(D_METHOD("get_custom_data", "layer_name"), &TileData::get_custom_data);
	ClassRegistry::bind_method(D_METHOD("has_custom_data", "layer_name"), &TileData::has_custom_data);
	ClassRegistry::bind_method(D_METHOD("set_custom_data_by_layer_id", "layer_id", "value"), &TileData::set_custom_data_by_layer_id);
	ClassRegistry::bind_method(D_METHOD("get_custom_data_by_layer_id", "layer_id"), &TileData::get_custom_data_by_layer_id);

	ADD_GROUP("Rendering", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_h"), "set_flip_h", "get_flip_h");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_v"), "set_flip_v", "get_flip_v");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "transpose"), "set_transpose", "get_transpose");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "texture_origin", PROPERTY_HINT_NONE, "suffix:px"), "set_texture_origin", "get_texture_origin");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "modulate"), "set_modulate", "get_modulate");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "CanvasItemMaterial,ShaderMaterial"), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "z_index"), "set_z_index", "get_z_index");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "y_sort_origin"), "set_y_sort_origin", "get_y_sort_origin");

	ADD_GROUP("Terrains", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "terrain_set"), "set_terrain_set", "get_terrain_set");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "terrain"), "set_terrain", "get_terrain");

	ADD_GROUP("Miscellaneous", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "probability"), "set_probability", "get_probability");

	ADD_SIGNAL(MethodInfo("changed"));
}
