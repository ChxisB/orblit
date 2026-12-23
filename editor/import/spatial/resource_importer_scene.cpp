/**************************************************************************/
/*  resource_importer_scene.cpp                                           */

#include "resource_importer_scene.h"

#include "core/error/error_macros.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/import/spatial/resource_importer_scene_scale.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/settings/editor_settings.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/occluder_instance_spatial.h"

namespace {

// Sets a member pointer for the length of one call into a script, and clears it on every way out.
template <typename T>
class plugin_ScopedSlot final {
	T *&slot;

public:
	plugin_ScopedSlot(T *&in_slot, T *in_value) :
			slot(in_slot) {
		slot = in_value;
	}
	~plugin_ScopedSlot() { slot = nullptr; }
	plugin_ScopedSlot(const plugin_ScopedSlot &) = delete;
	plugin_ScopedSlot &operator=(const plugin_ScopedSlot &) = delete;
};

void plugin_push_option(List<ResourceImporter::ImportOption> &out_options, Variant::Type in_type, const String &in_name, const Variant &in_default, PropertyHint in_hint, const String &in_hint_string, int in_usage) {
	out_options.push_back(ResourceImporter::ImportOption(PropertyInfo(in_type, in_name, in_hint, in_hint_string, in_usage), in_default));
}

// Scripts got a boolean before there were more import types, so the type is passed that way.
bool plugin_is_animation_library(const String &in_import_type) {
	return in_import_type == "AnimationLibrary";
}

struct imp_TypeInfo final {
	const char *type;
	const char *importer_name;
	const char *visible_name;
	const char *save_extension;
};

// Files that were imported before this table keep their importer names, so those names stay.
constexpr imp_TypeInfo imp_types[] = {
	{ "Prefab", "scene", "Scene", "oscnb" },
	{ "AnimationLibrary", "animation_library", nullptr, nullptr },
	{ "ArrayMesh", nullptr, "Single Mesh", nullptr },
};

const imp_TypeInfo *imp_find_type(const String &in_type) {
	for (const imp_TypeInfo &info : imp_types) {
		if (in_type == info.type) {
			return &info;
		}
	}
	return nullptr;
}

struct imp_SavedKind final {
	const char *key;
	const char *hash_suffix;
};

constexpr imp_SavedKind imp_saved_kinds[] = {
	{ "meshes", "m" },
	{ "animations", "a" },
};

Dictionary imp_get_subresources(const Dictionary &in_subresources, const char *in_key) {
	Dictionary found;
	if (in_subresources.has(in_key)) {
		found = in_subresources[in_key];
	}
	return found;
}

// A path that was saved as a uid but no longer leads to a folder falls back to the last path that worked.
String imp_resolve_saved_path(const String &in_raw_path, Dictionary &io_settings, const String &in_fallback_key) {
	String save_path = ResourceUID::ensure_path(in_raw_path);
	if (!in_raw_path.begins_with("uid://")) {
		return save_path;
	}
	if (!save_path.is_empty() && DirAccess::exists(save_path.get_base_dir())) {
		io_settings[in_fallback_key] = save_path;
		return save_path;
	}
	if (!io_settings.has(in_fallback_key)) {
		return save_path;
	}
	const String fallback = io_settings[in_fallback_key];
	if (!fallback.is_empty() && DirAccess::exists(fallback.get_base_dir())) {
		ResourceUID::get_singleton()->add_id(ResourceUID::get_singleton()->text_to_id(in_raw_path), fallback);
		return fallback;
	}
	return save_path;
}

// The uid of a file that is not known yet comes from the source file and the name of the resource.
String imp_make_uid_text(ResourceUID::ID in_source_id, const String &in_hash_text, const String &in_save_path) {
	const ResourceUID::ID known = ResourceLoader::get_resource_uid(in_save_path);
	if (known != ResourceUID::INVALID_ID) {
		return ResourceUID::get_singleton()->id_to_text(known);
	}
	ResourceUID::ID save_id = hash64_murmur3_64(in_hash_text.hash64(), in_source_id) & 0x7FFFFFFFFFFFFFFF;
	if (ResourceUID::get_singleton()->has_id(save_id) && in_save_path != ResourceUID::get_singleton()->get_id_path(save_id)) {
		// The user has specified a path which does not match the default UID.
		save_id = ResourceUID::get_singleton()->create_id_for_path(in_save_path);
	}
	ResourceUID::get_singleton()->add_id(save_id, in_save_path);
	return ResourceUID::get_singleton()->id_to_text(save_id);
}

Error imp_convert_path_to_uid(ResourceUID::ID in_source_id, const String &in_hash_text, Dictionary &io_settings, const String &in_path_key, const String &in_fallback_key) {
	const String raw_path = io_settings[in_path_key];
	const String save_path = imp_resolve_saved_path(raw_path, io_settings, in_fallback_key);
	RETURN_VALUE_IF(!save_path.is_empty() && !DirAccess::exists(save_path.get_base_dir()), ERR_FILE_BAD_PATH);
	if (save_path.is_empty() || raw_path.begins_with("uid://")) {
		return OK;
	}
	io_settings[in_path_key] = imp_make_uid_text(in_source_id, in_hash_text, save_path);
	io_settings[in_fallback_key] = save_path;
	return OK;
}

Error imp_check_slice_paths(ResourceUID::ID in_source_id, const String &in_hash_prefix, Dictionary &io_settings) {
	const int slice_count = io_settings["slices/amount"];
	for (int slice = 0; slice < slice_count; slice++) {
		const String enabled_key = SceneImportRules::get_slice_key(slice, "save_to_file/enabled");
		const String path_key = SceneImportRules::get_slice_key(slice, "save_to_file/path");
		if (!bool(io_settings.get(enabled_key, false)) || !io_settings.has(path_key)) {
			continue;
		}
		const Error err = imp_convert_path_to_uid(in_source_id, in_hash_prefix + itos(slice + 1), io_settings, path_key, SceneImportRules::get_slice_key(slice, "save_to_file/fallback_path"));
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Slice save path %s not valid. Ensure parent directory has been created.", io_settings[path_key]));
	}
	return OK;
}

Ref<AnimationLibrary> imp_find_animation_library(const Entity *in_scene) {
	for (int i = 0; i < in_scene->get_child_count(); i++) {
		AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_scene->get_child(i));
		if (!player) {
			continue;
		}
		LocalVector<StringName> libraries;
		player->get_animation_library_list(&libraries);
		if (libraries.size()) {
			return player->get_animation_library(libraries[0]);
		}
	}
	return Ref<AnimationLibrary>();
}

