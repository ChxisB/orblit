/**************************************************************************/
/*  resource_importer.cpp                                                 */

#include "resource_importer.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/image.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/variant/variant_parser.h"

bool ResourceFormatImporter::SortImporterByName::operator()(const Ref<ResourceImporter> &in_a_arg, const Ref<ResourceImporter> &in_b_arg) const {
	return in_a_arg->get_importer_name() < in_b_arg->get_importer_name();
}

Error ResourceFormatImporter::_get_path_and_type(const String &in_path, PathAndType &out_path_and_type, bool in_load, bool *out_valid) const {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path + ".import", FileAccess::READ, &err);

	if (f.is_null()) {
		if (out_valid) {
			*out_valid = false;
		}
		return err;
	}

	VariantParser::StreamFile stream;
	stream.f = f;

	String assign;
	Variant value;
	VariantParser::Tag next_tag;

	if (out_valid) {
		*out_valid = true;
	}

	int lines = 0;
	String error_text;
	bool path_found = false; // First match must have priority.

	String decomp_path;
	bool decomp_path_found = false;
	while (true) {
		assign = Variant();
		next_tag.fields.clear();
		next_tag.name = String();

		err = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, nullptr, true);
		if (err == ERR_FILE_EOF) {
			if (in_load && !path_found && decomp_path_found) {
				print_verbose(vformat("No natively supported texture format found for %s, using decompressable format %s.", in_path, decomp_path));
				out_path_and_type.path = decomp_path;
			}

			return OK;
		} else if (err != OK) {
			PRINT_ERROR(vformat("ResourceFormatImporter::load - %s.import:%d error: %s.", in_path, lines, error_text));
			return err;
		}

		if (!assign.is_empty()) {
			if (!path_found && assign.begins_with("path.") && out_path_and_type.path.is_empty()) {
				String feature = assign.get_slicec('.', 1);
				if (OS::get_singleton()->has_feature(feature)) {
					out_path_and_type.path = value;
					path_found = true; // First match must have priority.
				} else if (in_load && Image::can_decompress(feature) && !decomp_path_found) { // When loading, check for decompressable formats and use first one found if nothing else is supported.
					decomp_path = value;
					decomp_path_found = true; // First match must have priority.
				}

			} else if (!path_found && assign == "path") {
				out_path_and_type.path = value;
				path_found = true; // First match must have priority.
			} else if (assign == "type") {
				out_path_and_type.type = value;
			} else if (assign == "importer") {
				out_path_and_type.importer = value;
			} else if (assign == "uid") {
				out_path_and_type.uid = ResourceUID::get_singleton()->text_to_id(value);
			} else if (assign == "group_file") {
				out_path_and_type.group_file = value;
			} else if (assign == "metadata") {
				out_path_and_type.metadata = value;
			} else if (assign == "valid") {
				if (out_valid) {
					*out_valid = value;
				}
			}

		} else if (next_tag.name != "remap") {
			break;
		}
	}

	if (in_load && !path_found && decomp_path_found) {
		print_verbose(vformat("No natively supported texture format found for %s, using decompressable format %s.", in_path, decomp_path));
		out_path_and_type.path = decomp_path;
		return OK;
	}

#ifdef TOOLS_ENABLED
	if (out_path_and_type.metadata && !out_path_and_type.path.is_empty()) {
		Dictionary meta = out_path_and_type.metadata;
		if (meta.has("has_editor_variant")) {
			out_path_and_type.path = out_path_and_type.path.get_basename() + ".editor." + out_path_and_type.path.get_extension();
		}
	}
#endif

	if (out_path_and_type.type.is_empty()) {
		return ERR_FILE_CORRUPT;
	}
	if (out_path_and_type.path.is_empty()) {
		// Some importers may not write files to the .orblit folder, so the path can be empty.
		if (out_path_and_type.importer.is_empty()) {
			return ERR_FILE_CORRUPT;
		}

		// It's only invalid if the extension for the importer is not empty.
		Ref<ResourceImporter> importer = get_importer_by_name(out_path_and_type.importer);
		if (importer.is_null() || !importer->get_save_extension().is_empty()) {
			return ERR_FILE_CORRUPT;
		}
	}
	return OK;
}

