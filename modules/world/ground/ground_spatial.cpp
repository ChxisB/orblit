/**************************************************************************/
/*  ground_spatial.cpp                                                    */

#include "ground_spatial.h"

#include "cover_texel.h"
#include "ground_clipmap.h"
#include "ground_grass_surface.h"
#include "ground_shader.h"

#include "core/containers/hash_set.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/mesh.h"
#include "scene/resources/shader.h"
#include "scene/spatial/mesh_instance_spatial.h"

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "scene/resources/navigation_mesh.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"

RID Ground3D::_navmesh_source_geometry_parser;
#endif // NAVIGATION_SPATIAL_DISABLED

namespace {

// Division that rounds toward negative infinity, so tile -1 holds texels -64 to -1.
int floor_div(int in_value, int in_divisor) {
	return in_value >= 0 ? in_value / in_divisor : -((-in_value - 1) / in_divisor) - 1;
}

// Null when the palette has no texture of either kind.
Ref<Texture2DArray> make_array(const Ref<GroundPalette> &in_palette, GroundPalette::Kind in_kind) {
	Ref<Texture2DArray> array;
	if (in_palette.is_null()) {
		return array;
	}
	const Vector<Ref<Image>> images = in_palette->make_images(in_kind);
	if (images.is_empty()) {
		return array;
	}
	array.instantiate();
	RETURN_VALUE_IF_MSG(array->create_from_images(images) != OK, Ref<Texture2DArray>(), "Could not build a palette array.");
	return array;
}

} // namespace

float Ground3D::_find_height(int in_texel_x, int in_texel_z) const {
	const Vector2i coord(floor_div(in_texel_x, tile_size), floor_div(in_texel_z, tile_size));
	const HashMap<Vector2i, Ref<GroundTile>>::ConstIterator found = tiles.find(coord);
	if (found == tiles.end()) {
		return Math::NaN;
	}
	return found->value->get_solid_height(in_texel_x - coord.x * tile_size, in_texel_z - coord.y * tile_size);
}

Vector<float> Ground3D::_sample_heights(const Rect2i &in_area) const {
	Vector<float> heights;
	heights.resize(in_area.size.x * in_area.size.y);
	heights.fill(Math::NaN);
	float *out = heights.ptrw();
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		const Vector2i origin = entry.key * tile_size;
		const Rect2i hit = Rect2i(origin, Vector2i(tile_size, tile_size)).intersection(in_area);
		for (int y = hit.position.y; y < hit.get_end().y; y++) {
			for (int x = hit.position.x; x < hit.get_end().x; x++) {
				out[(y - in_area.position.y) * in_area.size.x + (x - in_area.position.x)] = entry.value->get_height(x - origin.x, y - origin.y);
			}
		}
	}
	return heights;
}

float Ground3D::_neighbour_mean(const Dab &in_dab, const Vector2i &in_texel) const {
	const Rect2i &area = in_dab.heights_area;
	float sum = 0.0f;
	int count = 0;
	for (int y = in_texel.y - 1; y <= in_texel.y + 1; y++) {
		for (int x = in_texel.x - 1; x <= in_texel.x + 1; x++) {
			const float height = in_dab.heights[(y - area.position.y) * area.size.x + (x - area.position.x)];
			if (!Math::is_nan(height)) {
				sum += height;
				count++;
			}
		}
	}
	// The texel itself always has a tile, so the count is never zero.
	return sum / count;
}

void Ground3D::_shape_texel(const Dab &in_dab, GroundTile &in_tile, const Vector2i &in_texel) const {
	const float weight = in_dab.brush->get_weight((Vector2(in_texel) - in_dab.center).length() / in_dab.reach);
	if (weight <= 0.0f) {
		return;
	}
	const int x = Math::posmod(in_texel.x, tile_size);
	const int y = Math::posmod(in_texel.y, tile_size);
	switch (in_dab.brush->get_layer()) {
		case GroundBrush::LAYER_HEIGHT: {
			const float mean = in_dab.brush->get_mode() == GroundBrush::MODE_SMOOTH ? _neighbour_mean(in_dab, in_texel) : 0.0f;
			in_tile.set_height(x, y, in_dab.brush->shape_height(in_tile.get_height(x, y), mean, Vector2(in_texel) * vertex_spacing, weight));
		} break;
		case GroundBrush::LAYER_COVER:
			in_tile.set_cover(x, y, in_dab.brush->shape_cover(in_tile.get_cover(x, y), weight));
			break;
		case GroundBrush::LAYER_COLOR:
			in_tile.set_color(x, y, in_dab.brush->shape_color(in_tile.get_color(x, y), weight));
			break;
	}
}

