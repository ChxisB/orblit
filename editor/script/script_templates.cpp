/**************************************************************************/
/*  script_templates.cpp                                                  */

#include "script_templates.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"

// Templates store one of these per level, so each user's indent setting applies.
static constexpr const char *SCRIPT_TEMPLATE_INDENT_MARK = "_TS_";

static String mark_script_template_indent(const String &in_line, int in_spaces_per_level) {
	String marked;
	int pending_spaces = 0;
	int end = 0;
	while (end < in_line.length() && (in_line[end] == ' ' || in_line[end] == '\t')) {
		if (in_line[end] == '\t') {
			// Spaces short of a level stay as they are, ahead of the tab.
			marked += String(" ").repeat(pending_spaces) + SCRIPT_TEMPLATE_INDENT_MARK;
			pending_spaces = 0;
		} else if (++pending_spaces == in_spaces_per_level) {
			marked += SCRIPT_TEMPLATE_INDENT_MARK;
			pending_spaces = 0;
		}
		end++;
	}
	return marked + String(" ").repeat(pending_spaces) + in_line.substr(end);
}

// A bad value is reported and the width in use stays.
static int read_script_template_indent(const String &in_value, int in_current) {
	if (!in_value.is_valid_int()) {
		PRINT_WARNING(vformat("Template meta-space-indent need to be a valid integer value. Found %s.", in_value));
		return in_current;
	}
	const int width = int(in_value.to_int());
	if (width < 0) {
		PRINT_WARNING(vformat("Template meta-space-indent need to be a non-negative integer value. Found %s.", in_value));
		return in_current;
	}
	return width;
}

static void read_script_template_meta(const String &in_meta, ScriptLanguage::ScriptTemplate &r_template, int &r_spaces_per_level) {
	if (in_meta.begins_with("name:")) {
		r_template.name = in_meta.trim_prefix("name:").strip_edges();
	} else if (in_meta.begins_with("description:")) {
		r_template.description = in_meta.trim_prefix("description:").strip_edges();
	} else if (in_meta.begins_with("space-indent:")) {
		r_spaces_per_level = read_script_template_indent(in_meta.trim_prefix("space-indent:").strip_edges(), r_spaces_per_level);
	}
}

String ScriptTemplates::parent_class_of_script(const String &in_path) {
	// Every script ends at Object, so that is the answer when nothing loads.
	if (!ResourceLoader::exists(in_path, "Script")) {
		return "Object";
	}
	Ref<Script> script = ResourceLoader::load(in_path, "Script");
	RETURN_VALUE_IF(script.is_null(), "Object");

	const Ref<Script> base = script->get_base_script();
	if (base.is_null()) {
		// The base is a native class, which the language reports by name.
		String native_base;
		_ALLOW_DISCARD_ script->get_language()->get_global_class_name(script->get_path(), &native_base);
		return native_base;
	}

	const String base_name = script->get_language()->get_global_class_name(base->get_path());
	return base_name.is_empty() ? parent_class_of_script(base->get_path()) : base_name;
}

Vector<String> ScriptTemplates::class_hierarchy(const String &in_class_name) {
	Vector<String> hierarchy;
	String class_name = in_class_name;
	while (true) {
		if (ClassRegistry::class_exists(class_name)) {
			hierarchy.push_back(class_name);
			class_name = ClassRegistry::get_parent_class(class_name);
		} else if (ScriptSystem::is_global_class(class_name)) {
			hierarchy.push_back(class_name);
			Ref<Script> script = EditorNode::get_editor_data().script_class_load_script(class_name);
			BREAK_IF(script.is_null());
			class_name = parent_class_of_script(script->get_path());
		} else {
			break;
		}
	}

	if (hierarchy.is_empty()) {
		// An unknown but usable name may still have its own template folder.
		if (in_class_name.is_valid_ascii_identifier()) {
			hierarchy.push_back(in_class_name);
		}
		hierarchy.push_back("Object");
	}
	return hierarchy;
}

String ScriptTemplates::meta_prefix(const Vector<String> &in_comment_delimiters) {
	// A delimiter with a space in it is a start and end pair, not a line comment.
	for (const String &delimiter : in_comment_delimiters) {
		if (!delimiter.contains_char(' ')) {
			return delimiter + " meta-";
		}
	}
	return " meta-";
}

ScriptLanguage::ScriptTemplate ScriptTemplates::read_file(const String &in_path, const String &in_meta_prefix) {
	ScriptLanguage::ScriptTemplate result;
	// Applies to the lines before a space-indent line as well as to files without one.
	int spaces_per_level = 4;

	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ, &err);
	while (err == OK && !file->eof_reached()) {
		const String line = file->get_line();
		if (line.begins_with(in_meta_prefix)) {
			read_script_template_meta(line.substr(in_meta_prefix.length()), result, spaces_per_level);
		} else {
			result.content += mark_script_template_indent(line, spaces_per_level) + "\n";
		}
	}
	result.content = result.content.lstrip("\n");

	if (result.name.is_empty()) {
		result.name = in_path.get_file().get_basename().capitalize();
	}
	return result;
}

Vector<ScriptLanguage::ScriptTemplate> ScriptTemplates::in_folder(const ScriptLanguage *in_language, const String &in_folder_path, const String &in_class_name, ScriptLanguage::TemplateLocation in_origin) {
	Vector<ScriptLanguage::ScriptTemplate> templates;
	const Ref<DirAccess> folder = DirAccess::open(in_folder_path);
	if (folder.is_null()) {
		return templates;
	}

	const String extension = in_language->get_extension();
	const String prefix = meta_prefix(in_language->get_comment_delimiters());
	folder->list_dir_begin();
	for (String file = folder->get_next(); !file.is_empty(); file = folder->get_next()) {
		if (file.get_extension() != extension) {
			continue;
		}
		ScriptLanguage::ScriptTemplate found = read_file(in_folder_path.path_join(file), prefix);
		found.origin = in_origin;
		found.inherit = in_class_name;
		templates.push_back(found);
	}
	folder->list_dir_end();
	return templates;
}

void ScriptTemplateChoice::offer(const String &in_hash, int in_index, int in_level) {
	if (nearest == -1 || in_level < nearest_level) {
		nearest = in_index;
		nearest_level = in_level;
	}
	if (in_hash == project_hash) {
		from_project = in_index;
	} else if (from_editor == -1 && in_hash == editor_hash) {
		from_editor = in_index;
	}
}

int ScriptTemplateChoice::get_index() const {
	if (from_project != -1) {
		return from_project;
	}
	return from_editor != -1 ? from_editor : nearest;
}
