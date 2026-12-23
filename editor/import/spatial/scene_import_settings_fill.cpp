/**************************************************************************/
/*  scene_import_settings_fill.cpp                                        */

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/import/spatial/scene_import_settings_data.h"
#include "editor/scene/spatial/skeleton_spatial_editor_plugin.h"
#include "scene/animation/animation_player.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/multimesh_instance_spatial.h"

// A tag or a name lets the next import match the resource again. Without either there is no lasting id.
static bool _find_lasting_id(const Ref<Resource> &in_resource, String &out_id) {
	if (in_resource->has_meta("import_id")) {
		out_id = in_resource->get_meta("import_id");
		return true;
	}
	out_id = in_resource->get_name();
	return !out_id.is_empty();
}

// Every row carries what is needed to find its settings again once clicked.
static TreeItem *_add_row(Tree *in_tree, TreeItem *in_parent, const String &in_type, const String &in_import_id) {
	TreeItem *item = in_tree->create_item(in_parent);
	item->set_meta("type", in_type);
	item->set_meta("import_id", in_import_id);
	item->set_selectable(0, true);
	return item;
}

// Where a node ends up in the file, worked out before the scene is inside a viewport.
static Transform3D _get_transform_in_file(Entity *in_node) {
	Transform3D total;
	Entity3D *spatial = Object::cast_to<Entity3D>(in_node);
	while (spatial) {
		total = spatial->get_transform() * total;
		spatial = Object::cast_to<Entity3D>(spatial->get_parent());
	}
	return total;
}

// Collision shapes are shown on a hidden child, which is filled in once they are wanted.
static void _add_collider_view(MeshInstance3D *in_mesh_node) {
	MeshInstance3D *collider_view = heap_new(MeshInstance3D);
	collider_view->set_name("collider_view");
	collider_view->set_visible(false);
	in_mesh_node->add_child(collider_view, true);
	collider_view->set_owner(in_mesh_node);
}

void SceneImportSettingsDialog::_update_scene() {
	scene_tree->clear();
	material_tree->clear();
	mesh_tree->clear();

	// These two tabs are flat lists under a hidden root.
	material_tree->create_item();
	mesh_tree->create_item();

	_fill_scene(scene, nullptr);
}

void SceneImportSettingsDialog::_fill_scene(Entity *in_node_arg, TreeItem *in_parent_item) {
	if (!in_node_arg->has_meta("import_id")) {
		in_node_arg->set_meta("import_id", "PATH:" + String(scene->get_path_to(in_node_arg)));
	}
	const String import_id = in_node_arg->get_meta("import_id");

	ImporterMeshInstance3D *importer_mesh_node = Object::cast_to<ImporterMeshInstance3D>(in_node_arg);
	const bool was_importer_mesh = importer_mesh_node != nullptr;
	if (was_importer_mesh) {
		in_node_arg = _replace_importer_mesh(importer_mesh_node);
	}

	TreeItem *item = _add_node_row(in_node_arg, import_id, in_parent_item);
	_record_node(in_node_arg, import_id, was_importer_mesh);
	NodeData &node_data = node_map[import_id];
	node_data.node = in_node_arg;
	node_data.scene_node = item;

	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node_arg);
	if (player) {
		_fill_player_animations(player, item);
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_fill_scene(in_node_arg->get_child(i), item);
	}

	// Done after the children, so that the collider view added here is never listed.
	const Transform3D transform = _get_transform_in_file(in_node_arg);
	MeshInstance3D *mesh_node = Object::cast_to<MeshInstance3D>(in_node_arg);
	if (mesh_node && mesh_node->get_mesh().is_valid()) {
		_preview_mesh_node(mesh_node, transform, item);
	}
	MultiMeshInstance3D *multimesh_node = Object::cast_to<MultiMeshInstance3D>(in_node_arg);
	if (multimesh_node && multimesh_node->get_multimesh().is_valid()) {
		_preview_multimesh_node(multimesh_node, transform, item);
	}
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node_arg);
	if (skeleton) {
		_preview_skeleton(skeleton, transform);
	}
}

// Importer meshes cannot be drawn, so a plain mesh instance takes each one's place.
MeshInstance3D *SceneImportSettingsDialog::_replace_importer_mesh(ImporterMeshInstance3D *in_source) {
	MeshInstance3D *mesh_node = heap_new(MeshInstance3D);
	mesh_node->set_name(in_source->get_name());
	mesh_node->set_transform(in_source->get_transform());
	mesh_node->set_skin(in_source->get_skin());
	mesh_node->set_skeleton_path(in_source->get_skeleton_path());
	mesh_node->set_visible(in_source->is_visible());
	const Ref<ImporterMesh> importer_mesh = in_source->get_mesh();
	if (importer_mesh.is_valid()) {
		mesh_node->set_mesh(importer_mesh->get_mesh());
	}
	if (unlikely(in_source == scene)) {
		scene = mesh_node;
	}
	in_source->replace_by(mesh_node);
	heap_delete(in_source);
	return mesh_node;
}

