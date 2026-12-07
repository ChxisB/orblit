/**************************************************************************/
/*  voxel_terrain_3d.cpp                                                  */

#include "voxel_terrain_3d.h"

#include "voxel_coarse.h"
#include "voxel_ray.h"
#include "voxel_save.h"

#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/mesh.h"
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/viewport.h"

namespace {
constexpr float MIN_VOXEL_SIZE = 0.01f;
constexpr int MAX_VIEW_DISTANCE = 12;
constexpr int MAX_VIEW_HEIGHT = 8;
constexpr int MAX_UNDO = 256;
// A mesh stays this many chunks past the view, so that a viewer turning at the edge does not
// make and free the same chunk each frame. The field keeps one more, for the mesh's neighbors.
constexpr int KEEP_MARGIN = 2;
} //namespace

void VoxelTerrain3D::rebuild_order() {
	view_order.clear();
	// The view box grows by one chunk when a coarser level rounds it outward to pairs, and every
	// chunk that is meshed needs its neighbors.
	const int margin = lod_levels > 0 ? 2 : 1;
	const int reach = view_distance + margin;
	const int height = view_height + margin;
	for (int z = -reach; z <= reach; z++) {
		for (int y = -height; y <= height; y++) {
			for (int x = -reach; x <= reach; x++) {
				view_order.push_back(Vector3i(x, y, z));
			}
		}
	}
	view_order.sort_custom<VoxelNearestFirst>();
	lod.configure(lod_levels, view_distance, view_height);
	lod_cache_valid = false;
	evict_pending = true;
	settled = false;
}

void VoxelTerrain3D::restart_generation() {
	generator = VoxelGenerator(generator_settings);
	generator_settings = generator.get_settings();
	scratch.clear();
	for (const KeyValue<Vector3i, VoxelChunk> &kv : field.get_chunks()) {
		if (!kv.value.is_edited()) {
			scratch.push_back(kv.key);
		}
	}
	for (const Vector3i &position : scratch) {
		field.remove_chunk(position);
	}
	for (KeyValue<Vector3i, ChunkView> &kv : views) {
		free_view(kv.value);
	}
	views.clear();
	stale.clear();
	scratch.clear();
	clear_lod();
	settled = false;
}

bool VoxelTerrain3D::is_within(const Vector3i &in_chunk, int in_distance, int in_height_arg) const {
	const Vector3i away = (in_chunk - viewer_chunk).abs();
	return away.x <= in_distance && away.z <= in_distance && away.y <= in_height_arg;
}

bool VoxelTerrain3D::is_near(const Vector3i &in_chunk) const {
	return collision_distance > 0 && is_within(in_chunk, collision_distance, collision_distance);
}

void VoxelTerrain3D::generate_range(const Vector3i &in_first, const Vector3i &in_last) {
	VoxelField::for_each_in_range(in_first, in_last, [&](const Vector3i &in_position) {
		if (!field.has_chunk(in_position)) {
			field.put_chunk(in_position, generator.make_chunk(in_position));
		}
	});
}

bool VoxelTerrain3D::generate_missing() {
	int made = 0;
	for (const Vector3i &offset : view_order) {
		const Vector3i position = viewer_chunk + offset;
		if (field.has_chunk(position)) {
			continue;
		}
		if (made == generate_per_frame) {
			return true;
		}
		field.put_chunk(position, generator.make_chunk(position));
		made++;
	}
	return false;
}

bool VoxelTerrain3D::needs_refresh(const Vector3i &in_chunk) const {
	const HashMap<Vector3i, ChunkView>::ConstIterator it = views.find(in_chunk);
	if (it == views.end() || stale.has(in_chunk)) {
		return true;
	}
	return is_near(in_chunk) && it->value.mesh && !it->value.body;
}

bool VoxelTerrain3D::refresh_views() {
	int meshed = 0;
	for (const Vector3i &offset : view_order) {
		const Vector3i position = viewer_chunk + offset;
		// A chunk without its neighbors waits: generation is not finished, and says so.
		if (!lod.is_drawn(0, position) || !needs_refresh(position) || !field.has_neighbours(position)) {
			continue;
		}
		if (meshed == mesh_per_frame) {
			return true;
		}
		refresh_chunk(position);
		meshed++;
	}
	return false;
}