void Ground3D::_dab_tile(const Dab &in_dab, const Vector2i &in_coord, const Ref<GroundTile> &in_tile, const Rect2i &in_hit) const {
	const Rect2i local(in_hit.position - in_coord * tile_size, in_hit.size);
	in_dab.stroke->record_before(in_coord, *in_tile.ptr(), local);
	for (int y = in_hit.position.y; y < in_hit.get_end().y; y++) {
		for (int x = in_hit.position.x; x < in_hit.get_end().x; x++) {
			_shape_texel(in_dab, *in_tile.ptr(), Vector2i(x, y));
		}
	}
	in_dab.stroke->record_after(in_coord, *in_tile.ptr(), local);
	in_tile->emit_changed();
}

void Ground3D::_write_blocks(const Ref<GroundStroke> &in_stroke, Vector<uint32_t> GroundStroke::Block::*in_words) const {
	RETURN_IF_MSG(in_stroke.is_null(), "Stroke is null.");
	HashSet<Vector2i> touched;
	for (const KeyValue<Vector4i, GroundStroke::Block> &entry : in_stroke->get_blocks()) {
		const Ref<GroundTile> tile = get_tile(entry.value.tile);
		if (tile.is_null()) {
			continue;
		}
		tile->write_block(entry.value.index, entry.value.*in_words);
		touched.insert(entry.value.tile);
	}
	for (const Vector2i &coord : touched) {
		get_tile(coord)->emit_changed();
	}
}

bool Ground3D::_is_in_window(const Rect2i &in_texels) const {
	// The sums are 64-bit, so a position at the end of the int range cannot wrap.
	const int64_t half = (int64_t)GroundAtlas::REGION_HALF * tile_size;
	return in_texels.position.x >= -half && in_texels.position.y >= -half &&
			(int64_t)in_texels.position.x + in_texels.size.x <= half &&
			(int64_t)in_texels.position.y + in_texels.size.y <= half;
}

Rect2i Ground3D::_tile_range(const Rect2i &in_texels) const {
	const Vector2i end = in_texels.get_end();
	const Vector2i first(floor_div(in_texels.position.x, tile_size), floor_div(in_texels.position.y, tile_size));
	const Vector2i last(floor_div(end.x - 1, tile_size), floor_div(end.y - 1, tile_size));
	return Rect2i(first, last - first + Vector2i(1, 1));
}

// The count includes every missing tile the area touches, whether or not the
// image has data there, so the check does not read the image.
bool Ground3D::_can_import(const Rect2i &in_area) const {
	if (!_is_in_window(in_area)) {
		return false;
	}
	const Rect2i range = _tile_range(in_area);
	int missing = 0;
	for (int y = range.position.y; y < range.get_end().y; y++) {
		for (int x = range.position.x; x < range.get_end().x; x++) {
			missing += tiles.has(Vector2i(x, y)) ? 0 : 1;
		}
	}
	return (int)tiles.size() + missing <= GroundAtlas::MAX_TILES;
}

// NaN means no data: a pixel that is not finite, or one the range pushes out of the float range.
float Ground3D::_imported_height(const Import &in_import, const Vector2i &in_texel) const {
	const Vector2i pixel = in_texel - in_import.area.position;
	const float value = in_import.pixels[pixel.y * in_import.area.size.x + pixel.x];
	const float height = in_import.range.x + value * (in_import.range.y - in_import.range.x);
	return Math::is_finite(height) ? height : Math::NaN;
}

bool Ground3D::_has_imported_data(const Import &in_import, const Rect2i &in_hit) const {
	for (int y = in_hit.position.y; y < in_hit.get_end().y; y++) {
		for (int x = in_hit.position.x; x < in_hit.get_end().x; x++) {
			if (!Math::is_nan(_imported_height(in_import, Vector2i(x, y)))) {
				return true;
			}
		}
	}
	return false;
}

void Ground3D::_write_imported(const Import &in_import, GroundTile &out_tile, const Vector2i &in_origin, const Rect2i &in_hit) const {
	for (int y = in_hit.position.y; y < in_hit.get_end().y; y++) {
		for (int x = in_hit.position.x; x < in_hit.get_end().x; x++) {
			const float height = _imported_height(in_import, Vector2i(x, y));
			if (!Math::is_nan(height)) {
				out_tile.set_height(x - in_origin.x, y - in_origin.y, height);
			}
		}
	}
}

void Ground3D::_import_tile(const Import &in_import, const Vector2i &in_coord) {
	const Vector2i origin = in_coord * tile_size;
	const Rect2i hit = Rect2i(origin, Vector2i(tile_size, tile_size)).intersection(in_import.area);
	Ref<GroundTile> tile = get_tile(in_coord);
	const bool is_new = tile.is_null();
	if (is_new) {
		if (!_has_imported_data(in_import, hit)) {
			return;
		}
		tile.instantiate();
		tile->set_size(tile_size);
	}
	const Rect2i local(hit.position - origin, hit.size);
	if (in_import.stroke.is_valid()) {
		in_import.stroke->record_before(in_coord, *tile.ptr(), local);
	}
	_write_imported(in_import, *tile.ptr(), origin, hit);
	if (in_import.stroke.is_valid()) {
		in_import.stroke->record_after(in_coord, *tile.ptr(), local);
	}
	// A new tile is filled before it goes in, so its collision and props are built once.
	if (is_new) {
		add_tile(in_coord, tile);
	} else {
		tile->emit_changed();
	}
}