TreeItem *SceneImportSettingsDialog::_add_node_row(Entity *in_node, const String &in_import_id, TreeItem *in_parent) {
	String type = in_node->get_class();
	if (!has_theme_icon(type, EditorStringName(EditorIcons))) {
		type = "Entity3D";
	}

	TreeItem *item = _add_row(scene_tree, in_parent, "Entity", in_import_id);
	const bool is_root = in_node == scene;
	item->set_text(0, is_root ? TTR("Scene") : String(in_node->get_name()));
	item->set_icon(0, get_editor_theme_icon(is_root ? CACHED_NAME("Prefab") : StringName(type)));
	item->set_meta("class", type);
	item->set_tooltip_text(0, vformat(TTR("Type: %s\nImport ID: %s"), type, in_import_id));
	return item;
}

void SceneImportSettingsDialog::_record_node(Entity *in_node, const String &in_import_id, bool in_was_importer_mesh) {
	if (node_map.has(in_import_id)) {
		return;
	}
	NodeData nd;
	// The root has no settings of its own. It shows those of the whole file.
	if (in_node != scene) {
		ResourceImporterScene::InternalImportCategory category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_NODE;
		if (in_was_importer_mesh) {
			category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE;
		} else if (Object::cast_to<AnimationPlayer>(in_node)) {
			category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE;
		} else if (Object::cast_to<Skeleton3D>(in_node)) {
			category = ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE;
		}
		_watch_node(in_node);
		_load_default_subresource_settings(nd.settings, "nodes", in_import_id, category);
	}
	node_map[in_import_id] = nd;
}

// The preview has to hear from animation players and skeletons.
void SceneImportSettingsDialog::_watch_node(Entity *in_node) {
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_node);
	if (player) {
		animation_player = player;
		animation_player->connect(SCENE_NAME(animation_finished), member_callable(this, &SceneImportSettingsDialog::_animation_finished));
	}
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node);
	if (skeleton) {
		skeleton->connect(SCENE_NAME(stage_entered), member_callable(this, &SceneImportSettingsDialog::_skeleton_tree_entered).bind(skeleton));
		skeletons.push_back(skeleton);
	}
}

void SceneImportSettingsDialog::_fill_player_animations(AnimationPlayer *in_player, TreeItem *in_parent) {
	Vector<String> names;
	for (const StringName &E : in_player->get_sorted_animation_list()) {
		_fill_animation(scene_tree, in_player->get_animation(E), E, in_parent);
		names.append(E);
	}
	if (scene_import_settings_data != nullptr) {
		scene_import_settings_data->animation_list = names;
	}
}

void SceneImportSettingsDialog::_preview_mesh_node(MeshInstance3D *in_node, const Transform3D &in_transform, TreeItem *in_item) {
	// An animation library drops meshes, so they are not listed for one.
	if (_resource_importer_scene->get_scene_import_type() != "AnimationLibrary") {
		_fill_mesh(scene_tree, in_node->get_mesh(), in_item);
	}
	_add_collider_view(in_node);
	_grow_contents(in_transform.xform(in_node->get_mesh()->get_aabb()));
}

void SceneImportSettingsDialog::_preview_multimesh_node(MultiMeshInstance3D *in_node, const Transform3D &in_transform, TreeItem *in_item) {
	const Ref<MultiMesh> multimesh = in_node->get_multimesh();
	const Ref<Mesh> instanced = multimesh->get_mesh();
	if (instanced.is_valid()) {
		_fill_mesh(scene_tree, instanced, in_item);
	}
	_grow_contents(in_transform.xform(multimesh->get_aabb()));
}

void SceneImportSettingsDialog::_preview_skeleton(Skeleton3D *in_skeleton, const Transform3D &in_transform) {
	const Ref<ArrayMesh> bones_mesh = Skeleton3DGizmoPlugin::get_bones_mesh(in_skeleton, -1, true);
	bones_mesh_preview->set_mesh(bones_mesh);
	bones_mesh_preview->set_transform(in_transform * in_skeleton->get_transform());
	_grow_contents(in_transform.xform(bones_mesh->get_aabb()));
}

void SceneImportSettingsDialog::_grow_contents(const AABB &in_aabb) {
	if (first_aabb) {
		contents_aabb = in_aabb;
		first_aabb = false;
	} else {
		contents_aabb.merge_with(in_aabb);
	}
}

