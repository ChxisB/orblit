/**************************************************************************/
/*  script_templates.h                                                    */

#pragma once

#include "core/object/script_language.h"

// Which scripts a new one may start from: the classes to search, the files a
// user keeps for them, and the one to offer first.
namespace ScriptTemplates {

// The nearest class name above the script at this path.
[[nodiscard]] String parent_class_of_script(const String &in_path);
// Every class a template may be written for, the given one first.
[[nodiscard]] Vector<String> class_hierarchy(const String &in_class_name);

// Starts a line that describes a template rather than being part of it.
[[nodiscard]] String meta_prefix(const Vector<String> &in_comment_delimiters);
// Takes the name, description and content from the file. The caller says where
// it came from.
[[nodiscard]] ScriptLanguage::ScriptTemplate read_file(const String &in_path, const String &in_meta_prefix);
// The templates a folder holds for one language and class.
[[nodiscard]] Vector<ScriptLanguage::ScriptTemplate> in_folder(const ScriptLanguage *in_language, const String &in_folder_path, const String &in_class_name, ScriptLanguage::TemplateLocation in_origin);

} // namespace ScriptTemplates

// Watches the offered templates go by and settles on the one to select: the last
// used in this project, else the last used anywhere, else the first one written
// for the nearest class.
class ScriptTemplateChoice {
	String project_hash;
	String editor_hash;
	int from_project = -1;
	int from_editor = -1;
	int nearest = -1;
	int nearest_level = -1;

public:
	// The hashes are empty when nothing was remembered.
	ScriptTemplateChoice(const String &in_project_hash, const String &in_editor_hash) :
			project_hash(in_project_hash), editor_hash(in_editor_hash) {}

	// Level counts classes up from the one being extended.
	void offer(const String &in_hash, int in_index, int in_level);
	// -1 when nothing was offered.
	[[nodiscard]] int get_index() const;
};
