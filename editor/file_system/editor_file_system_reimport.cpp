/**************************************************************************/
/*  editor_file_system_reimport.cpp                                       */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_import_writer.h"
#include "editor/file_system/editor_file_system_rules.h"
#include "editor/file_system/editor_file_system_support.h"
#include "editor/inspector/editor_resource_preview.h"
#include "scene/resources/texture.h"

using namespace EditorFileSystemImportWriter;

namespace {

Array to_array(const Vector<String> &values) {
	Array array;
	for (const String &value : values) {
		array.push_back(value);
	}
	return array;
}

// A resource that is open may have been loaded from the old import output. Pointing it at the
// new output and clearing its time makes it reload.
void refresh_loaded_import(const String &file) {
	const Ref<Resource> loaded = ResourceCache::get_ref(file);
	if (loaded.is_null() || loaded->get_import_path().is_empty()) {
		return;
	}
	loaded->set_import_path(ResourceFormatImporter::get_singleton()->get_internal_resource_path(file));
	loaded->set_import_last_modified_time(0);
}

RemapHeader remap_header_of(const Ref<ResourceImporter> &importer, ResourceUID::ID uid) {
	return { importer->get_importer_name(), importer->get_format_version(), importer->get_resource_type(), uid };
}

} // namespace

EditorFileSystem::ImportSettings EditorFileSystem::_read_import_settings(const String &file, const ReimportOptions &options) {
	ImportSettings settings;
	settings.params = options.custom_options;
	settings.importer_name = options.custom_importer;
	if (options.generator_parameters) {
		settings.generator_parameters = *options.generator_parameters;
	}

	Ref<ConfigFile> config;
	config.instantiate();
	if (!FileAccess::exists(file + ".import") || config->load(file + ".import") != OK) {
		return settings;
	}

	// Parameters given by the caller win over the stored ones.
	if (config->has_section("params")) {
		for (const String &key : config->get_section_keys("params")) {
			if (!settings.params.has(key)) {
				settings.params[key] = config->get_value("params", key);
			}
		}
	}
	if (!config->has_section("remap")) {
		return settings;
	}
	if (options.custom_importer.is_empty()) {
		settings.importer_name = config->get_value("remap", "importer");
	}
	if (config->has_section_key("remap", "uid")) {
		settings.uid = ResourceUID::get_singleton()->text_to_id(config->get_value("remap", "uid"));
	}
	if (config->has_section_key("remap", "group_file")) {
		settings.group_file = config->get_value("remap", "group_file");
	}
	if (!options.generator_parameters && config->has_section_key("remap", "generator_parameters")) {
		settings.generator_parameters = config->get_value("remap", "generator_parameters");
	}
	return settings;
}

void EditorFileSystem::_mark_import_kept(EditorFileSystemDirectory::FileInfo *info, const String &file) {
	info->modified_time = FileAccess::get_modified_time(file);
	info->import_modified_time = FileAccess::get_modified_time(file + ".import");
	info->import_md5 = FileAccess::get_md5(file + ".import");
	info->import_dest_paths = Vector<String>();
	info->deps.clear();
	info->type = "";
	info->import_valid = false;
	EditorResourcePreview::get_singleton()->check_for_invalidation(file);
}

Ref<ResourceImporter> EditorFileSystem::_resolve_importer(const String &file, const ImportSettings &settings, bool &r_use_defaults) {
	if (!settings.importer_name.is_empty()) {
		const Ref<ResourceImporter> named = ResourceFormatImporter::get_singleton()->get_importer_by_name(settings.importer_name);
		if (named.is_valid()) {
			return named;
		}
	}
	// No importer by that name, so the extension decides. The project defaults then apply.
	r_use_defaults = true;
	return ResourceFormatImporter::get_singleton()->get_importer_by_file(file);
}

List<ResourceImporter::ImportOption> EditorFileSystem::_prepare_import_params(const String &file, const Ref<ResourceImporter> &importer, ImportSettings &r_settings, bool use_defaults) {
	if (FileAccess::exists(file + ".import")) {
		// Only files that were imported before can carry options of an older format.
		importer->handle_compatibility_options(r_settings.params);
	}

	// An option missing from the stored parameters takes its default.
	List<ResourceImporter::ImportOption> options;
	importer->get_import_options(file, &options);
	for (const ResourceImporter::ImportOption &option : options) {
		if (!r_settings.params.has(option.option.name)) {
			r_settings.params[option.option.name] = option.default_value;
		}
	}

	const String defaults_key = "importer_defaults/" + importer->get_importer_name();
	if (use_defaults && ProjectSettings::get_singleton()->has_setting(defaults_key)) {
		const Dictionary defaults = GET_PROJECT_SETTING(defaults_key);
		for (const KeyValue<Variant, Variant> &entry : defaults) {
			r_settings.params[entry.key] = entry.value;
		}
	}
	return options;
}

