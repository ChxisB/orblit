/**************************************************************************/
/*  main_tools.cpp                                                        */

#include "startup/main_tools.h"

#ifdef TOOLS_ENABLED

#include "core/config/engine.h"
#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/native_extension/extension_api_dump.h"
#include "core/native_extension/native_extension_interface_dump.gen.h"
#include "core/native_extension/native_extension_interface_header_generator.h"
#include "core/string/print_string.h"
#include "editor/doc/doc_data_class_path.gen.h"
#include "editor/doc/editor_help.h"

namespace {

bool doc_root_is_usable(const String &in_root, bool in_is_implicit) {
	Ref<DirAccess> root = DirAccess::open(in_root);
	RETURN_VALUE_IF_MSG(root.is_null(), false, "Argument supplied to --doctool must be a valid directory path.");
	RETURN_VALUE_IF_MSG(in_is_implicit && !root->dir_exists("doc"), false, "--doctool must be run from the Orblit repository's root folder, or specify a path that points there.");
	return true;
}

// Every folder of class XML the tool has read, so each is erased and written once.
struct DocFolders {
	HashMap<String, String> folder_of_class;
	HashSet<String> read;
};

Error read_module_docs(const String &in_root, DocTools &out_stored, DocFolders &out_folders) {
	for (int i = 0; i < _doc_data_class_path_count; i++) {
		// A custom module sits at an absolute path.
		String folder = _doc_data_class_paths[i].path;
		if (folder.is_relative_path()) {
			folder = in_root.path_join(folder);
		}
		out_folders.folder_of_class[_doc_data_class_paths[i].name] = folder;
		if (out_folders.read.has(folder)) {
			continue;
		}
		out_folders.read.insert(folder);

		Error err = DirAccess::create_for_path(folder)->make_dir_recursive(folder);
		RETURN_VALUE_IF_MSG(err != OK, err, "Error: Can't create directory: " + folder + ": " + itos(err));

		print_line("Loading docs from: " + folder);
		err = out_stored.load_classes(folder);
		RETURN_VALUE_IF_MSG(err != OK, err, "Error loading docs from: " + folder + ": " + itos(err));
	}
	return OK;
}

Error read_index_docs(const String &in_index, DocTools &out_stored, DocFolders &out_folders) {
	Error err = DirAccess::create_for_path(in_index)->make_dir_recursive(in_index);
	RETURN_VALUE_IF_MSG(err != OK, err, "Error: Can't create index directory: " + in_index + ": " + itos(err));

	print_line("Loading classes from: " + in_index);
	err = out_stored.load_classes(in_index);
	RETURN_VALUE_IF_MSG(err != OK, err, "Error loading classes from: " + in_index + ": " + itos(err));
	out_folders.read.insert(in_index);
	return OK;
}

Error erase_old_docs(const DocFolders &in_folders) {
	for (const String &folder : in_folders.read) {
		print_line("Erasing old docs at: " + folder);
		const Error err = DocTools::erase_classes(folder);
		RETURN_VALUE_IF_MSG(err != OK, err, "Error erasing old docs at: " + folder + ": " + itos(err));
	}
	return OK;
}

} // namespace

int run_doc_tool(const String &in_path, bool in_path_is_implicit, BitField<DocTools::GenerateFlags> in_flags) {
	// The default values of editor-only classes need an engine that is in editor mode.
	Engine::get_singleton()->set_editor_hint(true);
	if (!doc_root_is_usable(in_path, in_path_is_implicit)) {
		return EXIT_FAILURE;
	}

	DocTools current;
	current.generate(in_flags);

	DocTools stored;
	DocFolders folders;
	print_line("Loading docs...");

	const bool extension_only = in_flags.has_flag(DocTools::GENERATE_FLAG_EXTENSION_CLASSES_ONLY);
	if (!extension_only && read_module_docs(in_path, stored, folders) != OK) {
		return EXIT_FAILURE;
	}

	// NativeExtension docs follow the module layout, so they live in doc_classes.
	const String index = in_path.path_join(extension_only ? "doc_classes" : "docs/classes");
	if (read_index_docs(index, stored, folders) != OK) {
		return EXIT_FAILURE;
	}

	print_line("Merging docs...");
	current.merge_from(stored);

	if (erase_old_docs(folders) != OK) {
		return EXIT_FAILURE;
	}

	print_line("Generating new docs...");
	const Error saved = current.save_classes(index, folders.folder_of_class, !extension_only);
	RETURN_VALUE_IF_MSG(saved != OK, EXIT_FAILURE, "Error saving new docs:" + itos(saved));

	print_line("Deleting docs cache...");
	const String cache = EditorHelp::get_cache_full_path();
	if (FileAccess::exists(cache)) {
		DirAccess::remove_file_or_error(cache);
	}
	return EXIT_SUCCESS;
}

bool run_extension_dump(const StartupOptions &in_options, int &out_exit_code) {
	if (in_options.dump_native_extension_interface) {
		NativeExtensionInterfaceDump::generate_native_extension_interface_file("native_extension_interface.json");
	}
	if (in_options.dump_native_extension_interface_header) {
		NativeExtensionInterfaceHeaderGenerator::generate_native_extension_interface_header("native_extension_interface.h");
	}
	if (in_options.dump_extension_api) {
		// The dump lists editor singletons too.
		Engine::get_singleton()->set_editor_hint(true);
		NativeExtensionAPIDump::generate_extension_json_file("extension_api.json", in_options.include_docs_in_extension_api_dump);
	}
	if (in_options.dump_native_extension_interface || in_options.dump_native_extension_interface_header || in_options.dump_extension_api) {
		out_exit_code = EXIT_SUCCESS;
		return true;
	}

	if (in_options.validate_extension_api) {
		Engine::get_singleton()->set_editor_hint(true);
		const bool valid = NativeExtensionAPIDump::validate_extension_json_file(in_options.validate_extension_api_file) == OK;
		out_exit_code = valid ? EXIT_SUCCESS : EXIT_FAILURE;
		return true;
	}
	return false;
}

#endif // TOOLS_ENABLED
