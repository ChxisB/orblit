/**************************************************************************/
/*  resource_importer_scene_meshes.cpp                                    */

#include "core/containers/a_hash_map.h"
#include "core/io/resource_saver.h"
#include "core/object/worker_thread_pool.h"
#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/resources/spatial/mesh_library.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace {

using SceneImportRules::LightBake;
using SceneImportRules::MeshOverride;

struct mesh_LibraryItem final {
	Vector<MeshLibrary::ShapeData> shapes;
	Ref<NavigationMesh> nav_mesh;
	String category;
};

bool mesh_is_on(const HashMap<StringName, Variant> &in_options, const char *in_key) {
	return in_options.has(in_key) && in_options[in_key];
}

// The shapes of a body that sits under a mesh instance, with the place of each one.
void mesh_add_body_shapes(const StaticBody3D *in_body, mesh_LibraryItem &io_item) {
	for (const Entity *child : in_body->iterate_children()) {
		const CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(child);
		if (!collision || collision->get_shape().is_null()) {
			continue;
		}
		MeshLibrary::ShapeData data;
		data.shape = collision->get_shape();
		data.local_transform = collision->get_transform();
		io_item.shapes.push_back(data);
	}
}

// The names of the parents, from the nearest one up, make the category path.
String mesh_get_category(const Entity *in_node) {
	String category;
	for (const Entity *parent = in_node->get_parent(); parent; parent = parent->get_parent()) {
		category = category.path_join(parent->get_name());
	}
	return category;
}

mesh_LibraryItem mesh_read_library_item(const MeshInstance3D *in_instance, bool in_use_hierarchy) {
	mesh_LibraryItem item;
	for (const Entity *child : in_instance->iterate_children()) {
		if (const StaticBody3D *body = Object::cast_to<StaticBody3D>(child)) {
			mesh_add_body_shapes(body, item);
			continue;
		}
		const NavigationRegion3D *region = Object::cast_to<NavigationRegion3D>(child);
		if (region && region->get_navigation_mesh().is_valid() && item.nav_mesh.is_null()) {
			item.nav_mesh = region->get_navigation_mesh();
		}
	}
	if (in_use_hierarchy) {
		item.category = mesh_get_category(in_instance);
	}
	return item;
}

Transform3D mesh_get_global_transform(const Entity3D *in_node) {
	Transform3D global = in_node->get_transform();
	for (const Entity3D *parent = Object::cast_to<Entity3D>(in_node->get_parent()); parent; parent = Object::cast_to<Entity3D>(parent->get_parent())) {
		global = parent->get_transform() * global;
	}
	return global;
}

void mesh_set_gi_mode(MeshInstance3D *in_node, LightBake in_mode) {
	switch (in_mode) {
		case LightBake::DISABLED:
			in_node->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
			break;
		case LightBake::DYNAMIC:
			in_node->set_gi_mode(GeometryInstance3D::GI_MODE_DYNAMIC);
			break;
		case LightBake::STATIC:
		case LightBake::STATIC_LIGHTMAPS:
			in_node->set_gi_mode(GeometryInstance3D::GI_MODE_STATIC);
			break;
	}
}

void mesh_copy_instance_settings(const ImporterMeshInstance3D *in_from, MeshInstance3D *out_to) {
	out_to->set_layer_mask(in_from->get_layer_mask());
	out_to->set_cast_shadows_setting(in_from->get_cast_shadows_setting());
	out_to->set_visible(in_from->is_visible());
	out_to->set_visibility_range_begin(in_from->get_visibility_range_begin());
	out_to->set_visibility_range_begin_margin(in_from->get_visibility_range_begin_margin());
	out_to->set_visibility_range_end(in_from->get_visibility_range_end());
	out_to->set_visibility_range_end_margin(in_from->get_visibility_range_end_margin());
	out_to->set_visibility_range_fade_mode(in_from->get_visibility_range_fade_mode());
}