void Ground3D::_build_surface() {
	const GroundClipmap::Mesh clipmap = GroundClipmap::build();
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = clipmap.vertices;
	arrays[Mesh::ARRAY_INDEX] = clipmap.indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);

	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(GroundShader::get_code());
	material.instantiate();
	material->set_shader(shader);

	MeshInstance3D *surface = heap_new(MeshInstance3D);
	surface->set_mesh(mesh);
	surface->set_material_override(material);
	// shortcut: one box for the whole window and no culling, upgrade to a bound that follows the camera if overdraw shows up in a profile.
	surface->set_custom_aabb(AABB(Vector3(-1e6f, -1e6f, -1e6f), Vector3(2e6f, 2e6f, 2e6f)));
	add_child(surface, false, INTERNAL_MODE_FRONT);
}

void Ground3D::_sync_material() {
	_sync_grass();
	if (material.is_null()) {
		return;
	}
	_sync_lookups(material);
	_sync_palette();
}

// The textures the ground and its grass both read.
void Ground3D::_sync_lookups(const Ref<ShaderMaterial> &in_material) const {
	in_material->set_shader_parameter("heights", atlas.get_texture(GroundBrush::LAYER_HEIGHT));
	in_material->set_shader_parameter("covers", atlas.get_texture(GroundBrush::LAYER_COVER));
	in_material->set_shader_parameter("colors", atlas.get_texture(GroundBrush::LAYER_COLOR));
	in_material->set_shader_parameter("regions", atlas.get_regions());
	in_material->set_shader_parameter("tile_size", tile_size);
	in_material->set_shader_parameter("vertex_spacing", vertex_spacing);
	in_material->set_shader_parameter("ring_cells", GroundClipmap::CELLS);
	in_material->set_shader_parameter("region_half", GroundAtlas::REGION_HALF);
}

// The paint rules the ground and its grass both follow.
void Ground3D::_sync_rules(const Ref<ShaderMaterial> &in_material) const {
	in_material->set_shader_parameter("slot_count", palette.is_null() ? 0 : palette->get_slot_count());
	if (palette.is_null()) {
		return;
	}
	in_material->set_shader_parameter("auto_base", palette->get_auto_base());
	in_material->set_shader_parameter("auto_overlay", palette->get_auto_overlay());
	in_material->set_shader_parameter("auto_slope", palette->get_auto_slope());
}

void Ground3D::_sync_palette() {
	material->set_shader_parameter("albedo_array", albedo_array);
	material->set_shader_parameter("normal_array", normal_array);
	_sync_rules(material);
	// The ground shows no slot until one has a texture. The grass still counts
	// them, since the paint says where it grows.
	if (albedo_array.is_null()) {
		material->set_shader_parameter("slot_count", 0);
	}
	if (palette.is_null()) {
		return;
	}
	material->set_shader_parameter("repeat_length", palette->get_repeat_lengths());
	material->set_shader_parameter("blend_depth", palette->get_blend_depth());
}

// The grass node is made and freed with the grass, and shows it again on each change.
void Ground3D::_draw_grass() {
	if (grass.is_null()) {
		_drop_grass();
		return;
	}
	if (meadow == nullptr) {
		meadow = heap_new(GroundGrassSurface);
	}
	_attach_grass();
	meadow->show_grass(**grass);
	_sync_grass();
}

// The ground refuses a child while it starts its own, so start attaches the
// grass then.
void Ground3D::_attach_grass() {
	if (meadow != nullptr && meadow->get_parent() == nullptr && (!is_inside_stage() || is_ready())) {
		// Internal, so it stays out of the scene tree dock and out of the saved scene.
		add_child(meadow, false, INTERNAL_MODE_BACK);
	}
}

void Ground3D::_drop_grass() {
	if (meadow == nullptr) {
		return;
	}
	if (meadow->get_parent() == nullptr) {
		heap_delete(meadow);
	} else if (is_inside_stage() && !is_ready()) {
		// It cannot be removed during start either, so it goes after the frame.
		meadow->hide();
		meadow->queue_destroy();
	} else {
		remove_child(meadow);
		heap_delete(meadow);
	}
	meadow = nullptr;
}

void Ground3D::_sync_grass() {
	if (meadow == nullptr) {
		return;
	}
	_sync_lookups(meadow->get_material());
	_sync_rules(meadow->get_material());
}

void Ground3D::set_grass(const Ref<GroundGrass> &in_grass) {
	const Callable on_changed = member_callable(this, &Ground3D::_draw_grass);
	if (grass.is_valid()) {
		grass->disconnect_changed(on_changed);
	}
	grass = in_grass;
	if (grass.is_valid()) {
		grass->connect_changed(on_changed);
	}
	_draw_grass();
}