void imp_apply_reset(Entity *in_scene) {
	for (int i = 0; i < in_scene->get_child_count(); i++) {
		AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_scene->get_child(i));
		if (player && player->can_apply_reset()) {
			player->apply_reset();
		}
	}
}

// The lightmap caches of all meshes go into one file next to the source, behind a count.
void imp_write_lightmap_caches(const String &in_source_file, const Vector<Vector<uint8_t>> &in_caches) {
	if (in_caches.is_empty()) {
		return;
	}
	Ref<FileAccess> file = FileAccess::open(in_source_file + ".unwrap_cache", FileAccess::WRITE);
	if (file.is_null()) {
		return;
	}
	file->store_32(in_caches.size());
	for (const Vector<uint8_t> &cache : in_caches) {
		file->store_buffer(cache.ptr(), cache.size());
	}
}

} //namespace

void EditorSceneFormatImporter::get_extensions(List<String> *out_extensions) const {
	Vector<String> extensions;
	ORBLIT_VIRTUAL_CALL(_get_extensions, extensions);
	for (const String &extension : extensions) {
		out_extensions->push_back(extension);
	}
}

Entity *EditorSceneFormatImporter::import_scene(const String &in_path, uint32_t in_flags_arg, const HashMap<StringName, Variant> &in_options, List<String> *out_missing_deps, Error *out_err) {
	Dictionary options_dict;
	for (const KeyValue<StringName, Variant> &option : in_options) {
		options_dict[option.key] = option.value;
	}
	Object *imported = nullptr;
	ORBLIT_VIRTUAL_CALL(_import_scene, in_path, in_flags_arg, options_dict, imported);
	return Object::cast_to<Entity>(imported);
}

void EditorSceneFormatImporter::add_import_option(const String &in_name_arg, const Variant &in_default_value) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option() can only be called from get_import_options().");
	add_import_option_advanced(in_default_value.get_type(), in_name_arg, in_default_value);
}

void EditorSceneFormatImporter::add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint, const String &in_hint_string, int in_usage_flags) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option_advanced() can only be called from get_import_options().");
	plugin_push_option(*current_option_list, in_type_arg, in_name_arg, in_default_value, in_hint, in_hint_string, in_usage_flags);
}

void EditorSceneFormatImporter::get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options) {
	const plugin_ScopedSlot scope(current_option_list, out_options);
	ORBLIT_VIRTUAL_CALL(_get_import_options, in_path);
}

