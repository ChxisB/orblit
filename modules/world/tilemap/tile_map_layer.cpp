/**************************************************************************/
/*  tile_map_layer.cpp                                                    */

#include "tile_map_layer.h"

#include "core/config/engine.h"
#include "core/containers/a_hash_map.h"
#include "core/io/marshalls.h"
#include "core/math/geometry_planar.h"
#include "core/math/random_pcg.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/material.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/stage.h"
#include "scene/ui/control.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_PLANAR_DISABLED
#include "systems/physics_planar/physics_system_planar.h"
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_PLANAR_DISABLED
#include "scene/resources/planar/navigation_mesh_source_geometry_data_planar.h"
#include "systems/navigation_planar/navigation_system_planar.h"
Callable TileMapLayer::_navmesh_source_geometry_parsing_callback;
RID TileMapLayer::_navmesh_source_geometry_parser;
#endif // NAVIGATION_PLANAR_DISABLED

Vector2i TileMapLayer::_coords_to_quadrant_coords(const Vector2i &in_coords, const int in_quadrant_size) const {
	// Negative cells round down, so no quadrant straddles zero.
	const auto floor_divide = [in_quadrant_size](int in_value) {
		return in_value > 0 ? in_value / in_quadrant_size : (in_value - (in_quadrant_size - 1)) / in_quadrant_size;
	};
	return Vector2i(floor_divide(in_coords.x), floor_divide(in_coords.y));
}

// The flips a placed cell adds, packed into its alternative tile number.
struct CellTransform {
	bool flip_h = false;
	bool flip_v = false;
	bool transpose = false;

	explicit CellTransform(int in_alternative_tile) :
			flip_h(in_alternative_tile & TileSetAtlasSource::TRANSFORM_FLIP_H),
			flip_v(in_alternative_tile & TileSetAtlasSource::TRANSFORM_FLIP_V),
			transpose(in_alternative_tile & TileSetAtlasSource::TRANSFORM_TRANSPOSE) {}
};

static Transform2D _translation(const Vector2 &in_offset) {
	Transform2D xform;
	xform.set_origin(in_offset);
	return xform;
}

// The source behind a cell, when it is the wanted kind and still has the tile.
template <typename T>
static T *_find_tile_source(const Ref<TileSet> &in_tile_set, const TileMapCell &in_cell) {
	if (!in_tile_set->has_source(in_cell.source_id)) {
		return nullptr;
	}
	T *source = Object::cast_to<T>(*in_tile_set->get_source(in_cell.source_id));
	if (!source || !source->has_tile(in_cell.get_atlas_coords()) || !source->has_alternative_tile(in_cell.get_atlas_coords(), in_cell.alternative_tile)) {
		return nullptr;
	}
	return source;
}

// A runtime update leaves its own copy of the tile data on the cell.
static const TileData *_tile_data_of(const CellData &in_cell_data, const TileSetAtlasSource *in_source) {
	if (in_cell_data.runtime_tile_data_cache) {
		return in_cell_data.runtime_tile_data_cache;
	}
	return in_source->get_tile_data(in_cell_data.cell.get_atlas_coords(), in_cell_data.cell.alternative_tile);
}

static bool _holds_tiles(SelfList<CellData>::List &in_cells) {
	for (const CellData &cell_data : in_cells) {
		if (cell_data.cell.source_id != TileSet::INVALID_SOURCE) {
			return true;
		}
	}
	return false;
}

// The quadrant at these coordinates, made on first use.
template <typename T>
static Ref<T> _find_or_add_quadrant(HashMap<Vector2i, Ref<T>> &io_map, const Vector2i &in_coords) {
	Ref<T> *found = io_map.getptr(in_coords);
	if (found) {
		return *found;
	}
	Ref<T> quadrant;
	quadrant.instantiate();
	quadrant->quadrant_coords = in_coords;
	io_map[in_coords] = quadrant;
	return quadrant;
}

// Lists a quadrant for rebuild, once.
template <typename T>
static void _mark_stale(T &io_quadrant, typename SelfList<T>::List &io_stale) {
	if (!io_quadrant.dirty_quadrant_list_element.in_list()) {
		io_stale.add(&io_quadrant.dirty_quadrant_list_element);
	}
}

// Moves a cell into its next quadrant, or out of them all when there is none.
// Both quadrants it touches are listed for rebuild.
template <typename T>
static void _move_to_quadrant(SelfList<CellData> &io_element, Ref<T> &io_quadrant, const Ref<T> &in_next, typename SelfList<T>::List &io_stale) {
	if (io_quadrant.is_valid()) {
		_mark_stale(**io_quadrant, io_stale);
	}
	if (io_element.in_list()) {
		io_element.remove_from_list();
	}
	io_quadrant = in_next;
	if (in_next.is_valid()) {
		in_next->cells.add(&io_element);
		_mark_stale(**in_next, io_stale);
	}
}

// Visits every cell after a change to the whole layer, else only the dirty ones.
template <typename F>
void TileMapLayer::_for_changed_cells(bool in_all_cells, F in_visit) {
	if (in_all_cells) {
		for (KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
			in_visit(kv.value);
		}
	} else {
		for (CellData &cell_data : dirty.cell_list) {
			in_visit(cell_data);
		}
	}
}

bool TileMapLayer::_is_dirty(std::initializer_list<DirtyFlags> in_flags) const {
	for (const DirtyFlags flag : in_flags) {
		if (dirty.flags[flag]) {
			return true;
		}
	}
	return false;
}

#ifdef DEBUG_ENABLED
/* Debug. */
constexpr int TILE_MAP_DEBUG_QUADRANT_SIZE = 16;

// Shapes show when forced on, or by default when the running game asks.
static bool _is_debug_shown(TileMapLayer::DebugVisibilityMode in_mode, bool in_by_default) {
	switch (in_mode) {
		case TileMapLayer::DEBUG_VISIBILITY_MODE_FORCE_SHOW:
			return true;
		case TileMapLayer::DEBUG_VISIBILITY_MODE_FORCE_HIDE:
			return false;
		default:
			return in_by_default;
	}
}

static void _free_debug_quadrant(const DebugQuadrant &in_quadrant) {
	for (const RID &rid : { in_quadrant.canvas_item, in_quadrant.physics_mesh }) {
		if (rid.is_valid()) {
			RenderingSystem::get_singleton()->free_rid(rid);
		}
	}
}

void TileMapLayer::_debug_update(bool in_force_cleanup) {
	if (in_force_cleanup || !enabled || tile_set.is_null() || !is_visible_in_stage()) {
		if (!_debug_was_cleaned_up) {
			_debug_clear_quadrants();
		}
		return;
	}

	bool all_cells = _debug_was_cleaned_up;
	for (const bool flag : dirty.flags) {
		all_cells = all_cells || flag;
	}

	const HashSet<Vector2i> stale = _debug_list_quadrants(all_cells);
	for (const Vector2i &quadrant_coords : stale) {
		_find_or_add_quadrant(debug_quadrant_map, quadrant_coords);
	}
	_debug_add_cells(all_cells);
	for (const Vector2i &quadrant_coords : stale) {
		_debug_redraw_quadrant(quadrant_coords);
	}
	_debug_was_cleaned_up = false;
}

void TileMapLayer::_debug_clear_quadrants() {
	for (const KeyValue<Vector2i, Ref<DebugQuadrant>> &kv : debug_quadrant_map) {
		_free_debug_quadrant(**kv.value);
	}
	debug_quadrant_map.clear();
	_debug_was_cleaned_up = true;
}

HashSet<Vector2i> TileMapLayer::_debug_list_quadrants(bool in_all_cells) {
	HashSet<Vector2i> listed;
	_for_changed_cells(in_all_cells, [this, &listed](CellData &io_cell_data) {
		listed.insert(_coords_to_quadrant_coords(io_cell_data.coords, TILE_MAP_DEBUG_QUADRANT_SIZE));
#ifndef PHYSICS_PLANAR_DISABLED
		// Physics quadrants are drawn from their origin.
		const Vector2i origin = _coords_to_quadrant_coords(io_cell_data.coords, physics_quadrant_size) * physics_quadrant_size;
		listed.insert(_coords_to_quadrant_coords(origin, TILE_MAP_DEBUG_QUADRANT_SIZE));
#endif // PHYSICS_PLANAR_DISABLED
	});
	return listed;
}

void TileMapLayer::_debug_add_cells(bool in_all_cells) {
	_for_changed_cells(in_all_cells, [this](CellData &io_cell_data) {
		const Ref<DebugQuadrant> &quadrant = debug_quadrant_map[_coords_to_quadrant_coords(io_cell_data.coords, TILE_MAP_DEBUG_QUADRANT_SIZE)];
		if (!io_cell_data.debug_quadrant_list_element.in_list()) {
			quadrant->cells.add(&io_cell_data.debug_quadrant_list_element);
		}
	});
}

void TileMapLayer::_debug_redraw_quadrant(const Vector2i &in_quadrant_coords) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const Ref<DebugQuadrant> quadrant = debug_quadrant_map[in_quadrant_coords];

	RID &quadrant_item = quadrant->canvas_item;
	if (quadrant_item.is_valid()) {
		rs->canvas_item_clear(quadrant_item);
	} else {
		quadrant_item = rs->canvas_item_create();
		if (is_inside_stage() && get_stage()->is_physics_interpolation_enabled() && !is_physics_interpolated()) {
			rs->canvas_item_set_interpolated(quadrant_item, false);
		}
		rs->canvas_item_set_z_index(quadrant_item, RenderingSystemEnums::CANVAS_ITEM_Z_MAX - 1);
		rs->canvas_item_set_parent(quadrant_item, get_canvas_item());
	}
	const Vector2 quadrant_pos = tile_set->map_to_local(quadrant->quadrant_coords * TILE_MAP_DEBUG_QUADRANT_SIZE);
	rs->canvas_item_set_transform(quadrant_item, Transform2D(0, quadrant_pos));

#ifndef PHYSICS_PLANAR_DISABLED
	_physics_draw_quadrant_debug(quadrant_item, **quadrant);
#endif // PHYSICS_PLANAR_DISABLED
	for (const CellData &cell_data : quadrant->cells) {
		if (cell_data.cell.source_id == TileSet::INVALID_SOURCE) {
			continue;
		}
		_rendering_draw_cell_debug(quadrant_item, quadrant_pos, cell_data);
#ifndef NAVIGATION_PLANAR_DISABLED
		_navigation_draw_cell_debug(quadrant_item, quadrant_pos, cell_data);
#endif // NAVIGATION_PLANAR_DISABLED
		_scenes_draw_cell_debug(quadrant_item, quadrant_pos, cell_data);
		quadrant->drawn_to = true;
	}

	if (!quadrant->drawn_to) {
		_free_debug_quadrant(**quadrant);
		debug_quadrant_map.erase(in_quadrant_coords);
	}
}

void TileMapLayer::_physics_debug_changed() {
#ifndef PHYSICS_PLANAR_DISABLED
	_queue_dirty(DIRTY_FLAGS_LAYER_COLLISION_VISIBILITY_MODE);
#endif
}
#endif // DEBUG_ENABLED

Color TileMapLayer::_highlight_color(const Color &in_modulate) const {
	if (highlight_mode == HIGHLIGHT_MODE_DEFAULT) {
		return in_modulate;
	}
	// Layers above the selected one also fade, so it shows through them.
	Color color = in_modulate.darkened(0.5);
	if (highlight_mode == HIGHLIGHT_MODE_ABOVE) {
		color.a *= 0.3;
	}
	return color;
}

/* Rendering. */

// Orders quadrants the way their cells have to draw.
struct QuadrantDrawOrder {
	_ALWAYS_INLINE_ bool operator()(const Pair<Vector2, const RenderingQuadrant *> &in_a_arg, const Pair<Vector2, const RenderingQuadrant *> &in_b_arg) const {
		return RenderingQuadrant::CoordsWorldComparator()(in_a_arg.first, in_b_arg.first);
	}
};

static void _free_canvas_items(const List<RID> &in_canvas_items) {
	for (const RID &item : in_canvas_items) {
		if (item.is_valid()) {
			RenderingSystem::get_singleton()->free_rid(item);
		}
	}
}

static void _reset_interpolation(const List<RID> &in_canvas_items) {
	for (const RID &item : in_canvas_items) {
		if (item.is_valid()) {
			RenderingSystem::get_singleton()->canvas_item_reset_physics_interpolation(item);
		}
	}
}

void TileMapLayer::_rendering_update(bool in_force_cleanup) {
	const bool forced_cleanup = in_force_cleanup || !enabled || tile_set.is_null() || !is_visible_in_stage();
	if (forced_cleanup && _rendering_was_cleaned_up) {
		return;
	}

	Color layer_modulate = get_self_modulate();
#ifdef TOOLS_ENABLED
	if (!forced_cleanup) {
		layer_modulate = _highlight_color(layer_modulate);
		RenderingSystem::get_singleton()->canvas_item_set_self_modulate(get_canvas_item(), layer_modulate);
	}
#endif // TOOLS_ENABLED

	// Quadrants are keyed by row position when y sorting, else by block of cells.
	const bool shape_changed = _is_dirty({ DIRTY_FLAGS_LAYER_Y_SORT_ENABLED, DIRTY_FLAGS_TILE_SET }) ||
			(is_y_sort_enabled() ? _is_dirty({ DIRTY_FLAGS_LAYER_Y_SORT_ORIGIN, DIRTY_FLAGS_LAYER_X_DRAW_ORDER_REVERSED, DIRTY_FLAGS_LAYER_LOCAL_TRANSFORM }) : dirty.flags[DIRTY_FLAGS_LAYER_RENDERING_QUADRANT_SIZE]);
	if (!_rendering_was_cleaned_up && (forced_cleanup || shape_changed)) {
		_rendering_clear_quadrants();
	}

	if (!forced_cleanup) {
		_rendering_redraw_quadrants(layer_modulate);
		_rendering_assign_draw_order();
		if (_is_dirty({ DIRTY_FLAGS_LAYER_LIGHT_MASK, DIRTY_FLAGS_LAYER_TEXTURE_FILTER, DIRTY_FLAGS_LAYER_TEXTURE_REPEAT, DIRTY_FLAGS_LAYER_SELF_MODULATE, DIRTY_FLAGS_LAYER_HIGHLIGHT_MODE })) {
			_rendering_apply_look(layer_modulate);
		}
	}

	_rendering_was_cleaned_up = forced_cleanup;
	_rendering_update_occluders(forced_cleanup || !occlusion_enabled);
}

void TileMapLayer::_rendering_apply_look(const Color &in_modulate) const {
	for (const KeyValue<Vector2i, Ref<RenderingQuadrant>> &kv : rendering_quadrant_map) {
		for (const RID &item : kv.value->canvas_items) {
			_rendering_set_item_look(item, in_modulate);
		}
	}
}

void TileMapLayer::_rendering_clear_quadrants() {
	for (const KeyValue<Vector2i, Ref<RenderingQuadrant>> &kv : rendering_quadrant_map) {
		_free_canvas_items(kv.value->canvas_items);
		kv.value->cells.clear();
	}
	rendering_quadrant_map.clear();
	_rendering_was_cleaned_up = true;
}

void TileMapLayer::_rendering_redraw_quadrants(const Color &in_modulate) {
	SelfList<RenderingQuadrant>::List stale;
	const bool all_cells = _is_dirty({ DIRTY_FLAGS_TILE_SET, DIRTY_FLAGS_LAYER_IN_TREE }) || _rendering_was_cleaned_up;
	_for_changed_cells(all_cells, [this, &stale](CellData &io_cell_data) {
		_rendering_quadrants_update_cell(io_cell_data, stale);
	});

	for (SelfList<RenderingQuadrant> *element = stale.first(); element;) {
		SelfList<RenderingQuadrant> *next = element->next(); // The quadrant may die below.
		const Ref<RenderingQuadrant> quadrant = element->self();
		if (_holds_tiles(quadrant->cells)) {
			_rendering_redraw_quadrant(**quadrant, in_modulate);
		} else {
			_free_canvas_items(quadrant->canvas_items);
			quadrant->cells.clear();
			rendering_quadrant_map.erase(quadrant->quadrant_coords);
		}
		element = next;
	}
	stale.clear();
}

