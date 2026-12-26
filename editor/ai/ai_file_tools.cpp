/**************************************************************************/
/*  ai_file_tools.cpp                                                     */

#include "ai_file_tools.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_path.h"
#include "editor/ai/ai_property_json.h"

namespace {

constexpr int LIST_LIMIT = 500;
constexpr int READ_LIMIT = 256 * 1024;
constexpr int BINARY_PROBE = 8000;
const char *PATH_HELP = "A file's path under res://.";
const char *ROOT_FOLDER = "res://";

// A zero byte near the start marks a file that is not text.
bool _is_binary(const String &in_absolute) {
	const Ref<FileAccess> file = FileAccess::open(in_absolute, FileAccess::READ);
	return file.is_valid() && file->get_buffer(BINARY_PROBE).has(0);
}

// Files that have their own tools, or that a write by hand would break.
String _get_write_refusal(const String &in_path) {
	const String name = in_path.get_file().to_lower();
	const String extension = name.get_extension();
	if (name == "project.orblit") {
		return "project.orblit is changed with project_settings, input_map and autoload.";
	}
	if (extension == "oscn" || extension == "oscnb" || extension == "scn") {
		return "A scene is changed with the scene and entity tools.";
	}
	if (extension == "ograph") {
		return "A graph script is changed with the graph tools.";
	}
	return String();
}

bool _can_make_resource(const String &in_class) {
	return ClassRegistry::class_exists(in_class) && ClassRegistry::is_parent_class(in_class, "Resource") && ClassRegistry::can_instantiate(in_class);
}

// The resource in the file, or a new one of the class when there is no file. Null with a failure otherwise.
Ref<Resource> _open_or_make(const String &in_path, const String &in_class, AiResult &out_failure) {
	if (!ResourceLoader::exists(in_path)) {
		if (!_can_make_resource(in_class)) {
			out_failure = AiResult::fail("bad_argument", "Give a resource class that can be made, such as StandardMaterial3D.");
			return Ref<Resource>();
		}
		return Ref<Resource>(Object::cast_to<Resource>(ClassRegistry::instantiate(in_class)));
	}
	const Ref<Resource> found = ResourceLoader::load(in_path);
	if (found.is_null()) {
		out_failure = AiResult::fail("io", vformat("%s could not be loaded.", in_path));
		return found;
	}
	if (!in_class.is_empty() && found->get_class() != in_class) {
		out_failure = AiResult::fail("refused", vformat("%s is a %s. Delete it first to make a %s there.", in_path, found->get_class(), in_class));
		return Ref<Resource>();
	}
	return found;
}

} // namespace

String AiFileTools::_get_absolute(const String &in_path) const {
	return hooks.get_project_folder().path_join(in_path.trim_prefix(ROOT_FOLDER));
}

AiResult AiFileTools::_list(const AiArgs &in_args) const {
	String folder = in_args.get_text("folder", ROOT_FOLDER);
	if (folder != ROOT_FOLDER) {
		folder = folder.trim_suffix("/");
		const String problem = AiPath::get_problem(folder);
		if (!problem.is_empty()) {
			return AiResult::fail("bad_argument", problem);
		}
	}
	const String absolute = _get_absolute(folder);
	if (!DirAccess::dir_exists_absolute(absolute)) {
		return AiResult::fail("not_found", vformat("There is no folder %s.", folder));
	}
	Array entries;
	for (const String &name : DirAccess::get_directories_at(absolute)) {
		entries.push_back(name + "/");
	}
	for (const String &name : DirAccess::get_files_at(absolute)) {
		entries.push_back(name);
	}
	Dictionary answer;
	answer["folder"] = folder;
	answer["total"] = entries.size();
	answer["entries"] = entries.slice(0, LIST_LIMIT);
	return AiResult::ok(answer);
}

AiResult AiFileTools::_read(const AiArgs &in_args) const {
	const String path = in_args.get_text("path");
	const String problem = AiPath::get_problem(path);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	const String absolute = _get_absolute(path);
	const Ref<FileAccess> file = FileAccess::open(absolute, FileAccess::READ);
	if (file.is_null()) {
		return AiResult::fail("not_found", vformat("There is no file at %s.", path));
	}
	if (file->get_length() > READ_LIMIT) {
		return AiResult::fail("refused", vformat("%s is larger than %d bytes.", path, READ_LIMIT));
	}
	if (_is_binary(absolute)) {
		return AiResult::fail("refused", vformat("%s is not a text file.", path));
	}
	Dictionary answer;
	answer["path"] = path;
	answer["content"] = file->get_as_text();
	return AiResult::ok(answer);
}

AiResult AiFileTools::_write(const AiArgs &in_args) const {
	const String path = in_args.get_text("path");
	const String problem = AiPath::get_problem(path);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	const String refusal = _get_write_refusal(path);
	if (!refusal.is_empty()) {
		return AiResult::fail("refused", refusal);
	}
	const String absolute = _get_absolute(path);
	if (FileAccess::exists(absolute) && _is_binary(absolute)) {
		return AiResult::fail("refused", vformat("%s is not a text file, so writing text over it would destroy it.", path));
	}
	const AiResult failed = AiResult::fail("io", vformat("%s could not be written.", path));
	if (DirAccess::make_dir_recursive_absolute(absolute.get_base_dir()) != OK) {
		return failed;
	}
	Ref<FileAccess> file = FileAccess::open(absolute, FileAccess::WRITE);
	if (file.is_null() || !file->store_string(in_args.get_text("content"))) {
		return failed;
	}
	// Closed here, so the editor reads the whole file.
	file.unref();
	hooks.on_written(path);
	Dictionary answer;
	answer["path"] = path;
	return AiResult::ok(answer);
}