// shortcut: any palette change builds both arrays again, even a change to one
// slot. Upgrade to updating one layer when a profile shows the rebuild.
void Ground3D::_rebuild_palette() {
	albedo_array = make_array(palette, GroundPalette::KIND_ALBEDO);
	normal_array = make_array(palette, GroundPalette::KIND_NORMAL);
	_sync_material();
}

// shortcut: any edit uploads all three layers, even a paint stroke that left the heights alone. Upgrade when a profile shows the upload, by tracking which layer a stroke touched.
void Ground3D::_refresh_tile(const Vector2i &in_coord) {
	atlas.refresh(in_coord);
	_refresh_collision(in_coord);
	instancer.draw_around(in_coord);
}

void Ground3D::_redraw_props() {
	instancer.draw_all();
}

// The shape of a tile has one sample more than the tile on each side. The extra
// row and column are the first ones of the tiles after it, so two shapes meet
// with no gap. A sample with no tile is a gap.
Vector<real_t> Ground3D::_collision_heights(const Vector2i &in_coord) const {
	const int side = tile_size + 1;
	Vector<real_t> heights;
	heights.resize(side * side);
	heights.fill(Math::NaN);
	real_t *out = heights.ptrw();
	for (int i = 0; i < 4; i++) {
		const Vector2i offset(i & 1, i >> 1);
		const Ref<GroundTile> tile = get_tile(in_coord + offset);
		if (tile.is_valid()) {
			const Vector2i count(offset.x != 0 ? 1 : tile_size, offset.y != 0 ? 1 : tile_size);
			tile->write_solid_heights(count, side, out + (offset.y * side + offset.x) * tile_size);
		}
	}
	return heights;
}

// shortcut: a spacing change comes here for every tile and builds each shape again, though only the placement moved. Upgrade if changing the spacing of a large ground shows in a profile.
void Ground3D::_update_collision_tile(const Vector2i &in_coord) {
	// The shape has one unit between samples and is centered on its tile.
	const Transform3D placement(Basis::from_scale(Vector3(vertex_spacing, 1.0f, vertex_spacing)), Vector3(in_coord.x + 0.5f, 0.0f, in_coord.y + 0.5f) * (tile_size * vertex_spacing));
	collision.set_tile(in_coord, tile_size + 1, _collision_heights(in_coord), placement);
}

// A changed tile moves the samples at the edge of the three tiles before it.
void Ground3D::_refresh_collision(const Vector2i &in_coord) {
	for (int i = 0; i < 4; i++) {
		const Vector2i coord = in_coord - Vector2i(i & 1, i >> 1);
		if (tiles.has(coord)) {
			_update_collision_tile(coord);
		}
	}
}

void Ground3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			if (atlas.get_regions().is_null()) {
				atlas.clear();
			}
			_build_surface();
			_sync_material();
			_attach_grass();
		} break;
		case NOTIFICATION_ENTER_WORLD: {
			collision.set_transform(get_global_transform());
			collision.set_space(get_world_3d()->get_space());
		} break;
		case NOTIFICATION_EXIT_WORLD: {
			collision.set_space(RID());
		} break;
		case NOTIFICATION_TRANSFORM_CHANGED: {
			collision.set_transform(get_global_transform());
		} break;
	}
}

void Ground3D::set_vertex_spacing(float in_spacing) {
	RETURN_IF_MSG(!(in_spacing > 0.0f), "Vertex spacing must be above zero.");
	vertex_spacing = in_spacing;
	_sync_material();
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		_update_collision_tile(entry.key);
	}
	instancer.draw_all();
}

float Ground3D::get_vertex_spacing() const {
	return vertex_spacing;
}

void Ground3D::set_tile_size(int in_size_arg) {
	RETURN_IF_MSG(!tiles.is_empty(), "Tile size cannot change while the ground has tiles.");
	RETURN_IF_MSG(!GroundTile::is_valid_size(in_size_arg), "Tile size must be a power of two from 64 to 1024.");
	tile_size = in_size_arg;
	_sync_material();
}

int Ground3D::get_tile_size() const {
	return tile_size;
}

void Ground3D::set_collision_layer(uint32_t in_layer) {
	collision_layer = in_layer;
	collision.set_filter(collision_layer, collision_mask);
}

uint32_t Ground3D::get_collision_layer() const {
	return collision_layer;
}

void Ground3D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
	collision.set_filter(collision_layer, collision_mask);
}

uint32_t Ground3D::get_collision_mask() const {
	return collision_mask;
}

void Ground3D::set_palette(const Ref<GroundPalette> &in_palette) {
	const Callable on_changed = member_callable(this, &Ground3D::_rebuild_palette);
	if (palette.is_valid()) {
		palette->disconnect_changed(on_changed);
	}
	palette = in_palette;
	if (palette.is_valid()) {
		palette->connect_changed(on_changed);
	}
	_rebuild_palette();
}