void mesh_save_one(const ResourceImporterScene::MeshJob &in_job) {
	const String res_path = ResourceUID::ensure_path(in_job.save_to_file);
	Ref<Mesh> existing = ResourceCache::get_ref(res_path);
	if (existing.is_valid()) {
		// A mesh that is already loaded from this file is reused, so the objects that hold it see the new data.
		existing->reset_state();
	}
	Ref<ArrayMesh> mesh = in_job.mesh->get_mesh(existing);
	if (mesh.is_null()) {
		return;
	}

	const Error err = ResourceSaver::save(mesh, res_path);
	if (err != OK) {
		PRINT_WARNING(vformat("Failed to save mesh %s to '%s'.", mesh->get_name(), res_path));
	}
	if (err == OK && in_job.save_to_file.begins_with("uid://")) {
		// slow
		ResourceSaver::set_uid(res_path, ResourceUID::get_singleton()->text_to_id(in_job.save_to_file));
	}
	mesh->set_path(res_path, true); // Takes over the old resource, if there is one.
}

} //namespace

Error ResourceImporterScene::_save_scene_as_mesh_library(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg) {
	const TypedArray<Entity> instances = in_orblit_scene->find_children("*", "MeshInstance3D", true, false);
	const bool use_node_names = mesh_is_on(in_options, "mesh_library/use_node_names_as_mesh_names");
	const bool use_hierarchy = mesh_is_on(in_options, "mesh_library/create_categories_from_hierarchy");

	AHashMap<Ref<Mesh>, mesh_LibraryItem> unique_meshes;
	for (int i = 0; i < instances.size(); i++) {
		MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(instances[i]);
		const Ref<Mesh> mesh = instance->get_mesh();
		if (mesh.is_null() || unique_meshes.has(mesh)) {
			continue;
		}
		if (use_node_names) {
			mesh->set_name(instance->get_name());
		}
		unique_meshes.insert(mesh, mesh_read_library_item(instance, use_hierarchy));
	}

	Ref<MeshLibrary> library;
	library.instantiate();
	for (const KeyValue<Ref<Mesh>, mesh_LibraryItem> &entry : unique_meshes) {
		// The scene importers guarantee mesh names to be unique and non-empty, so there is no fallback name.
		const int id = library->get_last_unused_item_id();
		library->create_item(id);
		library->set_item_name(id, entry.key->get_name());
		library->set_item_mesh(id, entry.key);
		library->set_item_shapes(id, entry.value.shapes);
		library->set_item_navigation_mesh(id, entry.value.nav_mesh);
		library->set_item_category(id, entry.value.category);
	}
	return ResourceSaver::save(library, in_save_path + ".oresb", in_flags_arg);
}

Error ResourceImporterScene::_save_scene_as_single_mesh(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg) {
	const TypedArray<Entity> instances = in_orblit_scene->find_children("*", "MeshInstance3D", true, false);
	RETURN_VALUE_IF_MSG(instances.size() == 0, ERR_INVALID_DATA, "Cannot import GLTF file " + in_source_file + " as a single mesh, because it contains no meshes.");
	const String save_file_path = in_save_path + ".oresb";

	// A lone mesh is saved as it is.
	if (instances.size() == 1) {
		const Ref<ArrayMesh> only = Object::cast_to<MeshInstance3D>(instances[0])->get_mesh();
		if (only.is_valid()) {
			only->set_path(save_file_path, true);
			return ResourceSaver::save(only, save_file_path, in_flags_arg);
		}
	}

	// Several meshes are merged into one, each at its place in the scene.
	TypedArray<ImporterMesh> meshes;
	TypedArray<Transform3D> transforms;
	for (int i = 0; i < instances.size(); i++) {
		const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(instances[i]);
		const Ref<ArrayMesh> array_mesh = instance->get_mesh();
		if (array_mesh.is_valid()) {
			meshes.append(ImporterMesh::from_mesh(array_mesh));
			transforms.append(mesh_get_global_transform(instance));
		}
	}
	const bool deduplicate = mesh_is_on(in_options, "array_mesh/deduplicate_surfaces");
	const Ref<ImporterMesh> merged = ImporterMesh::merge_importer_meshes(meshes, transforms, deduplicate);
	return ResourceSaver::save(merged->get_mesh(), save_file_path, in_flags_arg);
}

Array ResourceImporterScene::_get_skinned_pose_transforms(ImporterMeshInstance3D *in_src_mesh_node) {
	Array poses;
	const Ref<Skin> skin = in_src_mesh_node->get_skin();
	if (skin.is_null()) {
		return poses;
	}
	const Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_src_mesh_node->get_entity_or_null(in_src_mesh_node->get_skeleton_path()));
	if (!skeleton) {
		return poses;
	}

	for (int i = 0; i < skin->get_bind_count(); i++) {
		const String bind_name = skin->get_bind_name(i);
		const int bone = bind_name.is_empty() ? skin->get_bind_bone(i) : skeleton->find_bone(bind_name);
		RETURN_VALUE_IF(bone >= skeleton->get_bone_count(), Array());

		// A bind without a bone of its own takes the bone at its own index.
		const Transform3D bone_pose = skeleton->get_bone_global_pose(bone >= 0 ? bone : i);
		poses.push_back(bone_pose * skin->get_bind_pose(i));
	}
	return poses;
}