Variant EditorSceneFormatImporter::get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) {
	Variant visibility;
	ORBLIT_VIRTUAL_CALL(_get_option_visibility, in_path, plugin_is_animation_library(in_scene_import_type), in_option, visibility);
	return visibility;
}

void EditorSceneFormatImporter::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_import_option", "name", "value"), &EditorSceneFormatImporter::add_import_option);
	ClassRegistry::bind_method(D_METHOD("add_import_option_advanced", "type", "name", "default_value", "hint", "hint_string", "usage_flags"), &EditorSceneFormatImporter::add_import_option_advanced, DEFVAL(PROPERTY_HINT_NONE), DEFVAL(""), DEFVAL(PROPERTY_USAGE_DEFAULT));

	ORBLIT_VIRTUAL_BIND(_get_extensions);
	ORBLIT_VIRTUAL_BIND(_import_scene, "path", "flags", "options");
	ORBLIT_VIRTUAL_BIND(_get_import_options, "path");
	ORBLIT_VIRTUAL_BIND(_get_option_visibility, "path", "for_animation", "option");

	BIND_FLAG_VALUE(IMPORT_SCENE);
	BIND_FLAG_VALUE(IMPORT_ANIMATION);
	BIND_FLAG_VALUE(IMPORT_FAIL_ON_MISSING_DEPENDENCIES);
	BIND_FLAG_VALUE(IMPORT_GENERATE_TANGENT_ARRAYS);
	BIND_FLAG_VALUE(IMPORT_USE_NAMED_SKIN_BINDS);
	BIND_FLAG_VALUE(IMPORT_DISCARD_MESHES_AND_MATERIALS);
	BIND_FLAG_VALUE(IMPORT_FORCE_DISABLE_MESH_COMPRESSION);
}

void EditorScenePostImport::register_members() {
	ORBLIT_VIRTUAL_BIND(_post_import, "scene")
	ClassRegistry::bind_method(D_METHOD("get_source_file"), &EditorScenePostImport::get_source_file);
}

Entity *EditorScenePostImport::post_import(Entity *in_scene_arg) {
	Object *replacement;
	if (ORBLIT_VIRTUAL_CALL(_post_import, in_scene_arg, replacement)) {
		return Object::cast_to<Entity>(replacement);
	}
	return in_scene_arg;
}

String EditorScenePostImport::get_source_file() const {
	return source_file;
}

void EditorScenePostImport::init(const String &in_source_file) {
	source_file = in_source_file;
}

Variant EditorScenePostImportPlugin::get_option_value(const StringName &in_name_arg) const {
	RETURN_VALUE_IF_MSG(current_options == nullptr && current_options_dict == nullptr, Variant(), "get_option_value called from a function where option values are not available.");
	RETURN_VALUE_IF_MSG(current_options && !current_options->has(in_name_arg), Variant(), "get_option_value called with unexisting option argument: " + String(in_name_arg));
	RETURN_VALUE_IF_MSG(current_options_dict && !current_options_dict->has(in_name_arg), Variant(), "get_option_value called with unexisting option argument: " + String(in_name_arg));
	// The checks above leave one source that holds the option.
	if (current_options) {
		return (*current_options)[in_name_arg];
	}
	return (*current_options_dict)[in_name_arg];
}

void EditorScenePostImportPlugin::add_import_option(const String &in_name_arg, const Variant &in_default_value) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option() can only be called from get_import_options().");
	add_import_option_advanced(in_default_value.get_type(), in_name_arg, in_default_value);
}

void EditorScenePostImportPlugin::add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint, const String &in_hint_string, int in_usage_flags) {
	RETURN_IF_NULL_MSG(current_option_list, "add_import_option_advanced() can only be called from get_import_options().");
	plugin_push_option(*current_option_list, in_type_arg, in_name_arg, in_default_value, in_hint, in_hint_string, in_usage_flags);
}

void EditorScenePostImportPlugin::get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options) {
	const plugin_ScopedSlot scope(current_option_list, out_options);
	ORBLIT_VIRTUAL_CALL(_get_internal_import_options, in_category);
}

Variant EditorScenePostImportPlugin::get_internal_option_visibility(InternalImportCategory in_category, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	const plugin_ScopedSlot scope(current_options, &in_options);
	Variant visibility;
	ORBLIT_VIRTUAL_CALL(_get_internal_option_visibility, in_category, plugin_is_animation_library(in_scene_import_type), in_option, visibility);
	return visibility;
}