void EditorFileSystem::_write_import_outputs(const Ref<FileAccess> &file, ImportRun &run) {
	if (run.outcome.err != OK) {
		file->store_line("valid=false");
		return;
	}
	const String extension = run.importer->get_save_extension();
	if (extension.is_empty()) {
		return;
	}
	if (run.outcome.variants.is_empty()) {
		const String path = run.outcome.base_path + "." + extension;
		file->store_line("path=\"" + path + "\"");
		run.dest_paths.push_back(path);
		return;
	}
	for (const String &variant : run.outcome.variants) {
		const String path = run.outcome.base_path.c_escape() + "." + variant + "." + extension;
		file->store_line("path." + variant + "=\"" + path + "\"");
		run.dest_paths.push_back(path);
	}
}

Error EditorFileSystem::_write_import_file(ImportRun &run) {
	const String import_path = run.file + ".import";
	const Ref<FileAccess> file = FileAccess::open(import_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(file.is_null(), ERR_FILE_CANT_OPEN, "Cannot open file from path '" + import_path + "'.");

	write_remap_header(file, remap_header_of(run.importer, run.settings.uid));
	if (!run.settings.group_file.is_empty()) {
		file->store_line("group_file=\"" + run.settings.group_file + "\"");
	}
	_write_import_outputs(file, run);
	if (run.outcome.metadata != Variant()) {
		file->store_line("metadata=" + format_value(run.outcome.metadata));
	}
	if (run.settings.generator_parameters != Variant()) {
		file->store_line("generator_parameters=" + format_value(run.settings.generator_parameters));
	}
	file->store_line("");

	file->store_line("[deps]\n");
	if (!run.outcome.generated_files.is_empty()) {
		Array generated;
		for (const String &path : run.outcome.generated_files) {
			generated.push_back(path);
			run.dest_paths.push_back(path);
		}
		file->store_line("files=" + format_value(generated));
		file->store_line("");
	}
	file->store_line("source_file=" + Variant(run.file).get_construct_string());
	if (run.dest_paths.size()) {
		file->store_line("dest_files=" + Variant(to_array(run.dest_paths)).get_construct_string());
	}
	file->store_line("");

	file->store_line("[params]");
	file->store_line("");
	// Options keep the importer's order so the file does not change between runs. The first match wins on reading.
	for (const ResourceImporter::ImportOption &option : run.options) {
		write_param(file, option.option.name, run.settings.params[option.option.name]);
	}
	return OK;
}

void EditorFileSystem::_record_import_in_filesystem(const ImportRun &run) {
	// Files the import created may have moved the entry, so it is looked up again.
	EditorFileSystemDirectory *directory = nullptr;
	int index = -1;
	_find_file(run.file, &directory, index);

	EditorFileSystemDirectory::FileInfo *info = directory->files[index];
	info->modified_time = FileAccess::get_modified_time(run.file);
	info->import_modified_time = FileAccess::get_modified_time(run.file + ".import");
	info->import_md5 = FileAccess::get_md5(run.file + ".import");
	info->import_dest_paths = run.dest_paths;
	info->deps = _get_dependencies(run.file);
	info->type = run.importer->get_resource_type();
	info->resource_script_class = ResourceLoader::get_resource_script_class(run.file);
	info->uid = run.settings.uid;
	info->import_valid = info->type == "TextFile" || ResourceLoader::is_import_valid(run.file);
}

Error EditorFileSystem::_reimport_file(const String &file) {
	return _reimport_file(file, ReimportOptions());
}

Error EditorFileSystem::_reimport_file(const String &file, const ReimportOptions &options) {
	print_verbose(vformat("EditorFileSystem: Importing file: %s", file));
	const uint64_t start_time = OS::get_singleton()->get_ticks_msec();

	EditorFileSystemDirectory *directory = nullptr;
	int index = -1;
	if (options.update_file_system) {
		const bool found = _find_file(file, &directory, index);
		RETURN_VALUE_IF_MSG(!found, ERR_FILE_NOT_FOUND, vformat("Can't find file '%s' during file reimport.", file));
	}

	ImportRun run;
	run.file = file;
	run.settings = _read_import_settings(file, options);
	if (EditorFileSystemSupport::is_passive_importer(run.settings.importer_name)) {
		if (options.update_file_system) {
			_mark_import_kept(directory->files[index], file);
		}
		return OK;
	}

	bool use_defaults = false;
	run.importer = _resolve_importer(file, run.settings, use_defaults);
	if (run.importer.is_null()) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CANT_OPEN, "BUG: File queued for import, but can't be imported, importer for type '" + run.settings.importer_name + "' not found.");
	}
	run.options = _prepare_import_params(file, run.importer, run.settings, use_defaults);
	if (run.settings.uid == ResourceUID::INVALID_ID) {
		run.settings.uid = ResourceUID::get_singleton()->create_id_for_path(file);
	}

	run.outcome.base_path = ResourceFormatImporter::get_singleton()->get_import_base_path(file);
	run.outcome.err = run.importer->import(run.settings.uid, file, run.outcome.base_path, run.settings.params, &run.outcome.variants, &run.outcome.generated_files, &run.outcome.metadata);

	const Error written = _write_import_file(run);
	if (written != OK) {
		return written;
	}
	const Error hashed = write_hash_file(file, run.outcome.base_path, run.dest_paths);
	if (hashed != OK) {
		return hashed;
	}
	if (options.update_file_system) {
		_record_import_in_filesystem(run);
	}

	_refresh_after_import(run);

	print_verbose(vformat("EditorFileSystem: \"%s\" import took %d ms.", file, OS::get_singleton()->get_ticks_msec() - start_time));
	RETURN_VALUE_IF_MSG(run.outcome.err != OK, ERR_FILE_UNRECOGNIZED, "Error importing '" + file + "'.");
	return OK;
}