Ref<GroundPalette> Ground3D::get_palette() const {
	return palette;
}

bool Ground3D::_insert_tile(const Vector2i &in_coord, const Ref<GroundTile> &in_tile) {
	RETURN_VALUE_IF_MSG(in_tile.is_null(), false, "Tile is null.");
	RETURN_VALUE_IF_MSG(in_tile->get_size() != tile_size, false, vformat("Tile size %d does not match the ground tile size %d.", in_tile->get_size(), tile_size));
	RETURN_VALUE_IF_MSG(tiles.has(in_coord), false, vformat("Tile %s already exists.", in_coord));
	if (!atlas.add(in_coord, in_tile)) {
		return false;
	}
	tiles.insert(in_coord, in_tile);
	in_tile->connect_changed(member_callable(this, &Ground3D::_refresh_tile).bind(in_coord));
	return true;
}

void Ground3D::add_tile(const Vector2i &in_coord, const Ref<GroundTile> &in_tile) {
	if (_insert_tile(in_coord, in_tile)) {
		_sync_material();
		_refresh_collision(in_coord);
		instancer.draw_around(in_coord);
	}
}

void Ground3D::remove_tile(const Vector2i &in_coord) {
	const HashMap<Vector2i, Ref<GroundTile>>::ConstIterator found = tiles.find(in_coord);
	if (found == tiles.end()) {
		return;
	}
	found->value->disconnect_changed(member_callable(this, &Ground3D::_refresh_tile).bind(in_coord));
	atlas.remove(in_coord);
	tiles.erase(in_coord);
	collision.remove_tile(in_coord);
	_sync_material();
	_refresh_collision(in_coord);
	instancer.draw_around(in_coord);
}

bool Ground3D::has_tile(const Vector2i &in_coord) const {
	return tiles.has(in_coord);
}

Ref<GroundTile> Ground3D::get_tile(const Vector2i &in_coord) const {
	const HashMap<Vector2i, Ref<GroundTile>>::ConstIterator found = tiles.find(in_coord);
	return found == tiles.end() ? Ref<GroundTile>() : found->value;
}

void Ground3D::set_tiles(const Dictionary &in_tiles) {
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		entry.value->disconnect_changed(member_callable(this, &Ground3D::_refresh_tile).bind(entry.key));
	}
	tiles.clear();
	atlas.clear();
	collision.clear();
	// Every tile goes in before any shape is built, so a shape is built once.
	for (const KeyValue<Variant, Variant> &entry : in_tiles) {
		_insert_tile(entry.key, entry.value);
	}
	_sync_material();
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		_update_collision_tile(entry.key);
	}
	instancer.draw_all();
}

Dictionary Ground3D::get_tiles() const {
	Dictionary result;
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		result[entry.key] = entry.value;
	}
	return result;
}

void Ground3D::add_prop(const Ref<GroundProp> &in_prop) {
	RETURN_IF_MSG(in_prop.is_null(), "Prop is null.");
	in_prop->connect_changed(member_callable(this, &Ground3D::_redraw_props));
	props.push_back(in_prop);
	instancer.draw_all();
}

void Ground3D::remove_prop(int in_index) {
	RETURN_IF_BAD_INDEX_MSG(in_index, (int)props.size(), "Prop index is out of range.");
	props[in_index]->disconnect_changed(member_callable(this, &Ground3D::_redraw_props));
	props.remove_at(in_index);
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		entry.value->erase_instances(in_index);
	}
	instancer.draw_all();
}

void Ground3D::set_props(const TypedArray<GroundProp> &in_props) {
	// A null would shift the number of every prop after it.
	for (int i = 0; i < in_props.size(); i++) {
		const Ref<GroundProp> prop = in_props[i];
		RETURN_IF_MSG(prop.is_null(), vformat("Prop %d is not a GroundProp.", i));
	}
	const Callable on_changed = member_callable(this, &Ground3D::_redraw_props);
	for (const Ref<GroundProp> &prop : props) {
		prop->disconnect_changed(on_changed);
	}
	props.clear();
	for (int i = 0; i < in_props.size(); i++) {
		const Ref<GroundProp> prop = in_props[i];
		prop->connect_changed(on_changed);
		props.push_back(prop);
	}
	instancer.draw_all();
}

TypedArray<GroundProp> Ground3D::get_props() const {
	TypedArray<GroundProp> result;
	for (const Ref<GroundProp> &prop : props) {
		result.push_back(prop);
	}
	return result;
}

void Ground3D::scatter(int in_prop, const Vector2 &in_center, float in_radius, int64_t in_seed) {
	instancer.scatter(in_prop, in_center, in_radius, in_seed);
}