Variant EditorScenePostImportPlugin::get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	const plugin_ScopedSlot scope(current_options, &in_options);
	Variant update_required;
	ORBLIT_VIRTUAL_CALL(_get_internal_option_update_view_required, in_category, in_option, update_required);
	return update_required;
}

void EditorScenePostImportPlugin::internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options) {
	const plugin_ScopedSlot scope(current_options_dict, &in_options);
	ORBLIT_VIRTUAL_CALL(_internal_process, in_category, in_base_scene, in_node_arg, in_resource);
}

void EditorScenePostImportPlugin::get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options) {
	const plugin_ScopedSlot scope(current_option_list, out_options);
	ORBLIT_VIRTUAL_CALL(_get_import_options, in_path);
}

Variant EditorScenePostImportPlugin::get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	const plugin_ScopedSlot scope(current_options, &in_options);
	Variant visibility;
	ORBLIT_VIRTUAL_CALL(_get_option_visibility, in_path, plugin_is_animation_library(in_scene_import_type), in_option, visibility);
	return visibility;
}

void EditorScenePostImportPlugin::pre_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) {
	const plugin_ScopedSlot scope(current_options, &in_options);
	ORBLIT_VIRTUAL_CALL(_pre_process, in_scene_arg);
}

void EditorScenePostImportPlugin::post_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) {
	const plugin_ScopedSlot scope(current_options, &in_options);
	ORBLIT_VIRTUAL_CALL(_post_process, in_scene_arg);
}

void EditorScenePostImportPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_option_value", "name"), &EditorScenePostImportPlugin::get_option_value);

	ClassRegistry::bind_method(D_METHOD("add_import_option", "name", "value"), &EditorScenePostImportPlugin::add_import_option);
	ClassRegistry::bind_method(D_METHOD("add_import_option_advanced", "type", "name", "default_value", "hint", "hint_string", "usage_flags"), &EditorScenePostImportPlugin::add_import_option_advanced, DEFVAL(PROPERTY_HINT_NONE), DEFVAL(""), DEFVAL(PROPERTY_USAGE_DEFAULT));

	ORBLIT_VIRTUAL_BIND(_get_internal_import_options, "category");
	ORBLIT_VIRTUAL_BIND(_get_internal_option_visibility, "category", "for_animation", "option");
	ORBLIT_VIRTUAL_BIND(_get_internal_option_update_view_required, "category", "option");
	ORBLIT_VIRTUAL_BIND(_internal_process, "category", "base_node", "node", "resource");
	ORBLIT_VIRTUAL_BIND(_get_import_options, "path");
	ORBLIT_VIRTUAL_BIND(_get_option_visibility, "path", "for_animation", "option");
	ORBLIT_VIRTUAL_BIND(_pre_process, "scene");
	ORBLIT_VIRTUAL_BIND(_post_process, "scene");

	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MESH);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MATERIAL);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_ANIMATION);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE);
	BIND_ENUM_VALUE(INTERNAL_IMPORT_CATEGORY_MAX);
}

const String ResourceImporterScene::material_extension[3] = { ".ores", ".oresb", ".omat" };

Vector<Ref<EditorSceneFormatImporter>> ResourceImporterScene::scene_importers;
Vector<Ref<EditorScenePostImportPlugin>> ResourceImporterScene::post_importer_plugins;

ResourceImporterScene::ResourceImporterScene(const String &in_scene_import_type) {
	_scene_import_type = in_scene_import_type;
}

String ResourceImporterScene::get_importer_name() const {
	const imp_TypeInfo *info = imp_find_type(_scene_import_type);
	return info && info->importer_name ? String(info->importer_name) : _scene_import_type;
}

String ResourceImporterScene::get_visible_name() const {
	// Friendly names are nice but not vital, so a type without one shows its own name.
	const imp_TypeInfo *info = imp_find_type(_scene_import_type);
	return info && info->visible_name ? String(info->visible_name) : _scene_import_type.capitalize();
}

String ResourceImporterScene::get_save_extension() const {
	const imp_TypeInfo *info = imp_find_type(_scene_import_type);
	return info && info->save_extension ? info->save_extension : "oresb";
}

void ResourceImporterScene::get_recognized_extensions(List<String> *in_extensions) const {
	get_scene_importer_extensions(in_extensions);
}

String ResourceImporterScene::get_resource_type() const {
	return _scene_import_type;
}

int ResourceImporterScene::get_format_version() const {
	return 1;
}

