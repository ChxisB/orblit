/**************************************************************************/
/*  voxel_terrain_3d.cpp                                                  */

#include "voxel_terrain_3d.h"

#include "voxel_save.h"

#include "core/io/file_access.h"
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

// Nearest first, with the rest of the order fixed so that two runs make chunks in one order.
struct NearestFirst {
	bool operator()(const Vector3i &p_a, const Vector3i &p_b) const {
		if (p_a.length_squared() != p_b.length_squared()) {
			return p_a.length_squared() < p_b.length_squared();
		}
		if (p_a.y != p_b.y) {
			return p_a.y < p_b.y;
		}
		return p_a.z != p_b.z ? p_a.z < p_b.z : p_a.x < p_b.x;
	}
};
} //namespace

void VoxelTerrain3D::rebuild_order() {
	view_order.clear();
	const int reach = view_distance + 1;
	const int height = view_height + 1;
	for (int z = -reach; z <= reach; z++) {
		for (int y = -height; y <= height; y++) {
			for (int x = -reach; x <= reach; x++) {
				view_order.push_back(Vector3i(x, y, z));
			}
		}
	}
	view_order.sort_custom<NearestFirst>();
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
	settled = false;
}

bool VoxelTerrain3D::is_within(const Vector3i &p_chunk, int p_distance, int p_height) const {
	const Vector3i away = (p_chunk - viewer_chunk).abs();
	return away.x <= p_distance && away.z <= p_distance && away.y <= p_height;
}

bool VoxelTerrain3D::is_near(const Vector3i &p_chunk) const {
	return collision_distance > 0 && is_within(p_chunk, collision_distance, collision_distance);
}