void Ground3D::erase_props(int in_prop, const Vector2 &in_center, float in_radius) {
	instancer.erase(in_prop, in_center, in_radius);
}

Vector<float> Ground3D::get_prop_instances(const Vector2i &in_coord, int in_prop) const {
	const Ref<GroundTile> tile = get_tile(in_coord);
	return tile.is_null() ? Vector<float>() : tile->get_instances(in_prop);
}

void Ground3D::set_prop_instances(const Vector2i &in_coord, int in_prop, const Vector<float> &in_data_arg) {
	instancer.set_instances(in_coord, in_prop, in_data_arg);
}

float Ground3D::get_height_at(const Vector2 &in_local_xz) const {
	const float u = in_local_xz.x / vertex_spacing;
	const float v = in_local_xz.y / vertex_spacing;
	// No tile lies this far out. The test also catches NaN, and keeps the cast to int defined.
	if (!(Math::abs(u) < 1e6f && Math::abs(v) < 1e6f)) {
		return Math::NaN;
	}
	const float floor_u = Math::floor(u);
	const float floor_v = Math::floor(v);
	const int x = (int)floor_u;
	const int z = (int)floor_v;
	const float along_x = u - floor_u;
	const float along_z = v - floor_v;

	// The clipmap splits a cell along the line from (x + 1, z) to (x, z + 1).
	const float near_x = _find_height(x + 1, z);
	const float near_z = _find_height(x, z + 1);
	if (along_x + along_z <= 1.0f) {
		const float origin = _find_height(x, z);
		return origin + (near_x - origin) * along_x + (near_z - origin) * along_z;
	}
	const float corner = _find_height(x + 1, z + 1);
	return corner + (near_z - corner) * (1.0f - along_x) + (near_x - corner) * (1.0f - along_z);
}

void Ground3D::apply_brush(const Ref<GroundBrush> &in_brush, const Vector2 &in_center, const Ref<GroundStroke> &in_stroke) {
	RETURN_IF_MSG(in_brush.is_null(), "Brush is null.");
	RETURN_IF_MSG(in_stroke.is_null(), "Stroke is null.");
	RETURN_IF_MSG(!in_center.is_finite(), "Brush center must be finite.");
	Dab dab;
	dab.brush = in_brush;
	dab.stroke = in_stroke;
	dab.center = in_center / vertex_spacing;
	dab.reach = in_brush->get_radius() / vertex_spacing;
	RETURN_IF_MSG(dab.reach > MAX_BRUSH_TEXELS, vformat("Brush covers more than %d texels across its radius.", int(MAX_BRUSH_TEXELS)));

	const Vector2i first(Math::ceil(dab.center.x - dab.reach), Math::ceil(dab.center.y - dab.reach));
	const Vector2i end(Math::floor(dab.center.x + dab.reach) + 1, Math::floor(dab.center.y + dab.reach) + 1);
	const Rect2i area(first, end - first);
	if (!area.has_area()) {
		return;
	}
	if (in_brush->get_mode() == GroundBrush::MODE_SMOOTH) {
		dab.heights_area = area.grow(1);
		dab.heights = _sample_heights(dab.heights_area);
	}
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		const Rect2i hit = Rect2i(entry.key * tile_size, Vector2i(tile_size, tile_size)).intersection(area);
		if (hit.has_area()) {
			_dab_tile(dab, entry.key, entry.value, hit);
		}
	}
}

// shortcut: the heights are copied once into the image, so the peak is twice the image. Upgrade if exports of the largest area show in a profile.
Ref<Image> Ground3D::get_height_image(const Rect2i &in_texels) const {
	RETURN_VALUE_IF_MSG(!in_texels.has_area(), Ref<Image>(), "Area is empty.");
	RETURN_VALUE_IF_MSG(!_is_in_window(in_texels), Ref<Image>(), vformat("Area must lie inside the window of %d tiles each way from the origin.", GroundAtlas::REGION_HALF));
	RETURN_VALUE_IF_MSG((int64_t)in_texels.size.x * in_texels.size.y > Image::MAX_PIXELS, Ref<Image>(), vformat("Area holds more than %d texels.", Image::MAX_PIXELS));
	const Vector<float> heights = _sample_heights(in_texels);
	Vector<uint8_t> bytes;
	bytes.resize(heights.size() * sizeof(float));
	memcpy(bytes.ptrw(), heights.ptr(), bytes.size());
	return Image::create_from_data(in_texels.size.x, in_texels.size.y, false, Image::FORMAT_RF, bytes);
}