int ResourceImporterScene::get_preset_count() const {
	return 0;
}

String ResourceImporterScene::get_preset_name(int in_idx_arg) const {
	return String();
}

bool ResourceImporterScene::has_advanced_options() const {
	return true;
}

void ResourceImporterScene::show_advanced_options(const String &in_path) {
	SceneImportSettingsDialog::get_singleton()->open_settings(in_path, _scene_import_type);
}

void ResourceImporterScene::handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {
	for (const Ref<EditorSceneFormatImporter> &importer : scene_importers) {
		importer->handle_compatibility_options(in_import_params);
	}
}

void ResourceImporterScene::add_scene_importer(Ref<EditorSceneFormatImporter> in_importer, bool in_first_priority) {
	RETURN_IF(in_importer.is_null());
	if (in_first_priority) {
		scene_importers.insert(0, in_importer);
		return;
	}
	scene_importers.push_back(in_importer);
}

void ResourceImporterScene::remove_scene_importer(Ref<EditorSceneFormatImporter> in_importer) {
	scene_importers.erase(in_importer);
}

void ResourceImporterScene::add_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin, bool in_first_priority) {
	RETURN_IF(in_plugin.is_null());
	if (in_first_priority) {
		post_importer_plugins.insert(0, in_plugin);
		return;
	}
	post_importer_plugins.push_back(in_plugin);
}

void ResourceImporterScene::remove_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin) {
	post_importer_plugins.erase(in_plugin);
}

void ResourceImporterScene::clean_up_importer_plugins() {
	scene_importers.clear();
	post_importer_plugins.clear();
}

void ResourceImporterScene::get_scene_importer_extensions(List<String> *in_extensions) {
	for (const Ref<EditorSceneFormatImporter> &importer : scene_importers) {
		importer->get_extensions(in_extensions);
	}
}

Ref<EditorSceneFormatImporter> ResourceImporterScene::_find_scene_importer(const String &in_source_file) {
	const String extension = in_source_file.get_extension().to_lower();
	for (const Ref<EditorSceneFormatImporter> &candidate : scene_importers) {
		List<String> names;
		candidate->get_extensions(&names);
		for (const String &name : names) {
			if (name.to_lower() == extension) {
				return candidate;
			}
		}
	}
	return Ref<EditorSceneFormatImporter>();
}

Entity *ResourceImporterScene::pre_import(const String &in_source_file, const HashMap<StringName, Variant> &in_options) {
	// TRANSLATORS: This is an editor progress label.
	EditorProgress progress("pre-import", TTR("Pre-Import Scene"), 0);
	progress.step(TTR("Importing Scene..."), 0);

	const Ref<EditorSceneFormatImporter> importer = _find_scene_importer(in_source_file);
	RETURN_VALUE_IF(importer.is_null(), nullptr);
	RETURN_VALUE_IF(in_options.is_empty(), nullptr);

	Error err = OK;
	constexpr uint32_t flags = EditorSceneFormatImporter::IMPORT_ANIMATION | EditorSceneFormatImporter::IMPORT_GENERATE_TANGENT_ARRAYS | EditorSceneFormatImporter::IMPORT_FORCE_DISABLE_MESH_COMPRESSION;
	Entity *scene = importer->import_scene(in_source_file, flags, in_options, nullptr, &err);
	if (!scene || err != OK) {
		return nullptr;
	}

	_pre_fix_global(scene, in_options);

	HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> collision_map;
	List<Pair<EntityPath, Entity *>> renames;
	PreFixState state;
	state.root = scene;
	state.collision_map = &collision_map;
	state.renames = &renames;
	state.options = &in_options;
	_pre_fix_node(scene, state);
	return scene;
}

int ResourceImporterScene::_get_import_flags(const String &in_scene_import_type, const HashMap<StringName, Variant> &in_options) {
	int flags = 0;
	if (plugin_is_animation_library(in_scene_import_type)) {
		flags |= EditorSceneFormatImporter::IMPORT_ANIMATION | EditorSceneFormatImporter::IMPORT_DISCARD_MESHES_AND_MATERIALS;
	} else if (bool(in_options["animation/import"])) {
		flags |= EditorSceneFormatImporter::IMPORT_ANIMATION;
	}
	if (bool(in_options["skins/use_named_skins"])) {
		flags |= EditorSceneFormatImporter::IMPORT_USE_NAMED_SKIN_BINDS;
	}
	if (bool(in_options["meshes/ensure_tangents"])) {
		flags |= EditorSceneFormatImporter::IMPORT_GENERATE_TANGENT_ARRAYS;
	}
	if (bool(in_options["meshes/force_disable_compression"])) {
		flags |= EditorSceneFormatImporter::IMPORT_FORCE_DISABLE_MESH_COMPRESSION;
	}
	return flags;
}