void TileMapLayer::_rendering_redraw_quadrant(RenderingQuadrant &io_quadrant, const Color &in_modulate) {
	_free_canvas_items(io_quadrant.canvas_items);
	io_quadrant.canvas_items.clear();
	if (is_y_sort_enabled() && x_draw_order_reversed) {
		io_quadrant.cells.sort_custom<CellDataYSortedXReversedComparator>();
	} else {
		io_quadrant.cells.sort();
	}

	// Cells in a run share a canvas item while material and z index match.
	RID quadrant_item;
	Ref<Material> shader_material;
	int item_z = 0;
	for (const CellData &cell_data : io_quadrant.cells) {
		const TileMapCell &cell = cell_data.cell;
		TileSetAtlasSource *source = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(cell.source_id));
		const TileData *tile_data = _tile_data_of(cell_data, source);
		if (quadrant_item == RID() || shader_material != tile_data->get_material() || item_z != tile_data->get_z_index()) {
			shader_material = tile_data->get_material();
			item_z = tile_data->get_z_index();
			quadrant_item = _rendering_add_canvas_item(io_quadrant, shader_material, item_z, in_modulate);
		}

		const Vector2 local_pos = tile_set->map_to_local(cell_data.coords);
		real_t animation_offset = 0.0;
		if (source->get_tile_animation_mode(cell.get_atlas_coords()) != TileSetAtlasSource::TILE_ANIMATION_MODE_DEFAULT) {
			// Seeded by position and layer, so the offset survives a redraw.
			const Array seed = { local_pos, get_instance_id() };
			animation_offset = RandomPCG(seed.hash()).randf();
		}
		draw_tile(quadrant_item, local_pos - io_quadrant.canvas_items_position, tile_set, cell.source_id, cell.get_atlas_coords(), cell.alternative_tile, -1, tile_data, animation_offset);
	}

	if (is_physics_interpolated_and_enabled() && is_visible_in_stage()) {
		_reset_interpolation(io_quadrant.canvas_items);
	}
}

RID TileMapLayer::_rendering_add_canvas_item(RenderingQuadrant &io_quadrant, const Ref<Material> &in_material, int in_z_index, const Color &in_modulate) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const RID item = rs->canvas_item_create();
	if (Stage::is_fti_enabled() && !is_physics_interpolated()) {
		rs->canvas_item_set_interpolated(item, false);
	}
	if (in_material.is_valid()) {
		rs->canvas_item_set_material(item, in_material->get_rid());
	}
	rs->canvas_item_set_parent(item, get_canvas_item());
	rs->canvas_item_set_use_parent_material(item, in_material.is_null());
	rs->canvas_item_set_transform(item, Transform2D(0, io_quadrant.canvas_items_position));
	rs->canvas_item_set_z_as_relative_to_parent(item, true);
	rs->canvas_item_set_z_index(item, in_z_index);
	_rendering_set_item_look(item, in_modulate);
	io_quadrant.canvas_items.push_back(item);
	return item;
}

// The settings every canvas item copies from the layer.
void TileMapLayer::_rendering_set_item_look(const RID &in_canvas_item, const Color &in_modulate) const {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	rs->canvas_item_set_light_mask(in_canvas_item, get_light_mask());
	rs->canvas_item_set_self_modulate(in_canvas_item, in_modulate);
	rs->canvas_item_set_default_texture_filter(in_canvas_item, RenderingSystemEnums::CanvasItemTextureFilter(get_texture_filter_in_tree()));
	rs->canvas_item_set_default_texture_repeat(in_canvas_item, RenderingSystemEnums::CanvasItemTextureRepeat(get_texture_repeat_in_tree()));
}

void TileMapLayer::_rendering_assign_draw_order() {
	LocalVector<Pair<Vector2, const RenderingQuadrant *>> ordered;
	ordered.reserve(rendering_quadrant_map.size());
	for (const KeyValue<Vector2i, Ref<RenderingQuadrant>> &kv : rendering_quadrant_map) {
		ordered.push_back(Pair<Vector2, const RenderingQuadrant *>(tile_set->map_to_local(kv.value->quadrant_coords), *kv.value));
	}
	ordered.sort_custom<QuadrantDrawOrder>();

	int index = INT32_MIN; // Tiles always draw below the layer's children.
	for (const Pair<Vector2, const RenderingQuadrant *> &entry : ordered) {
		for (const RID &item : entry.second->canvas_items) {
			RenderingSystem::get_singleton()->canvas_item_set_draw_index(item, index++);
		}
	}
}

void TileMapLayer::_rendering_update_occluders(bool in_cleanup) {
	if (in_cleanup && _occlusion_was_cleaned_up) {
		return;
	}
	if (in_cleanup) {
		for (KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
			_rendering_occluders_clear_cell(kv.value);
		}
	} else {
		_for_changed_cells(_occlusion_was_cleaned_up || dirty.flags[DIRTY_FLAGS_TILE_SET], [this](CellData &io_cell_data) {
			_rendering_occluders_update_cell(io_cell_data);
		});
	}
	_occlusion_was_cleaned_up = in_cleanup;
}

template <typename F>
static void _for_each_occluder(const CellData &in_cell_data, F in_visit) {
	for (const LocalVector<RID> &layer : in_cell_data.occluders) {
		for (const RID &occluder : layer) {
			if (occluder.is_valid()) {
				in_visit(occluder);
			}
		}
	}
}

void TileMapLayer::_rendering_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSFORM_CHANGED:
		case NOTIFICATION_ENTER_CANVAS:
		case NOTIFICATION_VISIBILITY_CHANGED:
			_rendering_place_occluders();
			break;
		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION:
			if (is_physics_interpolated_and_enabled() && is_visible_in_stage()) {
				for (const KeyValue<Vector2i, Ref<RenderingQuadrant>> &kv : rendering_quadrant_map) {
					_reset_interpolation(kv.value->canvas_items);
				}
			}
			break;
	}
}

void TileMapLayer::_rendering_place_occluders() {
	if (tile_set.is_null()) {
		return;
	}
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const Transform2D layer_xform = get_global_transform();
	for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		_for_each_occluder(kv.value, [&](const RID &in_occluder) {
			rs->canvas_light_occluder_attach_to_canvas(in_occluder, get_canvas());
			rs->canvas_light_occluder_set_transform(in_occluder, layer_xform * Transform2D(0, tile_set->map_to_local(kv.key)));
		});
	}
}

void TileMapLayer::_rendering_quadrants_update_cell(CellData &out_cell_data, SelfList<RenderingQuadrant>::List &out_dirty_rendering_quadrant_list) {
	Ref<RenderingQuadrant> quadrant;
	const TileSetAtlasSource *source = _find_tile_source<TileSetAtlasSource>(tile_set, out_cell_data.cell);
	if (source) {
		quadrant = _rendering_quadrant_for(out_cell_data.coords, _tile_data_of(out_cell_data, source)->get_y_sort_origin());
	}
	_move_to_quadrant(out_cell_data.rendering_quadrant_list_element, out_cell_data.rendering_quadrant, quadrant, out_dirty_rendering_quadrant_list);
}

Ref<RenderingQuadrant> TileMapLayer::_rendering_quadrant_for(const Vector2i &in_coords, int in_tile_y_sort_origin) {
	Vector2i quadrant_coords;
	Vector2 at;
	if (is_y_sort_enabled()) {
		// One quadrant per row height, so rows sort against other nodes.
		at = Vector2(0, tile_set->map_to_local(in_coords).y + in_tile_y_sort_origin + y_sort_origin);
		quadrant_coords = at * 100;
	} else {
		quadrant_coords = _coords_to_quadrant_coords(in_coords, rendering_quadrant_size);
		at = tile_set->map_to_local(rendering_quadrant_size * quadrant_coords);
	}
	const bool is_new = !rendering_quadrant_map.has(quadrant_coords);
	const Ref<RenderingQuadrant> quadrant = _find_or_add_quadrant(rendering_quadrant_map, quadrant_coords);
	if (is_new) {
		quadrant->canvas_items_position = at;
	}
	return quadrant;
}

// Frees the occluders past the new size before dropping them.
static void _resize_occluders(LocalVector<RID> &io_occluders, uint32_t in_size) {
	for (uint32_t i = in_size; i < io_occluders.size(); i++) {
		if (io_occluders[i].is_valid()) {
			RenderingSystem::get_singleton()->free_rid(io_occluders[i]);
		}
	}
	io_occluders.resize(in_size);
}

void TileMapLayer::_rendering_occluders_clear_cell(CellData &out_cell_data) {
	for (LocalVector<RID> &layer : out_cell_data.occluders) {
		_resize_occluders(layer, 0);
	}
	out_cell_data.occluders.clear();
}

void TileMapLayer::_rendering_occluders_update_cell(CellData &out_cell_data) {
	const uint32_t layer_count = tile_set->get_occlusion_layers_count();
	for (uint32_t i = layer_count; i < out_cell_data.occluders.size(); i++) {
		_resize_occluders(out_cell_data.occluders[i], 0);
	}
	out_cell_data.occluders.resize(layer_count);

	const TileSetAtlasSource *source = _find_tile_source<TileSetAtlasSource>(tile_set, out_cell_data.cell);
	if (!source) {
		_rendering_occluders_clear_cell(out_cell_data);
		return;
	}
	const TileData *tile_data = _tile_data_of(out_cell_data, source);
	for (uint32_t layer = 0; layer < layer_count; layer++) {
		_rendering_occluders_update_layer(out_cell_data, tile_data, layer);
	}
}

void TileMapLayer::_rendering_occluders_update_layer(CellData &io_cell_data, const TileData *in_tile_data, uint32_t in_layer) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const CellTransform cell(io_cell_data.cell.alternative_tile);
	LocalVector<RID> &occluders = io_cell_data.occluders[in_layer];
	_resize_occluders(occluders, in_tile_data->get_occluder_polygons_count(in_layer));

	for (uint32_t i = 0; i < occluders.size(); i++) {
		RID &occluder = occluders[i];
		if (in_tile_data->get_occluder_polygon(in_layer, i).is_null()) {
			if (occluder.is_valid()) {
				rs->free_rid(occluder);
				occluder = RID();
			}
			continue;
		}
		if (!occluder.is_valid()) {
			occluder = rs->canvas_light_occluder_create();
			if (Stage::is_fti_enabled() && !is_physics_interpolated()) {
				rs->canvas_light_occluder_set_interpolated(occluder, false);
			}
		}
		rs->canvas_light_occluder_set_transform(occluder, get_global_transform() * _translation(tile_set->map_to_local(io_cell_data.coords)));
		rs->canvas_light_occluder_set_polygon(occluder, in_tile_data->get_occluder_polygon(in_layer, i, cell.flip_h, cell.flip_v, cell.transpose)->get_rid());
		rs->canvas_light_occluder_attach_to_canvas(occluder, get_canvas());
		rs->canvas_light_occluder_set_light_mask(occluder, tile_set->get_occlusion_layer_light_mask(in_layer));
		rs->canvas_light_occluder_set_as_sdf_collision(occluder, tile_set->get_occlusion_layer_sdf_collision(in_layer));
	}
}

#ifdef DEBUG_ENABLED
// A dot colored by the tile's identity, for a tile with nothing else to show.
void TileMapLayer::_draw_placeholder_dot(const RID &in_canvas_item, const Vector2 &in_offset, const Array &in_identity) const {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const uint32_t hash = RandomPCG(in_identity.hash()).rand();
	const Color color = Color::from_hsv(
			(float)((hash >> 24) & 0xFF) / 256.0,
			Math::lerp(0.5, 1.0, (float)((hash >> 16) & 0xFF) / 256.0),
			Math::lerp(0.5, 1.0, (float)((hash >> 8) & 0xFF) / 256.0),
			0.8);
	const Size2i tile_size = tile_set->get_tile_size();
	rs->canvas_item_add_set_transform(in_canvas_item, _translation(in_offset));
	rs->canvas_item_add_circle(in_canvas_item, Vector2(), MIN(tile_size.x, tile_size.y) / 4.0, color);
}

void TileMapLayer::_rendering_draw_cell_debug(const RID &in_canvas_item, const Vector2 &in_quadrant_pos, const CellData &out_cell_data) {
	RETURN_IF(tile_set.is_null());
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const TileMapCell &cell = out_cell_data.cell;
	const TileSetAtlasSource *source = _find_tile_source<TileSetAtlasSource>(tile_set, cell);
	if (!source) {
		return;
	}
	// Only a tile with no texture behind it needs a stand in.
	const Vector2i grid_size = source->get_atlas_grid_size();
	const Vector2i atlas_coords = cell.get_atlas_coords();
	if (source->get_runtime_texture().is_null() || atlas_coords.x >= grid_size.x || atlas_coords.y >= grid_size.y) {
		_draw_placeholder_dot(in_canvas_item, tile_set->map_to_local(out_cell_data.coords) - in_quadrant_pos, Array{ cell.source_id, atlas_coords, cell.alternative_tile });
	}
}
#endif // DEBUG_ENABLED

/* Physics. */

#ifndef PHYSICS_PLANAR_DISABLED
static PS2DE::BodyMode _body_mode(bool in_kinematic) {
	return in_kinematic ? PS2DE::BODY_MODE_KINEMATIC : PS2DE::BODY_MODE_STATIC;
}

// Calls in_visit with every body and the coordinates of its quadrant.
template <typename F>
void TileMapLayer::_for_each_body(F in_visit) const {
	for (const KeyValue<Vector2i, Ref<PhysicsQuadrant>> &kv : physics_quadrant_map) {
		for (const KeyValue<PhysicsQuadrant::PhysicsBodyKey, PhysicsQuadrant::PhysicsBodyValue> &body : kv.value->bodies) {
			in_visit(kv.key, body.value.body);
		}
	}
}

void TileMapLayer::_physics_update(bool in_force_cleanup) {
	const bool forced_cleanup = in_force_cleanup || !enabled || !collision_enabled || !is_inside_stage() || tile_set.is_null();
	if (forced_cleanup && _physics_was_cleaned_up) {
		return;
	}
	if (!_physics_was_cleaned_up && (forced_cleanup || _is_dirty({ DIRTY_FLAGS_TILE_SET, DIRTY_FLAGS_LAYER_PHYSICS_QUADRANT_SIZE }))) {
		_physics_clear_quadrants();
	}
	if (!forced_cleanup) {
		_physics_rebuild_dirty_quadrants();
		if (dirty.flags[DIRTY_FLAGS_LAYER_USE_KINEMATIC_BODIES]) {
			const PS2DE::BodyMode mode = _body_mode(use_kinematic_bodies);
			_for_each_body([mode](const Vector2i &, const RID &in_body) {
				PhysicsSystem2D::get_singleton()->body_set_mode(in_body, mode);
			});
		}
	}
	_physics_was_cleaned_up = forced_cleanup;
}

void TileMapLayer::_physics_clear_quadrants() {
	for (const KeyValue<Vector2i, Ref<PhysicsQuadrant>> &kv : physics_quadrant_map) {
		_physics_free_bodies(**kv.value);
		kv.value->cells.clear();
	}
	physics_quadrant_map.clear();
	_physics_was_cleaned_up = true;
}

void TileMapLayer::_physics_free_bodies(PhysicsQuadrant &io_quadrant) {
	for (const KeyValue<PhysicsQuadrant::PhysicsBodyKey, PhysicsQuadrant::PhysicsBodyValue> &kv : io_quadrant.bodies) {
		if (kv.value.body.is_valid()) {
			bodies_coords.erase(kv.value.body);
			PhysicsSystem2D::get_singleton()->free_rid(kv.value.body);
		}
	}
	io_quadrant.bodies.clear();
}

void TileMapLayer::_physics_rebuild_dirty_quadrants() {
	SelfList<PhysicsQuadrant>::List stale;
	_for_changed_cells(dirty.flags[DIRTY_FLAGS_LAYER_IN_TREE] || _physics_was_cleaned_up, [this, &stale](CellData &io_cell_data) {
		_physics_quadrants_update_cell(io_cell_data, stale);
	});

	for (SelfList<PhysicsQuadrant> *element = stale.first(); element;) {
		SelfList<PhysicsQuadrant> *next = element->next(); // The quadrant may die below.
		const Ref<PhysicsQuadrant> quadrant = element->self();
		_physics_free_bodies(**quadrant);
		if (_holds_tiles(quadrant->cells)) {
			quadrant->shapes.clear();
			_physics_build_bodies(**quadrant);
		} else {
			quadrant->cells.clear();
			physics_quadrant_map.erase(quadrant->quadrant_coords);
		}
		element = next;
	}
	stale.clear();
}

// Cells that agree on layer, velocity and one way settings share a body, and
// their polygons merge into as few shapes as possible.
void TileMapLayer::_physics_build_bodies(PhysicsQuadrant &io_quadrant) {
	for (uint32_t layer = 0; layer < (uint32_t)tile_set->get_physics_layers_count(); layer++) {
		for (const CellData &cell_data : io_quadrant.cells) {
			_physics_collect_cell(io_quadrant, cell_data, layer);
		}
	}
	for (const KeyValue<PhysicsQuadrant::PhysicsBodyKey, PhysicsQuadrant::PhysicsBodyValue> &kv : io_quadrant.bodies) {
		_physics_add_shapes(io_quadrant, kv.key, kv.value);
	}
}