void Ground3D::import_height_image(const Ref<Image> &in_image_arg, const Vector2i &in_origin, const Vector2 &in_range_arg, const Ref<GroundStroke> &in_stroke) {
	RETURN_IF_MSG(in_image_arg.is_null() || in_image_arg->is_empty(), "Image is empty.");
	RETURN_IF_MSG(in_image_arg->is_compressed(), "A compressed image cannot be read as heights.");
	RETURN_IF_MSG(!in_range_arg.is_finite(), "Height range must be finite.");
	const Rect2i area(in_origin, in_image_arg->get_size());
	RETURN_IF_MSG(!_can_import(area), vformat("The image must lie inside the window of %d tiles each way from the origin, and a ground holds at most %d tiles.", GroundAtlas::REGION_HALF, GroundAtlas::MAX_TILES));

	Ref<Image> source = in_image_arg;
	if (source->get_format() != Image::FORMAT_RF) {
		source = in_image_arg->duplicate();
		source->convert(Image::FORMAT_RF);
	}
	RETURN_IF_MSG(source->get_format() != Image::FORMAT_RF, "The image could not be read as floats.");

	Import import;
	import.pixels = reinterpret_cast<const float *>(source->ptr());
	import.area = area;
	import.range = in_range_arg;
	import.stroke = in_stroke;
	const Rect2i range = _tile_range(area);
	for (int y = range.position.y; y < range.get_end().y; y++) {
		for (int x = range.position.x; x < range.get_end().x; x++) {
			_import_tile(import, Vector2i(x, y));
		}
	}
}

void Ground3D::undo_stroke(const Ref<GroundStroke> &in_stroke) {
	_write_blocks(in_stroke, &GroundStroke::Block::before);
}

void Ground3D::redo_stroke(const Ref<GroundStroke> &in_stroke) {
	_write_blocks(in_stroke, &GroundStroke::Block::after);
}

#ifndef NAVIGATION_SPATIAL_DISABLED
// NaN unless a bake may walk on the texel. A missing tile, a hole and a texel
// without the navigation bit all give NaN.
float Ground3D::_find_walkable_height(int in_texel_x, int in_texel_z) const {
	const Vector2i coord(floor_div(in_texel_x, tile_size), floor_div(in_texel_z, tile_size));
	const HashMap<Vector2i, Ref<GroundTile>>::ConstIterator found = tiles.find(coord);
	if (found == tiles.end()) {
		return Math::NaN;
	}
	const int x = in_texel_x - coord.x * tile_size;
	const int z = in_texel_z - coord.y * tile_size;
	if (!CoverTexel::from_bits(found->value->get_cover(x, z)).is_navigation()) {
		return Math::NaN;
	}
	return found->value->get_solid_height(x, z);
}

// One more row and column than the tile has texels, because the last cells
// reach into the next tile. Each texel is looked up once, not once per cell.
void Ground3D::_fill_walkable_heights(const Vector2i &in_coord, LocalVector<float> &out_heights) const {
	const int side = tile_size + 1;
	out_heights.resize(side * side);
	for (int z = 0; z < side; z++) {
		for (int x = 0; x < side; x++) {
			out_heights[z * side + x] = _find_walkable_height(in_coord.x * tile_size + x, in_coord.y * tile_size + z);
		}
	}
}

void Ground3D::_add_walkable_faces(const Vector2i &in_coord, PackedVector3Array &out_faces) const {
	LocalVector<float> heights;
	_fill_walkable_heights(in_coord, heights);
	const int side = tile_size + 1;
	for (int z = 0; z < tile_size; z++) {
		for (int x = 0; x < tile_size; x++) {
			const float origin = heights[z * side + x];
			const float east = heights[z * side + x + 1];
			const float south = heights[(z + 1) * side + x];
			const float corner = heights[(z + 1) * side + x + 1];
			// A corner that is NaN or infinite makes the sum not finite.
			if (!Math::is_finite(origin + east + south + corner)) {
				continue;
			}
			const float left = (in_coord.x * tile_size + x) * vertex_spacing;
			const float top = (in_coord.y * tile_size + z) * vertex_spacing;
			const Vector3 a(left, origin, top);
			const Vector3 b(left + vertex_spacing, east, top);
			const Vector3 c(left, south, top + vertex_spacing);
			const Vector3 d(left + vertex_spacing, corner, top + vertex_spacing);
			// Clockwise seen from above, like a mesh. The split matches the draw.
			for (const Vector3 &vertex : { a, b, c, d, c, b }) {
				out_faces.push_back(vertex);
			}
		}
	}
}

// shortcut: ignores the baking box, so a bake reads every painted cell, and a
// tile with no navigation bit is still scanned. Skip tiles outside the box and
// keep a flag on the tile if a large ground bakes slowly.
PackedVector3Array Ground3D::_find_walkable_faces() const {
	PackedVector3Array faces;
	for (const KeyValue<Vector2i, Ref<GroundTile>> &entry : tiles) {
		_add_walkable_faces(entry.key, faces);
	}
	return faces;
}

void Ground3D::navmesh_parse_init() {
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
	if (_navmesh_source_geometry_parser.is_valid()) {
		return;
	}
	_navmesh_source_geometry_parser = NavigationSystem3D::get_singleton()->source_geometry_parser_create();
	NavigationSystem3D::get_singleton()->source_geometry_parser_set_callback(_navmesh_source_geometry_parser, static_callable(&Ground3D::navmesh_parse_source_geometry));
}