void EditorFileSystem::_refresh_after_import(const ImportRun &run) {
	for (const String &path : run.outcome.generated_files) {
		const Ref<Resource> cached = ResourceCache::get_ref(path);
		if (cached.is_valid()) {
			cached->reload_from_file();
		}
	}
	EditorFileSystemSupport::bind_uid(run.settings.uid, run.file);
	refresh_loaded_import(run.file);
	EditorResourcePreview::get_singleton()->check_for_invalidation(run.file);
}

Error EditorFileSystem::_add_group_member(const String &file, const String &member_importer, const Ref<ConfigFile> &config, GroupInputs &r_inputs) {
	if (!r_inputs.importer_name.is_empty() && r_inputs.importer_name != member_importer) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("There are multiple importers for different types pointing to file %s, import aborted"), r_inputs.group_file));
		RETURN_VALUE_AFTER_ERROR(ERR_FILE_CORRUPT);
	}

	r_inputs.uids[file] = config->has_section_key("remap", "uid") ? ResourceUID::get_singleton()->text_to_id(config->get_value("remap", "uid")) : ResourceUID::INVALID_ID;
	r_inputs.options[file] = HashMap<StringName, Variant>();
	r_inputs.importer_name = member_importer;
	if (EditorFileSystemSupport::is_passive_importer(member_importer)) {
		return OK;
	}

	const Ref<ResourceImporter> importer = ResourceFormatImporter::get_singleton()->get_importer_by_name(member_importer);
	RETURN_VALUE_IF(importer.is_null(), ERR_FILE_CORRUPT);
	List<ResourceImporter::ImportOption> defaults;
	importer->get_import_options(file, &defaults);
	HashMap<StringName, Variant> &member_options = r_inputs.options[file];
	for (const ResourceImporter::ImportOption &option : defaults) {
		member_options[option.option.name] = option.default_value;
	}
	// Whatever the file stores overrides the defaults.
	if (config->has_section("params")) {
		for (const String &key : config->get_section_keys("params")) {
			member_options[key] = config->get_value("params", key);
		}
	}
	r_inputs.base_paths[file] = ResourceFormatImporter::get_singleton()->get_import_base_path(file);
	return OK;
}