MeshInstance3D *VoxelTerrain3D::make_mesh_instance(const Vector3 &in_position, const VoxelMesher::Output &in_mesh) {
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedInt32Array indices;
	vertices.resize(in_mesh.vertices.size());
	normals.resize(in_mesh.normals.size());
	indices.resize(in_mesh.indices.size());
	memcpy(vertices.ptrw(), in_mesh.vertices.ptr(), in_mesh.vertices.size() * sizeof(Vector3));
	memcpy(normals.ptrw(), in_mesh.normals.ptr(), in_mesh.normals.size() * sizeof(Vector3));
	memcpy(indices.ptrw(), in_mesh.indices.ptr(), in_mesh.indices.size() * sizeof(int32_t));
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	// A smooth mesh has no colors, and an empty copy would pass a null pointer to memcpy.
	if (!in_mesh.colors.is_empty()) {
		PackedColorArray colors;
		colors.resize(in_mesh.colors.size());
		memcpy(colors.ptrw(), in_mesh.colors.ptr(), in_mesh.colors.size() * sizeof(Color));
		arrays[Mesh::ARRAY_COLOR] = colors;
	}
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	MeshInstance3D *instance = heap_new(MeshInstance3D);
	instance->set_mesh(mesh);
	instance->set_material_override(drawn_material);
	instance->set_position(in_position);
	add_child(instance, false, INTERNAL_MODE_BACK);
	return instance;
}

StaticBody3D *VoxelTerrain3D::make_body(const VoxelMesher::Output &in_mesh) {
	// The skirts hang inside the ground, where nothing can touch them.
	Vector<Vector3> faces;
	faces.resize(in_mesh.surface_index_count);
	Vector3 *corners = faces.ptrw();
	for (uint32_t i = 0; i < in_mesh.surface_index_count; i++) {
		corners[i] = in_mesh.vertices[in_mesh.indices[i]];
	}
	Ref<ConcavePolygonShape3D> shape;
	shape.instantiate();
	shape->set_faces(faces);
	CollisionShape3D *collider = heap_new(CollisionShape3D);
	collider->set_shape(shape);
	StaticBody3D *body = heap_new(StaticBody3D);
	body->add_child(collider);
	return body;
}

void VoxelTerrain3D::refresh_chunk(const Vector3i &in_chunk) {
	field.copy_padded(in_chunk, padded.ptr());
	// Skirts cover the crack to a coarser level, which can be one voxel of a coarser cell away.
	const VoxelMesher::Output &mesh = mesher.build(padded.ptr(), voxel_size, lod_levels > 0 ? voxel_size * 2.0f : 0.0f, make_style(in_chunk * VoxelChunk::SIZE));
	remove_view(in_chunk);
	stale.erase(in_chunk);
	ChunkView view;
	if (!mesh.indices.is_empty()) {
		view.mesh = make_mesh_instance(Vector3(in_chunk) * (VoxelChunk::SIZE * voxel_size), mesh);
		if (is_near(in_chunk)) {
			view.body = make_body(mesh);
			view.mesh->add_child(view.body);
		}
	}
	views.insert(in_chunk, view);
}

void VoxelTerrain3D::free_view(ChunkView &out_view) {
	if (out_view.mesh) {
		heap_delete(out_view.mesh); // The body is its child.
	}
	out_view = ChunkView();
}

void VoxelTerrain3D::remove_view(const Vector3i &in_chunk) {
	HashMap<Vector3i, ChunkView>::Iterator it = views.find(in_chunk);
	if (it != views.end()) {
		free_view(it->value);
		views.remove(it);
	}
}

void VoxelTerrain3D::evict() {
	evict_pending = false;
	scratch.clear();
	for (const KeyValue<Vector3i, VoxelChunk> &kv : field.get_chunks()) {
		if (!kv.value.is_edited() && !is_within(kv.key, view_distance + KEEP_MARGIN + 1, view_height + KEEP_MARGIN + 1)) {
			scratch.push_back(kv.key);
		}
	}
	for (const Vector3i &position : scratch) {
		field.remove_chunk(position);
	}
	scratch.clear();
	for (KeyValue<Vector3i, ChunkView> &kv : views) {
		if (!is_within(kv.key, view_distance + KEEP_MARGIN, view_height + KEEP_MARGIN)) {
			scratch.push_back(kv.key);
		} else if (kv.value.body && !is_near(kv.key)) {
			heap_delete(kv.value.body);
			kv.value.body = nullptr;
		}
	}
	for (const Vector3i &position : scratch) {
		remove_view(position);
		stale.erase(position);
	}
	scratch.clear();
}

void VoxelTerrain3D::mark_stale(const Vector3i &in_first, const Vector3i &in_last) {
	VoxelField::for_each_in_range(in_first, in_last, [&](const Vector3i &in_position) {
		if (views.has(in_position)) {
			stale.insert(in_position);
		}
	});
	// A coarse mesh reads one coarse sample beyond its cell, so the cells around count too.
	const Vector3i around(1, 1, 1);
	for (int level = 1; level <= lod_levels; level++) {
		const int slot = level - 1;
		VoxelField::for_each_in_range(VoxelLod::to_cell(in_first, level) - around, VoxelLod::to_cell(in_last, level) + around, [&](const Vector3i &in_cell) {
			if (lod_views[slot].has(in_cell)) {
				lod_stale[slot].insert(in_cell);
			}
		});
	}
}