void SceneImportSettingsDialog::_fill_material(Tree *in_tree_arg, const Ref<Material> &in_material, TreeItem *in_parent) {
	String import_id;
	const bool has_import_id = _find_lasting_id(in_material, import_id);
	if (!has_import_id) {
		// The number is remembered, so every tab shows the same entry.
		if (!unnamed_material_name_map.has(in_material)) {
			unnamed_material_name_map[in_material] = "@MATERIAL:" + itos(material_map.size());
		}
		import_id = unnamed_material_name_map[in_material];
	}

	const bool created = !material_map.has(import_id);
	if (created) {
		MaterialData md;
		md.has_import_id = has_import_id;
		md.material = in_material;
		_load_default_subresource_settings(md.settings, "materials", import_id, ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MATERIAL);
		material_map[import_id] = md;
	}

	MaterialData &material_data = material_map[import_id];
	RETURN_IF(in_material != material_data.material);
	_apply_material_extraction(import_id, material_data);

	TreeItem *item = _add_row(in_tree_arg, in_parent, "Material", import_id);
	item->set_text(0, in_material->get_name().is_empty() ? TTR("<Unnamed Material>") : in_material->get_name());
	item->set_icon(0, get_editor_theme_icon(CACHED_NAME("StandardMaterial3D")));
	item->set_tooltip_text(0, vformat(TTR("Import ID: %s"), import_id));

	if (in_tree_arg == scene_tree) {
		material_data.scene_node = item;
	} else if (in_tree_arg == mesh_tree) {
		material_data.mesh_node = item;
	} else {
		material_data.material_node = item;
	}

	// A material seen for the first time also joins the Materials tab.
	if (created) {
		_fill_material(material_tree, in_material, material_tree->get_root());
	}
}

// While extraction is on, every material points at a file of its own.
void SceneImportSettingsDialog::_apply_material_extraction(const String &in_import_id, MaterialData &io_material) const {
	if (!_extracts_materials()) {
		return;
	}
	const String path = _get_extract_dir().path_join(in_import_id.validate_filename() + _get_extract_extension());
	const String uid_path = ResourceUID::path_to_uid(path);
	io_material.settings["use_external/enabled"] = true;
	io_material.settings["use_external/path"] = uid_path;
	io_material.settings["use_external/fallback_path"] = path;
}

void SceneImportSettingsDialog::_fill_mesh(Tree *in_tree_arg, const Ref<Mesh> &in_mesh, TreeItem *in_parent) {
	String import_id;
	const bool has_import_id = _find_lasting_id(in_mesh, import_id);
	if (!has_import_id) {
		// Counted afresh for every row, so each tab ends up with its own entry for an unnamed mesh.
		import_id = "@MESH:" + itos(mesh_set.size());
	}

	if (!mesh_map.has(import_id)) {
		MeshData md;
		md.has_import_id = has_import_id;
		md.mesh = in_mesh;
		_load_default_subresource_settings(md.settings, "meshes", import_id, ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_MESH);
		mesh_map[import_id] = md;
	}
	MeshData &mesh_data = mesh_map[import_id];

	TreeItem *item = _add_row(in_tree_arg, in_parent, "Mesh", import_id);
	item->set_text(0, in_mesh->get_name());
	item->set_icon(0, get_editor_theme_icon(CACHED_NAME("MeshItem")));
	item->set_tooltip_text(0, vformat(TTR("Import ID: %s"), import_id));
	item->set_collapsed(true);
	if (in_tree_arg == scene_tree) {
		mesh_data.scene_node = item;
	} else {
		mesh_data.mesh_node = item;
	}

	const bool created = !mesh_set.has(in_mesh);
	mesh_set.insert(in_mesh);

	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		const Ref<Material> surface_material = in_mesh->surface_get_material(i);
		if (surface_material.is_valid()) {
			_fill_material(in_tree_arg, surface_material, item);
		}
	}

	// A mesh seen for the first time also joins the Meshes tab.
	if (created) {
		_fill_mesh(mesh_tree, in_mesh, mesh_tree->get_root());
	}
}

void SceneImportSettingsDialog::_fill_animation(Tree *in_tree_arg, const Ref<Animation> &in_anim, const String &in_name_arg, TreeItem *in_parent) {
	if (!animation_map.has(in_name_arg)) {
		AnimationData ad;
		ad.animation = in_anim;
		_load_default_subresource_settings(ad.settings, "animations", in_name_arg, ResourceImporterScene::INTERNAL_IMPORT_CATEGORY_ANIMATION);
		// The first import has no saved loop mode. Keep what the file asked for, or the default of no loop wins.
		const Animation::LoopMode loop_mode = in_anim->get_loop_mode();
		if (!ad.settings.has("settings/loop_mode") && loop_mode != Animation::LoopMode::LOOP_NONE) {
			ad.settings["settings/loop_mode"] = loop_mode;
		}
		animation_map[in_name_arg] = ad;
	}

	TreeItem *item = _add_row(in_tree_arg, in_parent, "Animation", in_name_arg);
	item->set_text(0, in_name_arg);
	item->set_icon(0, get_editor_theme_icon(CACHED_NAME("Animation")));
	animation_map[in_name_arg].scene_node = item;
}

void SceneImportSettingsDialog::_load_default_subresource_settings(HashMap<StringName, Variant> &settings, const String &in_type_arg, const String &in_import_id, ResourceImporterScene::InternalImportCategory in_category) {
	const Dictionary by_id = base_subresource_settings.get(in_type_arg, Dictionary());
	if (!by_id.has(in_import_id)) {
		return;
	}
	const Dictionary stored = by_id[in_import_id];
	List<ResourceImporterScene::ImportOption> options;
	_resource_importer_scene->get_internal_import_options(in_category, &options);
	// Keys that are no longer options are dropped here.
	for (const ResourceImporterScene::ImportOption &E : options) {
		const String key = E.option.name;
		if (stored.has(key)) {
			settings[key] = stored[key];
		}
	}
}