Error EditorFileSystem::_write_group_import_file(const String &file, const GroupInputs &inputs, const GroupResult &result) {
	const Ref<FileAccess> out = FileAccess::open(file + ".import", FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(out.is_null(), ERR_FILE_CANT_OPEN, "Cannot open import file '" + file + ".import'.");

	const Ref<ResourceImporter> &importer = result.importer;
	write_remap_header(out, remap_header_of(importer, result.uid));
	if (result.err == OK) {
		out->store_line("path=\"" + result.dest_paths[0] + "\"");
	}
	out->store_line("group_file=" + Variant(inputs.group_file).get_construct_string());
	out->store_line(result.err == OK ? "valid=true" : "valid=false");
	out->store_line("[deps]\n");
	out->store_line("");
	out->store_line("source_file=" + Variant(file).get_construct_string());
	if (result.dest_paths.size()) {
		out->store_line("dest_files=" + Variant(to_array(result.dest_paths)).get_construct_string() + "\n");
	}
	out->store_line("[params]");
	out->store_line("");

	// The importer's order is kept so the file does not change between runs.
	List<ResourceImporter::ImportOption> options;
	importer->get_import_options(file, &options);
	const HashMap<StringName, Variant> &member_options = inputs.options[file];
	for (const ResourceImporter::ImportOption &option : options) {
		const StringName name = option.option.name;
		write_param(out, name, member_options.has(name) ? member_options[name] : option.default_value);
	}
	return OK;
}

Error EditorFileSystem::_record_group_member(const String &file, const GroupResult &result) {
	EditorFileSystemDirectory *directory = nullptr;
	int index = -1;
	const bool found = _find_file(file, &directory, index);
	RETURN_VALUE_IF_MSG(!found, ERR_UNCONFIGURED, vformat("Can't find file '%s' during group reimport.", file));

	// Times and hashes are brought up to date so the file is not reimported again.
	EditorFileSystemDirectory::FileInfo *info = directory->files[index];
	info->modified_time = FileAccess::get_modified_time(file);
	info->import_modified_time = FileAccess::get_modified_time(file + ".import");
	info->import_md5 = FileAccess::get_md5(file + ".import");
	info->import_dest_paths = result.dest_paths;
	info->deps = _get_dependencies(file);
	info->uid = result.uid;
	info->type = EditorFileSystemRules::type_or_fallback(result.importer->get_resource_type(), file.get_extension().to_lower(), textfile_extensions, other_file_extensions);
	info->import_valid = result.err == OK;

	EditorFileSystemSupport::bind_uid(result.uid, file);
	refresh_loaded_import(file);
	EditorResourcePreview::get_singleton()->check_for_invalidation(file);
	return OK;
}

Error EditorFileSystem::_store_group_results(const GroupInputs &inputs, GroupResult &r_result) {
	// The import went through, so the .import files get their real remaps and the hash files their hashes.
	for (const KeyValue<String, HashMap<StringName, Variant>> &member : inputs.options) {
		const String &file = member.key;
		const String base_path = ResourceFormatImporter::get_singleton()->get_import_base_path(file);
		r_result.uid = inputs.uids[file];
		if (r_result.uid == ResourceUID::INVALID_ID) {
			r_result.uid = ResourceUID::get_singleton()->create_id_for_path(file);
		}
		r_result.dest_paths.clear();
		if (r_result.err == OK) {
			r_result.dest_paths.push_back(base_path + "." + r_result.importer->get_save_extension());
		}

		const Error written = _write_group_import_file(file, inputs, r_result);
		if (written != OK) {
			return written;
		}
		const Error hashed = write_hash_file(file, base_path, r_result.dest_paths);
		if (hashed != OK) {
			return hashed;
		}
		const Error recorded = _record_group_member(file, r_result);
		if (recorded != OK) {
			return recorded;
		}
	}
	return OK;
}

Error EditorFileSystem::_reimport_group(const String &group_file, const Vector<String> &files) {
	GroupInputs inputs;
	inputs.group_file = group_file;
	for (const String &file : files) {
		Ref<ConfigFile> config;
		config.instantiate();
		CONTINUE_IF(config->load(file + ".import") != OK);
		CONTINUE_IF(!config->has_section_key("remap", "importer"));
		const String member_importer = config->get_value("remap", "importer");
		CONTINUE_IF(member_importer.is_empty());
		const Error added = _add_group_member(file, member_importer, config, inputs);
		if (added != OK) {
			return added;
		}
	}
	if (EditorFileSystemSupport::is_passive_importer(inputs.importer_name)) {
		return OK;
	}
	RETURN_VALUE_IF(inputs.importer_name.is_empty(), ERR_UNCONFIGURED);

	GroupResult result;
	result.importer = ResourceFormatImporter::get_singleton()->get_importer_by_name(inputs.importer_name);
	result.err = result.importer->import_group_file(group_file, inputs.options, inputs.base_paths);

	const Error stored = _store_group_results(inputs, result);
	if (stored != OK) {
		return stored;
	}
	return result.err;
}