void TileMapLayer::_physics_collect_cell(PhysicsQuadrant &io_quadrant, const CellData &in_cell_data, uint32_t in_layer) {
	const TileSetAtlasSource *source = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(in_cell_data.cell.source_id));
	const TileData *tile_data = _tile_data_of(in_cell_data, source);
	const CellTransform cell(in_cell_data.cell.alternative_tile);
	const Vector2 quadrant_origin = tile_set->map_to_local(io_quadrant.quadrant_coords);

	for (int polygon = 0; polygon < tile_data->get_collision_polygons_count(in_layer); polygon++) {
		PhysicsQuadrant::PhysicsBodyKey key;
		key.physics_layer = in_layer;
		key.linear_velocity = tile_data->get_constant_linear_velocity(in_layer);
		key.angular_velocity = tile_data->get_constant_angular_velocity(in_layer);
		key.one_way_collision = tile_data->is_collision_polygon_one_way(in_layer, polygon);
		key.one_way_collision_margin = tile_data->get_collision_polygon_one_way_margin(in_layer, polygon);
		key.y_origin = tile_set->map_to_local(in_cell_data.coords).y;
		if (!io_quadrant.bodies.has(key)) {
			_physics_add_body(io_quadrant, key);
		}

		for (int shape = 0; shape < tile_data->get_collision_polygon_shapes_count(in_layer, polygon); shape++) {
			Vector<Vector2> points = tile_data->get_collision_polygon_shape(in_layer, polygon, shape, cell.flip_h, cell.flip_v, cell.transpose)->get_points();
			for (int i = 0; i < points.size(); i++) {
				points.set(i, points[i] + tile_set->map_to_local(in_cell_data.coords) - quadrant_origin);
			}
			io_quadrant.bodies[key].polygons.push_back(points);
		}
	}
}

void TileMapLayer::_physics_add_body(PhysicsQuadrant &io_quadrant, const PhysicsQuadrant::PhysicsBodyKey &in_key) {
	PhysicsSystem2D *ps = PhysicsSystem2D::get_singleton();
	const RID body = ps->body_create();
	io_quadrant.bodies[in_key].body = body;
	bodies_coords[body] = io_quadrant.quadrant_coords;

	ps->body_set_mode(body, _body_mode(use_kinematic_bodies));
	ps->body_set_space(body, get_world_2d()->get_space());
	ps->body_set_state(body, PS2DE::BODY_STATE_TRANSFORM, get_global_transform() * _translation(tile_set->map_to_local(io_quadrant.quadrant_coords)));
	ps->body_attach_object_instance_id(body, get_instance_id());
	ps->body_set_collision_layer(body, tile_set->get_physics_layer_collision_layer(in_key.physics_layer));
	ps->body_set_collision_mask(body, tile_set->get_physics_layer_collision_mask(in_key.physics_layer));
	ps->body_set_pickable(body, false);
	ps->body_set_state(body, PS2DE::BODY_STATE_LINEAR_VELOCITY, in_key.linear_velocity);
	ps->body_set_state(body, PS2DE::BODY_STATE_ANGULAR_VELOCITY, in_key.angular_velocity);

	const Ref<PhysicsMaterial> shader_material = tile_set->get_physics_layer_physics_material(in_key.physics_layer);
	ps->body_set_param(body, PS2DE::BODY_PARAM_BOUNCE, shader_material.is_valid() ? shader_material->computed_bounce() : 0);
	ps->body_set_param(body, PS2DE::BODY_PARAM_FRICTION, shader_material.is_valid() ? shader_material->computed_friction() : 1);
}

void TileMapLayer::_physics_add_shapes(PhysicsQuadrant &io_quadrant, const PhysicsQuadrant::PhysicsBodyKey &in_key, const PhysicsQuadrant::PhysicsBodyValue &in_body) {
	PhysicsSystem2D *ps = PhysicsSystem2D::get_singleton();
	Vector<Vector<Vector2>> outlines;
	Vector<Vector<Vector2>> holes;
	Geometry2D::merge_many_polygons(in_body.polygons, outlines, holes);
	const Vector<Vector<Vector2>> convex_parts = Geometry2D::decompose_many_polygons_in_convex(outlines, holes);

	int shape_index = 0;
	for (const Vector<Vector2> &points : convex_parts) {
		Ref<ConvexPolygonShape2D> shape;
		shape.instantiate();
		shape->set_points(points);
		ps->body_add_shape(in_body.body, shape->get_rid());
		ps->body_set_shape_as_one_way_collision(in_body.body, shape_index++, in_key.one_way_collision, in_key.one_way_collision_margin);
		io_quadrant.shapes.push_back(shape);
	}
}

void TileMapLayer::_physics_quadrants_update_cell(CellData &out_cell_data, SelfList<PhysicsQuadrant>::List &out_dirty_physics_quadrant_list) {
	Ref<PhysicsQuadrant> quadrant;
	if (_find_tile_source<TileSetAtlasSource>(tile_set, out_cell_data.cell)) {
		quadrant = _find_or_add_quadrant(physics_quadrant_map, _coords_to_quadrant_coords(out_cell_data.coords, physics_quadrant_size));
	}
	_move_to_quadrant(out_cell_data.physics_quadrant_list_element, out_cell_data.physics_quadrant, quadrant, out_dirty_physics_quadrant_list);
}

void TileMapLayer::_physics_notification(int in_what) {
	// Asked on every notification, which also re-arms the transform ones.
	const Transform2D layer_xform = get_global_transform();
	PhysicsSystem2D *ps = PhysicsSystem2D::get_singleton();

	if (in_what == NOTIFICATION_TRANSFORM_CHANGED && is_inside_stage() && tile_set.is_valid()) {
		_for_each_body([&](const Vector2i &in_coords, const RID &in_body) {
			ps->body_set_state(in_body, PS2DE::BODY_STATE_TRANSFORM, layer_xform * Transform2D(0, tile_set->map_to_local(in_coords)));
		});
	} else if (in_what == NOTIFICATION_ENTER_STAGE && is_inside_stage()) {
		// Entering under another viewport changes the physics space.
		const RID space = get_world_2d()->get_space();
		_for_each_body([&](const Vector2i &, const RID &in_body) {
			ps->body_set_space(in_body, space);
		});
	}
}

#ifdef DEBUG_ENABLED
// Buffers for one physics quadrant's debug mesh, reused from one to the next.
struct DebugMeshData {
	LocalVector<Vector2> face_vertices;
	LocalVector<Color> face_colors;
	LocalVector<int32_t> face_indices;
	LocalVector<Vector2> line_vertices;
	LocalVector<Color> line_colors;
	AHashMap<Vector2, int> face_vertex_ids;

	// Keeps the memory.
	void clear() {
		face_vertices.clear();
		face_colors.clear();
		face_indices.clear();
		line_vertices.clear();
		line_colors.clear();
		face_vertex_ids.clear();
	}

	int face_vertex_id(const Vector2 &in_vertex, const Color &in_color) {
		AHashMap<Vector2, int>::Iterator found = face_vertex_ids.find(in_vertex);
		if (found) {
			return found->value;
		}
		const int id = face_vertex_ids.size();
		face_vertex_ids.insert(in_vertex, id);
		face_vertices.push_back(in_vertex);
		face_colors.push_back(in_color);
		return id;
	}

	// Outlines a convex polygon and fills it with a triangle fan.
	void add_polygon(const Vector<Vector2> &in_points, const Color &in_face_color) {
		const Color line_color = in_face_color.lightened(0.2);
		Vector2 previous_point = in_points[in_points.size() - 1];
		for (const Vector2 &point : in_points) {
			line_vertices.push_back(previous_point);
			line_vertices.push_back(point);
			line_colors.push_back(line_color);
			line_colors.push_back(line_color);
			previous_point = point;
		}

		const int anchor = face_vertex_id(in_points[0], in_face_color);
		int previous = face_vertex_id(in_points[1], in_face_color);
		for (int i = 2; i < in_points.size(); i++) {
			const int current = face_vertex_id(in_points[i], in_face_color);
			face_indices.push_back(anchor);
			face_indices.push_back(previous);
			face_indices.push_back(current);
			previous = current;
		}
	}
};

static void _add_debug_surfaces(const RID &in_mesh, const DebugMeshData &in_data) {
	if (in_data.face_indices.size() <= 2) {
		return;
	}
	RenderingSystem *rs = RenderingSystem::get_singleton();
	Array faces;
	faces.resize(RenderingSystemEnums::ARRAY_MAX);
	faces[RenderingSystemEnums::ARRAY_VERTEX] = Vector<Vector2>(in_data.face_vertices);
	faces[RenderingSystemEnums::ARRAY_INDEX] = Vector<int32_t>(in_data.face_indices);
	faces[RenderingSystemEnums::ARRAY_COLOR] = Vector<Color>(in_data.face_colors);
	rs->mesh_add_surface_from_arrays(in_mesh, RenderingSystemEnums::PRIMITIVE_TRIANGLES, faces, Array(), Dictionary(), RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);

	Array lines;
	lines.resize(RenderingSystemEnums::ARRAY_MAX);
	lines[RenderingSystemEnums::ARRAY_VERTEX] = Vector<Vector2>(in_data.line_vertices);
	lines[RenderingSystemEnums::ARRAY_COLOR] = Vector<Color>(in_data.line_colors);
	rs->mesh_add_surface_from_arrays(in_mesh, RenderingSystemEnums::PRIMITIVE_LINES, lines, Array(), Dictionary(), RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);
}

void TileMapLayer::_physics_draw_quadrant_debug(const RID &in_canvas_item, DebugQuadrant &out_debug_quadrant) {
	RETURN_IF(tile_set.is_null());
	if (!get_stage() || !_is_debug_shown(collision_visibility_mode, !Engine::get_singleton()->is_editor_hint() && PhysicsSystem2D::get_singleton()->debug_is_enabled())) {
		return;
	}

	RenderingSystem *rs = RenderingSystem::get_singleton();
	RandomPCG generator;
	generator.seed(hash_murmur3_one_real(out_debug_quadrant.quadrant_coords.y, hash_murmur3_one_real(out_debug_quadrant.quadrant_coords.x)));
	if (!out_debug_quadrant.physics_mesh.is_valid()) {
		out_debug_quadrant.physics_mesh = rs->mesh_create();
	}
	rs->mesh_clear(out_debug_quadrant.physics_mesh);

	// The physics quadrants whose origin cell lies inside this debug quadrant.
	const Rect2i covered(out_debug_quadrant.quadrant_coords * TILE_MAP_DEBUG_QUADRANT_SIZE, Vector2i(TILE_MAP_DEBUG_QUADRANT_SIZE, TILE_MAP_DEBUG_QUADRANT_SIZE));
	const Vector2i first = _coords_to_quadrant_coords(covered.get_position() - Vector2i(1, 1), physics_quadrant_size) + Vector2i(1, 1);
	const Vector2i end = _coords_to_quadrant_coords(covered.get_end() - Vector2i(1, 1), physics_quadrant_size) + Vector2i(1, 1);
	DebugMeshData mesh;
	for (int x = first.x; x < end.x; x++) {
		for (int y = first.y; y < end.y; y++) {
			const Ref<PhysicsQuadrant> *quadrant = physics_quadrant_map.getptr(Vector2i(x, y));
			if (!quadrant) {
				continue;
			}
			out_debug_quadrant.drawn_to = true;
			mesh.clear();
			_physics_collect_debug_mesh(out_debug_quadrant.quadrant_coords, ***quadrant, generator, mesh);
			_add_debug_surfaces(out_debug_quadrant.physics_mesh, mesh);
		}
	}
	rs->canvas_item_add_mesh(in_canvas_item, out_debug_quadrant.physics_mesh, Transform2D());
}

void TileMapLayer::_physics_collect_debug_mesh(const Vector2i &in_debug_coords, const PhysicsQuadrant &in_quadrant, RandomPCG &io_generator, DebugMeshData &io_mesh) const {
	PhysicsSystem2D *ps = PhysicsSystem2D::get_singleton();
	const Color base = get_stage()->get_debug_collisions_color();
	const Vector2 debug_pos = tile_set->map_to_local(in_debug_coords * TILE_MAP_DEBUG_QUADRANT_SIZE);
	const Transform2D global_to_debug = (get_global_transform() * Transform2D(0, debug_pos)).affine_inverse();

	for (const KeyValue<PhysicsQuadrant::PhysicsBodyKey, PhysicsQuadrant::PhysicsBodyValue> &kv : in_quadrant.bodies) {
		const RID &body = kv.value.body;
		const int shape_count = ps->body_get_shape_count(body);
		if (shape_count == 0) {
			continue;
		}
		const Transform2D body_to_debug = global_to_debug * Transform2D(ps->body_get_state(body, PS2DE::BODY_STATE_TRANSFORM));
		// A slightly different shade per body shows where one ends.
		Color face_color;
		face_color.set_hsv(
				base.get_h() + io_generator.random(-1.0, 1.0) * 0.05,
				base.get_s(),
				base.get_v() + io_generator.random(-1.0, 1.0) * 0.1,
				base.a);

		for (int i = 0; i < shape_count; i++) {
			const RID shape = ps->body_get_shape(body, i);
			if (ps->shape_get_type(shape) != PS2DE::SHAPE_CONVEX_POLYGON) {
				PRINT_WARNING("Wrong shape type for a tile, should be SHAPE_CONVEX_POLYGON.");
				continue;
			}
			const PackedVector2Array outline = ps->shape_get_data(shape);
			if (outline.size() >= 3) {
				io_mesh.add_polygon((body_to_debug * ps->body_get_shape_transform(body, i)).xform(outline), face_color);
			}
		}
	}
}
#endif // DEBUG_ENABLED
#endif // PHYSICS_PLANAR_DISABLED

#ifndef NAVIGATION_PLANAR_DISABLED
/* Navigation. */

/* Navigation. */

static void _free_navigation_region(RID &io_region) {
	if (io_region.is_valid()) {
		NavigationSystem2D::get_singleton()->region_set_map(io_region, RID());
		NavigationSystem2D::get_singleton()->free_rid(io_region);
		io_region = RID();
	}
}

void TileMapLayer::_navigation_update(bool in_force_cleanup) {
	RETURN_IF_NULL(NavigationSystem2D::get_singleton());
	const bool forced_cleanup = in_force_cleanup || !enabled || !navigation_enabled || !is_inside_stage() || tile_set.is_null();
	if (forced_cleanup && _navigation_was_cleaned_up) {
		return;
	}
	if (forced_cleanup) {
		for (KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
			_navigation_clear_cell(kv.value);
		}
	} else {
		const bool all_cells = _navigation_was_cleaned_up || _is_dirty({ DIRTY_FLAGS_TILE_SET, DIRTY_FLAGS_LAYER_IN_TREE, DIRTY_FLAGS_LAYER_NAVIGATION_MAP });
		_for_changed_cells(all_cells, [this](CellData &io_cell_data) {
			_navigation_update_cell(io_cell_data);
		});
	}
	_navigation_was_cleaned_up = forced_cleanup;
}

void TileMapLayer::_navigation_notification(int in_what) {
	if (in_what != NOTIFICATION_TRANSFORM_CHANGED || tile_set.is_null()) {
		return;
	}
	const Transform2D layer_xform = get_global_transform();
	for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		for (const RID &region : kv.value.navigation_regions) {
			if (region.is_valid()) {
				NavigationSystem2D::get_singleton()->region_set_transform(region, layer_xform * _translation(tile_set->map_to_local(kv.key)));
			}
		}
	}
}

void TileMapLayer::_navigation_clear_cell(CellData &out_cell_data) {
	for (RID &region : out_cell_data.navigation_regions) {
		_free_navigation_region(region);
	}
	out_cell_data.navigation_regions.clear();
}

void TileMapLayer::_navigation_update_cell(CellData &out_cell_data) {
	NavigationSystem2D *ns = NavigationSystem2D::get_singleton();
	const Transform2D layer_xform = get_global_transform();
	const RID map = navigation_map_override.is_valid() ? navigation_map_override : get_world_2d()->get_navigation_map();
	RETURN_IF(map.is_null());

	const TileSetAtlasSource *source = _find_tile_source<TileSetAtlasSource>(tile_set, out_cell_data.cell);
	if (!source) {
		_navigation_clear_cell(out_cell_data);
		return;
	}
	const TileData *tile_data = _tile_data_of(out_cell_data, source);
	const CellTransform cell(out_cell_data.cell.alternative_tile);
	const uint32_t layer_count = tile_set->get_navigation_layers_count();
	LocalVector<RID> &regions = out_cell_data.navigation_regions;
	for (uint32_t i = layer_count; i < regions.size(); i++) {
		_free_navigation_region(regions[i]);
	}
	regions.resize(layer_count);

	for (uint32_t layer = 0; layer < layer_count; layer++) {
		const Ref<NavigationPolygon> polygon = tile_data->get_navigation_polygon(layer, cell.flip_h, cell.flip_v, cell.transpose);
		RID &region = regions[layer];
		if (polygon.is_null() || (polygon->get_polygon_count() <= 0 && polygon->get_outline_count() <= 0)) {
			_free_navigation_region(region);
			continue;
		}
		if (!region.is_valid()) {
			region = ns->region_create();
		}
		ns->region_set_owner_id(region, get_instance_id());
		ns->region_set_map(region, map);
		ns->region_set_transform(region, layer_xform * _translation(tile_set->map_to_local(out_cell_data.coords)));
		ns->region_set_navigation_layers(region, tile_set->get_navigation_layer_layers(layer));
		ns->region_set_navigation_polygon(region, polygon);
	}
}