void VoxelTerrain3D::mark_all_stale() {
	for (const KeyValue<Vector3i, ChunkView> &kv : views) {
		stale.insert(kv.key);
	}
	for (int slot = 0; slot < VoxelLod::MAX_LEVELS; slot++) {
		for (const KeyValue<Vector3i, ChunkView> &kv : lod_views[slot]) {
			lod_stale[slot].insert(kv.key);
		}
	}
}

void VoxelTerrain3D::prune_lod(int in_level) {
	const int slot = in_level - 1;
	scratch.clear();
	for (const KeyValue<Vector3i, ChunkView> &kv : lod_views[slot]) {
		if (!lod.is_drawn(in_level, kv.key)) {
			scratch.push_back(kv.key);
		}
	}
	for (const Vector3i &cell : scratch) {
		HashMap<Vector3i, ChunkView>::Iterator it = lod_views[slot].find(cell);
		free_view(it->value);
		lod_views[slot].remove(it);
		lod_stale[slot].erase(cell);
	}
	scratch.clear();
}

void VoxelTerrain3D::update_lod_lists() {
	for (int level = 1; level <= lod_levels; level++) {
		const int slot = level - 1;
		const LodCache now{ lod.get_box(level), lod.get_box(level - 1) };
		if (lod_cache_valid && lod_cache[slot].box == now.box && lod_cache[slot].inner == now.inner) {
			continue;
		}
		lod_cache[slot] = now;
		lod.collect(level, lod_wanted[slot]);
		prune_lod(level);
	}
	lod_cache_valid = true;
}

void VoxelTerrain3D::clear_lod() {
	for (int slot = 0; slot < VoxelLod::MAX_LEVELS; slot++) {
		for (KeyValue<Vector3i, ChunkView> &kv : lod_views[slot]) {
			free_view(kv.value);
		}
		lod_views[slot].clear();
		lod_stale[slot].clear();
		lod_wanted[slot].clear();
	}
	lod_cache_valid = false;
}

bool VoxelTerrain3D::needs_lod_refresh(const VoxelLodCell &in_cell) const {
	const int slot = in_cell.level - 1;
	return !lod_views[slot].has(in_cell.position) || lod_stale[slot].has(in_cell.position);
}

void VoxelTerrain3D::build_lod_cell(const VoxelLodCell &in_cell) {
	const int slot = in_cell.level - 1;
	VoxelCoarse::fill(generator, field, in_cell, padded.ptr());
	// Samples are a step apart, so a voxel of the mesh is a step wide.
	const float step_size = voxel_size * float(1 << in_cell.level);
	const VoxelMesher::Output &mesh = mesher.build(padded.ptr(), step_size, step_size * 2.0f, make_style(in_cell.position * VoxelChunk::SIZE));
	HashMap<Vector3i, ChunkView>::Iterator old = lod_views[slot].find(in_cell.position);
	if (old != lod_views[slot].end()) {
		free_view(old->value);
		lod_views[slot].remove(old);
	}
	lod_stale[slot].erase(in_cell.position);
	ChunkView view;
	if (!mesh.indices.is_empty()) {
		view.mesh = make_mesh_instance(Vector3(in_cell.position) * (VoxelChunk::SIZE * step_size), mesh);
	}
	lod_views[slot].insert(in_cell.position, view);
}

bool VoxelTerrain3D::refresh_lod() {
	int built = 0;
	for (int level = 1; level <= lod_levels; level++) {
		for (const Vector3i &position : lod_wanted[level - 1]) {
			const VoxelLodCell cell{ position, level };
			if (!needs_lod_refresh(cell)) {
				continue;
			}
			if (built == generate_per_frame) {
				return true;
			}
			build_lod_cell(cell);
			built++;
		}
	}
	return false;
}

Vector3 VoxelTerrain3D::to_voxels(const Vector3 &in_world) const {
	return to_local(in_world) / voxel_size;
}

void VoxelTerrain3D::update_streaming(const Vector3 &in_viewer) {
	RETURN_IF(!is_inside_stage());
	const Vector3 voxel = to_voxels(in_viewer);
	RETURN_IF_MSG(!VoxelField::is_in_range(voxel), "The viewer is too far from the terrain.");
	const Vector3i chunk = VoxelField::chunk_of(voxel);
	if (chunk != viewer_chunk) {
		viewer_chunk = chunk;
		lod.set_viewer(chunk);
		settled = false;
		evict_pending = true;
	}
	if (settled) {
		return;
	}
	if (evict_pending) {
		evict();
	}
	update_lod_lists();
	const bool more_data = generate_missing();
	const bool more_meshes = refresh_views();
	// Far ground waits for the view, which the player stands in.
	const bool more_lod = !more_data && !more_meshes && refresh_lod();
	settled = !more_data && !more_meshes && !more_lod;
}