Ref<Resource> ResourceFormatImporter::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
#ifdef TOOLS_ENABLED
	// When loading a resource on startup, we use the load_on_startup callback,
	// which executes the loading in the EditorFileSystem. It can reimport
	// the resource and retry the load, allowing the resource to be loaded
	// even if it is not yet imported.
	if (ResourceImporter::load_on_startup != nullptr) {
		return ResourceImporter::load_on_startup(this, in_path, out_error_arg, in_use_sub_threads, out_progress, in_cache_mode);
	}
#endif

	return load_internal(in_path, out_error_arg, in_use_sub_threads, out_progress, in_cache_mode, false);
}

Ref<Resource> ResourceFormatImporter::load_internal(const String &in_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode, bool in_silence_errors) {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, true);

	if (err != OK) {
		if (out_error_arg) {
			*out_error_arg = err;
		}

		return Ref<Resource>();
	}

	if (in_silence_errors) {
		// Note: Some importers do not create files in the .orblit folder, so we need to check if the path is empty.
		if (!pat.path.is_empty() && !FileAccess::exists(pat.path)) {
			return Ref<Resource>();
		}
	}

	Ref<Resource> res = ResourceLoader::_load(pat.path, in_path, pat.type, in_cache_mode, out_error_arg, in_use_sub_threads, out_progress);

#ifdef TOOLS_ENABLED
	if (res.is_valid()) {
		res->set_import_last_modified_time(res->get_last_modified_time()); //pass this, if used
		res->set_import_path(pat.path);
	}
#endif

	return res;
}

void ResourceFormatImporter::get_recognized_extensions(List<String> *in_extensions) const {
	HashSet<String> found;

	for (int i = 0; i < importers.size(); i++) {
		List<String> local_exts;
		importers[i]->get_recognized_extensions(&local_exts);
		for (const String &F : local_exts) {
			if (!found.has(F)) {
				in_extensions->push_back(F);
				found.insert(F);
			}
		}
	}
}

void ResourceFormatImporter::get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const {
	if (in_type_arg.is_empty()) {
		get_recognized_extensions(in_extensions);
		return;
	}

	HashSet<String> found;

	for (int i = 0; i < importers.size(); i++) {
		String res_type = importers[i]->get_resource_type();
		if (res_type.is_empty()) {
			continue;
		}

		if (!ClassRegistry::is_parent_class(res_type, in_type_arg)) {
			continue;
		}

		List<String> local_exts;
		importers[i]->get_recognized_extensions(&local_exts);
		for (const String &F : local_exts) {
			if (!found.has(F)) {
				in_extensions->push_back(F);
				found.insert(F);
			}
		}
	}
}

bool ResourceFormatImporter::exists(const String &in_path) const {
	return FileAccess::exists(in_path + ".import");
}

bool ResourceFormatImporter::recognize_path(const String &in_path, const String &in_for_type) const {
	return FileAccess::exists(in_path + ".import");
}

Error ResourceFormatImporter::get_import_order_threads_and_importer(const String &in_path, int &out_order, bool &out_can_threads, String &out_importer) const {
	out_order = 0;
	out_importer = "";

	out_can_threads = false;
	Ref<ResourceImporter> importer;

	if (FileAccess::exists(in_path + ".import")) {
		PathAndType pat;
		Error err = _get_path_and_type(in_path, pat, false);

		if (err == OK) {
			importer = get_importer_by_name(pat.importer);
		}
	} else {
		importer = get_importer_by_file(in_path);
	}

	if (importer.is_valid()) {
		out_order = importer->get_import_order();
		out_importer = importer->get_importer_name();
		out_can_threads = importer->can_import_threaded();
		return OK;
	} else {
		return ERR_INVALID_PARAMETER;
	}
}

int ResourceFormatImporter::get_import_order(const String &in_path) const {
	Ref<ResourceImporter> importer;

	if (FileAccess::exists(in_path + ".import")) {
		PathAndType pat;
		Error err = _get_path_and_type(in_path, pat, false);

		if (err == OK) {
			importer = get_importer_by_name(pat.importer);
		}
	} else {
		importer = get_importer_by_file(in_path);
	}

	if (importer.is_valid()) {
		return importer->get_import_order();
	}

	return 0;
}