#ifdef DEBUG_ENABLED
void TileMapLayer::_navigation_draw_cell_debug(const RID &in_canvas_item, const Vector2 &in_quadrant_pos, const CellData &out_cell_data) {
	if (!_is_debug_shown(navigation_visibility_mode, !Engine::get_singleton()->is_editor_hint() && get_stage()->is_debugging_navigation_hint()) || out_cell_data.navigation_regions.is_empty()) {
		return;
	}
	const TileSetAtlasSource *source = _find_tile_source<TileSetAtlasSource>(tile_set, out_cell_data.cell);
	if (!source) {
		return;
	}
	const TileData *tile_data = _tile_data_of(out_cell_data, source);
	const CellTransform cell(out_cell_data.cell.alternative_tile);
	RenderingSystem::get_singleton()->canvas_item_add_set_transform(in_canvas_item, _translation(tile_set->map_to_local(out_cell_data.coords) - in_quadrant_pos));

	RandomPCG generator;
	for (int layer = 0; layer < tile_set->get_navigation_layers_count(); layer++) {
		const Ref<NavigationPolygon> polygon = tile_data->get_navigation_polygon(layer, cell.flip_h, cell.flip_v, cell.transpose);
		if (polygon.is_null() || polygon->get_vertices().size() < 3) {
			continue;
		}
		if (!_try_draw_navigation_polygons(in_canvas_item, polygon, generator)) {
			return;
		}
	}
}

// False when a polygon names a vertex the mesh does not have.
bool TileMapLayer::_try_draw_navigation_polygons(const RID &in_canvas_item, const Ref<NavigationPolygon> &in_navigation_mesh, RandomPCG &io_generator) const {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const NavigationSystem2D *ns = NavigationSystem2D::get_singleton();
	const Color base = ns->get_debug_navigation_geometry_face_color();
	const Vector<Vector2> vertices = in_navigation_mesh->get_vertices();

	for (int i = 0; i < in_navigation_mesh->get_polygon_count(); i++) {
		Vector<Vector2> corners;
		for (const int index : in_navigation_mesh->get_polygon(i)) {
			RETURN_VALUE_IF_BAD_INDEX(index, vertices.size(), false);
			corners.push_back(vertices[index]);
		}

		Color color = base;
		if (ns->get_debug_navigation_enable_geometry_face_random_color()) {
			color.set_hsv(
					base.get_h() + io_generator.random(-1.0, 1.0) * 0.1,
					base.get_s(),
					base.get_v() + io_generator.random(-1.0, 1.0) * 0.2);
		}
		color.a = base.a;
		rs->canvas_item_add_polygon(in_canvas_item, corners, { color });

		if (ns->get_debug_navigation_enable_edge_lines()) {
			corners.push_back(corners[0]); // Closes the outline.
			rs->canvas_item_add_polyline(in_canvas_item, corners, { ns->get_debug_navigation_geometry_edge_color() });
		}
	}
	return true;
}
#endif // DEBUG_ENABLED
#endif // NAVIGATION_PLANAR_DISABLED

/* Scenes. */

void TileMapLayer::_scenes_update(bool in_force_cleanup) {
	const bool forced_cleanup = in_force_cleanup || !enabled || !is_inside_stage() || tile_set.is_null();
	if (forced_cleanup && _scenes_was_cleaned_up) {
		return;
	}
	if (forced_cleanup) {
		for (KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
			_scenes_clear_cell(kv.value);
		}
	} else {
		const bool all_cells = _scenes_was_cleaned_up || _is_dirty({ DIRTY_FLAGS_TILE_SET, DIRTY_FLAGS_LAYER_IN_TREE, DIRTY_FLAGS_LAYER_HIGHLIGHT_MODE });
		_for_changed_cells(all_cells, [this](CellData &io_cell_data) {
			_scenes_update_cell(io_cell_data);
		});
	}
	_scenes_was_cleaned_up = forced_cleanup;
}

void TileMapLayer::_scenes_clear_cell(CellData &out_cell_data) {
	// Cleanup existing scene.
	Entity *node = get_entity_or_null(out_cell_data.scene);
	if (node) {
		node->queue_destroy();
	}
	out_cell_data.scene = "";
}

void TileMapLayer::_scenes_update_cell(CellData &out_cell_data) {
	_scenes_clear_cell(out_cell_data);

	const TileSetScenesCollectionSource *source = _find_tile_source<TileSetScenesCollectionSource>(tile_set, out_cell_data.cell);
	if (!source) {
		return;
	}
	const Ref<Prefab> prefab = source->get_scene_tile_scene(out_cell_data.cell.alternative_tile);
	if (prefab.is_null()) {
		return;
	}
	Entity *scene = prefab->instantiate();
	_place_scene(scene, out_cell_data);
	add_child(scene);
	out_cell_data.scene = scene->get_name();
}

void TileMapLayer::_place_scene(Entity *in_scene, const CellData &in_cell_data) {
	const Vector2 cell_position = tile_set->map_to_local(in_cell_data.coords);
	Control *control = Object::cast_to<Control>(in_scene);
	Entity2D *entity_2d = Object::cast_to<Entity2D>(in_scene);
	if (control) {
		control->set_position(cell_position + control->get_position());
	} else if (entity_2d) {
		_set_scene_transform_with_alternative(entity_2d, cell_position, in_cell_data.cell.alternative_tile);
	}
#ifdef TOOLS_ENABLED
	CanvasItem *item = Object::cast_to<CanvasItem>(in_scene);
	if (item) {
		RenderingSystem::get_singleton()->canvas_item_set_modulate(item->get_canvas_item(), _highlight_color(item->get_modulate()));
	}
#endif // TOOLS_ENABLED
}

#ifdef DEBUG_ENABLED
void TileMapLayer::_scenes_draw_cell_debug(const RID &in_canvas_item, const Vector2 &in_quadrant_pos, const CellData &out_cell_data) {
	RETURN_IF(tile_set.is_null());
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const TileMapCell &cell = out_cell_data.cell;
	const TileSetScenesCollectionSource *source = _find_tile_source<TileSetScenesCollectionSource>(tile_set, cell);
	if (!source) {
		return;
	}
	if (source->get_scene_tile_scene(cell.alternative_tile).is_null() || source->get_scene_tile_display_placeholder(cell.alternative_tile)) {
		_draw_placeholder_dot(in_canvas_item, tile_set->map_to_local(out_cell_data.coords) - in_quadrant_pos, Array{ cell.source_id, cell.alternative_tile });
	}
}
#endif // DEBUG_ENABLED

void TileMapLayer::_set_scene_transform_with_alternative(Entity2D *in_scene_arg, const Vector2 &in_cell_position, const int in_alternative_id) {
	const CellTransform cell(in_alternative_id);
	// A transposed cell swaps which column carries each flip.
	const int axis_h = cell.transpose ? 1 : 0;
	Transform2D xform;
	xform[axis_h] = Vector2(cell.flip_h ? -1.0f : 1.0f, 0.0f);
	xform[1 - axis_h] = Vector2(0.0f, cell.flip_v ? -1.0f : 1.0f);
	xform.set_origin(in_cell_position);
	in_scene_arg->set_transform(xform * in_scene_arg->get_transform());
}

void TileMapLayer::_build_runtime_update_tile_data(bool in_force_cleanup) {
	// Check if we should cleanup everything.
	bool forced_cleanup = in_force_cleanup || !enabled || tile_set.is_null() || !is_visible_in_stage();
	if (!forced_cleanup) {
		bool valid_runtime_update = ORBLIT_VIRTUAL_IS_OVERRIDDEN(_use_tile_data_runtime_update) && ORBLIT_VIRTUAL_IS_OVERRIDDEN(_tile_data_runtime_update);
		if (valid_runtime_update) {
			if (_runtime_update_tile_data_was_cleaned_up || dirty.flags[DIRTY_FLAGS_TILE_SET]) {
				_runtime_update_needs_all_cells_cleaned_up = true;
				for (KeyValue<Vector2i, CellData> &E : tile_map_layer_data) {
					_build_runtime_update_tile_data_for_cell(E.value);
				}
			} else if (dirty.flags[DIRTY_FLAGS_LAYER_RUNTIME_UPDATE]) {
				for (KeyValue<Vector2i, CellData> &E : tile_map_layer_data) {
					_build_runtime_update_tile_data_for_cell(E.value, true);
				}
			} else {
				for (CellData &cell_data : dirty.cell_list) {
					_build_runtime_update_tile_data_for_cell(cell_data);
				}
			}
		}
	}

	// -----------
	// Mark the tile data state as up to date.
	_runtime_update_tile_data_was_cleaned_up = forced_cleanup;
}

void TileMapLayer::_build_runtime_update_tile_data_for_cell(CellData &out_cell_data, bool in_auto_add_to_dirty_list) {
	TileMapCell &c = out_cell_data.cell;
	TileSetSource *source;
	if (tile_set->has_source(c.source_id)) {
		source = *tile_set->get_source(c.source_id);

		if (source->has_tile(c.get_atlas_coords()) && source->has_alternative_tile(c.get_atlas_coords(), c.alternative_tile)) {
			TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
			if (atlas_source) {
				bool ret = false;

				if (ORBLIT_VIRTUAL_CALL(_use_tile_data_runtime_update, out_cell_data.coords, ret) && ret) {
					TileData *tile_data = atlas_source->get_tile_data(c.get_atlas_coords(), c.alternative_tile);

					// Create the runtime TileData.
					TileData *tile_data_runtime_use = tile_data->duplicate();
					tile_data_runtime_use->set_allow_transform(true);
					out_cell_data.runtime_tile_data_cache = tile_data_runtime_use;

					ORBLIT_VIRTUAL_CALL(_tile_data_runtime_update, out_cell_data.coords, tile_data_runtime_use);

					if (in_auto_add_to_dirty_list && !out_cell_data.dirty_list_element.in_list()) {
						dirty.cell_list.add(&out_cell_data.dirty_list_element);
					}
				}
			}
		}
	}
}

void TileMapLayer::_clear_runtime_update_tile_data() {
	if (_runtime_update_needs_all_cells_cleaned_up) {
		for (KeyValue<Vector2i, CellData> &E : tile_map_layer_data) {
			_clear_runtime_update_tile_data_for_cell(E.value);
		}
		_runtime_update_needs_all_cells_cleaned_up = false;
	} else {
		for (CellData &cell_data : dirty.cell_list) {
			_clear_runtime_update_tile_data_for_cell(cell_data);
		}
	}
}

void TileMapLayer::_clear_runtime_update_tile_data_for_cell(CellData &out_cell_data) {
	// Clear the runtime tile data.
	if (out_cell_data.runtime_tile_data_cache) {
		heap_delete(out_cell_data.runtime_tile_data_cache);
		out_cell_data.runtime_tile_data_cache = nullptr;
	}
}

void TileMapLayer::_update_cells_callback(bool in_force_cleanup) {
	if (!ORBLIT_VIRTUAL_IS_OVERRIDDEN(_update_cells)) {
		return;
	}

	// Check if we should cleanup everything.
	bool forced_cleanup = in_force_cleanup || !enabled || tile_set.is_null() || !is_visible_in_stage();

	// List all the dirty cell's positions to notify script of cell updates.
	TypedArray<Vector2i> dirty_cell_positions;
	for (const CellData &cell_data : dirty.cell_list) {
		dirty_cell_positions.push_back(cell_data.coords);
	}

	ORBLIT_VIRTUAL_CALL(_update_cells, dirty_cell_positions, forced_cleanup);
}

/* Terrains. */

// Adds the cost of a bit that disagrees with its constraint. False when the bit
// would change although nothing constrains it.
static bool _try_add_bit_cost(const RBSet<TerrainConstraint> &in_constraints, const TerrainConstraint &in_bit, int in_current_terrain, int &io_score) {
	const RBSet<TerrainConstraint>::Element *found = in_constraints.find(in_bit);
	if (!found) {
		return in_current_terrain == in_bit.get_terrain();
	}
	if (found->get().get_terrain() != in_bit.get_terrain()) {
		io_score += found->get().get_priority();
	}
	return true;
}

// Calls in_visit with each side and corner the terrain set uses.
template <typename F>
void TileMapLayer::_for_each_peering_bit(int in_terrain_set, F in_visit) const {
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
		if (tile_set->is_valid_terrain_peering_bit(in_terrain_set, bit)) {
			in_visit(bit);
		}
	}
}

TileData *TileMapLayer::_find_terrain_tile(const Vector2i &in_coords, int in_terrain_set) const {
	const TileMapCell cell = get_cell(in_coords);
	if (cell.source_id == TileSet::INVALID_SOURCE) {
		return nullptr;
	}
	const TileSetAtlasSource *source = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(cell.source_id));
	if (!source) {
		return nullptr;
	}
	TileData *tile_data = source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile);
	return tile_data && tile_data->get_terrain_set() == in_terrain_set ? tile_data : nullptr;
}

TileSet::TerrainsPattern TileMapLayer::_get_terrains_pattern_at(const Vector2i &in_coords, int in_terrain_set) const {
	const TileData *tile_data = _find_terrain_tile(in_coords, in_terrain_set);
	return tile_data ? tile_data->get_terrains_pattern() : TileSet::TerrainsPattern(*tile_set, in_terrain_set);
}

TileSet::TerrainsPattern TileMapLayer::_get_best_terrain_pattern_for_constraints(int in_terrain_set, const Vector2i &in_position, const RBSet<TerrainConstraint> &in_constraints, TileSet::TerrainsPattern in_current_pattern) const {
	if (tile_set.is_null()) {
		return TileSet::TerrainsPattern();
	}
	RBSet<TileSet::TerrainsPattern> patterns = tile_set->get_terrains_pattern_set(in_terrain_set);
	RETURN_VALUE_IF(patterns.is_empty(), TileSet::TerrainsPattern());

	const auto try_score = [&](const TileSet::TerrainsPattern &in_pattern, int &io_score) {
		const TerrainConstraint center(tile_set, in_position, in_pattern.get_terrain());
		if (!_try_add_bit_cost(in_constraints, center, in_current_pattern.get_terrain(), io_score)) {
			return false;
		}
		for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
			const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
			if (!tile_set->is_valid_terrain_peering_bit(in_terrain_set, bit)) {
				continue;
			}
			const TerrainConstraint side(tile_set, in_position, bit, in_pattern.get_terrain_peering_bit(bit));
			if (!_try_add_bit_cost(in_constraints, side, in_current_pattern.get_terrain_peering_bit(bit), io_score)) {
				return false;
			}
		}
		return true;
	};

	// The first of the cheapest patterns wins, in the set's order.
	TileSet::TerrainsPattern best = in_current_pattern;
	int best_score = INT32_MAX;
	for (const TileSet::TerrainsPattern &pattern : patterns) {
		int score = 0;
		if (try_score(pattern, score) && score < best_score) {
			best = pattern;
			best_score = score;
		}
	}
	return best;
}

RBSet<TerrainConstraint> TileMapLayer::_get_terrain_constraints_from_added_pattern(const Vector2i &in_position, int in_terrain_set, TileSet::TerrainsPattern in_terrains_pattern) const {
	RBSet<TerrainConstraint> output;
	if (tile_set.is_null()) {
		return output;
	}
	output.insert(TerrainConstraint(tile_set, in_position, in_terrains_pattern.get_terrain()));
	_for_each_peering_bit(in_terrain_set, [&](TileSet::CellNeighbor in_bit) {
		output.insert(TerrainConstraint(tile_set, in_position, in_bit, in_terrains_pattern.get_terrain_peering_bit(in_bit)));
	});
	return output;
}

RBSet<TerrainConstraint> TileMapLayer::_get_terrain_constraints_from_painted_cells_list(const RBSet<Vector2i> &in_painted, int in_terrain_set, bool in_ignore_empty_terrains) const {
	RBSet<TerrainConstraint> constraints;
	if (tile_set.is_null()) {
		return constraints;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, tile_set->get_terrain_sets_count(), constraints);

	// Every bit the painted cells touch. Neighbors share bits, so a set keeps
	// one of each.
	RBSet<TerrainConstraint> touched;
	for (const Vector2i &coords : in_painted) {
		_for_each_peering_bit(in_terrain_set, [&](TileSet::CellNeighbor in_bit) {
			touched.insert(TerrainConstraint(tile_set, coords, in_bit, -1));
		});
	}
	for (const TerrainConstraint &bit : touched) {
		TerrainConstraint constraint = bit;
		int terrain = -1;
		if (_try_find_common_terrain(bit, in_terrain_set, in_ignore_empty_terrains, terrain)) {
			constraint.set_terrain(terrain);
			constraints.insert(constraint);
		}
	}

	for (const Vector2i &coords : in_painted) {
		const TileData *tile_data = _find_terrain_tile(coords, in_terrain_set);
		const int terrain = tile_data ? tile_data->get_terrain() : -1;
		if (!in_ignore_empty_terrains || terrain >= 0) {
			constraints.insert(TerrainConstraint(tile_set, coords, terrain));
		}
	}
	return constraints;
}