void VoxelTerrain3D::apply_edit(const VoxelShape &in_shape, EditMode in_mode) {
	const AABB bounds = in_shape.get_bounds();
	const float widest = MAX(bounds.size.x, MAX(bounds.size.y, bounds.size.z));
	RETURN_IF_MSG(!VoxelField::is_in_range(bounds.position) || !VoxelField::is_in_range(bounds.get_end()) || !(widest <= MAX_BRUSH_VOXELS), "The brush is too large, too far away or not a number.");
	Vector3i first;
	Vector3i last;
	VoxelField::get_edit_range(bounds, first, last);
	generate_range(first, last);
	VoxelEdit edit = field.edit(in_shape, VoxelField::EditMode(in_mode));
	if (edit.entries.is_empty()) {
		return;
	}
	mark_stale(edit.first, edit.last);
	undo_stack.push_back(std::move(edit));
	while (undo_stack.size() > uint32_t(max_undo)) {
		undo_stack.remove_at(0);
	}
	redo_stack.clear();
	settled = false;
}

void VoxelTerrain3D::step_history(LocalVector<VoxelEdit> &out_from, LocalVector<VoxelEdit> &out_to) {
	if (out_from.is_empty()) {
		return;
	}
	VoxelEdit edit = std::move(out_from[out_from.size() - 1]);
	out_from.remove_at(out_from.size() - 1);
	field.swap_edit(edit);
	mark_stale(edit.first, edit.last);
	out_to.push_back(std::move(edit));
	settled = false;
}

void VoxelTerrain3D::edit_ball(const Vector3 &in_center, float in_radius, EditMode in_mode) {
	RETURN_IF(!is_inside_stage());
	apply_edit(VoxelShape::ball(to_voxels(in_center), in_radius / voxel_size), in_mode);
}

void VoxelTerrain3D::edit_box(const Vector3 &in_center, const Vector3 &in_half_extents, EditMode in_mode) {
	RETURN_IF(!is_inside_stage());
	apply_edit(VoxelShape::box(to_voxels(in_center), in_half_extents / voxel_size), in_mode);
}

void VoxelTerrain3D::edit_capsule(const Vector3 &in_from, const Vector3 &in_to, float in_radius, EditMode in_mode) {
	RETURN_IF(!is_inside_stage());
	apply_edit(VoxelShape::capsule(to_voxels(in_from), to_voxels(in_to), in_radius / voxel_size), in_mode);
}

void VoxelTerrain3D::undo() {
	step_history(undo_stack, redo_stack);
}

void VoxelTerrain3D::redo() {
	step_history(redo_stack, undo_stack);
}

float VoxelTerrain3D::get_distance_at(const Vector3 &in_world_point) const {
	RETURN_VALUE_IF(!is_inside_stage(), Math::NaN);
	return field.get_distance(to_voxels(in_world_point)) * voxel_size;
}

Dictionary VoxelTerrain3D::raycast(const Vector3 &in_from, const Vector3 &in_direction, float in_max_distance) const {
	Dictionary result;
	result["hit"] = false;
	RETURN_VALUE_IF(!is_inside_stage(), result);
	const Vector3 origin = to_voxels(in_from);
	const Vector3 end = to_voxels(in_from + in_direction.normalized() * in_max_distance);
	const float length = origin.distance_to(end);
	RETURN_VALUE_IF_MSG(!VoxelField::is_in_range(origin) || !VoxelField::is_in_range(end) || !(in_max_distance > 0.0f) || !(length > 0.0f), result, "The ray is too long, too far away, has no direction or is not a number.");
	const VoxelRayHit hit = VoxelRay::cast(field, origin, (end - origin) / length, length);
	result["hit"] = hit.hit;
	if (hit.hit) {
		result["position"] = to_global(hit.position * voxel_size);
		result["normal"] = get_global_transform().basis.xform(hit.normal).normalized();
		result["distance"] = hit.distance * voxel_size;
	}
	return result;
}

int VoxelTerrain3D::get_mesh_count() const {
	int count = 0;
	for (const KeyValue<Vector3i, ChunkView> &kv : views) {
		count += kv.value.mesh ? 1 : 0;
	}
	return count;
}

int VoxelTerrain3D::get_lod_mesh_count() const {
	int count = 0;
	for (const HashMap<Vector3i, ChunkView> &level : lod_views) {
		for (const KeyValue<Vector3i, ChunkView> &kv : level) {
			count += kv.value.mesh ? 1 : 0;
		}
	}
	return count;
}

int VoxelTerrain3D::get_body_count() const {
	int count = 0;
	for (const KeyValue<Vector3i, ChunkView> &kv : views) {
		count += kv.value.body ? 1 : 0;
	}
	return count;
}