Error ResourceImporterScene::_check_resource_save_paths(ResourceUID::ID in_source_id, const String &in_hash_suffix, const Dictionary &in_data_arg) {
	for (const KeyValue<Variant, Variant> &entry : in_data_arg) {
		Dictionary settings = entry.value;
		const String hash_prefix = entry.key.operator String() + in_hash_suffix;

		if (bool(settings.get("save_to_file/enabled", false)) && settings.has("save_to_file/path")) {
			const Error err = imp_convert_path_to_uid(in_source_id, hash_prefix, settings, "save_to_file/path", "save_to_file/fallback_path");
			RETURN_VALUE_IF_MSG(err != OK, err, vformat("Resource save path %s not valid. Ensure parent directory has been created.", settings["save_to_file/path"]));
		}
		if (!settings.has("slices/amount")) {
			continue;
		}
		const Error err = imp_check_slice_paths(in_source_id, hash_prefix, settings);
		if (err != OK) {
			return err;
		}
	}
	return OK;
}

void ResourceImporterScene::_scale_scene(ImportContext &io_context) const {
	const HashMap<StringName, Variant> &options = *io_context.options;
	if (options.has("nodes/apply_root_scale")) {
		io_context.apply_root = options["nodes/apply_root_scale"];
		// These types are baked in the scene, so there is no root left to hold a scale.
		if (_scene_import_type == "ArrayMesh" || _scene_import_type == "MeshLibrary") {
			io_context.apply_root = true;
		}
	}
	if (options.has("nodes/root_scale")) {
		io_context.root_scale = options["nodes/root_scale"];
	}

	Entity3D *root_3d = Object::cast_to<Entity3D>(io_context.scene);
	if (!root_3d) {
		return;
	}
	const Vector3 scale = Vector3(io_context.root_scale, io_context.root_scale, io_context.root_scale);
	if (io_context.apply_root) {
		SceneImportScale::apply_to_descendants(io_context.scene, scale);
	} else {
		root_3d->scale(scale);
	}
}

void ResourceImporterScene::_run_pre_fix(ImportContext &io_context) {
	const HashMap<StringName, Variant> &options = *io_context.options;
	_pre_fix_global(io_context.scene, options);

	List<Pair<EntityPath, Entity *>> renames;
	PreFixState state;
	state.root = io_context.scene;
	state.collision_map = &io_context.collision_map;
	state.occluder_arrays = &io_context.occluder_arrays;
	state.renames = &renames;
	state.options = &options;
	_pre_fix_node(io_context.scene, state);

	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		plugin->pre_process(io_context.scene, options);
	}
}

void ResourceImporterScene::_run_post_fix(ImportContext &io_context) {
	const HashMap<StringName, Variant> &options = *io_context.options;
	// The plugins may have changed the subresources, so they are read only now.
	PostFixState state;
	state.root = io_context.scene;
	state.collision_map = &io_context.collision_map;
	state.occluder_arrays = &io_context.occluder_arrays;
	state.node_data = imp_get_subresources(io_context.subresources, "nodes");
	state.material_data = imp_get_subresources(io_context.subresources, "materials");
	state.animation_data = imp_get_subresources(io_context.subresources, "animations");
	state.source_file = io_context.source_file;
	state.applied_root_scale = io_context.apply_root ? io_context.root_scale : 1.0;
	state.options = &options;
	io_context.mesh_data = imp_get_subresources(io_context.subresources, "meshes");

	if (options.has(CACHED_NAME("animation/fps"))) {
		state.animation_fps = (float)options[CACHED_NAME("animation/fps")];
	}
	const bool remove_immutable_tracks = options.has("animation/remove_immutable_tracks") ? (bool)options["animation/remove_immutable_tracks"] : true;

	_pre_fix_animations(io_context.scene, io_context.scene, state.node_data);
	_post_fix_node(io_context.scene, state);
	_post_fix_animations(io_context.scene, io_context.scene, state.node_data, state.animation_data, state.animation_fps, remove_immutable_tracks);
}