// The terrain most of the cells sharing this bit show there now.
bool TileMapLayer::_try_find_common_terrain(const TerrainConstraint &in_bit, int in_terrain_set, bool in_ignore_empty_terrains, int &out_terrain) const {
	HashMap<int, int> counts;
	for (const KeyValue<Vector2i, TileSet::CellNeighbor> &kv : in_bit.get_overlapping_coords_and_peering_bits()) {
		const TileData *tile_data = _find_terrain_tile(kv.key, in_terrain_set);
		const int terrain = tile_data ? tile_data->get_terrain_peering_bit(kv.value) : -1;
		if (!in_ignore_empty_terrains || terrain >= 0) {
			counts[terrain] += 1;
		}
	}

	int best_count = 0;
	for (const KeyValue<int, int> &kv : counts) {
		if (kv.value > best_count) {
			best_count = kv.value;
			out_terrain = kv.key;
		}
	}
	return best_count > 0;
}

void TileMapLayer::_tile_set_changed() {
	_mark_changed(DIRTY_FLAGS_TILE_SET);
}

void TileMapLayer::_queue_dirty(DirtyFlags in_flag) {
	dirty.flags[in_flag] = true;
	_queue_internal_update();
}

void TileMapLayer::_mark_changed(DirtyFlags in_flag) {
	_queue_dirty(in_flag);
	emit_signal(CoreStringName(changed));
}

void TileMapLayer::_renamed() {
	emit_signal(CoreStringName(changed));
}

void TileMapLayer::_update_notify_local_transform() {
	// Kinematic bodies and y sorting both follow the layer as it moves.
	set_notify_local_transform(use_kinematic_bodies || is_y_sort_enabled());
}

void TileMapLayer::_queue_internal_update() {
	// Outside the stage there is nothing to update, and deferring would race.
	if (pending_update || !is_inside_stage()) {
		return;
	}
	pending_update = true;
	member_callable(this, &TileMapLayer::_deferred_internal_update).call_deferred();
}

void TileMapLayer::_deferred_internal_update() {
	if (pending_update) {
		_internal_update(false);
	}
}

void TileMapLayer::_internal_update(bool in_force_cleanup) {
	// Both of these may add cells to the dirty list, so they run first.
	_build_runtime_update_tile_data(in_force_cleanup);
	_update_cells_callback(in_force_cleanup);

	_rendering_update(in_force_cleanup);
#ifndef PHYSICS_PLANAR_DISABLED
	_physics_update(in_force_cleanup);
#endif // PHYSICS_PLANAR_DISABLED
#ifndef NAVIGATION_PLANAR_DISABLED
	_navigation_update(in_force_cleanup);
#endif // NAVIGATION_PLANAR_DISABLED
	_scenes_update(in_force_cleanup);
#ifdef DEBUG_ENABLED
	_debug_update(in_force_cleanup);
#endif // DEBUG_ENABLED

	_clear_runtime_update_tile_data();
	_forget_dirty_state();
	pending_update = false;
}

void TileMapLayer::_forget_dirty_state() {
	for (bool &flag : dirty.flags) {
		flag = false;
	}
	// Emptied cells leave the map once every system has cleaned up after them.
	LocalVector<Vector2i> emptied;
	for (const CellData &cell_data : dirty.cell_list) {
		if (cell_data.cell.source_id == TileSet::INVALID_SOURCE) {
			emptied.push_back(cell_data.coords);
		}
	}
	for (const Vector2i &coords : emptied) {
		tile_map_layer_data.erase(coords);
	}
	dirty.cell_list.clear();
}

void TileMapLayer::_physics_interpolated_changed() {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const bool interpolated = is_physics_interpolated();
	const bool needs_reset = interpolated && is_visible_in_stage();

	for (const KeyValue<Vector2i, Ref<RenderingQuadrant>> &kv : rendering_quadrant_map) {
		for (const RID &item : kv.value->canvas_items) {
			if (item.is_valid()) {
				rs->canvas_item_set_interpolated(item, interpolated);
			}
		}
		if (needs_reset) {
			_reset_interpolation(kv.value->canvas_items);
		}
	}

	for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		_for_each_occluder(kv.value, [&](const RID &in_occluder) {
			rs->canvas_light_occluder_set_interpolated(in_occluder, interpolated);
			if (needs_reset) {
				rs->canvas_light_occluder_reset_physics_interpolation(in_occluder);
			}
		});
	}
}

void TileMapLayer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE:
			connect(CACHED_NAME("renamed"), member_callable(this, &TileMapLayer::_renamed));
			break;
		case NOTIFICATION_ENTER_STAGE:
			_update_notify_local_transform();
			_queue_dirty(DIRTY_FLAGS_LAYER_IN_TREE);
			break;
		case NOTIFICATION_ENTER_CANVAS:
			_queue_dirty(DIRTY_FLAGS_LAYER_IN_CANVAS);
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			_queue_dirty(DIRTY_FLAGS_LAYER_VISIBILITY);
			break;
		// Leaving cannot wait for the deferred update.
		case NOTIFICATION_EXIT_STAGE:
			dirty.flags[DIRTY_FLAGS_LAYER_IN_TREE] = true;
			_internal_update(true);
			break;
		case NOTIFICATION_EXIT_CANVAS:
			dirty.flags[DIRTY_FLAGS_LAYER_IN_CANVAS] = true;
			_internal_update(true);
			break;
	}

	_rendering_notification(in_what);
#ifndef PHYSICS_PLANAR_DISABLED
	_physics_notification(in_what);
#endif // PHYSICS_PLANAR_DISABLED
#ifndef NAVIGATION_PLANAR_DISABLED
	_navigation_notification(in_what);
#endif // NAVIGATION_PLANAR_DISABLED
}

void TileMapLayer::register_members() {
	// --- Cells manipulation ---
	// Generic cells manipulations and access.
	ClassRegistry::bind_method(D_METHOD("set_cell", "coords", "source_id", "atlas_coords", "alternative_tile"), &TileMapLayer::set_cell, DEFVAL(TileSet::INVALID_SOURCE), DEFVAL(TileSetSource::INVALID_ATLAS_COORDS), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("erase_cell", "coords"), &TileMapLayer::erase_cell);
	ClassRegistry::bind_method(D_METHOD("fix_invalid_tiles"), &TileMapLayer::fix_invalid_tiles);
	ClassRegistry::bind_method(D_METHOD("clear"), &TileMapLayer::clear);

	ClassRegistry::bind_method(D_METHOD("get_cell_source_id", "coords"), &TileMapLayer::get_cell_source_id);
	ClassRegistry::bind_method(D_METHOD("get_cell_atlas_coords", "coords"), &TileMapLayer::get_cell_atlas_coords);
	ClassRegistry::bind_method(D_METHOD("get_cell_alternative_tile", "coords"), &TileMapLayer::get_cell_alternative_tile);
	ClassRegistry::bind_method(D_METHOD("get_cell_tile_data", "coords"), &TileMapLayer::get_cell_tile_data);

	ClassRegistry::bind_method(D_METHOD("is_cell_flipped_h", "coords"), &TileMapLayer::is_cell_flipped_h);
	ClassRegistry::bind_method(D_METHOD("is_cell_flipped_v", "coords"), &TileMapLayer::is_cell_flipped_v);
	ClassRegistry::bind_method(D_METHOD("is_cell_transposed", "coords"), &TileMapLayer::is_cell_transposed);

	ClassRegistry::bind_method(D_METHOD("get_used_cells"), &TileMapLayer::get_used_cells);
	ClassRegistry::bind_method(D_METHOD("get_used_cells_by_id", "source_id", "atlas_coords", "alternative_tile"), &TileMapLayer::get_used_cells_by_id, DEFVAL(TileSet::INVALID_SOURCE), DEFVAL(TileSetSource::INVALID_ATLAS_COORDS), DEFVAL(TileSetSource::INVALID_TILE_ALTERNATIVE));
	ClassRegistry::bind_method(D_METHOD("get_used_rect"), &TileMapLayer::get_used_rect);

	// Patterns.
	ClassRegistry::bind_method(D_METHOD("get_pattern", "coords_array"), &TileMapLayer::get_pattern);
	ClassRegistry::bind_method(D_METHOD("set_pattern", "position", "pattern"), &TileMapLayer::set_pattern);

	// Terrains.
	ClassRegistry::bind_method(D_METHOD("set_cells_terrain_connect", "cells", "terrain_set", "terrain", "ignore_empty_terrains"), &TileMapLayer::set_cells_terrain_connect, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("set_cells_terrain_path", "path", "terrain_set", "terrain", "ignore_empty_terrains"), &TileMapLayer::set_cells_terrain_path, DEFVAL(true));

#ifndef PHYSICS_PLANAR_DISABLED
	// --- Physics helpers ---
	ClassRegistry::bind_method(D_METHOD("has_body_rid", "body"), &TileMapLayer::has_body_rid);
	ClassRegistry::bind_method(D_METHOD("get_coords_for_body_rid", "body"), &TileMapLayer::get_coords_for_body_rid);
#endif // PHYSICS_PLANAR_DISABLED

	// --- Runtime ---
	ClassRegistry::bind_method(D_METHOD("update_internals"), &TileMapLayer::update_internals);
	ClassRegistry::bind_method(D_METHOD("notify_runtime_tile_data_update"), &TileMapLayer::notify_runtime_tile_data_update);

	// --- Shortcuts to methods defined in TileSet ---
	ClassRegistry::bind_method(D_METHOD("map_pattern", "position_in_tilemap", "coords_in_pattern", "pattern"), &TileMapLayer::map_pattern);
	ClassRegistry::bind_method(D_METHOD("get_surrounding_cells", "coords"), &TileMapLayer::get_surrounding_cells);
	ClassRegistry::bind_method(D_METHOD("get_neighbor_cell", "coords", "neighbor"), &TileMapLayer::get_neighbor_cell);
	ClassRegistry::bind_method(D_METHOD("map_to_local", "map_position"), &TileMapLayer::map_to_local);
	ClassRegistry::bind_method(D_METHOD("local_to_map", "local_position"), &TileMapLayer::local_to_map);

	// --- Accessors ---
	ClassRegistry::bind_method(D_METHOD("set_tile_map_data_from_array", "tile_map_layer_data"), &TileMapLayer::set_tile_map_data_from_array);
	ClassRegistry::bind_method(D_METHOD("get_tile_map_data_as_array"), &TileMapLayer::get_tile_map_data_as_array);

	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &TileMapLayer::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &TileMapLayer::is_enabled);

	ClassRegistry::bind_method(D_METHOD("set_tile_set", "tile_set"), &TileMapLayer::set_tile_set);
	ClassRegistry::bind_method(D_METHOD("get_tile_set"), &TileMapLayer::get_tile_set);

	ClassRegistry::bind_method(D_METHOD("set_y_sort_origin", "y_sort_origin"), &TileMapLayer::set_y_sort_origin);
	ClassRegistry::bind_method(D_METHOD("get_y_sort_origin"), &TileMapLayer::get_y_sort_origin);
	ClassRegistry::bind_method(D_METHOD("set_x_draw_order_reversed", "x_draw_order_reversed"), &TileMapLayer::set_x_draw_order_reversed);
	ClassRegistry::bind_method(D_METHOD("is_x_draw_order_reversed"), &TileMapLayer::is_x_draw_order_reversed);
	ClassRegistry::bind_method(D_METHOD("set_rendering_quadrant_size", "size"), &TileMapLayer::set_rendering_quadrant_size);
	ClassRegistry::bind_method(D_METHOD("get_rendering_quadrant_size"), &TileMapLayer::get_rendering_quadrant_size);

	ClassRegistry::bind_method(D_METHOD("set_collision_enabled", "enabled"), &TileMapLayer::set_collision_enabled);
	ClassRegistry::bind_method(D_METHOD("is_collision_enabled"), &TileMapLayer::is_collision_enabled);
	ClassRegistry::bind_method(D_METHOD("set_use_kinematic_bodies", "use_kinematic_bodies"), &TileMapLayer::set_use_kinematic_bodies);
	ClassRegistry::bind_method(D_METHOD("is_using_kinematic_bodies"), &TileMapLayer::is_using_kinematic_bodies);
	ClassRegistry::bind_method(D_METHOD("set_collision_visibility_mode", "visibility_mode"), &TileMapLayer::set_collision_visibility_mode);
	ClassRegistry::bind_method(D_METHOD("get_collision_visibility_mode"), &TileMapLayer::get_collision_visibility_mode);
	ClassRegistry::bind_method(D_METHOD("set_physics_quadrant_size", "size"), &TileMapLayer::set_physics_quadrant_size);
	ClassRegistry::bind_method(D_METHOD("get_physics_quadrant_size"), &TileMapLayer::get_physics_quadrant_size);

	ClassRegistry::bind_method(D_METHOD("set_occlusion_enabled", "enabled"), &TileMapLayer::set_occlusion_enabled);
	ClassRegistry::bind_method(D_METHOD("is_occlusion_enabled"), &TileMapLayer::is_occlusion_enabled);

#ifndef NAVIGATION_PLANAR_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_navigation_enabled", "enabled"), &TileMapLayer::set_navigation_enabled);
	ClassRegistry::bind_method(D_METHOD("is_navigation_enabled"), &TileMapLayer::is_navigation_enabled);
	ClassRegistry::bind_method(D_METHOD("set_navigation_map", "map"), &TileMapLayer::set_navigation_map);
	ClassRegistry::bind_method(D_METHOD("get_navigation_map"), &TileMapLayer::get_navigation_map);
	ClassRegistry::bind_method(D_METHOD("set_navigation_visibility_mode", "show_navigation"), &TileMapLayer::set_navigation_visibility_mode);
	ClassRegistry::bind_method(D_METHOD("get_navigation_visibility_mode"), &TileMapLayer::get_navigation_visibility_mode);
#endif // NAVIGATION_PLANAR_DISABLED

	ORBLIT_VIRTUAL_BIND(_use_tile_data_runtime_update, "coords");
	ORBLIT_VIRTUAL_BIND(_tile_data_runtime_update, "coords", "tile_data");
	ORBLIT_VIRTUAL_BIND(_update_cells, "coords", "forced_cleanup");

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "tile_map_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_tile_map_data_from_array", "get_tile_map_data_as_array");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "tile_set", PROPERTY_HINT_RESOURCE_TYPE, TileSet::get_static_class_name()), "set_tile_set", "get_tile_set");
	ADD_GROUP("Rendering", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "occlusion_enabled"), "set_occlusion_enabled", "is_occlusion_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "y_sort_origin"), "set_y_sort_origin", "get_y_sort_origin");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "x_draw_order_reversed"), "set_x_draw_order_reversed", "is_x_draw_order_reversed");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rendering_quadrant_size"), "set_rendering_quadrant_size", "get_rendering_quadrant_size");
	ADD_GROUP("Physics", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collision_enabled"), "set_collision_enabled", "is_collision_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_kinematic_bodies"), "set_use_kinematic_bodies", "is_using_kinematic_bodies");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_visibility_mode", PROPERTY_HINT_ENUM, "Default,Force Show,Force Hide"), "set_collision_visibility_mode", "get_collision_visibility_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "physics_quadrant_size"), "set_physics_quadrant_size", "get_physics_quadrant_size");
#ifndef NAVIGATION_PLANAR_DISABLED
	ADD_GROUP("Navigation", "navigation_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "navigation_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_navigation_enabled", "is_navigation_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "navigation_visibility_mode", PROPERTY_HINT_ENUM, "Default,Force Show,Force Hide"), "set_navigation_visibility_mode", "get_navigation_visibility_mode");
#endif // NAVIGATION_PLANAR_DISABLED

	ADD_SIGNAL(MethodInfo(CoreStringName(changed)));

	BIND_ENUM_VALUE(DEBUG_VISIBILITY_MODE_DEFAULT);
	BIND_ENUM_VALUE(DEBUG_VISIBILITY_MODE_FORCE_HIDE);
	BIND_ENUM_VALUE(DEBUG_VISIBILITY_MODE_FORCE_SHOW);
}

void TileMapLayer::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Y sorting decides which of these two settings does nothing.
	const char *unused = is_y_sort_enabled() ? "rendering_quadrant_size" : "x_draw_order_reversed";
	if (in_property.name == unused) {
		in_property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
}

void TileMapLayer::_update_self_texture_filter(RenderingSystemEnums::CanvasItemTextureFilter in_texture_filter) {
	CanvasItem::_update_self_texture_filter(in_texture_filter);
	_mark_changed(DIRTY_FLAGS_LAYER_TEXTURE_FILTER);
}