int64_t VoxelTerrain3D::get_memory_bytes() const {
	return int64_t(field.get_byte_count() + generator_settings.heights.get_byte_count());
}

void VoxelTerrain3D::set_voxel_size(float in_meters) {
	voxel_size = MAX(in_meters, MIN_VOXEL_SIZE);
	generator_settings.voxel_size = voxel_size;
	if (has_height_map()) {
		// The map is in meters, so a new voxel size moves its ground in voxels.
		restart_generation();
		return;
	}
	mark_all_stale();
	settled = false;
}

void VoxelTerrain3D::set_view_distance(int in_chunks) {
	view_distance = CLAMP(in_chunks, 1, MAX_VIEW_DISTANCE);
	rebuild_order();
}

void VoxelTerrain3D::set_view_height(int in_chunks) {
	view_height = CLAMP(in_chunks, 1, MAX_VIEW_HEIGHT);
	rebuild_order();
}

void VoxelTerrain3D::set_collision_distance(int in_chunks) {
	collision_distance = CLAMP(in_chunks, 0, MAX_VIEW_DISTANCE);
	evict_pending = true;
	settled = false;
}

void VoxelTerrain3D::set_lod_levels(int in_levels) {
	const int levels = CLAMP(in_levels, 0, VoxelLod::MAX_LEVELS);
	if (levels == lod_levels) {
		return;
	}
	lod_levels = levels;
	clear_lod();
	// The level 0 meshes gain or lose their skirts.
	mark_all_stale();
	rebuild_order();
}

void VoxelTerrain3D::set_max_undo(int in_edits) {
	max_undo = CLAMP(in_edits, 0, MAX_UNDO);
	while (undo_stack.size() > uint32_t(max_undo)) {
		undo_stack.remove_at(0);
	}
}

void VoxelTerrain3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	apply_material();
}

VoxelMeshStyle VoxelTerrain3D::make_style(const Vector3i &in_cell_origin) const {
	VoxelMeshStyle mesh_style;
	mesh_style.flat = style == STYLE_LOW_POLY;
	mesh_style.jitter = mesh_style.flat ? jitter : 0.0f;
	mesh_style.cell_origin = in_cell_origin;
	mesh_style.palette = is_colored() ? &palette : nullptr;
	return mesh_style;
}

void VoxelTerrain3D::apply_material() {
	drawn_material = material;
	if (drawn_material.is_null() && is_colored()) {
		if (vertex_color_material.is_null()) {
			vertex_color_material.instantiate();
			vertex_color_material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		}
		drawn_material = vertex_color_material;
	}
	const auto apply = [this](const ChunkView &in_view) {
		if (in_view.mesh) {
			in_view.mesh->set_material_override(drawn_material);
		}
	};
	for (const KeyValue<Vector3i, ChunkView> &kv : views) {
		apply(kv.value);
	}
	for (const HashMap<Vector3i, ChunkView> &level : lod_views) {
		for (const KeyValue<Vector3i, ChunkView> &kv : level) {
			apply(kv.value);
		}
	}
}

void VoxelTerrain3D::restyle() {
	apply_material();
	mark_all_stale();
	settled = false;
}

void VoxelTerrain3D::refresh_low_poly_look() {
	// A smooth terrain ignores the low poly settings, so they cost it nothing.
	if (style == STYLE_LOW_POLY) {
		restyle();
	}
}

void VoxelTerrain3D::palette_changed() {
	palette = VoxelPalette(palette_options);
	refresh_low_poly_look();
}

void VoxelTerrain3D::set_style(Style in_style) {
	RETURN_IF_BAD_INDEX(int(in_style), int(STYLE_LOW_POLY) + 1);
	if (in_style == style) {
		return;
	}
	style = in_style;
	restyle();
}

void VoxelTerrain3D::set_jitter(float in_voxels) {
	if (!Math::is_finite(in_voxels)) {
		return;
	}
	jitter = CLAMP(in_voxels, 0.0f, 1.0f);
	refresh_low_poly_look();
}

void VoxelTerrain3D::set_palette(const Ref<Gradient> &in_gradient) {
	if (in_gradient == palette_options.gradient) {
		return;
	}
	const Callable on_changed = member_callable(this, &VoxelTerrain3D::palette_changed);
	if (palette_options.gradient.is_valid()) {
		palette_options.gradient->disconnect_changed(on_changed);
	}
	palette_options.gradient = in_gradient;
	if (in_gradient.is_valid()) {
		in_gradient->connect_changed(on_changed);
	}
	// A palette gained or lost changes the material that is drawn, even when the style stays.
	palette_changed();
	apply_material();
}

void VoxelTerrain3D::set_palette_min_height(float in_meters) {
	if (Math::is_finite(in_meters)) {
		palette_options.min_height = in_meters;
		palette_changed();
	}
}