bool ResourceFormatImporter::handles_type(const String &in_type_arg) const {
	for (int i = 0; i < importers.size(); i++) {
		String res_type = importers[i]->get_resource_type();
		if (res_type.is_empty()) {
			continue;
		}
		if (ClassRegistry::is_parent_class(res_type, in_type_arg)) {
			return true;
		}
	}

	return true;
}

String ResourceFormatImporter::get_internal_resource_path(const String &in_path) const {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err != OK) {
		return String();
	}

	return pat.path;
}

void ResourceFormatImporter::get_internal_resource_path_list(const String &in_path, List<String> *out_paths) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path + ".import", FileAccess::READ, &err);

	if (f.is_null()) {
		return;
	}

	VariantParser::StreamFile stream;
	stream.f = f;

	String assign;
	Variant value;
	VariantParser::Tag next_tag;

	int lines = 0;
	String error_text;
	while (true) {
		assign = Variant();
		next_tag.fields.clear();
		next_tag.name = String();

		err = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, nullptr, true);
		if (err == ERR_FILE_EOF) {
			return;
		} else if (err != OK) {
			PRINT_ERROR(vformat("ResourceFormatImporter::get_internal_resource_path_list - %s.import:%d error: %s.", in_path, lines, error_text));
			return;
		}

		if (!assign.is_empty()) {
			if (assign.begins_with("path.")) {
				out_paths->push_back(value);
			} else if (assign == "path") {
				out_paths->push_back(value);
			}
		} else if (next_tag.name != "remap") {
			break;
		}
	}
}

String ResourceFormatImporter::get_import_group_file(const String &in_path) const {
	bool valid = true;
	PathAndType pat;
	_get_path_and_type(in_path, pat, false, &valid);
	return valid ? pat.group_file : String();
}

bool ResourceFormatImporter::is_import_valid(const String &in_path) const {
	bool valid = true;
	PathAndType pat;
	_get_path_and_type(in_path, pat, false, &valid);
	return valid;
}

String ResourceFormatImporter::get_resource_type(const String &in_path) const {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err != OK) {
		return "";
	}

	return pat.type;
}

String ResourceFormatImporter::get_resource_script_class(const String &in_path) const {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err != OK) {
		return String();
	}

	return ResourceLoader::get_resource_script_class(pat.path);
}

ResourceUID::ID ResourceFormatImporter::get_resource_uid(const String &in_path) const {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err != OK) {
		return ResourceUID::INVALID_ID;
	}

	return pat.uid;
}

bool ResourceFormatImporter::has_custom_uid_support() const {
	return true;
}

Error ResourceFormatImporter::get_resource_import_info(const String &in_path, StringName &out_type_arg, ResourceUID::ID &out_uid, String &out_import_group_file) const {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err == OK) {
		out_type_arg = pat.type;
		out_uid = pat.uid;
		out_import_group_file = pat.group_file;
	} else {
		out_type_arg = "";
		out_uid = ResourceUID::INVALID_ID;
		out_import_group_file = "";
	}

	return err;
}

Variant ResourceFormatImporter::get_resource_metadata(const String &in_path) const {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err != OK) {
		return Variant();
	}

	return pat.metadata;
}

void ResourceFormatImporter::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err != OK) {
		return;
	}

	ResourceLoader::get_classes_used(pat.path, out_classes);
}

void ResourceFormatImporter::get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types) {
	PathAndType pat;
	Error err = _get_path_and_type(in_path, pat, false);

	if (err != OK) {
		return;
	}

	ResourceLoader::get_dependencies(pat.path, in_dependencies, in_add_types);
}

void ResourceFormatImporter::get_build_dependencies(const String &in_path, HashSet<String> *out_dependencies) {
	if (!exists(in_path)) {
		return;
	}

	List<Ref<ResourceImporter>> valid_importers;
	get_importers_for_file(in_path, &valid_importers);
	for (Ref<ResourceImporter> importer : valid_importers) {
		importer->get_build_dependencies(in_path, out_dependencies);
	}
}