void TileMapLayer::_update_self_texture_repeat(RenderingSystemEnums::CanvasItemTextureRepeat in_texture_repeat) {
	CanvasItem::_update_self_texture_repeat(in_texture_repeat);
	_mark_changed(DIRTY_FLAGS_LAYER_TEXTURE_REPEAT);
}

#ifdef TOOLS_ENABLED
bool TileMapLayer::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	return tile_set.is_valid() && get_cell_source_id(local_to_map(in_point)) != TileSet::INVALID_SOURCE;
}
#endif

Rect2 TileMapLayer::get_rect(bool &out_changed) const {
	if (tile_set.is_null()) {
		out_changed = rect_cache != Rect2();
		return Rect2();
	}
	out_changed = false;
#ifdef DEBUG_ENABLED
	if (rect_cache_dirty) {
		// The box around every cell's center.
		Rect2 bounds;
		bool empty = true;
		for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
			const Vector2 center = tile_set->map_to_local(kv.key);
			if (empty) {
				bounds = Rect2(center, Size2());
			} else {
				bounds.expand_to(center);
			}
			empty = false;
		}
		out_changed = rect_cache != bounds;
		rect_cache = bounds;
		rect_cache_dirty = false;
	}
#endif
	return rect_cache;
}

HashMap<Vector2i, TileSet::TerrainsPattern> TileMapLayer::terrain_fill_constraints(const Vector<Vector2i> &in_to_replace, int in_terrain_set, const RBSet<TerrainConstraint> &in_constraints) const {
	HashMap<Vector2i, TileSet::TerrainsPattern> output;
	if (tile_set.is_null()) {
		return output;
	}
	RBSet<TerrainConstraint> constraints(in_constraints);
	for (const Vector2i &coords : in_to_replace) {
		const TileSet::TerrainsPattern pattern = _get_best_terrain_pattern_for_constraints(in_terrain_set, coords, constraints, _get_terrains_pattern_at(coords, in_terrain_set));
		// What was just chosen binds the cells still to come.
		for (TerrainConstraint constraint : _get_terrain_constraints_from_added_pattern(coords, in_terrain_set, pattern)) {
			constraint.set_priority(5);
			constraints.erase(constraint);
			constraints.insert(constraint);
		}
		output[coords] = pattern;
	}
	return output;
}

// The painted cells, and every neighbor that in_reaches leads to.
template <typename F>
TileMapLayer::TerrainStroke TileMapLayer::_trace_terrain_stroke(const Vector<Vector2i> &in_coords_array, F in_reaches) const {
	TerrainStroke stroke;
	for (int i = in_coords_array.size() - 1; i >= 0; i--) {
		stroke.cells.push_back(in_coords_array[i]);
		stroke.reached.insert(in_coords_array[i]);
		stroke.painted.insert(in_coords_array[i]);
	}
	for (const Vector2i &coords : in_coords_array) {
		for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
			const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
			if (!in_reaches(bit)) {
				continue;
			}
			const Vector2i neighbor = tile_set->get_neighbor_cell(coords, bit);
			if (!stroke.reached.has(neighbor)) {
				stroke.cells.push_back(neighbor);
				stroke.reached.insert(neighbor);
			}
		}
	}
	return stroke;
}

// What the stroke asks for outranks what is already on the map.
static void _insert_painted(RBSet<TerrainConstraint> &io_constraints, TerrainConstraint in_constraint) {
	in_constraint.set_priority(10);
	io_constraints.insert(in_constraint);
}

// Adds what the surrounding tiles show, then picks a pattern for every cell.
HashMap<Vector2i, TileSet::TerrainsPattern> TileMapLayer::_fill_terrain_stroke(const TerrainStroke &in_stroke, int in_terrain_set, RBSet<TerrainConstraint> &io_constraints, bool in_ignore_empty_terrains) const {
	for (const TerrainConstraint &constraint : _get_terrain_constraints_from_painted_cells_list(in_stroke.painted, in_terrain_set, in_ignore_empty_terrains)) {
		io_constraints.insert(constraint);
	}
	return terrain_fill_constraints(in_stroke.cells, in_terrain_set, io_constraints);
}

HashMap<Vector2i, TileSet::TerrainsPattern> TileMapLayer::terrain_fill_connect(const Vector<Vector2i> &in_coords_array, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains) const {
	RETURN_VALUE_IF(tile_set.is_null(), (HashMap<Vector2i, TileSet::TerrainsPattern>()));
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, tile_set->get_terrain_sets_count(), (HashMap<Vector2i, TileSet::TerrainsPattern>()));
	const TerrainStroke stroke = _trace_terrain_stroke(in_coords_array, [this](TileSet::CellNeighbor in_bit) {
		return tile_set->is_existing_neighbor(in_bit);
	});

	// The cells that have, or are getting, the terrain at their center.
	RBSet<Vector2i> centers(stroke.painted);
	for (const Vector2i &coords : stroke.reached) {
		const TileData *tile_data = centers.has(coords) ? nullptr : _find_terrain_tile(coords, in_terrain_set);
		if (tile_data && tile_data->get_terrain() == in_terrain) {
			centers.insert(coords);
		}
	}

	RBSet<TerrainConstraint> constraints;
	for (const Vector2i &coords : in_coords_array) {
		_insert_painted(constraints, TerrainConstraint(tile_set, coords, in_terrain));
		_for_each_peering_bit(in_terrain_set, [&](TileSet::CellNeighbor in_bit) {
			const TerrainConstraint constraint(tile_set, coords, in_bit, in_terrain);
			if (_is_bit_surrounded(constraint, coords, in_bit, centers)) {
				_insert_painted(constraints, constraint);
			}
		});
	}
	return _fill_terrain_stroke(stroke, in_terrain_set, constraints, in_ignore_empty_terrains);
}

// A side joins when the cell across it has the terrain at its center. A corner
// needs that of every cell around it.
bool TileMapLayer::_is_bit_surrounded(const TerrainConstraint &in_constraint, const Vector2i &in_coords, TileSet::CellNeighbor in_bit, const RBSet<Vector2i> &in_centers) const {
	// Sides have even neighbor numbers, corners odd ones.
	if (int(in_bit) % 2 == 0) {
		return in_centers.has(tile_set->get_neighbor_cell(in_coords, in_bit));
	}
	for (const KeyValue<Vector2i, TileSet::CellNeighbor> &kv : in_constraint.get_overlapping_coords_and_peering_bits()) {
		if (!in_centers.has(kv.key)) {
			return false;
		}
	}
	return true;
}

TileSet::CellNeighbor TileMapLayer::_find_neighbor_bit(const Vector2i &in_from, const Vector2i &in_to) const {
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
		if (tile_set->is_existing_neighbor(bit) && tile_set->get_neighbor_cell(in_from, bit) == in_to) {
			return bit;
		}
	}
	return TileSet::CELL_NEIGHBOR_MAX;
}

HashMap<Vector2i, TileSet::TerrainsPattern> TileMapLayer::terrain_fill_path(const Vector<Vector2i> &in_coords_array, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains) const {
	RETURN_VALUE_IF(tile_set.is_null(), (HashMap<Vector2i, TileSet::TerrainsPattern>()));
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, tile_set->get_terrain_sets_count(), (HashMap<Vector2i, TileSet::TerrainsPattern>()));

	Vector<TileSet::CellNeighbor> steps;
	for (int i = 0; i < in_coords_array.size() - 1; i++) {
		const TileSet::CellNeighbor step = _find_neighbor_bit(in_coords_array[i], in_coords_array[i + 1]);
		RETURN_VALUE_IF_MSG(step == TileSet::CELL_NEIGHBOR_MAX, (HashMap<Vector2i, TileSet::TerrainsPattern>()), vformat("Invalid terrain path, %s is not a neighboring tile of %s", in_coords_array[i + 1], in_coords_array[i]));
		steps.push_back(step);
	}

	const TerrainStroke stroke = _trace_terrain_stroke(in_coords_array, [this, in_terrain_set](TileSet::CellNeighbor in_bit) {
		return tile_set->is_valid_terrain_peering_bit(in_terrain_set, in_bit);
	});
	RBSet<TerrainConstraint> constraints;
	for (const Vector2i &coords : in_coords_array) {
		_insert_painted(constraints, TerrainConstraint(tile_set, coords, in_terrain));
	}
	for (int i = 0; i < steps.size(); i++) {
		_insert_painted(constraints, TerrainConstraint(tile_set, in_coords_array[i], steps[i], in_terrain));
	}
	return _fill_terrain_stroke(stroke, in_terrain_set, constraints, in_ignore_empty_terrains);
}

HashMap<Vector2i, TileSet::TerrainsPattern> TileMapLayer::terrain_fill_pattern(const Vector<Vector2i> &in_coords_array, int in_terrain_set, TileSet::TerrainsPattern in_terrains_pattern, bool in_ignore_empty_terrains) const {
	RETURN_VALUE_IF(tile_set.is_null(), (HashMap<Vector2i, TileSet::TerrainsPattern>()));
	RETURN_VALUE_IF_BAD_INDEX(in_terrain_set, tile_set->get_terrain_sets_count(), (HashMap<Vector2i, TileSet::TerrainsPattern>()));
	const TerrainStroke stroke = _trace_terrain_stroke(in_coords_array, [this](TileSet::CellNeighbor in_bit) {
		return tile_set->is_existing_neighbor(in_bit);
	});

	RBSet<TerrainConstraint> constraints;
	for (const Vector2i &coords : in_coords_array) {
		for (const TerrainConstraint &constraint : _get_terrain_constraints_from_added_pattern(coords, in_terrain_set, in_terrains_pattern)) {
			_insert_painted(constraints, constraint);
		}
	}
	return _fill_terrain_stroke(stroke, in_terrain_set, constraints, in_ignore_empty_terrains);
}

TileMapCell TileMapLayer::get_cell(const Vector2i &in_coords) const {
	const CellData *found = tile_map_layer_data.getptr(in_coords);
	return found ? found->cell : TileMapCell();
}

void TileMapLayer::draw_tile(RID in_canvas_item, const Vector2 &in_position, const Ref<TileSet> in_tile_set, int in_atlas_source_id, const Vector2i &in_atlas_coords, int in_alternative_tile, int in_frame_arg, const TileData *in_tile_data_override, real_t in_normalized_animation_offset) {
	RETURN_IF(in_tile_set.is_null());
	RETURN_IF(!in_tile_set->has_source(in_atlas_source_id));
	RETURN_IF(!in_tile_set->get_source(in_atlas_source_id)->has_tile(in_atlas_coords));
	RETURN_IF(!in_tile_set->get_source(in_atlas_source_id)->has_alternative_tile(in_atlas_coords, in_alternative_tile));
	const TileSetAtlasSource *source = Object::cast_to<TileSetAtlasSource>(*in_tile_set->get_source(in_atlas_source_id));
	if (!source) {
		return;
	}
	if (in_frame_arg >= 0) {
		RETURN_IF_BAD_INDEX(in_frame_arg, source->get_tile_animation_frames_count(in_atlas_coords));
	}
	const Ref<Texture2D> texture = source->get_runtime_texture();
	const Vector2i grid_size = source->get_atlas_grid_size();
	if (texture.is_null() || in_atlas_coords.x >= grid_size.x || in_atlas_coords.y >= grid_size.y) {
		return;
	}

	const TileData *tile_data = in_tile_data_override ? in_tile_data_override : source->get_tile_data(in_atlas_coords, in_alternative_tile);
	Rect2 dest_rect;
	bool transpose;
	compute_transformed_tile_dest_rect(dest_rect, transpose, in_position, source->get_runtime_tile_texture_region(in_atlas_coords).size, tile_data, in_alternative_tile);
	const auto draw_frame = [&](int in_frame) {
		const Rect2i region = source->get_runtime_tile_texture_region(in_atlas_coords, in_frame);
		texture->draw_rect_region(in_canvas_item, dest_rect, region, tile_data->get_modulate(), transpose, in_tile_set->is_uv_clipping());
	};

	const int frame_count = source->get_tile_animation_frames_count(in_atlas_coords);
	if (in_frame_arg >= 0 || frame_count == 1) {
		draw_frame(MAX(in_frame_arg, 0));
		return;
	}
	// The rendering server plays the frames as time slices. Lengths are summed
	// before dividing by the speed, so rounding errors do not build up.
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const real_t speed = source->get_tile_animation_speed(in_atlas_coords);
	const real_t duration = source->get_tile_animation_total_duration(in_atlas_coords) / speed;
	const real_t offset = in_normalized_animation_offset * duration;
	real_t elapsed = 0.0;
	for (int frame = 0; frame < frame_count; frame++) {
		const real_t length = source->get_tile_animation_frame_duration(in_atlas_coords, frame);
		rs->canvas_item_add_animation_slice(in_canvas_item, duration, elapsed / speed, (elapsed + length) / speed, offset);
		draw_frame(frame);
		elapsed += length;
	}
	rs->canvas_item_add_animation_slice(in_canvas_item, 1.0, 0.0, 1.0, 0.0);
}

void TileMapLayer::compute_transformed_tile_dest_rect(Rect2 &out_dest_rect, bool &out_transpose, const Vector2 &in_position, const Vector2 &in_dest_rect_size, const TileData *in_tile_data, int in_alternative_tile) {
	ASSERT_IN_DEV_BUILD(in_tile_data);
	// A tile starts centered on the origin. Its own flips apply first, then its
	// texture origin, then the cell's flips, then the position.
	const CellTransform cell(in_alternative_tile);
	const bool tile_flip_h = in_tile_data->get_flip_h();
	const bool tile_flip_v = in_tile_data->get_flip_v();
	const bool transpose = in_tile_data->get_transpose() != cell.transpose;
	// A cell transpose swaps which of the tile's flips runs along each axis.
	const bool flip_h = cell.flip_h != (cell.transpose ? tile_flip_v : tile_flip_h);
	const bool flip_v = cell.flip_v != (cell.transpose ? tile_flip_h : tile_flip_v);

	// The draw command mirrors by the sign of the size and transposes by itself,
	// so the size stays untransposed. The position needs the transposed extent.
	Rect2 rect;
	rect.size = in_dest_rect_size + Size2(FP_ADJUST, FP_ADJUST);
	const Vector2 extent = transpose ? Vector2(rect.size.y, rect.size.x) : rect.size;
	if (flip_h) {
		rect.size.x = -rect.size.x;
	}
	if (flip_v) {
		rect.size.y = -rect.size.y;
	}

	const Vector2 texture_origin = in_tile_data->get_texture_origin();
	rect.position = -0.5f * extent;
	rect.position -= cell.transpose ? Vector2(texture_origin.y, texture_origin.x) : texture_origin;
	if (cell.flip_h) {
		rect.position.x = -(rect.position.x + extent.x);
	}
	if (cell.flip_v) {
		rect.position.y = -(rect.position.y + extent.y);
	}
	rect.position += in_position;

	out_dest_rect = rect;
	out_transpose = transpose;
}

void TileMapLayer::set_cell(const Vector2i &in_coords, int in_source_id, const Vector2i &in_atlas_coords, int in_alternative_tile) {
	// A tile is named by all three parts, so one missing part empties the cell.
	const bool erasing = in_source_id == TileSet::INVALID_SOURCE || in_atlas_coords == TileSetSource::INVALID_ATLAS_COORDS || in_alternative_tile == TileSetSource::INVALID_TILE_ALTERNATIVE;
	const TileMapCell wanted = erasing ? TileMapCell() : TileMapCell(in_source_id, in_atlas_coords, in_alternative_tile);

	HashMap<Vector2i, CellData>::Iterator found = tile_map_layer_data.find(in_coords);
	if (!found) {
		if (erasing) {
			return;
		}
		CellData fresh;
		fresh.coords = in_coords;
		found = tile_map_layer_data.insert(in_coords, fresh);
	} else if (found->value.cell.source_id == (erasing ? TileSet::INVALID_SOURCE : in_source_id) &&
			found->value.cell.get_atlas_coords() == (erasing ? TileSetSource::INVALID_ATLAS_COORDS : in_atlas_coords) &&
			found->value.cell.alternative_tile == (erasing ? TileSetSource::INVALID_TILE_ALTERNATIVE : in_alternative_tile)) {
		return;
	}

	found->value.cell = wanted;
	if (!found->value.dirty_list_element.in_list()) {
		dirty.cell_list.add(&found->value.dirty_list_element);
	}
	_queue_internal_update();
	used_rect_cache_dirty = true;
}

void TileMapLayer::erase_cell(const Vector2i &in_coords) {
	set_cell(in_coords, TileSet::INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);
}