void VoxelTerrain3D::set_palette_max_height(float in_meters) {
	if (Math::is_finite(in_meters)) {
		palette_options.max_height = in_meters;
		palette_changed();
	}
}

void VoxelTerrain3D::set_cliff_color(const Color &in_color) {
	palette_options.cliff_color = in_color;
	palette_changed();
}

void VoxelTerrain3D::set_cliff_slope(float in_degrees) {
	if (Math::is_finite(in_degrees)) {
		palette_options.cliff_slope = CLAMP(in_degrees, 0.0f, 90.0f);
		palette_changed();
	}
}

void VoxelTerrain3D::set_seed(int in_seed) {
	generator_settings.seed = in_seed;
	restart_generation();
}

void VoxelTerrain3D::set_base_height(float in_voxels) {
	generator_settings.base_height = in_voxels;
	restart_generation();
}

void VoxelTerrain3D::set_height_scale(float in_voxels) {
	generator_settings.height_scale = in_voxels;
	restart_generation();
}

void VoxelTerrain3D::set_noise_frequency(float in_frequency) {
	generator_settings.frequency = in_frequency;
	restart_generation();
}

void VoxelTerrain3D::set_cave_size(float in_size_arg) {
	generator_settings.cave_size = in_size_arg;
	restart_generation();
}

void VoxelTerrain3D::set_height_map(const Ref<Image> &in_image_arg, const Vector2 &in_origin, float in_meters_per_pixel) {
	if (in_image_arg.is_valid()) {
		RETURN_IF_MSG(!VoxelHeightMap::is_usable(in_image_arg, in_origin, in_meters_per_pixel), vformat("A height map must be a float image (FORMAT_RF) of 2 to %d pixels a side, with a finite origin and a pixel size above zero.", VoxelHeightMap::MAX_SIDE));
	}
	generator_settings.heights = VoxelHeightMap(in_image_arg, in_origin, in_meters_per_pixel);
	restart_generation();
}

Error VoxelTerrain3D::save_edits(const String &in_path) const {
	Error error = OK;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &error);
	RETURN_VALUE_IF_MSG(error != OK, error, vformat("Could not open \"%s\" to save the terrain edits.", in_path));
	file->store_buffer(VoxelSave::encode(field));
	return file->get_error();
}

Error VoxelTerrain3D::load_edits(const String &in_path) {
	Error error = OK;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(in_path, &error);
	RETURN_VALUE_IF_MSG(error != OK, error, vformat("Could not read \"%s\".", in_path));
	VoxelEdit loaded;
	error = VoxelSave::decode(bytes, loaded);
	RETURN_VALUE_IF_MSG(error != OK, error, vformat("\"%s\" is not a terrain edit file.", in_path));
	for (VoxelEdit::Entry &entry : loaded.entries) {
		const Vector3i position = entry.position;
		field.put_chunk(position, std::move(entry.chunk));
		mark_stale(position - Vector3i(1, 1, 1), position + Vector3i(1, 1, 1));
	}
	undo_stack.clear();
	redo_stack.clear();
	settled = false;
	return OK;
}

void VoxelTerrain3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			set_internal_frame_enabled(true);
			settled = false;
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			set_internal_frame_enabled(false);
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			const Camera3D *camera = get_viewport()->get_camera_3d();
			update_streaming(camera ? camera->get_global_position() : get_global_position());
		} break;
	}
}