void ResourceImporterScene::process_mesh_jobs(LocalVector<MeshJob> &in_jobs) {
	if (in_jobs.is_empty()) {
		return;
	}
	if (!jobs_share_arrays(in_jobs)) {
		WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
		const WorkerThreadPool::GroupID group = pool->add_native_group_task(&_process_mesh_job, in_jobs.ptr(), in_jobs.size(), -1, true, "Generate mesh LODs");
		pool->wait_for_group_task_completion(group);
		return;
	}
	for (uint32_t i = 0; i < in_jobs.size(); i++) {
		_process_mesh_job(in_jobs.ptr(), i);
	}
}

bool ResourceImporterScene::jobs_share_arrays(const LocalVector<MeshJob> &in_jobs) {
	HashSet<const void *> seen;
	for (const MeshJob &job : in_jobs) {
		for (int surface = 0; surface < job.mesh->get_surface_count(); surface++) {
			const void *arrays = job.mesh->get_surface_arrays(surface).id();
			if (seen.has(arrays)) {
				return true;
			}
			seen.insert(arrays);
		}
	}
	return false;
}

void ResourceImporterScene::_process_mesh_job(void *in_jobs, uint32_t in_index) {
	MeshJob &job = static_cast<MeshJob *>(in_jobs)[in_index];
	if (job.generate_lods) {
		job.mesh->generate_lods(job.normal_merge_angle, job.skin_pose_transforms);
	}
	if (job.create_shadow_mesh) {
		job.mesh->create_shadow_mesh();
	}
	job.mesh->optimize_indices();
}

void ResourceImporterScene::_collect_mesh_jobs(Entity *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs) {
	ImporterMeshInstance3D *mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	if (mesh_node) {
		const Ref<ImporterMesh> mesh = mesh_node->get_mesh();
		if (mesh.is_valid() && !mesh->has_mesh() && !out_jobs.meshes.has(mesh.ptr())) {
			out_jobs.meshes.insert(mesh.ptr());
			_add_mesh_job(mesh_node, in_options, out_jobs);
		}
	}
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_collect_mesh_jobs(in_node_arg->get_child(i), in_options, out_jobs);
	}
}

void ResourceImporterScene::_apply_mesh_override(const Dictionary &in_mesh_settings, const String &in_key, bool &out_value_arg) {
	if (!in_mesh_settings.has(in_key)) {
		return;
	}
	switch (MeshOverride(int(in_mesh_settings[in_key]))) {
		case MeshOverride::ENABLE:
			out_value_arg = true;
			break;
		case MeshOverride::DISABLE:
			out_value_arg = false;
			break;
		default:
			break;
	}
}

void ResourceImporterScene::_apply_mesh_settings(ImporterMeshInstance3D *in_node_arg, Dictionary &out_mesh_settings, MeshJob &out_job, bool &out_bake_lightmaps) {
	// The import file stores only changed options, and post import plugins read them all.
	_fill_missing_defaults(out_mesh_settings, INTERNAL_IMPORT_CATEGORY_MESH);

	_apply_mesh_override(out_mesh_settings, "generate/shadow_meshes", out_job.create_shadow_mesh);
	_apply_mesh_override(out_mesh_settings, "generate/lightmap_uv", out_bake_lightmaps);
	_apply_mesh_override(out_mesh_settings, "generate/lods", out_job.generate_lods);
	if (out_mesh_settings.has("lods/normal_merge_angle")) {
		out_job.normal_merge_angle = out_mesh_settings["lods/normal_merge_angle"];
	}

	if (bool(out_mesh_settings.get("save_to_file/enabled", false))) {
		out_job.save_to_file = out_mesh_settings.get("save_to_file/path", String());
		if (!ResourceUID::ensure_path(out_job.save_to_file).is_resource_file()) {
			out_job.save_to_file = "";
		}
	}

	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		plugin->internal_process(EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MESH, nullptr, in_node_arg, out_job.mesh, out_mesh_settings);
	}
	// The node is rebuilt from the mesh the plugins were given, so a mesh a plugin sets on the node is not used.
	in_node_arg->set_mesh(out_job.mesh);
}

