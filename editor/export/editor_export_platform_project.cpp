/**************************************************************************/
/*  editor_export_platform_project.cpp                                    */

// One export of a project: picks the files, lets plugins rewrite them and hands
// each one to the writer.

#include "editor_export_platform.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access_pack.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/native_extension/native_extension.h"
#include "core/os/shared_object.h"
#include "core/string/translation.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_platform_customize.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/export_file_selection.h"
#include "editor/export/export_rules.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"

namespace {

struct PluginNameOrder {
	bool operator()(const Ref<EditorExportPlugin> &in_left, const Ref<EditorExportPlugin> &in_right) const {
		return in_left->get_name() < in_right->get_name();
	}
};

// The project lists are cut down to the exported files. Anything else is read as it is.
Vector<uint8_t> forced_content(const String &in_file, const ExportFileSelection::FilteredCaches &in_caches) {
	if (in_file == NativeExtension::get_extension_list_config_file()) {
		return in_caches.extension_list;
	}
	if (in_file == ProjectSettings::get_singleton()->get_global_class_list_path()) {
		return in_caches.global_class_list;
	}
	return FileAccess::get_file_as_bytes(in_file);
}

} // namespace

class EditorExportPlatform::ProjectRun {
public:
	// Where the files go.
	struct Sink {
		SaveFileFunction save = nullptr;
		// Set for patches only.
		RemoveFileFunction remove = nullptr;
		SaveSharedObjectFunction share = nullptr;
		void *userdata = nullptr;
	};

	ProjectRun(EditorExportPlatform &in_platform, const Ref<EditorExportPreset> &in_preset, bool in_debug, const Sink &in_sink) :
			platform(in_platform), preset(in_preset), debug(in_debug), sink(in_sink) {}

	Error run();

private:
	EditorExportPlatform &platform;
	const Ref<EditorExportPreset> preset;
	const bool debug;
	const Sink sink;

	HashSet<String> paths;
	// Kept for patches, which remove whatever was not saved.
	HashSet<String> saved_paths;
	// Pairs of the path the game asks for and the path it gets.
	Vector<String> path_remaps;
	Vector<Ref<EditorExportPlugin>> plugins;
	HashSet<String> features;
	Vector<String> feature_list;
	Customizer customizer;
	bool convert_text_to_binary = false;
	// Reused from file to file, as the progress counters run across them.
	SaveFileInfo info;

	void _choose_files();
	void _add_resources();
	void _add_selected();
	void _add_autoloads();
	void _add_startup_screens();

	void _collect_plugins();
	uint32_t _begin_customization();
	void _open_cache(uint32_t in_hash);
	void _end_customization();
	[[nodiscard]] bool _rewrites() const { return convert_text_to_binary || customizer.has_plugins(); }