void TileMapLayer::fix_invalid_tiles() {
	RETURN_IF_MSG(tile_set.is_null(), "Cannot call fix_invalid_tiles() on a TileMapLayer without a valid TileSet.");

	// Sorted, so the cells are erased in the same order every time.
	RBSet<Vector2i> broken;
	for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		const TileMapCell &cell = kv.value.cell;
		const TileSetSource *source = *tile_set->get_source(cell.source_id);
		if (!source || !source->has_tile(cell.get_atlas_coords()) || !source->has_alternative_tile(cell.get_atlas_coords(), cell.alternative_tile)) {
			broken.insert(kv.key);
		}
	}
	for (const Vector2i &coords : broken) {
		erase_cell(coords);
	}
}

void TileMapLayer::clear() {
	// Remove all tiles.
	for (KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		erase_cell(kv.key);
	}
	used_rect_cache_dirty = true;
}

int TileMapLayer::get_cell_source_id(const Vector2i &in_coords) const {
	return get_cell(in_coords).source_id;
}

Vector2i TileMapLayer::get_cell_atlas_coords(const Vector2i &in_coords) const {
	return get_cell(in_coords).get_atlas_coords();
}

int TileMapLayer::get_cell_alternative_tile(const Vector2i &in_coords) const {
	return get_cell(in_coords).alternative_tile;
}

TileData *TileMapLayer::get_cell_tile_data(const Vector2i &in_coords) const {
	const TileMapCell cell = get_cell(in_coords);
	if (cell.source_id == TileSet::INVALID_SOURCE || tile_set.is_null()) {
		return nullptr;
	}
	const Ref<TileSetAtlasSource> source = tile_set->get_source(cell.source_id);
	return source.is_valid() ? source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile) : nullptr;
}

TypedArray<Vector2i> TileMapLayer::get_used_cells() const {
	// An invalid filter matches anything.
	return get_used_cells_by_id(TileSet::INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);
}

TypedArray<Vector2i> TileMapLayer::get_used_cells_by_id(int in_source_id, const Vector2i &in_atlas_coords, int in_alternative_tile) const {
	TypedArray<Vector2i> matches;
	for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		const TileMapCell &cell = kv.value.cell;
		if (cell.source_id == TileSet::INVALID_SOURCE) {
			continue;
		}
		const bool source_matches = in_source_id == TileSet::INVALID_SOURCE || in_source_id == cell.source_id;
		const bool atlas_matches = in_atlas_coords == TileSetSource::INVALID_ATLAS_COORDS || in_atlas_coords == cell.get_atlas_coords();
		const bool alternative_matches = in_alternative_tile == TileSetSource::INVALID_TILE_ALTERNATIVE || in_alternative_tile == cell.alternative_tile;
		if (source_matches && atlas_matches && alternative_matches) {
			matches.push_back(kv.key);
		}
	}
	return matches;
}

Rect2i TileMapLayer::get_used_rect() const {
	if (!used_rect_cache_dirty) {
		return used_rect_cache;
	}
	used_rect_cache = Rect2i();
	bool empty = true;
	for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		if (kv.value.cell.source_id == TileSet::INVALID_SOURCE) {
			continue;
		}
		if (empty) {
			used_rect_cache = Rect2i(kv.key, Size2i());
			empty = false;
		}
		used_rect_cache.expand_to(kv.key);
	}
	// The bounds name top left corners, so the last cell adds its own size.
	if (!empty) {
		used_rect_cache.size += Vector2i(1, 1);
	}
	used_rect_cache_dirty = false;
	return used_rect_cache;
}

bool TileMapLayer::is_cell_flipped_h(const Vector2i &in_coords) const {
	return get_cell_alternative_tile(in_coords) & TileSetAtlasSource::TRANSFORM_FLIP_H;
}

bool TileMapLayer::is_cell_flipped_v(const Vector2i &in_coords) const {
	return get_cell_alternative_tile(in_coords) & TileSetAtlasSource::TRANSFORM_FLIP_V;
}

bool TileMapLayer::is_cell_transposed(const Vector2i &in_coords) const {
	return get_cell_alternative_tile(in_coords) & TileSetAtlasSource::TRANSFORM_TRANSPOSE;
}

// A cell's place in a pattern. Stacked layouts stagger every other row or
// column, so a pattern cut at an odd one shifts its staggered cells.
Vector2i TileMapLayer::_get_pattern_coords(const Vector2i &in_coords, const Vector2i &in_min) const {
	Vector2i local = in_coords - in_min;
	const TileSet::TileLayout layout = tile_set->get_tile_layout();
	const bool staggered = layout == TileSet::TILE_LAYOUT_STACKED || layout == TileSet::TILE_LAYOUT_STACKED_OFFSET;
	if (tile_set->get_tile_shape() == TileSet::TILE_SHAPE_SQUARE || !staggered) {
		return local;
	}
	const int across = tile_set->get_tile_offset_axis() == TileSet::TILE_OFFSET_AXIS_HORIZONTAL ? 1 : 0;
	if (in_min[across] % 2 && local[across] % 2) {
		local[1 - across] += layout == TileSet::TILE_LAYOUT_STACKED ? -1 : 1;
	}
	return local;
}

Ref<TileMapPattern> TileMapLayer::get_pattern(TypedArray<Vector2i> in_coords_array) {
	RETURN_VALUE_IF(tile_set.is_null(), nullptr);
	Ref<TileMapPattern> output;
	output.instantiate();
	if (in_coords_array.is_empty()) {
		return output;
	}

	Vector2i min = in_coords_array[0];
	for (int i = 1; i < in_coords_array.size(); i++) {
		min = min.min(Vector2i(in_coords_array[i]));
	}
	LocalVector<Vector2i> places;
	// A shifted cell can land before the pattern's origin, so all move over.
	Vector2i shift;
	for (int i = 0; i < in_coords_array.size(); i++) {
		const Vector2i place = _get_pattern_coords(in_coords_array[i], min);
		shift = shift.max(Vector2i(place.x < 0, place.y < 0));
		places.push_back(place);
	}
	for (uint32_t i = 0; i < places.size(); i++) {
		const Vector2i coords = in_coords_array[i];
		output->set_cell(places[i] + shift, get_cell_source_id(coords), get_cell_atlas_coords(coords), get_cell_alternative_tile(coords));
	}
	return output;
}

void TileMapLayer::set_pattern(const Vector2i &in_position, const Ref<TileMapPattern> in_pattern) {
	RETURN_IF(tile_set.is_null());
	RETURN_IF(in_pattern.is_null());
	const TypedArray<Vector2i> used_cells = in_pattern->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		const Vector2i from = used_cells[i];
		set_cell(tile_set->map_pattern(in_position, from, in_pattern), in_pattern->get_cell_source_id(from), in_pattern->get_cell_atlas_coords(from), in_pattern->get_cell_alternative_tile(from));
	}
}

static Vector<Vector2i> _to_coords(const TypedArray<Vector2i> &in_cells) {
	Vector<Vector2i> coords;
	for (int i = 0; i < in_cells.size(); i++) {
		coords.push_back(in_cells[i]);
	}
	return coords;
}

// Gives each painted cell a random fitting tile. Around the stroke a cell keeps
// its tile unless its terrains have to change.
void TileMapLayer::_paint_terrain(const HashMap<Vector2i, TileSet::TerrainsPattern> &in_fill, const Vector<Vector2i> &in_painted, int in_terrain_set) {
	HashSet<Vector2i> painted;
	for (const Vector2i &coords : in_painted) {
		painted.insert(coords);
	}
	for (const KeyValue<Vector2i, TileSet::TerrainsPattern> &kv : in_fill) {
		if (painted.has(kv.key) || _get_terrains_pattern_at(kv.key, in_terrain_set) != kv.value) {
			const TileMapCell tile = tile_set->get_random_tile_from_terrains_pattern(in_terrain_set, kv.value);
			set_cell(kv.key, tile.source_id, tile.get_atlas_coords(), tile.alternative_tile);
		}
	}
}

void TileMapLayer::set_cells_terrain_connect(TypedArray<Vector2i> in_cells, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains) {
	RETURN_IF(tile_set.is_null());
	RETURN_IF_BAD_INDEX(in_terrain_set, tile_set->get_terrain_sets_count());
	const Vector<Vector2i> cells = _to_coords(in_cells);
	_paint_terrain(terrain_fill_connect(cells, in_terrain_set, in_terrain, in_ignore_empty_terrains), cells, in_terrain_set);
}

void TileMapLayer::set_cells_terrain_path(TypedArray<Vector2i> in_path, int in_terrain_set, int in_terrain, bool in_ignore_empty_terrains) {
	RETURN_IF(tile_set.is_null());
	RETURN_IF_BAD_INDEX(in_terrain_set, tile_set->get_terrain_sets_count());
	const Vector<Vector2i> path = _to_coords(in_path);
	_paint_terrain(terrain_fill_path(path, in_terrain_set, in_terrain, in_ignore_empty_terrains), path, in_terrain_set);
}

#ifndef PHYSICS_PLANAR_DISABLED
bool TileMapLayer::has_body_rid(RID in_physics_body) const {
	return bodies_coords.has(in_physics_body);
}

Vector2i TileMapLayer::get_coords_for_body_rid(RID in_physics_body) const {
	const Vector2i *found = bodies_coords.getptr(in_physics_body);
	RETURN_VALUE_IF_NULL(found, Vector2i());
	return *found;
}
#endif // PHYSICS_PLANAR_DISABLED

void TileMapLayer::update_internals() {
	_internal_update(false);
}

void TileMapLayer::notify_runtime_tile_data_update() {
	dirty.flags[TileMapLayer::DIRTY_FLAGS_LAYER_RUNTIME_UPDATE] = true;
	_queue_internal_update();
	emit_signal(CoreStringName(changed));
}

Vector2i TileMapLayer::map_pattern(const Vector2i &in_position_in_tilemap, const Vector2i &in_coords_in_pattern, Ref<TileMapPattern> in_pattern) {
	RETURN_VALUE_IF(tile_set.is_null(), Vector2i());
	return tile_set->map_pattern(in_position_in_tilemap, in_coords_in_pattern, in_pattern);
}

TypedArray<Vector2i> TileMapLayer::get_surrounding_cells(const Vector2i &in_coords) {
	RETURN_VALUE_IF(tile_set.is_null(), TypedArray<Vector2i>());
	return tile_set->get_surrounding_cells(in_coords);
}

Vector2i TileMapLayer::get_neighbor_cell(const Vector2i &in_coords, TileSet::CellNeighbor in_cell_neighbor) const {
	RETURN_VALUE_IF(tile_set.is_null(), Vector2i());
	return tile_set->get_neighbor_cell(in_coords, in_cell_neighbor);
}

Vector2 TileMapLayer::map_to_local(const Vector2i &in_pos_arg) const {
	RETURN_VALUE_IF(tile_set.is_null(), Vector2());
	return tile_set->map_to_local(in_pos_arg);
}

Vector2i TileMapLayer::local_to_map(const Vector2 &in_pos_arg) const {
	RETURN_VALUE_IF(tile_set.is_null(), Vector2i());
	return tile_set->local_to_map(in_pos_arg);
}

void TileMapLayer::set_enabled(bool in_enabled) {
	if (enabled != in_enabled) {
		enabled = in_enabled;
		_mark_changed(DIRTY_FLAGS_LAYER_ENABLED);
	}
}

bool TileMapLayer::is_enabled() const {
	return enabled;
}

void TileMapLayer::set_tile_set(const Ref<TileSet> &in_tile_set) {
	if (tile_set == in_tile_set) {
		return;
	}
	const Callable on_changed = member_callable(this, &TileMapLayer::_tile_set_changed);
	_queue_dirty(DIRTY_FLAGS_TILE_SET);
	if (tile_set.is_valid()) {
		tile_set->disconnect_changed(on_changed);
	}
	tile_set = in_tile_set;
	if (tile_set.is_valid()) {
		tile_set->connect_changed(on_changed);
	}
	emit_signal(CoreStringName(changed));
	// Some properties are read only without a tile set.
	notify_property_list_changed();
}

Ref<TileSet> TileMapLayer::get_tile_set() const {
	return tile_set;
}

void TileMapLayer::set_highlight_mode(HighlightMode in_highlight_mode) {
	// An editor view setting, so the layer does not count as changed.
	if (highlight_mode != in_highlight_mode) {
		highlight_mode = in_highlight_mode;
		_queue_dirty(DIRTY_FLAGS_LAYER_HIGHLIGHT_MODE);
	}
}

TileMapLayer::HighlightMode TileMapLayer::get_highlight_mode() const {
	return highlight_mode;
}

// Saved cells are a two byte format number, then a fixed record for each cell:
// x, y, source, atlas x, atlas y and alternative, sixteen bits each.
static constexpr int FORMAT_SIZE = 2;
static constexpr int CELL_RECORD_SIZE = 12;

void TileMapLayer::set_tile_map_data_from_array(const Vector<uint8_t> &in_data_arg) {
	if (in_data_arg.is_empty()) {
		clear();
		return;
	}
	const int size = in_data_arg.size();
	const uint8_t *bytes = in_data_arg.ptr();
	RETURN_IF_MSG(size < FORMAT_SIZE, "Corrupted tile map data: not enough bytes.");
	const uint16_t format = decode_uint16(bytes);
	RETURN_IF_MSG(format >= TileMapLayerDataFormat::TILE_MAP_LAYER_DATA_FORMAT_MAX, vformat("Unsupported tile map data format: %s. Expected format ID lower or equal to: %s", format, TileMapLayerDataFormat::TILE_MAP_LAYER_DATA_FORMAT_MAX - 1));

	clear();
	for (int at = FORMAT_SIZE; at < size; at += CELL_RECORD_SIZE) {
		RETURN_IF_MSG(at + CELL_RECORD_SIZE > size, vformat("Corrupted tile map data: tiles might be missing."));
		const uint8_t *record = bytes + at;
		const Vector2i coords(int16_t(decode_uint16(record)), int16_t(decode_uint16(record + 2)));
		set_cell(coords, decode_uint16(record + 4), Vector2i(decode_uint16(record + 6), decode_uint16(record + 8)), decode_uint16(record + 10));
	}
}

Vector<uint8_t> TileMapLayer::get_tile_map_data_as_array() const {
	Vector<uint8_t> output;
	if (tile_map_layer_data.is_empty()) {
		return output;
	}
	output.resize(FORMAT_SIZE + tile_map_layer_data.size() * CELL_RECORD_SIZE);
	uint8_t *bytes = output.ptrw();
	encode_uint16(TileMapLayerDataFormat::TILE_MAP_LAYER_DATA_FORMAT_MAX - 1, bytes);
	bytes += FORMAT_SIZE;

	for (const KeyValue<Vector2i, CellData> &kv : tile_map_layer_data) {
		const TileMapCell &cell = kv.value.cell;
		const int fields[] = { kv.key.x, kv.key.y, cell.source_id, cell.coord_x, cell.coord_y, cell.alternative_tile };
		for (const int field : fields) {
			encode_uint16(static_cast<uint16_t>(field), bytes);
			bytes += 2;
		}
	}
	return output;
}

void TileMapLayer::set_self_modulate(const Color &in_self_modulate) {
	if (get_self_modulate() != in_self_modulate) {
		CanvasItem::set_self_modulate(in_self_modulate);
		_mark_changed(DIRTY_FLAGS_LAYER_SELF_MODULATE);
	}
}

void TileMapLayer::set_y_sort_enabled(bool in_y_sort_enabled) {
	if (is_y_sort_enabled() == in_y_sort_enabled) {
		return;
	}
	CanvasItem::set_y_sort_enabled(in_y_sort_enabled);
	_mark_changed(DIRTY_FLAGS_LAYER_Y_SORT_ENABLED);
	notify_property_list_changed();
	_update_notify_local_transform();
}

void TileMapLayer::set_y_sort_origin(int in_y_sort_origin) {
	if (y_sort_origin != in_y_sort_origin) {
		y_sort_origin = in_y_sort_origin;
		_mark_changed(DIRTY_FLAGS_LAYER_Y_SORT_ORIGIN);
	}
}

int TileMapLayer::get_y_sort_origin() const {
	return y_sort_origin;
}

void TileMapLayer::set_x_draw_order_reversed(bool in_x_draw_order_reversed) {
	if (x_draw_order_reversed != in_x_draw_order_reversed) {
		x_draw_order_reversed = in_x_draw_order_reversed;
		_mark_changed(DIRTY_FLAGS_LAYER_X_DRAW_ORDER_REVERSED);
	}
}

bool TileMapLayer::is_x_draw_order_reversed() const {
	return x_draw_order_reversed;
}

void TileMapLayer::set_z_index(int in_z_index) {
	if (get_z_index() != in_z_index) {
		CanvasItem::set_z_index(in_z_index);
		_mark_changed(DIRTY_FLAGS_LAYER_Z_INDEX);
	}
}

void TileMapLayer::set_light_mask(int in_light_mask) {
	if (get_light_mask() != in_light_mask) {
		CanvasItem::set_light_mask(in_light_mask);
		_mark_changed(DIRTY_FLAGS_LAYER_LIGHT_MASK);
	}
}