void ResourceImporterScene::_add_mesh_job(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs) {
	MeshJob job;
	job.mesh = in_node_arg->get_mesh();
	job.generate_lods = in_options.generate_lods;
	job.create_shadow_mesh = in_options.create_shadow_meshes;
	bool bake_lightmaps = in_options.light_bake_mode == LightBake::STATIC_LIGHTMAPS;

	const String mesh_id = job.mesh->get_meta("import_id", job.mesh->get_name());
	if (!mesh_id.is_empty() && in_options.mesh_data.has(mesh_id)) {
		Dictionary mesh_settings = in_options.mesh_data[mesh_id];
		_apply_mesh_settings(in_node_arg, mesh_settings, job, bake_lightmaps);
	}
	if (bake_lightmaps) {
		_unwrap_lightmap(in_node_arg, in_options, out_jobs.lightmap_caches);
	}
	if (job.generate_lods) {
		job.skin_pose_transforms = _get_skinned_pose_transforms(in_node_arg);
	}
	out_jobs.list.push_back(job);
}

void ResourceImporterScene::_unwrap_lightmap(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, Vector<Vector<uint8_t>> &out_lightmap_caches) {
	Transform3D to_scene;
	for (Entity3D *node = in_node_arg; node; node = node->get_parent_entity_3d()) {
		to_scene = node->get_transform() * to_scene;
	}

	Vector<uint8_t> cache;
	in_node_arg->get_mesh()->lightmap_unwrap_cached(to_scene, in_options.lightmap_texel_size, in_options.src_lightmap_cache, cache);
	if (cache.is_empty()) {
		return;
	}

	// The checksum sits at the start of the cache data, and the caches are kept in order of it.
	Vector<String> sums;
	for (const Vector<uint8_t> &known : out_lightmap_caches) {
		sums.push_back(String::md5(known.ptr()));
	}
	const int slot = SceneImportRules::get_cache_slot(sums, String::md5(cache.ptr()));
	if (slot != SceneImportRules::CACHE_KNOWN) {
		out_lightmap_caches.insert(slot, cache);
	}
}

void ResourceImporterScene::_save_meshes(const LocalVector<MeshJob> &in_jobs) {
	for (const MeshJob &job : in_jobs) {
		if (!job.save_to_file.is_empty()) {
			mesh_save_one(job);
		}
	}
}

MeshInstance3D *ResourceImporterScene::_make_mesh_instance(const ImporterMeshInstance3D *in_src, SceneImportRules::LightBake in_light_bake_mode) {
	MeshInstance3D *node = heap_new(MeshInstance3D);
	node->set_name(in_src->get_name());
	node->set_transform(in_src->get_transform());
	node->set_skin(in_src->get_skin());
	node->set_skeleton_path(in_src->get_skeleton_path());
	node->merge_meta_from(in_src);

	const Ref<ImporterMesh> source_mesh = in_src->get_mesh();
	const Ref<ArrayMesh> mesh = source_mesh.is_valid() ? source_mesh->get_mesh() : Ref<ArrayMesh>();
	if (mesh.is_valid()) {
		_copy_meta(source_mesh.ptr(), mesh.ptr());
		node->set_mesh(mesh);
		for (int i = 0; i < mesh->get_surface_count(); i++) {
			node->set_surface_override_material(i, in_src->get_surface_material(i));
		}
		mesh->merge_meta_from(*source_mesh);
	}

	mesh_set_gi_mode(node, in_light_bake_mode);
	mesh_copy_instance_settings(in_src, node);
	return node;
}

Entity *ResourceImporterScene::_generate_meshes(Entity *in_node_arg, SceneImportRules::LightBake in_light_bake_mode) {
	if (const ImporterMeshInstance3D *source = Object::cast_to<ImporterMeshInstance3D>(in_node_arg)) {
		MeshInstance3D *node = _make_mesh_instance(source, in_light_bake_mode);
		_copy_meta(in_node_arg, node);
		in_node_arg->replace_by(node);
		in_node_arg->set_owner(nullptr);
		heap_delete(in_node_arg);
		in_node_arg = node;
	}
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_generate_meshes(in_node_arg->get_child(i), in_light_bake_mode);
	}
	return in_node_arg;
}