AiResult AiFileTools::_delete(const AiArgs &in_args) const {
	const String path = in_args.get_text("path");
	const String problem = AiPath::get_problem(path);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	if (path.get_file().to_lower() == "project.orblit") {
		return AiResult::fail("refused", "A project cannot be without project.orblit.");
	}
	const String absolute = _get_absolute(path);
	if (!FileAccess::exists(absolute)) {
		return AiResult::fail("not_found", vformat("There is no file at %s.", path));
	}
	if (hooks.trash(absolute) != OK) {
		return AiResult::fail("io", vformat("%s could not be moved to the trash.", path));
	}
	// The files the engine keeps beside an asset go with it.
	for (const String &suffix : { String(".import"), String(".uid") }) {
		if (FileAccess::exists(absolute + suffix)) {
			(void)hooks.trash(absolute + suffix);
		}
	}
	hooks.on_written(path);
	Dictionary answer;
	answer["trashed"] = path;
	return AiResult::ok(answer);
}

AiResult AiFileTools::_rescan(const AiArgs &) const {
	hooks.rescan();
	Dictionary answer;
	answer["scanning"] = true;
	return AiResult::ok(answer);
}

AiResult AiFileTools::_get_resource(const AiArgs &in_args) const {
	const String path = in_args.get_text("path");
	const String problem = AiPath::get_problem(path);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	if (!ResourceLoader::exists(path)) {
		return AiResult::fail("not_found", vformat("There is no resource at %s.", path));
	}
	const Ref<Resource> resource = ResourceLoader::load(path);
	if (resource.is_null()) {
		return AiResult::fail("io", vformat("%s could not be loaded.", path));
	}
	Dictionary answer;
	answer["path"] = path;
	answer["class"] = resource->get_class();
	answer["properties"] = AiPropertyJson::describe_properties(resource.ptr());
	return AiResult::ok(answer);
}

AiResult AiFileTools::_save_resource(const AiArgs &in_args) const {
	const String path = in_args.get_text("path");
	const String problem = AiPath::get_problem(path);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	if (path.get_extension() != "ores") {
		return AiResult::fail("bad_argument", "A resource is saved to a path that ends in .ores.");
	}
	AiResult failure;
	const Ref<Resource> resource = _open_or_make(path, in_args.get_text("class"), failure);
	if (resource.is_null()) {
		return failure;
	}
	const String refusal = AiPropertyJson::set_values(resource.ptr(), in_args.get_object("values"));
	if (!refusal.is_empty()) {
		return AiResult::fail("bad_argument", refusal);
	}
	if (ResourceSaver::save(resource, path, ResourceSaver::FLAG_CHANGE_PATH) != OK) {
		return AiResult::fail("io", vformat("%s could not be written.", path));
	}
	hooks.on_written(path);
	Dictionary answer;
	answer["path"] = path;
	answer["class"] = resource->get_class();
	return AiResult::ok(answer);
}

void AiFileTools::add_tools(AiCatalogue &in_catalogue) {
	const auto path_arg = []() { return AiArg::text("path", PATH_HELP); };
	in_catalogue.add({ "file_list", "Lists the folders and files in a folder of the project. A folder's name ends in a slash.", { AiArg::text("folder", "A folder under res://. The project root when left out.").optional() }, AiKind::READ, [this](const AiArgs &a) { return _list(a); } });
	in_catalogue.add({ "file_read", "Reads a text file of the project, such as a shader or a config file.", { path_arg() }, AiKind::READ, [this](const AiArgs &a) { return _read(a); } });
	in_catalogue.add({ "file_write", "Writes a text file of the project, with its folders. It replaces what was there and is not an undo step. Scenes, graph scripts and project.orblit have their own tools.", { path_arg(), AiArg::text("content", "The whole text of the file.") }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _write(a); } });
	in_catalogue.add({ "file_delete", "Moves a file of the project to the system's trash, with the files the engine keeps beside it.", { path_arg() }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _delete(a); } });
	in_catalogue.add({ "project_rescan", "Makes the editor look for files that were added, changed or removed outside it, and import new assets.", {}, AiKind::RUN, [this](const AiArgs &a) { return _rescan(a); } });
	in_catalogue.add({ "resource_get", "Reads a resource file, such as a material or a theme: its class and its properties.", { path_arg() }, AiKind::READ, [this](const AiArgs &a) { return _get_resource(a); } });
	in_catalogue.add({ "resource_save", "Makes or changes a resource file ending in .ores. Values are written as entity_set takes them. Nothing is written when one value is wrong.", { path_arg(), AiArg::text("class", "The class of a new resource, such as StandardMaterial3D.").optional(), AiArg::object("values", "Property names mapped to values.") }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _save_resource(a); } });
}