void Ground3D::navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg) {
	const Ground3D *ground = Object::cast_to<Ground3D>(in_node_arg);
	if (ground == nullptr) {
		return;
	}
	// The ground is solid to physics, so it counts as a static collider.
	if (in_navigation_mesh->get_parsed_geometry_type() == NavigationMesh::PARSED_GEOMETRY_MESH_INSTANCES || !(ground->collision_layer & in_navigation_mesh->get_collision_mask())) {
		return;
	}
	const PackedVector3Array faces = ground->_find_walkable_faces();
	if (!faces.is_empty()) {
		in_source_geometry_data->add_faces(faces, ground->get_global_transform());
	}
}
#endif // NAVIGATION_SPATIAL_DISABLED

void Ground3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_vertex_spacing", "spacing"), &Ground3D::set_vertex_spacing);
	ClassRegistry::bind_method(D_METHOD("get_vertex_spacing"), &Ground3D::get_vertex_spacing);
	ClassRegistry::bind_method(D_METHOD("set_tile_size", "size"), &Ground3D::set_tile_size);
	ClassRegistry::bind_method(D_METHOD("get_tile_size"), &Ground3D::get_tile_size);
	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "layer"), &Ground3D::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &Ground3D::get_collision_layer);
	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &Ground3D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &Ground3D::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_palette", "palette"), &Ground3D::set_palette);
	ClassRegistry::bind_method(D_METHOD("get_palette"), &Ground3D::get_palette);

	ClassRegistry::bind_method(D_METHOD("set_grass", "grass"), &Ground3D::set_grass);
	ClassRegistry::bind_method(D_METHOD("get_grass"), &Ground3D::get_grass);

	ClassRegistry::bind_method(D_METHOD("add_tile", "coord", "tile"), &Ground3D::add_tile);
	ClassRegistry::bind_method(D_METHOD("remove_tile", "coord"), &Ground3D::remove_tile);
	ClassRegistry::bind_method(D_METHOD("has_tile", "coord"), &Ground3D::has_tile);
	ClassRegistry::bind_method(D_METHOD("get_tile", "coord"), &Ground3D::get_tile);
	ClassRegistry::bind_method(D_METHOD("set_tiles", "tiles"), &Ground3D::set_tiles);
	ClassRegistry::bind_method(D_METHOD("get_tiles"), &Ground3D::get_tiles);
	ClassRegistry::bind_method(D_METHOD("add_prop", "prop"), &Ground3D::add_prop);
	ClassRegistry::bind_method(D_METHOD("remove_prop", "index"), &Ground3D::remove_prop);
	ClassRegistry::bind_method(D_METHOD("set_props", "props"), &Ground3D::set_props);
	ClassRegistry::bind_method(D_METHOD("get_props"), &Ground3D::get_props);
	ClassRegistry::bind_method(D_METHOD("scatter", "prop", "center", "radius", "seed"), &Ground3D::scatter);
	ClassRegistry::bind_method(D_METHOD("erase_props", "prop", "center", "radius"), &Ground3D::erase_props);
	ClassRegistry::bind_method(D_METHOD("get_prop_instances", "coord", "prop"), &Ground3D::get_prop_instances);
	ClassRegistry::bind_method(D_METHOD("set_prop_instances", "coord", "prop", "data"), &Ground3D::set_prop_instances);
	ClassRegistry::bind_method(D_METHOD("get_height_at", "local_xz"), &Ground3D::get_height_at);
	ClassRegistry::bind_method(D_METHOD("get_height_image", "texels"), &Ground3D::get_height_image);
	ClassRegistry::bind_method(D_METHOD("import_height_image", "image", "origin", "range", "stroke"), &Ground3D::import_height_image);
	ClassRegistry::bind_method(D_METHOD("apply_brush", "brush", "center", "stroke"), &Ground3D::apply_brush);
	ClassRegistry::bind_method(D_METHOD("undo_stroke", "stroke"), &Ground3D::undo_stroke);
	ClassRegistry::bind_method(D_METHOD("redo_stroke", "stroke"), &Ground3D::redo_stroke);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "vertex_spacing", PROPERTY_HINT_RANGE, "0.01,16,0.01,or_greater,suffix:m"), "set_vertex_spacing", "get_vertex_spacing");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "palette", PROPERTY_HINT_RESOURCE_TYPE, "GroundPalette"), "set_palette", "get_palette");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "grass", PROPERTY_HINT_RESOURCE_TYPE, "GroundGrass"), "set_grass", "get_grass");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "props", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("GroundProp")), "set_props", "get_props");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tile_size", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_tile_size", "get_tile_size");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "tiles", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_tiles", "get_tiles");
}

Ground3D::Ground3D() {
	set_notify_transform(true);
}