void TileMapLayer::set_rendering_quadrant_size(int in_size_arg) {
	if (rendering_quadrant_size == in_size_arg) {
		return;
	}
	RETURN_IF_MSG(in_size_arg < 1, "TileMapQuadrant size cannot be smaller than 1.");
	rendering_quadrant_size = in_size_arg;
	_mark_changed(DIRTY_FLAGS_LAYER_RENDERING_QUADRANT_SIZE);
}

int TileMapLayer::get_rendering_quadrant_size() const {
	return rendering_quadrant_size;
}

void TileMapLayer::set_collision_enabled(bool in_enabled) {
	if (collision_enabled != in_enabled) {
		collision_enabled = in_enabled;
		_mark_changed(DIRTY_FLAGS_LAYER_COLLISION_ENABLED);
	}
}

bool TileMapLayer::is_collision_enabled() const {
	return collision_enabled;
}

void TileMapLayer::set_use_kinematic_bodies(bool in_use_kinematic_bodies) {
	if (use_kinematic_bodies == in_use_kinematic_bodies) {
		return;
	}
	use_kinematic_bodies = in_use_kinematic_bodies;
	dirty.flags[DIRTY_FLAGS_LAYER_USE_KINEMATIC_BODIES] = true;
	_queue_internal_update();
	emit_signal(CoreStringName(changed));
}

bool TileMapLayer::is_using_kinematic_bodies() const {
	return use_kinematic_bodies;
}

void TileMapLayer::set_collision_visibility_mode(TileMapLayer::DebugVisibilityMode in_show_collision) {
	if (collision_visibility_mode != in_show_collision) {
		collision_visibility_mode = in_show_collision;
		_mark_changed(DIRTY_FLAGS_LAYER_COLLISION_VISIBILITY_MODE);
	}
}

TileMapLayer::DebugVisibilityMode TileMapLayer::get_collision_visibility_mode() const {
	return collision_visibility_mode;
}

void TileMapLayer::set_physics_quadrant_size(int in_size_arg) {
	if (physics_quadrant_size == in_size_arg) {
		return;
	}
	RETURN_IF_MSG(in_size_arg < 1, "Physics quandrant size cannot be smaller than 1.");
	physics_quadrant_size = in_size_arg;
	_mark_changed(DIRTY_FLAGS_LAYER_PHYSICS_QUADRANT_SIZE);
}

int TileMapLayer::get_physics_quadrant_size() const {
	return physics_quadrant_size;
}

void TileMapLayer::set_occlusion_enabled(bool in_enabled) {
	if (occlusion_enabled != in_enabled) {
		occlusion_enabled = in_enabled;
		_mark_changed(DIRTY_FLAGS_LAYER_OCCLUSION_ENABLED);
	}
}

bool TileMapLayer::is_occlusion_enabled() const {
	return occlusion_enabled;
}

#ifndef NAVIGATION_PLANAR_DISABLED
void TileMapLayer::set_navigation_enabled(bool in_enabled) {
	if (navigation_enabled != in_enabled) {
		navigation_enabled = in_enabled;
		_mark_changed(DIRTY_FLAGS_LAYER_NAVIGATION_ENABLED);
	}
}

bool TileMapLayer::is_navigation_enabled() const {
	return navigation_enabled;
}

void TileMapLayer::set_navigation_map(RID in_map) {
	if (navigation_map_override != in_map) {
		navigation_map_override = in_map;
		_mark_changed(DIRTY_FLAGS_LAYER_NAVIGATION_MAP);
	}
}

RID TileMapLayer::get_navigation_map() const {
	if (navigation_map_override.is_valid()) {
		return navigation_map_override;
	}
	return is_inside_stage() ? get_world_2d()->get_navigation_map() : RID();
}

void TileMapLayer::set_navigation_visibility_mode(TileMapLayer::DebugVisibilityMode in_show_navigation) {
	if (navigation_visibility_mode != in_show_navigation) {
		navigation_visibility_mode = in_show_navigation;
		_mark_changed(DIRTY_FLAGS_LAYER_NAVIGATION_VISIBILITY_MODE);
	}
}

TileMapLayer::DebugVisibilityMode TileMapLayer::get_navigation_visibility_mode() const {
	return navigation_visibility_mode;
}

void TileMapLayer::navmesh_parse_init() {
	RETURN_IF_NULL(NavigationSystem2D::get_singleton());
	if (!_navmesh_source_geometry_parser.is_valid()) {
		_navmesh_source_geometry_parsing_callback = static_callable(&TileMapLayer::navmesh_parse_source_geometry);
		_navmesh_source_geometry_parser = NavigationSystem2D::get_singleton()->source_geometry_parser_create();
		NavigationSystem2D::get_singleton()->source_geometry_parser_set_callback(_navmesh_source_geometry_parser, _navmesh_source_geometry_parsing_callback);
	}
}

// One placed tile, as the navigation mesh baker reads it.
struct NavmeshTile {
	const TileData *tile_data;
	Transform2D xform;
	CellTransform cell;
};

static void _add_traversable_outlines(const NavmeshTile &in_tile, int in_layer_count, NavigationMeshSourceGeometryData2D &io_geometry) {
	const CellTransform &cell = in_tile.cell;
	for (int layer = 0; layer < in_layer_count; layer++) {
		const Ref<NavigationPolygon> polygon = in_tile.tile_data->get_navigation_polygon(layer, cell.flip_h, cell.flip_v, cell.transpose);
		if (polygon.is_null()) {
			continue;
		}
		for (int i = 0; i < polygon->get_outline_count(); i++) {
			const Vector<Vector2> outline = polygon->get_outline(i);
			if (!outline.is_empty()) {
				io_geometry._add_traversable_outline(in_tile.xform.xform(outline));
			}
		}
	}
}

#ifndef PHYSICS_PLANAR_DISABLED
static void _add_obstruction_outlines(const NavmeshTile &in_tile, const Ref<TileSet> &in_tile_set, uint32_t in_collision_mask, NavigationMeshSourceGeometryData2D &io_geometry) {
	const CellTransform &cell = in_tile.cell;
	for (int layer = 0; layer < in_tile_set->get_physics_layers_count(); layer++) {
		if (!(in_tile_set->get_physics_layer_collision_layer(layer) & in_collision_mask)) {
			continue;
		}
		for (int i = 0; i < in_tile.tile_data->get_collision_polygons_count(layer); i++) {
			PackedVector2Array points = in_tile.tile_data->get_collision_polygon_points(layer, i);
			if (points.is_empty()) {
				continue;
			}
			if (cell.flip_h || cell.flip_v || cell.transpose) {
				points = TileData::get_transformed_vertices(points, cell.flip_h, cell.flip_v, cell.transpose);
			}
			io_geometry._add_obstruction_outline(in_tile.xform.xform(points));
		}
	}
}
#endif // PHYSICS_PLANAR_DISABLED

void TileMapLayer::navmesh_parse_source_geometry(const Ref<NavigationPolygon> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData2D> in_source_geometry_data, Entity *in_node_arg) {
	TileMapLayer *layer = Object::cast_to<TileMapLayer>(in_node_arg);
	if (!layer || layer->get_tile_set().is_null()) {
		return;
	}
	const Ref<TileSet> tile_set = layer->get_tile_set();
	const int navigation_layers = tile_set->get_navigation_layers_count();
	bool has_obstructions = false;
#ifndef PHYSICS_PLANAR_DISABLED
	has_obstructions = tile_set->get_physics_layers_count() > 0;
	const NavigationPolygon::ParsedGeometryType parsed = in_navigation_mesh->get_parsed_geometry_type();
	const bool reads_static = parsed == NavigationPolygon::PARSED_GEOMETRY_STATIC_COLLIDERS || parsed == NavigationPolygon::PARSED_GEOMETRY_BOTH;
	// A mask of zero matches no layer.
	const uint32_t collision_mask = reads_static ? in_navigation_mesh->get_parsed_collision_mask() : 0;
#endif // PHYSICS_PLANAR_DISABLED
	if (navigation_layers <= 0 && !has_obstructions) {
		return;
	}

	const Transform2D layer_xform = in_source_geometry_data->root_node_transform * layer->get_global_transform();
	for (const KeyValue<Vector2i, CellData> &kv : layer->get_tile_map_layer_data()) {
		const TileData *tile_data = layer->get_cell_tile_data(kv.key);
		if (!tile_data) {
			continue;
		}
		const NavmeshTile tile = { tile_data, layer_xform * _translation(layer->map_to_local(kv.key)), CellTransform(layer->get_cell_alternative_tile(kv.key)) };
		_add_traversable_outlines(tile, navigation_layers, **in_source_geometry_data);
#ifndef PHYSICS_PLANAR_DISABLED
		_add_obstruction_outlines(tile, tile_set, collision_mask, **in_source_geometry_data);
#endif // PHYSICS_PLANAR_DISABLED
	}
}
#endif // NAVIGATION_PLANAR_DISABLED

TileMapLayer::TileMapLayer() {
	set_notify_transform(true);

#if defined(DEBUG_ENABLED) && !defined(PHYSICS_PLANAR_DISABLED)
	PhysicsSystem2D::get_singleton()->connect("_debug_changed", member_callable(this, &TileMapLayer::_physics_debug_changed));
#endif
}

TileMapLayer::~TileMapLayer() {
	clear();
	_internal_update(true);
}

/* Terrain bit geometry. */

// Neighboring cells share sides and corners. Each shared one is a numbered bit
// of one of those cells, so two cells asking about it get the same constraint.

// A side or corner of a cell is bit `bit` of the cell one step `toward`.
struct TerrainBitOwner {
	TileSet::CellNeighbor side;
	int bit;
	TileSet::CellNeighbor toward;
};

// The cell one step `toward` from a bit's owner touches it at `side`.
struct TerrainBitSharer {
	int bit;
	TileSet::CellNeighbor toward;
	TileSet::CellNeighbor side;
};

struct TerrainLayout {
	Span<TerrainBitOwner> owners;
	Span<TerrainBitSharer> sharers;
};

// No step, so the cell itself.
static constexpr TileSet::CellNeighbor HERE = TileSet::CELL_NEIGHBOR_MAX;

static constexpr TerrainBitOwner SQUARE_OWNERS[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_SIDE, 1, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER, 2, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, 3, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER, 2, TileSet::CELL_NEIGHBOR_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_LEFT_SIDE, 1, TileSet::CELL_NEIGHBOR_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER, 2, TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER },
	{ TileSet::CELL_NEIGHBOR_TOP_SIDE, 3, TileSet::CELL_NEIGHBOR_TOP_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER, 2, TileSet::CELL_NEIGHBOR_TOP_SIDE },
};

static constexpr TerrainBitSharer SQUARE_SHARERS[] = {
	{ 1, HERE, TileSet::CELL_NEIGHBOR_RIGHT_SIDE },
	{ 1, TileSet::CELL_NEIGHBOR_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_LEFT_SIDE },
	{ 2, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER, TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER },
	{ 3, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE },
	{ 3, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, TileSet::CELL_NEIGHBOR_TOP_SIDE },
};

static constexpr TerrainBitOwner ISOMETRIC_OWNERS[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_CORNER, 2, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 1, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_CORNER, 2, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 3, HERE },
	{ TileSet::CELL_NEIGHBOR_LEFT_CORNER, 2, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 1, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_CORNER, 2, TileSet::CELL_NEIGHBOR_TOP_CORNER },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 3, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
};

static constexpr TerrainBitSharer ISOMETRIC_SHARERS[] = {
	{ 1, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE },
	{ 1, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ 2, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_LEFT_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_BOTTOM_CORNER, TileSet::CELL_NEIGHBOR_TOP_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, TileSet::CELL_NEIGHBOR_RIGHT_CORNER },
	{ 3, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE },
	{ 3, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
};

// Half offset shapes, offset along the horizontal axis.
static constexpr TerrainBitOwner HORIZONTAL_OWNERS[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_SIDE, 1, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER, 2, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 3, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_CORNER, 4, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 5, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER, 2, TileSet::CELL_NEIGHBOR_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_LEFT_SIDE, 1, TileSet::CELL_NEIGHBOR_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER, 4, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 3, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_CORNER, 2, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 5, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER, 4, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
};

static constexpr TerrainBitSharer HORIZONTAL_SHARERS[] = {
	{ 1, HERE, TileSet::CELL_NEIGHBOR_RIGHT_SIDE },
	{ 1, TileSet::CELL_NEIGHBOR_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_LEFT_SIDE },
	{ 2, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER },
	{ 2, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_TOP_CORNER },
	{ 3, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE },
	{ 3, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ 4, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_CORNER },
	{ 4, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER },
	{ 4, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER },
	{ 5, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE },
	{ 5, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
};

// Half offset shapes, offset along the vertical axis.
static constexpr TerrainBitOwner VERTICAL_OWNERS[] = {
	{ TileSet::CELL_NEIGHBOR_RIGHT_CORNER, 1, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, 2, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER, 3, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, 4, HERE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER, 1, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, 5, HERE },
	{ TileSet::CELL_NEIGHBOR_LEFT_CORNER, 3, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE, 2, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER, 1, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_SIDE, 4, TileSet::CELL_NEIGHBOR_TOP_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_CORNER, 3, TileSet::CELL_NEIGHBOR_TOP_SIDE },
	{ TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, 5, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
};

static constexpr TerrainBitSharer VERTICAL_SHARERS[] = {
	{ 1, HERE, TileSet::CELL_NEIGHBOR_RIGHT_CORNER },
	{ 1, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_CORNER },
	{ 1, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER },
	{ 2, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE },
	{ 2, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_TOP_LEFT_SIDE },
	{ 3, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER },
	{ 3, TileSet::CELL_NEIGHBOR_BOTTOM_RIGHT_SIDE, TileSet::CELL_NEIGHBOR_LEFT_CORNER },
	{ 3, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, TileSet::CELL_NEIGHBOR_TOP_LEFT_CORNER },
	{ 4, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE },
	{ 4, TileSet::CELL_NEIGHBOR_BOTTOM_SIDE, TileSet::CELL_NEIGHBOR_TOP_SIDE },
	{ 5, HERE, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE },
	{ 5, TileSet::CELL_NEIGHBOR_BOTTOM_LEFT_SIDE, TileSet::CELL_NEIGHBOR_TOP_RIGHT_SIDE },
};

static TerrainLayout _terrain_layout_of(const Ref<TileSet> &in_tile_set) {
	const TileSet::TileShape shape = in_tile_set->get_tile_shape();
	if (shape == TileSet::TILE_SHAPE_SQUARE) {
		return { SQUARE_OWNERS, SQUARE_SHARERS };
	}
	if (shape == TileSet::TILE_SHAPE_ISOMETRIC) {
		return { ISOMETRIC_OWNERS, ISOMETRIC_SHARERS };
	}
	if (in_tile_set->get_tile_offset_axis() == TileSet::TILE_OFFSET_AXIS_HORIZONTAL) {
		return { HORIZONTAL_OWNERS, HORIZONTAL_SHARERS };
	}
	return { VERTICAL_OWNERS, VERTICAL_SHARERS };
}

HashMap<Vector2i, TileSet::CellNeighbor> TerrainConstraint::get_overlapping_coords_and_peering_bits() const {
	HashMap<Vector2i, TileSet::CellNeighbor> output;
	RETURN_VALUE_IF(is_center_bit(), output);
	RETURN_VALUE_IF(tile_set.is_null(), output);
	for (const TerrainBitSharer &sharer : _terrain_layout_of(tile_set).sharers) {
		if (sharer.bit != bit) {
			continue;
		}
		const Vector2i coords = sharer.toward == HERE ? base_cell_coords : tile_set->get_neighbor_cell(base_cell_coords, sharer.toward);
		output[coords] = sharer.side;
	}
	if (output.is_empty()) {
		RETURN_VALUE_AFTER_ERROR(output);
	}
	return output;
}

TerrainConstraint::TerrainConstraint(Ref<TileSet> in_tile_set, const Vector2i &in_position, int in_terrain) {
	RETURN_IF(in_tile_set.is_null());
	tile_set = in_tile_set;
	bit = 0;
	base_cell_coords = in_position;
	terrain = in_terrain;
}

TerrainConstraint::TerrainConstraint(Ref<TileSet> in_tile_set, const Vector2i &in_position, const TileSet::CellNeighbor &in_bit, int in_terrain) {
	RETURN_IF(in_tile_set.is_null());
	tile_set = in_tile_set;
	for (const TerrainBitOwner &owner : _terrain_layout_of(tile_set).owners) {
		if (owner.side != in_bit) {
			continue;
		}
		bit = owner.bit;
		base_cell_coords = owner.toward == HERE ? in_position : tile_set->get_neighbor_cell(in_position, owner.toward);
		terrain = in_terrain;
		return;
	}
	RETURN_AFTER_ERROR();
}
