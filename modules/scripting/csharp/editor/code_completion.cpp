/**************************************************************************/
/*  code_completion.cpp                                                   */

#include "code_completion.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/control.h"

namespace dotnet_host {

// Almost everything here is taken from the code completion functions of the editor, adapted for C#.

_FORCE_INLINE_ String quoted(const String &in_str) {
	return "\"" + in_str + "\"";
}

void _add_nodes_suggestions(const Entity *in_base, const Entity *in_node_arg, PackedStringArray &out_suggestions) {
	if (in_node_arg != in_base && !in_node_arg->get_owner()) {
		return;
	}

	String path_relative_to_orig = String(in_base->get_path_to(in_node_arg));

	out_suggestions.push_back(quoted(path_relative_to_orig));

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_add_nodes_suggestions(in_base, in_node_arg->get_child(i), out_suggestions);
	}
}

Entity *_find_node_for_script(Entity *in_base, Entity *in_current, const Ref<Script> &in_script) {
	if (in_current->get_owner() != in_base && in_base != in_current) {
		return nullptr;
	}

	Ref<Script> c = in_current->get_script();

	if (c == in_script) {
		return in_current;
	}

	for (int i = 0; i < in_current->get_child_count(); i++) {
		Entity *found = _find_node_for_script(in_base, in_current->get_child(i), in_script);
		if (found) {
			return found;
		}
	}

	return nullptr;
}

void _get_directory_contents(EditorFileSystemDirectory *in_dir_arg, PackedStringArray &out_suggestions) {
	for (int i = 0; i < in_dir_arg->get_file_count(); i++) {
		out_suggestions.push_back(quoted(in_dir_arg->get_file_path(i)));
	}

	for (int i = 0; i < in_dir_arg->get_subdir_count(); i++) {
		_get_directory_contents(in_dir_arg->get_subdir(i), out_suggestions);
	}
}

Entity *_try_find_owner_node_in_tree(const Ref<Script> in_script) {
	Stage *tree = Stage::get_singleton();
	if (!tree) {
		return nullptr;
	}
	Entity *base = tree->get_edited_scene_root();
	if (base) {
		base = _find_node_for_script(base, base, in_script);
	}
	return base;
}