void ResourceImporterScene::_finish_root(ImportContext &io_context) {
	const HashMap<StringName, Variant> &options = *io_context.options;
	Entity *&scene = io_context.scene;
	const String root_type = options["nodes/root_type"];
	const Ref<Script> root_script = options["nodes/root_script"];
	scene = _replace_node_with_type_and_script(scene, root_type, root_script);

	const String root_name = options["nodes/root_name"];
	// Old .import files store "Scene Root" for a scene that has no name override.
	if (!root_name.is_empty() && root_name != "Scene Root") {
		scene->set_name(root_name);
	} else if (String(scene->get_name()).is_empty()) {
		scene->set_name(io_context.save_path.get_file().get_basename());
	}

	const Pair<PackedVector3Array, PackedInt32Array> &arrays = io_context.occluder_arrays;
	if (arrays.first.is_empty() || arrays.second.is_empty()) {
		return;
	}
	Ref<ArrayOccluder3D> occluder = heap_new(ArrayOccluder3D);
	occluder->set_arrays(arrays.first, arrays.second);
	OccluderInstance3D *instance = heap_new(OccluderInstance3D);
	instance->set_occluder(occluder);
	scene->add_child(instance, true);
	instance->set_owner(scene);
}

void ResourceImporterScene::_generate_mesh_resources(ImportContext &io_context) {
	const HashMap<StringName, Variant> &options = *io_context.options;
	MeshGenerateOptions mesh_options;
	mesh_options.mesh_data = io_context.mesh_data;
	mesh_options.generate_lods = bool(options["meshes/generate_lods"]);
	mesh_options.create_shadow_meshes = bool(options["meshes/create_shadow_meshes"]);
	mesh_options.light_bake_mode = SceneImportRules::LightBake(int(options["meshes/light_baking"]));
	mesh_options.lightmap_texel_size = MAX(0.001, float(options["meshes/lightmap_texel_size"]));

	Error err = OK;
	mesh_options.src_lightmap_cache = FileAccess::get_file_as_bytes(io_context.source_file + ".unwrap_cache", &err);
	if (err != OK) {
		mesh_options.src_lightmap_cache.clear();
	}

	MeshJobs jobs;
	_collect_mesh_jobs(io_context.scene, mesh_options, jobs);
	process_mesh_jobs(jobs.list);
	_save_meshes(jobs.list);
	io_context.scene = _generate_meshes(io_context.scene, mesh_options.light_bake_mode);
	imp_write_lightmap_caches(io_context.source_file, jobs.lightmap_caches);
}

Error ResourceImporterScene::_load_post_import_script(ImportContext &io_context, Ref<EditorScenePostImport> &out_script) {
	String path = (*io_context.options)["import_script/path"];
	if (path.is_empty()) {
		return OK;
	}
	if (path.is_relative_path()) {
		path = io_context.source_file.get_base_dir().path_join(path);
	}
	io_context.script_path = path;

	const Ref<Script> script = ResourceLoader::load(path);
	if (script.is_null()) {
		EditorNode::add_io_error(TTR("Couldn't load post-import script:") + " " + path);
		return OK;
	}
	if (script->get_instance_base_type() != "EditorScenePostImport") {
		EditorNode::add_io_error(TTR("Script is not a subtype of EditorScenePostImport:") + " " + path);
		return OK;
	}

	out_script.instantiate();
	out_script->set_script(script);
	if (!out_script->get_script_instance()) {
		EditorNode::add_io_error(TTR("Invalid/broken script for post-import (check console):") + " " + path);
		out_script.unref();
		return ERR_CANT_CREATE;
	}
	return OK;
}

bool ResourceImporterScene::_run_post_import_script(ImportContext &io_context, const Ref<EditorScenePostImport> &in_script) {
	in_script->init(io_context.source_file);
	const ObjectID imported = io_context.scene->get_instance_id();
	io_context.scene = in_script->post_import(io_context.scene);
	if (io_context.scene) {
		return true;
	}
	// The script may have freed the scene itself, so look it up again.
	io_context.scene = ObjectRegistry::get_instance<Entity>(imported);
	EditorNode::add_io_error(
			TTR("Error running post-import script:") + " " + io_context.script_path + "\n" +
			TTR("Did you return a Node-derived object in the `_post_import()` method?"));
	return false;
}