void VoxelTerrain3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_voxel_size", "meters"), &VoxelTerrain3D::set_voxel_size);
	ClassRegistry::bind_method(D_METHOD("get_voxel_size"), &VoxelTerrain3D::get_voxel_size);
	ClassRegistry::bind_method(D_METHOD("set_view_distance", "chunks"), &VoxelTerrain3D::set_view_distance);
	ClassRegistry::bind_method(D_METHOD("get_view_distance"), &VoxelTerrain3D::get_view_distance);
	ClassRegistry::bind_method(D_METHOD("set_view_height", "chunks"), &VoxelTerrain3D::set_view_height);
	ClassRegistry::bind_method(D_METHOD("get_view_height"), &VoxelTerrain3D::get_view_height);
	ClassRegistry::bind_method(D_METHOD("set_collision_distance", "chunks"), &VoxelTerrain3D::set_collision_distance);
	ClassRegistry::bind_method(D_METHOD("get_collision_distance"), &VoxelTerrain3D::get_collision_distance);
	ClassRegistry::bind_method(D_METHOD("set_generate_per_frame", "chunks"), &VoxelTerrain3D::set_generate_per_frame);
	ClassRegistry::bind_method(D_METHOD("get_generate_per_frame"), &VoxelTerrain3D::get_generate_per_frame);
	ClassRegistry::bind_method(D_METHOD("set_mesh_per_frame", "meshes"), &VoxelTerrain3D::set_mesh_per_frame);
	ClassRegistry::bind_method(D_METHOD("get_mesh_per_frame"), &VoxelTerrain3D::get_mesh_per_frame);
	ClassRegistry::bind_method(D_METHOD("set_max_undo", "edits"), &VoxelTerrain3D::set_max_undo);
	ClassRegistry::bind_method(D_METHOD("get_max_undo"), &VoxelTerrain3D::get_max_undo);
	ClassRegistry::bind_method(D_METHOD("set_lod_levels", "levels"), &VoxelTerrain3D::set_lod_levels);
	ClassRegistry::bind_method(D_METHOD("get_lod_levels"), &VoxelTerrain3D::get_lod_levels);
	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &VoxelTerrain3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &VoxelTerrain3D::get_material);
	ClassRegistry::bind_method(D_METHOD("set_style", "style"), &VoxelTerrain3D::set_style);
	ClassRegistry::bind_method(D_METHOD("get_style"), &VoxelTerrain3D::get_style);
	ClassRegistry::bind_method(D_METHOD("set_jitter", "voxels"), &VoxelTerrain3D::set_jitter);
	ClassRegistry::bind_method(D_METHOD("get_jitter"), &VoxelTerrain3D::get_jitter);
	ClassRegistry::bind_method(D_METHOD("set_palette", "gradient"), &VoxelTerrain3D::set_palette);
	ClassRegistry::bind_method(D_METHOD("get_palette"), &VoxelTerrain3D::get_palette);
	ClassRegistry::bind_method(D_METHOD("set_palette_min_height", "meters"), &VoxelTerrain3D::set_palette_min_height);
	ClassRegistry::bind_method(D_METHOD("get_palette_min_height"), &VoxelTerrain3D::get_palette_min_height);
	ClassRegistry::bind_method(D_METHOD("set_palette_max_height", "meters"), &VoxelTerrain3D::set_palette_max_height);
	ClassRegistry::bind_method(D_METHOD("get_palette_max_height"), &VoxelTerrain3D::get_palette_max_height);
	ClassRegistry::bind_method(D_METHOD("set_cliff_color", "color"), &VoxelTerrain3D::set_cliff_color);
	ClassRegistry::bind_method(D_METHOD("get_cliff_color"), &VoxelTerrain3D::get_cliff_color);
	ClassRegistry::bind_method(D_METHOD("set_cliff_slope", "degrees"), &VoxelTerrain3D::set_cliff_slope);
	ClassRegistry::bind_method(D_METHOD("get_cliff_slope"), &VoxelTerrain3D::get_cliff_slope);

	ClassRegistry::bind_method(D_METHOD("set_seed", "seed"), &VoxelTerrain3D::set_seed);
	ClassRegistry::bind_method(D_METHOD("get_seed"), &VoxelTerrain3D::get_seed);
	ClassRegistry::bind_method(D_METHOD("set_base_height", "voxels"), &VoxelTerrain3D::set_base_height);
	ClassRegistry::bind_method(D_METHOD("get_base_height"), &VoxelTerrain3D::get_base_height);
	ClassRegistry::bind_method(D_METHOD("set_height_scale", "voxels"), &VoxelTerrain3D::set_height_scale);
	ClassRegistry::bind_method(D_METHOD("get_height_scale"), &VoxelTerrain3D::get_height_scale);
	ClassRegistry::bind_method(D_METHOD("set_noise_frequency", "frequency"), &VoxelTerrain3D::set_noise_frequency);
	ClassRegistry::bind_method(D_METHOD("get_noise_frequency"), &VoxelTerrain3D::get_noise_frequency);
	ClassRegistry::bind_method(D_METHOD("set_cave_size", "size"), &VoxelTerrain3D::set_cave_size);
	ClassRegistry::bind_method(D_METHOD("get_cave_size"), &VoxelTerrain3D::get_cave_size);
	ClassRegistry::bind_method(D_METHOD("set_height_map", "image", "origin", "meters_per_pixel"), &VoxelTerrain3D::set_height_map);
	ClassRegistry::bind_method(D_METHOD("has_height_map"), &VoxelTerrain3D::has_height_map);

	ClassRegistry::bind_method(D_METHOD("update_streaming", "viewer"), &VoxelTerrain3D::update_streaming);
	ClassRegistry::bind_method(D_METHOD("is_streaming_complete"), &VoxelTerrain3D::is_streaming_complete);
	ClassRegistry::bind_method(D_METHOD("edit_ball", "center", "radius", "mode"), &VoxelTerrain3D::edit_ball, DEFVAL(EDIT_CARVE));
	ClassRegistry::bind_method(D_METHOD("edit_box", "center", "half_extents", "mode"), &VoxelTerrain3D::edit_box, DEFVAL(EDIT_CARVE));
	ClassRegistry::bind_method(D_METHOD("edit_capsule", "from", "to", "radius", "mode"), &VoxelTerrain3D::edit_capsule, DEFVAL(EDIT_CARVE));
	ClassRegistry::bind_method(D_METHOD("undo"), &VoxelTerrain3D::undo);
	ClassRegistry::bind_method(D_METHOD("redo"), &VoxelTerrain3D::redo);
	ClassRegistry::bind_method(D_METHOD("get_undo_count"), &VoxelTerrain3D::get_undo_count);
	ClassRegistry::bind_method(D_METHOD("get_redo_count"), &VoxelTerrain3D::get_redo_count);
	ClassRegistry::bind_method(D_METHOD("get_distance_at", "world_point"), &VoxelTerrain3D::get_distance_at);
	ClassRegistry::bind_method(D_METHOD("raycast", "from", "direction", "max_distance"), &VoxelTerrain3D::raycast);
	ClassRegistry::bind_method(D_METHOD("get_chunk_count"), &VoxelTerrain3D::get_chunk_count);
	ClassRegistry::bind_method(D_METHOD("get_edited_chunk_count"), &VoxelTerrain3D::get_edited_chunk_count);
	ClassRegistry::bind_method(D_METHOD("get_mesh_count"), &VoxelTerrain3D::get_mesh_count);
	ClassRegistry::bind_method(D_METHOD("get_lod_mesh_count"), &VoxelTerrain3D::get_lod_mesh_count);
	ClassRegistry::bind_method(D_METHOD("get_body_count"), &VoxelTerrain3D::get_body_count);
	ClassRegistry::bind_method(D_METHOD("get_memory_bytes"), &VoxelTerrain3D::get_memory_bytes);
	ClassRegistry::bind_method(D_METHOD("save_edits", "path"), &VoxelTerrain3D::save_edits);
	ClassRegistry::bind_method(D_METHOD("load_edits", "path"), &VoxelTerrain3D::load_edits);

	ADD_GROUP("Generator", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "base_height", PROPERTY_HINT_RANGE, "-1000,1000,0.1,or_greater,or_less,suffix:voxels"), "set_base_height", "get_base_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height_scale", PROPERTY_HINT_RANGE, "0,200,0.1,or_greater,suffix:voxels"), "set_height_scale", "get_height_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_frequency", PROPERTY_HINT_RANGE, "0.0001,1,0.0001"), "set_noise_frequency", "get_noise_frequency");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cave_size", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_cave_size", "get_cave_size");
	ADD_GROUP("Streaming", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "voxel_size", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater,suffix:m"), "set_voxel_size", "get_voxel_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "view_distance", PROPERTY_HINT_RANGE, "1,12,1"), "set_view_distance", "get_view_distance");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "view_height", PROPERTY_HINT_RANGE, "1,8,1"), "set_view_height", "get_view_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "lod_levels", PROPERTY_HINT_RANGE, "0,3,1"), "set_lod_levels", "get_lod_levels");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_distance", PROPERTY_HINT_RANGE, "0,12,1"), "set_collision_distance", "get_collision_distance");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "generate_per_frame", PROPERTY_HINT_RANGE, "1,64,1,or_greater"), "set_generate_per_frame", "get_generate_per_frame");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mesh_per_frame", PROPERTY_HINT_RANGE, "1,64,1,or_greater"), "set_mesh_per_frame", "get_mesh_per_frame");
	ADD_GROUP("Editing", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_undo", PROPERTY_HINT_RANGE, "0,256,1"), "set_max_undo", "get_max_undo");
	ADD_GROUP("Look", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "style", PROPERTY_HINT_ENUM, "Smooth,Low Poly"), "set_style", "get_style");
	ADD_GROUP("Low Poly", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "jitter", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_jitter", "get_jitter");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "palette", PROPERTY_HINT_RESOURCE_TYPE, "Gradient"), "set_palette", "get_palette");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "palette_min_height", PROPERTY_HINT_RANGE, "-1000,1000,0.1,or_greater,or_less,suffix:m"), "set_palette_min_height", "get_palette_min_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "palette_max_height", PROPERTY_HINT_RANGE, "-1000,1000,0.1,or_greater,or_less,suffix:m"), "set_palette_max_height", "get_palette_max_height");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "cliff_color"), "set_cliff_color", "get_cliff_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cliff_slope", PROPERTY_HINT_RANGE, U"0,90,0.1,suffix:°"), "set_cliff_slope", "get_cliff_slope");

	BIND_ENUM_VALUE(EDIT_ADD);
	BIND_ENUM_VALUE(EDIT_CARVE);
	BIND_ENUM_VALUE(STYLE_SMOOTH);
	BIND_ENUM_VALUE(STYLE_LOW_POLY);
}

VoxelTerrain3D::VoxelTerrain3D() {
	padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
	rebuild_order();
}