PackedStringArray get_code_completion(CompletionKind in_kind, const String &in_script_file) {
	PackedStringArray suggestions;

	switch (in_kind) {
		case CompletionKind::INPUT_ACTIONS: {
			List<PropertyInfo> project_props;
			ProjectSettings::get_singleton()->get_property_list(&project_props);

			for (const PropertyInfo &prop : project_props) {
				if (!prop.name.begins_with("input/")) {
					continue;
				}

				String name = prop.name.substr(prop.name.find_char('/') + 1);
				suggestions.push_back(quoted(name));
			}
		} break;
		case CompletionKind::ENTITY_PATHS: {
			{
				// Autoloads.
				HashMap<StringName, ProjectSettings::AutoloadInfo> autoloads(ProjectSettings::get_singleton()->get_autoload_list());

				for (const KeyValue<StringName, ProjectSettings::AutoloadInfo> &E : autoloads) {
					const ProjectSettings::AutoloadInfo &info = E.value;
					suggestions.push_back(quoted("/root/" + String(info.name)));
				}
			}

			{
				// Current edited scene tree
				Ref<Script> script = ResourceLoader::load(in_script_file.simplify_path());
				Entity *base = _try_find_owner_node_in_tree(script);
				if (base) {
					_add_nodes_suggestions(base, base, suggestions);
				}
			}
		} break;
		case CompletionKind::RESOURCE_PATHS: {
			if (bool(GET_EDITOR_SETTING("text_editor/completion/complete_file_paths"))) {
				_get_directory_contents(EditorFileSystem::get_singleton()->get_filesystem(), suggestions);
			}
		} break;
		case CompletionKind::SCENE_PATHS: {
			Ref<DirAccess> dir_access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
			List<String> directories;
			directories.push_back(dir_access->get_current_dir());

			while (!directories.is_empty()) {
				dir_access->change_dir(directories.back()->get());
				directories.pop_back();

				dir_access->list_dir_begin();
				String filename = dir_access->get_next();

				while (!filename.is_empty()) {
					if (filename == "." || filename == "..") {
						filename = dir_access->get_next();
						continue;
					}

					if (dir_access->dir_exists(filename)) {
						directories.push_back(dir_access->get_current_dir().path_join(filename));
					} else if (filename.ends_with(".oscn") || filename.ends_with(".oscnb")) {
						suggestions.push_back(quoted(dir_access->get_current_dir().path_join(filename)));
					}

					filename = dir_access->get_next();
				}
			}
		} break;
		case CompletionKind::SHADER_PARAMS: {
			print_verbose("Shader uniforms completion for C# is not implemented yet.");
		} break;
		case CompletionKind::SIGNALS: {
			Ref<Script> script = ResourceLoader::load(in_script_file.simplify_path());

			List<MethodInfo> signals;
			script->get_script_signal_list(&signals);

			StringName native = script->get_instance_base_type();
			if (native != StringName()) {
				ClassRegistry::get_signal_list(native, &signals, /* in_no_inheritance: */ false);
			}

			for (const MethodInfo &E : signals) {
				const String &signal = E.name;
				suggestions.push_back(quoted(signal));
			}
		} break;
		case CompletionKind::THEME_COLORS: {
			Ref<Script> script = ResourceLoader::load(in_script_file.simplify_path());
			Entity *base = _try_find_owner_node_in_tree(script);
			if (base && Object::cast_to<Control>(base)) {
				List<StringName> sn;
				ThemeDB::get_singleton()->get_default_theme()->get_color_list(base->get_class(), &sn);

				for (const StringName &E : sn) {
					suggestions.push_back(quoted(E));
				}
			}
		} break;
		case CompletionKind::THEME_CONSTANTS: {
			Ref<Script> script = ResourceLoader::load(in_script_file.simplify_path());
			Entity *base = _try_find_owner_node_in_tree(script);
			if (base && Object::cast_to<Control>(base)) {
				List<StringName> sn;
				ThemeDB::get_singleton()->get_default_theme()->get_constant_list(base->get_class(), &sn);

				for (const StringName &E : sn) {
					suggestions.push_back(quoted(E));
				}
			}
		} break;
		case CompletionKind::THEME_FONTS: {
			Ref<Script> script = ResourceLoader::load(in_script_file.simplify_path());
			Entity *base = _try_find_owner_node_in_tree(script);
			if (base && Object::cast_to<Control>(base)) {
				List<StringName> sn;
				ThemeDB::get_singleton()->get_default_theme()->get_font_list(base->get_class(), &sn);

				for (const StringName &E : sn) {
					suggestions.push_back(quoted(E));
				}
			}
		} break;
		case CompletionKind::THEME_FONT_SIZES: {
			Ref<Script> script = ResourceLoader::load(in_script_file.simplify_path());
			Entity *base = _try_find_owner_node_in_tree(script);
			if (base && Object::cast_to<Control>(base)) {
				List<StringName> sn;
				ThemeDB::get_singleton()->get_default_theme()->get_font_size_list(base->get_class(), &sn);

				for (const StringName &E : sn) {
					suggestions.push_back(quoted(E));
				}
			}
		} break;
		case CompletionKind::THEME_STYLES: {
			Ref<Script> script = ResourceLoader::load(in_script_file.simplify_path());
			Entity *base = _try_find_owner_node_in_tree(script);
			if (base && Object::cast_to<Control>(base)) {
				List<StringName> sn;
				ThemeDB::get_singleton()->get_default_theme()->get_stylebox_list(base->get_class(), &sn);

				for (const StringName &E : sn) {
					suggestions.push_back(quoted(E));
				}
			}
		} break;
		default:
			RETURN_VALUE_AFTER_ERROR_MSG(suggestions, "Invalid completion kind.");
	}

	return suggestions;
}
} // namespace dotnet_host