Ref<ResourceImporter> ResourceFormatImporter::get_importer_by_name(const String &in_name_arg) const {
	for (int i = 0; i < importers.size(); i++) {
		if (importers[i]->get_importer_name() == in_name_arg) {
			return importers[i];
		}
	}

	return Ref<ResourceImporter>();
}

void ResourceFormatImporter::add_importer(const Ref<ResourceImporter> &in_importer, bool in_first_priority) {
	RETURN_IF(in_importer.is_null());
	if (in_first_priority) {
		importers.insert(0, in_importer);
	} else {
		importers.push_back(in_importer);
	}
}

void ResourceFormatImporter::get_importers_for_file(const String &in_file, List<Ref<ResourceImporter>> *out_importers) {
	for (int i = 0; i < importers.size(); i++) {
		List<String> local_exts;
		importers[i]->get_recognized_extensions(&local_exts);
		for (const String &F : local_exts) {
			if (in_file.right(F.length()).nocasecmp_to(F) == 0) {
				out_importers->push_back(importers[i]);
				break;
			}
		}
	}
}

void ResourceFormatImporter::get_importers(List<Ref<ResourceImporter>> *out_importers) {
	for (int i = 0; i < importers.size(); i++) {
		out_importers->push_back(importers[i]);
	}
}

Ref<ResourceImporter> ResourceFormatImporter::get_importer_by_file(const String &in_file) const {
	Ref<ResourceImporter> importer;
	float priority = 0;

	for (int i = 0; i < importers.size(); i++) {
		List<String> local_exts;
		importers[i]->get_recognized_extensions(&local_exts);
		for (const String &F : local_exts) {
			if (in_file.right(F.length()).nocasecmp_to(F) == 0 && importers[i]->get_priority() > priority) {
				importer = importers[i];
				priority = importers[i]->get_priority();
				break;
			}
		}
	}

	return importer;
}

String ResourceFormatImporter::get_import_base_path(const String &in_for_file) const {
	return ProjectSettings::get_singleton()->get_imported_files_path().path_join(in_for_file.get_file() + "-" + in_for_file.md5_text());
}

bool ResourceFormatImporter::are_import_settings_valid(const String &in_path) const {
	bool valid = true;
	PathAndType pat;
	_get_path_and_type(in_path, pat, false, &valid);

	if (!valid) {
		return false;
	}

	for (int i = 0; i < importers.size(); i++) {
		if (importers[i]->get_importer_name() == pat.importer) {
			if (!importers[i]->are_import_settings_valid(in_path, pat.metadata)) { //importer thinks this is not valid
				return false;
			}
		}
	}

	return true;
}

String ResourceFormatImporter::get_import_settings_hash() const {
	Vector<Ref<ResourceImporter>> sorted_importers = importers;

	sorted_importers.sort_custom<SortImporterByName>();

	String hash;
	for (int i = 0; i < sorted_importers.size(); i++) {
		hash += ":" + sorted_importers[i]->get_importer_name() + ":" + sorted_importers[i]->get_import_settings_string();
	}
	return hash.md5_text();
}

ResourceFormatImporter::ResourceFormatImporter() {
	singleton = this;
}

//////////////

void ResourceImporter::get_build_dependencies(const String &in_path, HashSet<String> *out_dependencies) {
	Vector<String> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_build_dependencies, in_path, ret)) {
		for (int i = 0; i < ret.size(); i++) {
			out_dependencies->insert(ret[i]);
		}
		return;
	}
}

void ResourceImporter::register_members() {
	BIND_ENUM_VALUE(IMPORT_ORDER_DEFAULT);
	BIND_ENUM_VALUE(IMPORT_ORDER_SCENE);

	ORBLIT_VIRTUAL_BIND(_get_build_dependencies, "path");
}

/////

Error ResourceFormatImporterSaver::set_uid(const String &in_path, ResourceUID::ID in_uid) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	RETURN_IF_ERROR(cf->load(in_path + ".import"));
	cf->set_value("remap", "uid", ResourceUID::get_singleton()->id_to_text(in_uid));
	cf->save(in_path + ".import");

	return OK;
}
