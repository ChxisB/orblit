/**************************************************************************/
/*  resource_importer_shader_file.cpp                                     */

#include "resource_importer_shader_file.h"

#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/shader/shader_file_editor_plugin.h"
#include "systems/rendering/rendering_device_binds.h"

String ResourceImporterShaderFile::get_importer_name() const {
	return "glsl";
}

String ResourceImporterShaderFile::get_visible_name() const {
	return "GLSL Shader File";
}

void ResourceImporterShaderFile::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("glsl");
}

String ResourceImporterShaderFile::get_save_extension() const {
	return "oresb";
}

String ResourceImporterShaderFile::get_resource_type() const {
	return "RDShaderFile";
}

int ResourceImporterShaderFile::get_preset_count() const {
	return 0;
}

String ResourceImporterShaderFile::get_preset_name(int in_idx_arg) const {
	return String();
}

void ResourceImporterShaderFile::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
}

bool ResourceImporterShaderFile::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	return true;
}

#ifdef RD_ENABLED
static String _include_function(const String &in_path, void *userpointer) {
	Error err;

	String *base_path = (String *)userpointer;

	String include = in_path;
	if (include.is_relative_path()) {
		include = base_path->path_join(include);
	}

	Ref<FileAccess> file_inc = FileAccess::open(include, FileAccess::READ, &err);
	if (err != OK) {
		return String();
	}
	return file_inc->get_as_utf8_string();
}
#endif // RD_ENABLED

Error ResourceImporterShaderFile::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
#ifdef RD_ENABLED
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_source_file, FileAccess::READ, &err);
	RETURN_VALUE_IF(err != OK, ERR_CANT_OPEN);
	RETURN_VALUE_IF(file.is_null(), ERR_CANT_OPEN);

	String file_txt = file->get_as_utf8_string();
	Ref<RDShaderFile> shader_file;
	shader_file.instantiate();
	String base_path = in_source_file.get_base_dir();
	err = shader_file->parse_versions_from_text(file_txt, "", _include_function, &base_path);

	if (err != OK) {
		if (!ShaderFileEditor::singleton->is_visible_in_stage()) {
			static_callable(&EditorNode::add_io_error).call_deferred(vformat(TTR("Error importing GLSL shader file: '%s'. Open the file in the filesystem dock in order to see the reason."), in_source_file));
		}
	}

	ResourceSaver::save(shader_file, in_save_path + ".oresb");

	return OK;
#else
	RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_OPEN, "RenderingDevice not available.");
#endif // RD_ENABLED
}
