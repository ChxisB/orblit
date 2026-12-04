/**************************************************************************/
/*  shader_include_db.cpp                                                 */

#include "shader_include_db.h"

#include "core/object/class_registry.h"

HashMap<String, String> ShaderIncludeDB::built_in_includes;

void ShaderIncludeDB::register_members() {
	ClassRegistry::bind_static_method("ShaderIncludeDB", D_METHOD("list_built_in_include_files"), &ShaderIncludeDB::list_built_in_include_files);
	ClassRegistry::bind_static_method("ShaderIncludeDB", D_METHOD("has_built_in_include_file", "filename"), &ShaderIncludeDB::has_built_in_include_file);
	ClassRegistry::bind_static_method("ShaderIncludeDB", D_METHOD("get_built_in_include_file", "filename"), &ShaderIncludeDB::get_built_in_include_file);
}

void ShaderIncludeDB::register_built_in_include_file(const String &in_filename, const String &in_shader_code) {
	built_in_includes[in_filename] = in_shader_code;
}

PackedStringArray ShaderIncludeDB::list_built_in_include_files() {
	PackedStringArray ret;

	for (const KeyValue<String, String> &e : built_in_includes) {
		ret.push_back(e.key);
	}

	return ret;
}

bool ShaderIncludeDB::has_built_in_include_file(const String &in_filename) {
	return built_in_includes.has(in_filename);
}

String ShaderIncludeDB::get_built_in_include_file(const String &in_filename) {
	const String *ptr = built_in_includes.getptr(in_filename);

	return ptr ? *ptr : String();
}

String ShaderIncludeDB::parse_include_files(const String &in_code_arg) {
	// Prevent needless processing if we don't have any includes.
	if (in_code_arg.find("#include ") == -1) {
		return in_code_arg;
	}

	const String include = "#include ";
	String parsed_code;

	Vector<String> lines = in_code_arg.split("\n");
	int line_count = lines.size();
	for (int i = 0; i < line_count; i++) {
		const String &l = lines[i];

		if (l.begins_with(include)) {
			String include_file = l.replace(include, "").strip_edges();
			if (include_file[0] == '"') {
				int end_pos = include_file.find_char('"', 1);
				if (end_pos >= 0) {
					include_file = include_file.substr(1, end_pos - 1);

					String include_code = ShaderIncludeDB::get_built_in_include_file(include_file);
					if (!include_code.is_empty()) {
						// Add these lines into our parse list so we parse them as well.
						Vector<String> include_lines = include_code.split("\n");

						for (int j = include_lines.size() - 1; j >= 0; j--) {
							lines.insert(i + 1, include_lines[j]);
						}

						line_count = lines.size();
					} else {
						// Just add it back in, this will cause a compile error to alert the user.
						parsed_code += l + "\n";
					}
				} else {
					// Include as is.
					parsed_code += l + "\n";
				}
			} else {
				// Include as is.
				parsed_code += l + "\n";
			}
		} else {
			// Include as is.
			parsed_code += l + "\n";
		}
	}

	return parsed_code;
}