void VoxelTerrain3D::generate_range(const Vector3i &p_first, const Vector3i &p_last) {
	VoxelField::for_each_in_range(p_first, p_last, [&](const Vector3i &p_position) {
		if (!field.has_chunk(p_position)) {
			field.put_chunk(p_position, generator.make_chunk(p_position));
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

bool VoxelTerrain3D::needs_refresh(const Vector3i &p_chunk) const {
	const HashMap<Vector3i, ChunkView>::ConstIterator it = views.find(p_chunk);
	if (it == views.end() || stale.has(p_chunk)) {
		return true;
	}
	return is_near(p_chunk) && it->value.mesh && !it->value.body;
}

bool VoxelTerrain3D::refresh_views() {
	int meshed = 0;
	for (const Vector3i &offset : view_order) {
		const Vector3i position = viewer_chunk + offset;
		// A chunk without its neighbors waits: generation is not finished, and says so.
		if (!is_within(position, view_distance, view_height) || !needs_refresh(position) || !field.has_neighbours(position)) {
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

MeshInstance3D *VoxelTerrain3D::make_mesh_instance(const Vector3i &p_chunk, const VoxelMesher::Output &p_mesh) {
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedInt32Array indices;
	vertices.resize(p_mesh.vertices.size());
	normals.resize(p_mesh.normals.size());
	indices.resize(p_mesh.indices.size());
	memcpy(vertices.ptrw(), p_mesh.vertices.ptr(), p_mesh.vertices.size() * sizeof(Vector3));
	memcpy(normals.ptrw(), p_mesh.normals.ptr(), p_mesh.normals.size() * sizeof(Vector3));
	memcpy(indices.ptrw(), p_mesh.indices.ptr(), p_mesh.indices.size() * sizeof(int32_t));
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	MeshInstance3D *instance = memnew(MeshInstance3D);
	instance->set_mesh(mesh);
	instance->set_material_override(material);
	instance->set_position(Vector3(p_chunk) * (VoxelChunk::SIZE * voxel_size));
	add_child(instance, false, INTERNAL_MODE_BACK);
	return instance;
}

StaticBody3D *VoxelTerrain3D::make_body(const VoxelMesher::Output &p_mesh) {
	Vector<Vector3> faces;
	faces.resize(p_mesh.indices.size());
	Vector3 *corners = faces.ptrw();
	for (uint32_t i = 0; i < p_mesh.indices.size(); i++) {
		corners[i] = p_mesh.vertices[p_mesh.indices[i]];
	}
	Ref<ConcavePolygonShape3D> shape;
	shape.instantiate();
	shape->set_faces(faces);
	CollisionShape3D *collider = memnew(CollisionShape3D);
	collider->set_shape(shape);
	StaticBody3D *body = memnew(StaticBody3D);
	body->add_child(collider);
	return body;
}

void VoxelTerrain3D::refresh_chunk(const Vector3i &p_chunk) {
	field.copy_padded(p_chunk, padded.ptr());
	const VoxelMesher::Output &mesh = mesher.build(padded.ptr(), voxel_size);
	remove_view(p_chunk);
	stale.erase(p_chunk);
	ChunkView view;
	if (!mesh.indices.is_empty()) {
		view.mesh = make_mesh_instance(p_chunk, mesh);
		if (is_near(p_chunk)) {
			view.body = make_body(mesh);
			view.mesh->add_child(view.body);
		}
	}
	views.insert(p_chunk, view);
}

void VoxelTerrain3D::free_view(ChunkView &r_view) {
	if (r_view.mesh) {
		memdelete(r_view.mesh); // The body is its child.
	}
	r_view = ChunkView();
}

void VoxelTerrain3D::remove_view(const Vector3i &p_chunk) {
	HashMap<Vector3i, ChunkView>::Iterator it = views.find(p_chunk);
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
			memdelete(kv.value.body);
			kv.value.body = nullptr;
		}
	}
	for (const Vector3i &position : scratch) {
		remove_view(position);
		stale.erase(position);
	}
	scratch.clear();
}

void VoxelTerrain3D::mark_stale(const Vector3i &p_first, const Vector3i &p_last) {
	VoxelField::for_each_in_range(p_first, p_last, [&](const Vector3i &p_position) {
		if (views.has(p_position)) {
			stale.insert(p_position);
		}
	});
}

Vector3 VoxelTerrain3D::to_voxels(const Vector3 &p_world) const {
	return to_local(p_world) / voxel_size;
}

void VoxelTerrain3D::update_streaming(const Vector3 &p_viewer) {
	ERR_FAIL_COND(!is_inside_stage());
	const Vector3 voxel = to_voxels(p_viewer);
	ERR_FAIL_COND_MSG(!VoxelField::is_in_range(voxel), "The viewer is too far from the terrain.");
	const Vector3i chunk = VoxelField::chunk_of(voxel);
	if (chunk != viewer_chunk) {
		viewer_chunk = chunk;
		settled = false;
		evict_pending = true;
	}
	if (settled) {
		return;
	}
	if (evict_pending) {
		evict();
	}
	const bool more_data = generate_missing();
	const bool more_meshes = refresh_views();
	settled = !more_data && !more_meshes;
}

void VoxelTerrain3D::apply_edit(const VoxelShape &p_shape, EditMode p_mode) {
	const AABB bounds = p_shape.get_bounds();
	const float widest = MAX(bounds.size.x, MAX(bounds.size.y, bounds.size.z));
	ERR_FAIL_COND_MSG(!VoxelField::is_in_range(bounds.position) || !VoxelField::is_in_range(bounds.get_end()) || !(widest <= MAX_BRUSH_VOXELS), "The brush is too large, too far away or not a number.");
	Vector3i first;
	Vector3i last;
	VoxelField::get_edit_range(bounds, first, last);
	generate_range(first, last);
	VoxelEdit edit = field.edit(p_shape, VoxelField::EditMode(p_mode));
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

void VoxelTerrain3D::step_history(LocalVector<VoxelEdit> &r_from, LocalVector<VoxelEdit> &r_to) {
	if (r_from.is_empty()) {
		return;
	}
	VoxelEdit edit = std::move(r_from[r_from.size() - 1]);
	r_from.remove_at(r_from.size() - 1);
	field.swap_edit(edit);
	mark_stale(edit.first, edit.last);
	r_to.push_back(std::move(edit));
	settled = false;
}

void VoxelTerrain3D::edit_ball(const Vector3 &p_center, float p_radius, EditMode p_mode) {
	ERR_FAIL_COND(!is_inside_stage());
	apply_edit(VoxelShape::ball(to_voxels(p_center), p_radius / voxel_size), p_mode);
}

void VoxelTerrain3D::edit_box(const Vector3 &p_center, const Vector3 &p_half_extents, EditMode p_mode) {
	ERR_FAIL_COND(!is_inside_stage());
	apply_edit(VoxelShape::box(to_voxels(p_center), p_half_extents / voxel_size), p_mode);
}

void VoxelTerrain3D::edit_capsule(const Vector3 &p_from, const Vector3 &p_to, float p_radius, EditMode p_mode) {
	ERR_FAIL_COND(!is_inside_stage());
	apply_edit(VoxelShape::capsule(to_voxels(p_from), to_voxels(p_to), p_radius / voxel_size), p_mode);
}

void VoxelTerrain3D::undo() {
	step_history(undo_stack, redo_stack);
}

void VoxelTerrain3D::redo() {
	step_history(redo_stack, undo_stack);
}

float VoxelTerrain3D::get_distance_at(const Vector3 &p_world_point) const {
	ERR_FAIL_COND_V(!is_inside_stage(), Math::NaN);
	return field.get_distance(to_voxels(p_world_point)) * voxel_size;
}

int VoxelTerrain3D::get_mesh_count() const {
	int count = 0;
	for (const KeyValue<Vector3i, ChunkView> &kv : views) {
		count += kv.value.mesh ? 1 : 0;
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
	return int64_t(field.get_byte_count());
}

void VoxelTerrain3D::set_voxel_size(float p_meters) {
	voxel_size = MAX(p_meters, MIN_VOXEL_SIZE);
	for (const KeyValue<Vector3i, ChunkView> &kv : views) {
		stale.insert(kv.key);
	}
	settled = false;
}

void VoxelTerrain3D::set_view_distance(int p_chunks) {
	view_distance = CLAMP(p_chunks, 1, MAX_VIEW_DISTANCE);
	rebuild_order();
}

void VoxelTerrain3D::set_view_height(int p_chunks) {
	view_height = CLAMP(p_chunks, 1, MAX_VIEW_HEIGHT);
	rebuild_order();
}

void VoxelTerrain3D::set_collision_distance(int p_chunks) {
	collision_distance = CLAMP(p_chunks, 0, MAX_VIEW_DISTANCE);
	evict_pending = true;
	settled = false;
}

void VoxelTerrain3D::set_max_undo(int p_edits) {
	max_undo = CLAMP(p_edits, 0, MAX_UNDO);
	while (undo_stack.size() > uint32_t(max_undo)) {
		undo_stack.remove_at(0);
	}
}

void VoxelTerrain3D::set_material(const Ref<Material> &p_material) {
	material = p_material;
	for (const KeyValue<Vector3i, ChunkView> &kv : views) {
		if (kv.value.mesh) {
			kv.value.mesh->set_material_override(material);
		}
	}
}

void VoxelTerrain3D::set_seed(int p_seed) {
	generator_settings.seed = p_seed;
	restart_generation();
}

void VoxelTerrain3D::set_base_height(float p_voxels) {
	generator_settings.base_height = p_voxels;
	restart_generation();
}

void VoxelTerrain3D::set_height_scale(float p_voxels) {
	generator_settings.height_scale = p_voxels;
	restart_generation();
}

void VoxelTerrain3D::set_noise_frequency(float p_frequency) {
	generator_settings.frequency = p_frequency;
	restart_generation();
}

void VoxelTerrain3D::set_cave_size(float p_size) {
	generator_settings.cave_size = p_size;
	restart_generation();
}

Error VoxelTerrain3D::save_edits(const String &p_path) const {
	Error error = OK;
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &error);
	ERR_FAIL_COND_V_MSG(error != OK, error, vformat("Could not open \"%s\" to save the terrain edits.", p_path));
	file->store_buffer(VoxelSave::encode(field));
	return file->get_error();
}

Error VoxelTerrain3D::load_edits(const String &p_path) {
	Error error = OK;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(p_path, &error);
	ERR_FAIL_COND_V_MSG(error != OK, error, vformat("Could not read \"%s\".", p_path));
	VoxelEdit loaded;
	error = VoxelSave::decode(bytes, loaded);
	ERR_FAIL_COND_V_MSG(error != OK, error, vformat("\"%s\" is not a terrain edit file.", p_path));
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

void VoxelTerrain3D::_notification(int p_what) {
	switch (p_what) {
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
	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &VoxelTerrain3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &VoxelTerrain3D::get_material);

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
	ClassRegistry::bind_method(D_METHOD("get_chunk_count"), &VoxelTerrain3D::get_chunk_count);
	ClassRegistry::bind_method(D_METHOD("get_edited_chunk_count"), &VoxelTerrain3D::get_edited_chunk_count);
	ClassRegistry::bind_method(D_METHOD("get_mesh_count"), &VoxelTerrain3D::get_mesh_count);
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
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_distance", PROPERTY_HINT_RANGE, "0,12,1"), "set_collision_distance", "get_collision_distance");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "generate_per_frame", PROPERTY_HINT_RANGE, "1,64,1,or_greater"), "set_generate_per_frame", "get_generate_per_frame");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mesh_per_frame", PROPERTY_HINT_RANGE, "1,64,1,or_greater"), "set_mesh_per_frame", "get_mesh_per_frame");
	ADD_GROUP("Editing", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_undo", PROPERTY_HINT_RANGE, "0,256,1"), "set_max_undo", "get_max_undo");
	ADD_GROUP("Look", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");

	BIND_ENUM_CONSTANT(EDIT_ADD);
	BIND_ENUM_CONSTANT(EDIT_CARVE);
}

VoxelTerrain3D::VoxelTerrain3D() {
	padded.resize(VoxelChunk::PADDED * VoxelChunk::PADDED * VoxelChunk::PADDED);
	rebuild_order();
}