	Error _store(const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	Error _store_file(const String &in_path, const Vector<uint8_t> &in_data_arg);
	Error _share_objects(const Ref<EditorExportPlugin> &in_plugin);
	Error _flush_plugins();

	Error _export_files();
	Error _export_path(const String &in_path);
	Error _run_plugins(const String &in_path, const String &in_type_arg, bool &r_handled);
	Error _store_extra_files(const Ref<EditorExportPlugin> &in_plugin, const String &in_path, bool &r_handled);
	Error _export_plain(const String &in_path, const String &in_type_arg);
	Error _export_imported(const String &in_path, const Ref<ConfigFile> &in_config);
	Error _export_rewritten(const String &in_path, const String &in_export_path, const Ref<ConfigFile> &in_config);
	Error _export_import_targets(const String &in_path, const Ref<ConfigFile> &in_config);
	Error _store_import_file(const String &in_path, const Ref<ConfigFile> &in_config);
	HashSet<String> _remap_features(const Vector<String> &in_keys);

	Vector<String> _custom_features();
	Error _save_remaps();
	Error _save_forced_files();
	Error _save_internal_files();
	Error _save_project_settings(const Vector<String> &in_features);
	Error _remove_unsaved();
};

Error EditorExportPlatform::ProjectRun::run() {
	_choose_files();
	_collect_plugins();
	const uint32_t setup_hash = _begin_customization();
	// Plugins can add files while they set up.
	RETURN_IF_ERROR(_flush_plugins());
	_open_cache(setup_hash);
	RETURN_IF_ERROR(_export_files());
	_end_customization();
	// And again while they finish.
	RETURN_IF_ERROR(_flush_plugins());

	const Vector<String> custom_features = _custom_features();
	RETURN_IF_ERROR(_save_remaps());
	RETURN_IF_ERROR(_save_forced_files());
	RETURN_IF_ERROR(_save_internal_files());
	RETURN_IF_ERROR(_save_project_settings(custom_features));
	return _remove_unsaved();
}

void EditorExportPlatform::ProjectRun::_choose_files() {
	_add_resources();
	_add_startup_screens();
	// Native icons are not resources, so choosing resources does not find them.
	ExportFileSelection::apply_filter(paths, "*.icns", false);
	ExportFileSelection::apply_filter(paths, "*.ico", false);
	ExportFileSelection::apply_filter(paths, preset->get_include_filter(), false);
	ExportFileSelection::apply_filter(paths, preset->get_exclude_filter(), true);
	// Import files are written later, next to what they import.
	ExportFileSelection::apply_filter(paths, "*.import", true);
}

void EditorExportPlatform::ProjectRun::_add_resources() {
	EditorFileSystemDirectory *root = EditorFileSystem::get_singleton()->get_filesystem();
	switch (preset->get_export_filter()) {
		case EditorExportPreset::EXPORT_ALL_RESOURCES:
			ExportFileSelection::add_all(root, paths);
			break;
		case EditorExportPreset::EXCLUDE_SELECTED_RESOURCES:
			ExportFileSelection::add_all(root, paths);
			for (const String &file : preset->get_files_to_export()) {
				paths.erase(file);
			}
			break;
		case EditorExportPreset::EXPORT_CUSTOMIZED:
			ExportFileSelection::add_customized(preset, root, preset->get_file_export_mode("res://"), paths);
			break;
		default:
			_add_selected();
			_add_autoloads();
			break;
	}
}

void EditorExportPlatform::ProjectRun::_add_selected() {
	const bool scenes_only = preset->get_export_filter() == EditorExportPreset::EXPORT_SELECTED_SCENES;
	for (const String &file : preset->get_files_to_export()) {
		if (!scenes_only || ResourceLoader::get_resource_type(file) == "Prefab") {
			ExportFileSelection::add_with_dependencies(file, paths);
		}
	}
}

// Autoloads run whatever the preset selects, so they come with what they need.
void EditorExportPlatform::ProjectRun::_add_autoloads() {
	List<PropertyInfo> settings;
	ProjectSettings::get_singleton()->get_property_list(&settings);
	for (const PropertyInfo &setting : settings) {
		if (!setting.name.begins_with("globals/")) {
			continue;
		}
		// A leading star marks a node made global. The rest is a path or a UID.
		// Plugins and the dependency lookup need the file path.
		const String value = get_project_setting(preset, setting.name);
		const String path = ResourceUID::ensure_path(value.trim_prefix("*"));
		if (!path.is_empty()) {
			ExportFileSelection::add_with_dependencies(path, paths);
		}
	}
}

// The launch screens load these at start, so every export mode carries them.
void EditorExportPlatform::ProjectRun::_add_startup_screens() {
	const PackedStringArray screens = get_project_setting(preset, "application/boot_splash/startup_screens");
	for (const String &entry : screens) {
		const String path = ResourceUID::ensure_path(entry);
		if (FileAccess::exists(path)) {
			ExportFileSelection::add_with_dependencies(path, paths);
		} else {
			platform.add_message(EXPORT_MESSAGE_WARNING, TTR("Export"), vformat(TTR("Startup screen \"%s\" was not found, so the game will not show it."), entry));
		}
	}
}

void EditorExportPlatform::ProjectRun::_collect_plugins() {
	plugins = EditorExport::get_singleton()->get_export_plugins();
	// Sorted by name, so the result does not depend on the order they were added in.
	plugins.sort_custom<PluginNameOrder>();

	features = platform.get_features(preset, debug);
	for (const String &feature : features) {
		feature_list.push_back(feature);
	}
}

// Asks each plugin whether it rewrites files. The result names the folder that
// keeps the rewritten files, so a changed setup starts a new one.
uint32_t EditorExportPlatform::ProjectRun::_begin_customization() {
	uint32_t hash = HASH_MURMUR3_SEED;
	for (const Ref<EditorExportPlugin> &plugin : plugins) {
		if (plugin->_begin_customize_resources(Ref<EditorExportPlatform>(&platform), feature_list)) {
			customizer.resource_plugins.push_back(plugin);
			hash = hash_murmur3_one_64(plugin->get_name().hash64(), hash);
			hash = hash_murmur3_one_64(plugin->_get_customization_configuration_hash(), hash);
		}
		if (plugin->_begin_customize_scenes(Ref<EditorExportPlatform>(&platform), feature_list)) {
			customizer.scene_plugins.push_back(plugin);
			hash = hash_murmur3_one_64(plugin->get_name().hash64(), hash);
			// Only resource setups are part of the hash. Scene plugins are still asked for theirs.
			plugin->_get_customization_configuration_hash();
		}
	}
	return hash;
}

void EditorExportPlatform::ProjectRun::_open_cache(uint32_t in_hash) {
	const String data_path = ProjectSettings::get_singleton()->get_project_data_path();
	customizer.export_base_path = data_path.path_join("exported/") + itos(in_hash);
	convert_text_to_binary = get_project_setting(preset, "editor/export/convert_text_resources_to_binary");

	if (_rewrites() && !customizer.cache.load(customizer.export_base_path.path_join("file_cache"))) {
		Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		d->change_dir(data_path);
		d->make_dir_recursive("exported/" + itos(in_hash));
	}
	for (const Ref<EditorExportPlugin> &plugin : plugins) {
		plugin->set_export_base_path(customizer.export_base_path);
	}
}

void EditorExportPlatform::ProjectRun::_end_customization() {
	if (!_rewrites()) {
		return;
	}
	const String cache_path = customizer.export_base_path.path_join("file_cache");
	if (!customizer.cache.save(cache_path)) {
		PRINT_ERROR("Error opening export file cache: " + cache_path);
	}
	for (Ref<EditorExportPlugin> &plugin : customizer.resource_plugins) {
		plugin->_end_customize_resources();
	}
	for (Ref<EditorExportPlugin> &plugin : customizer.scene_plugins) {
		plugin->_end_customize_scenes();
	}
}

Error EditorExportPlatform::ProjectRun::_store(const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	if (sink.remove) {
		saved_paths.insert(in_info.path.simplify_path().trim_prefix("res://"));
	}
	return sink.save(preset, sink.userdata, in_info, in_data_arg);
}

// For files that are their own source.
Error EditorExportPlatform::ProjectRun::_store_file(const String &in_path, const Vector<uint8_t> &in_data_arg) {
	info.path = in_path;
	info.source_path = in_path;
	return _store(info, in_data_arg);
}

// Writers that cannot copy libraries are given none.
Error EditorExportPlatform::ProjectRun::_share_objects(const Ref<EditorExportPlugin> &in_plugin) {
	if (!sink.share) {
		return OK;
	}
	for (int i = 0; i < in_plugin->shared_objects.size(); i++) {
		RETURN_IF_ERROR(sink.share(preset, sink.userdata, in_plugin->shared_objects[i]));
	}
	return OK;
}

// Stores what plugins added outside the loop over the project files.
Error EditorExportPlatform::ProjectRun::_flush_plugins() {
	for (const Ref<EditorExportPlugin> &plugin : plugins) {
		RETURN_IF_ERROR(_share_objects(plugin));
		for (int i = 0; i < plugin->extra_files.size(); i++) {
			// These stand outside the progress count.
			SaveFileInfo extra;
			extra.path = plugin->extra_files[i].path;
			extra.source_path = extra.path;
			extra.file_count = paths.size();
			RETURN_IF_ERROR(_store(extra, plugin->extra_files[i].data));
		}
		plugin->_clear();
	}
	return OK;
}

Error EditorExportPlatform::ProjectRun::_export_files() {
	info.file_count = paths.size();
	// Each file adds one before use, so the count starts one short.
	info.file_index = info.file_count > 0 ? -1 : 0;
	for (const String &path : paths) {
		info.source_path = path;
		info.file_index++;
		RETURN_IF_ERROR(_export_path(path));
	}
	return OK;
}

Error EditorExportPlatform::ProjectRun::_export_path(const String &in_path) {
	const String type = ResourceLoader::get_resource_type(in_path);

	Ref<ConfigFile> config;
	if (FileAccess::exists(in_path + ".import")) {
		config.instantiate();
		if (config->load(in_path + ".import") != OK) {
			PRINT_ERROR("Could not parse: '" + in_path + "', not exported.");
			return OK;
		}
		if (String(config->get_value("remap", "importer")) == "skip") {
			return OK;
		}
	}

	bool handled = false;
	RETURN_IF_ERROR(_run_plugins(in_path, type, handled));
	if (handled) {
		return OK;
	}

	// An extra file from a plugin may have changed it.
	info.source_path = in_path;
	return config.is_valid() ? _export_imported(in_path, config) : _export_plain(in_path, type);
}

// Shows the file to each plugin, until one skips it or puts another in its place.
Error EditorExportPlatform::ProjectRun::_run_plugins(const String &in_path, const String &in_type_arg, bool &r_handled) {
	for (const Ref<EditorExportPlugin> &plugin : plugins) {
		if (ORBLIT_VIRTUAL_IS_OVERRIDDEN_PTR(plugin, _export_file)) {
			plugin->_export_file_script(in_path, in_type_arg, feature_list);
		} else {
			plugin->_export_file(in_path, in_type_arg, features);
		}
		RETURN_IF_ERROR(_share_objects(plugin));
		RETURN_IF_ERROR(_store_extra_files(plugin, in_path, r_handled));
		r_handled = r_handled || plugin->skipped;
		plugin->_clear();
		if (r_handled) {
			break;
		}
	}
	return OK;
}

Error EditorExportPlatform::ProjectRun::_store_extra_files(const Ref<EditorExportPlugin> &in_plugin, const String &in_path, bool &r_handled) {
	for (const EditorExportPlugin::ExtraFile &extra : in_plugin->extra_files) {
		info.path = extra.path;
		info.source_path = extra.remap ? in_path : info.path;
		RETURN_IF_ERROR(_store(info, extra.data));
		if (extra.remap) {
			r_handled = true;
			path_remaps.push_back(in_path);
			path_remaps.push_back(extra.path);
		}
	}
	return OK;
}

// A file without import settings is stored as it comes, unless it was rewritten.
Error EditorExportPlatform::ProjectRun::_export_plain(const String &in_path, const String &in_type_arg) {
	String export_path = in_path;
	if (!in_type_arg.is_empty()) {
		const bool force_binary = convert_text_to_binary && (in_path.has_extension("ores") || in_path.has_extension("oscn"));
		export_path = customizer._export_customize(in_path, force_binary);
		if (export_path != in_path) {
			path_remaps.push_back(in_path);
			path_remaps.push_back(export_path);
		}
	}
	info.path = export_path;
	return _store(info, FileAccess::get_file_as_bytes(export_path));
}

Error EditorExportPlatform::ProjectRun::_export_imported(const String &in_path, const Ref<ConfigFile> &in_config) {
	if (String(in_config->get_value("remap", "importer")) == "keep") {
		info.path = in_path;
		return _store(info, FileAccess::get_file_as_bytes(in_path));
	}
	const String export_path = customizer._export_customize(in_path, false);
	if (export_path != in_path) {
		return _export_rewritten(in_path, export_path, in_config);
	}
	return _export_import_targets(in_path, in_config);
}

// A rewritten file is not what the importer made, so the import file points at it.
Error EditorExportPlatform::ProjectRun::_export_rewritten(const String &in_path, const String &in_export_path, const Ref<ConfigFile> &in_config) {
	in_config->set_value("remap", "type", ResourceLoader::get_resource_type(in_export_path));
	for (const String &key : in_config->get_section_keys("remap")) {
		if (key.begins_with("path")) {
			in_config->erase_section_key("remap", key);
		}
	}
	in_config->set_value("remap", "path", in_export_path);
	RETURN_IF_ERROR(_store_import_file(in_path, in_config));

	info.path = in_export_path;
	return _store(info, FileAccess::get_file_as_bytes(in_export_path));
}

// An imported file is replaced by the files its import file names for these features.
Error EditorExportPlatform::ProjectRun::_export_import_targets(const String &in_path, const Ref<ConfigFile> &in_config) {
	const Vector<String> keys = in_config->get_section_keys("remap");
	const HashSet<String> wanted = _remap_features(keys);

	// Only the last result is checked, so an earlier failure goes unnoticed.
	Error err = OK;
	for (const String &key : keys) {
		if (key == "path" || (key.begins_with("path.") && wanted.has(key.get_slicec('.', 1)))) {
			info.path = in_config->get_value("remap", key);
			err = _store(info, FileAccess::get_file_as_bytes(info.path));
		} else if (key.begins_with("path.")) {
			in_config->erase_section_key("remap", key);
		}
	}
	if (err != OK) {
		return err;
	}
	return _store_import_file(in_path, in_config);
}

// The import file tells the game where the content went.
Error EditorExportPlatform::ProjectRun::_store_import_file(const String &in_path, const Ref<ConfigFile> &in_config) {
	// A running game reads neither of these.
	if (in_config->has_section("deps")) {
		in_config->erase_section("deps");
	}
	if (in_config->has_section("params")) {
		in_config->erase_section("params");
	}

	// The stored bytes end with the terminator.
	const CharString text = in_config->encode_to_text().utf8();
	Vector<uint8_t> content;
	content.resize(text.size());
	memcpy(content.ptrw(), text.ptr(), content.size());

	info.path = in_path + ".import";
	return _store(info, content);
}

HashSet<String> EditorExportPlatform::ProjectRun::_remap_features(const Vector<String> &in_keys) {
	HashSet<String> wanted;
	for (const String &key : in_keys) {
		const String feature = key.get_slicec('.', 1);
		if (features.has(feature)) {
			wanted.insert(feature);
		}
	}
	// The platform drops the ones a better format makes needless.
	if (wanted.size() > 1) {
		platform.resolve_platform_feature_priorities(preset, wanted);
	}
	return wanted;
}

// The feature tags the game starts with, from the preset and from plugins.
Vector<String> EditorExportPlatform::ProjectRun::_custom_features() {
	Vector<String> list = ExportRules::split_list(preset->get_custom_features());
	for (const Ref<EditorExportPlugin> &plugin : plugins) {
		list.append_array(plugin->_get_export_features(Ref<EditorExportPlatform>(&platform), debug));
	}
	return list;
}

Error EditorExportPlatform::ProjectRun::_save_remaps() {
	for (int i = 0; i < path_remaps.size(); i += 2) {
		info.path = path_remaps[i] + ".remap";
		info.source_path = path_remaps[i];
		RETURN_IF_ERROR(_store(info, ExportRules::remap_file(path_remaps[i + 1])));
	}
	return OK;
}

Error EditorExportPlatform::ProjectRun::_save_forced_files() {
	const ExportFileSelection::FilteredCaches caches = ExportFileSelection::filtered_caches(paths);
	for (const String &file : get_forced_export_files(preset)) {
		const Vector<uint8_t> content = forced_content(file, caches);
		if (content.is_empty()) {
			continue;
		}
		RETURN_IF_ERROR(_store_file(file, content));
	}
	// Written even when there are no ids.
	return _store_file(ResourceUID::get_cache_file(), caches.uids);
}

Error EditorExportPlatform::ProjectRun::_save_internal_files() {
	const Dictionary files = platform.get_internal_export_files(preset, debug);
	for (const KeyValue<Variant, Variant> &file : files) {
		RETURN_IF_ERROR(_store_file(file.key, file.value));
	}
	return OK;
}

// The game reads its settings in binary, with the platform's own values folded in.
Error EditorExportPlatform::ProjectRun::_save_project_settings(const Vector<String> &in_features) {
	const String temporary = EditorPaths::get_singleton()->get_temp_dir().path_join("tmpproject.binary");
	const ProjectSettings::CustomMap overrides = platform.get_custom_project_settings(preset);
	ProjectSettings::get_singleton()->save_custom(temporary, overrides, in_features);
	const Vector<uint8_t> content = FileAccess::get_file_as_bytes(temporary);
	DirAccess::remove_file_or_error(temporary);

	info.path = "res://project.binary";
	info.source_path = "res://project.orblit";
	return _store(info, content);
}

// A patch hides the files of earlier packs that the project no longer has.
Error EditorExportPlatform::ProjectRun::_remove_unsaved() {
	if (!sink.remove) {
		return OK;
	}
	for (const String &path : PackedData::get_singleton()->get_file_paths()) {
		if (!saved_paths.has(path)) {
			RETURN_IF_ERROR(sink.remove(preset, sink.userdata, path));
		}
	}
	return OK;
}

Error EditorExportPlatform::export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, SaveFileFunction in_save_func, RemoveFileFunction in_remove_func, void *in_udata, SaveSharedObjectFunction in_so_func) {
	const ProjectRun::Sink sink = { in_save_func, in_remove_func, in_so_func, in_udata };
	return ProjectRun(*this, in_preset, in_debug, sink).run();
}