Error ResourceImporterScene::_save_scene(const ImportContext &in_context, int in_flags) {
	const String &save_path = in_context.save_path;
	Entity *scene = in_context.scene;
	if (_scene_import_type == "AnimationLibrary") {
		Ref<AnimationLibrary> library = imp_find_animation_library(scene);
		if (library.is_null()) {
			library.instantiate(); // Will be empty
		}
		print_verbose("Saving animation to: " + save_path + ".oresb");
		// The files are not taken over, so that the resources that changed reload themselves.
		const Error err = ResourceSaver::save(library, save_path + ".oresb", in_flags);
		RETURN_VALUE_IF_MSG(err != OK, err, "Cannot save animation to file '" + save_path + ".oresb'.");
	} else if (_scene_import_type == "Prefab") {
		Ref<Prefab> packer = heap_new(Prefab);
		packer->pack(scene);
		print_verbose("Saving scene to: " + save_path + ".oscnb");
		const Error err = ResourceSaver::save(packer, save_path + ".oscnb", in_flags);
		RETURN_VALUE_IF_MSG(err != OK, err, "Cannot save scene to file '" + save_path + ".oscnb'.");
		EditorInterface::get_singleton()->make_scene_preview(in_context.source_file, scene, 1024);
	} else if (_scene_import_type == "ArrayMesh") {
		_save_scene_as_single_mesh(in_context.source_file, save_path, scene, *in_context.options, in_flags);
	} else if (_scene_import_type == "MeshLibrary") {
		_save_scene_as_mesh_library(in_context.source_file, save_path, scene, *in_context.options, in_flags);
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_UNRECOGNIZED, "Unknown scene import type: " + _scene_import_type);
	}
	return OK;
}

// A mesh or animation with a save path that cannot be used fails the import before any work is done.
Error ResourceImporterScene::_check_all_save_paths(ResourceUID::ID in_source_id, const ImportContext &in_context) {
	for (const imp_SavedKind &kind : imp_saved_kinds) {
		if (!in_context.subresources.has(kind.key)) {
			continue;
		}
		const Error check = _check_resource_save_paths(in_source_id, kind.hash_suffix, in_context.subresources[kind.key]);
		if (check != OK) {
			return check;
		}
	}
	return OK;
}

bool ResourceImporterScene::_run_post_steps(ImportContext &io_context, const Ref<EditorScenePostImport> &in_script) {
	if (_scene_import_type == "Prefab") {
		imp_apply_reset(io_context.scene); // Applied before serializing.
	}
	if (in_script.is_valid() && !_run_post_import_script(io_context, in_script)) {
		return false;
	}
	for (const Ref<EditorScenePostImportPlugin> &plugin : post_importer_plugins) {
		plugin->post_process(io_context.scene, *io_context.options);
	}
	return true;
}

Error ResourceImporterScene::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	EditorProgress progress("import", TTR("Import Scene"), 104);
	progress.step(TTR("Importing Scene..."), 0);

	const Ref<EditorSceneFormatImporter> importer = _find_scene_importer(in_source_file);
	RETURN_VALUE_IF(importer.is_null(), ERR_FILE_UNRECOGNIZED);
	RETURN_VALUE_IF(in_options.is_empty(), ERR_BUG);

	const int import_flags = _get_import_flags(_scene_import_type, in_options);
	ImportContext context;
	context.source_file = in_source_file;
	context.save_path = in_save_path;
	context.options = &in_options;
	context.subresources = in_options["_subresources"];

	const Error paths_ok = _check_all_save_paths(in_source_id, context);
	if (paths_ok != OK) {
		return paths_ok;
	}

	// Every way out of the import deletes the scene it made.
	struct SceneOwner final {
		ImportContext &context;

		~SceneOwner() {
			if (context.scene) {
				heap_delete(context.scene);
			}
		}
	} owner{ context };

	Error err = OK;
	List<String> missing_deps; // for now, not much will be done with this
	context.scene = importer->import_scene(in_source_file, import_flags, in_options, &missing_deps, &err);
	if (!context.scene || err != OK) {
		return err;
	}

	_scale_scene(context);
	_run_pre_fix(context);
	_run_post_fix(context);
	_finish_root(context);
	_generate_mesh_resources(context);

	progress.step(TTR("Running Custom Script..."), 2);
	Ref<EditorScenePostImport> post_import_script;
	err = _load_post_import_script(context, post_import_script);
	if (err != OK) {
		return err;
	}
	if (!_run_post_steps(context, post_import_script)) {
		return ERR_SCRIPT_FAILED;
	}

	progress.step(TTR("Saving..."), 104);
	const bool compress = EditorSettings::get_singleton() && GET_EDITOR_SETTING("filesystem/on_save/compress_binary_resources");
	return _save_scene(context, compress ? ResourceSaver::FLAG_COMPRESS : 0);
}
