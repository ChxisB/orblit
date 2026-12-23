/**************************************************************************/
/*  editor_export_platform_bindings.cpp                                   */

// The script side of the platform: the bound names, the callbacks a script
// writer is called through and the dictionaries it gets back.

#include "core/object/class_registry.h"
#include "core/os/shared_object.h"
#include "editor/export/editor_export_platform.h"

namespace {

// The two callables a script passed to export_project_files().
struct ScriptWriter {
	Callable save;
	Callable share;
};

Error _script_save_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const EditorExportPlatform::SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	const Callable &cb = static_cast<ScriptWriter *>(in_userdata)->save;
	RETURN_VALUE_IF(!cb.is_valid(), FAILED);

	Dictionary info;
	info["path"] = EditorExportPlatform::simplify_path(in_info.path);
	info["source_path"] = EditorExportPlatform::simplify_path(in_info.source_path);
	info["file_index"] = in_info.file_index;
	info["file_count"] = in_info.file_count;

	const Variant values[2] = { info, in_data_arg };
	const Variant *args[2] = { &values[0], &values[1] };
	Variant ret;
	Callable::CallError ce;
	cb.callp(args, 2, ret, ce);
	RETURN_VALUE_IF_MSG(ce.error != Callable::CallError::CALL_OK, FAILED, vformat("Failed to execute file save callback: %s.", Variant::get_callable_error_text(cb, args, 2, ce)));
	return (Error)ret.operator int();
}

Error _script_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	const Callable &cb = static_cast<ScriptWriter *>(in_userdata)->share;
	// A script that has no use for libraries passes no callable.
	if (!cb.is_valid()) {
		return OK;
	}

	const Variant values[3] = { in_so.path, in_so.tags, in_so.target };
	const Variant *args[3] = { &values[0], &values[1], &values[2] };
	Variant ret;
	Callable::CallError ce;
	cb.callp(args, 3, ret, ce);
	RETURN_VALUE_IF_MSG(ce.error != Callable::CallError::CALL_OK, FAILED, vformat("Failed to execute shared object save callback: %s.", Variant::get_callable_error_text(cb, args, 3, ce)));
	return (Error)ret.operator int();
}

// What a bound writer call hands back: the result and, on success, the libraries.
Dictionary writer_result(Error in_err, const Vector<SharedObject> &in_libraries) {
	Dictionary result;
	result["result"] = in_err;
	if (in_err != OK) {
		return result;
	}
	Array libraries;
	for (const SharedObject &library : in_libraries) {
		Dictionary entry;
		entry["path"] = library.path;
		entry["tags"] = library.tags;
		entry["target_folder"] = library.target;
		libraries.push_back(entry);
	}
	result["so_files"] = libraries;
	return result;
}

} // namespace

Error EditorExportPlatform::_export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, const Callable &in_save_func, const Callable &in_so_func) {
	ScriptWriter writer = { in_save_func, in_so_func };
	return export_project_files(in_preset, in_debug, _script_save_file, nullptr, &writer, _script_add_shared_object);
}

Dictionary EditorExportPlatform::_save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, bool in_embed) {
	Vector<SharedObject> libraries;
	int64_t embedded_start = 0;
	int64_t embedded_size = 0;
	const Error err = save_pack(in_preset, in_debug, in_path, &libraries, nullptr, nullptr, in_embed, &embedded_start, &embedded_size);

	Dictionary result = writer_result(err, libraries);
	if (err == OK && in_embed) {
		result["embedded_start"] = embedded_start;
		result["embedded_size"] = embedded_size;
	}
	return result;
}

Dictionary EditorExportPlatform::_save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	Vector<SharedObject> libraries;
	const Error err = save_zip(in_preset, in_debug, in_path, &libraries);
	return writer_result(err, libraries);
}

Dictionary EditorExportPlatform::_save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	Vector<SharedObject> libraries;
	const Error err = save_pack_patch(in_preset, in_debug, in_path, &libraries);
	return writer_result(err, libraries);
}

Dictionary EditorExportPlatform::_save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	Vector<SharedObject> libraries;
	const Error err = save_zip_patch(in_preset, in_debug, in_path, &libraries);
	return writer_result(err, libraries);
}

void EditorExportPlatform::register_members() {
	using Self = EditorExportPlatform;

	// The order here is the order scripts and the API dump list the methods in.
	ClassRegistry::bind_method(D_METHOD("get_os_name"), &Self::get_os_name);
	ClassRegistry::bind_method(D_METHOD("create_preset"), &Self::create_preset);
	ClassRegistry::bind_method(D_METHOD("find_export_template", "template_file_name"), &Self::_find_export_template);
	ClassRegistry::bind_method(D_METHOD("get_current_presets"), &Self::get_current_presets);

	ClassRegistry::bind_method(D_METHOD("save_pack", "preset", "debug", "path", "embed"), &Self::_save_pack, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("save_zip", "preset", "debug", "path"), &Self::_save_zip);
	ClassRegistry::bind_method(D_METHOD("save_pack_patch", "preset", "debug", "path"), &Self::_save_pack_patch);
	ClassRegistry::bind_method(D_METHOD("save_zip_patch", "preset", "debug", "path"), &Self::_save_zip_patch);

	ClassRegistry::bind_method(D_METHOD("gen_export_flags", "flags"), &Self::gen_export_flags);
	ClassRegistry::bind_method(D_METHOD("export_project_files", "preset", "debug", "save_cb", "shared_cb"), &Self::_export_project_files, DEFVAL(Callable()));

	ClassRegistry::bind_method(D_METHOD("export_project", "preset", "debug", "path", "flags", "notify"), &Self::export_project, DEFVAL(0), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("export_pack", "preset", "debug", "path", "flags"), &Self::export_pack, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("export_zip", "preset", "debug", "path", "flags"), &Self::export_zip, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("export_pack_patch", "preset", "debug", "path", "patches", "flags"), &Self::export_pack_patch, DEFVAL(PackedStringArray()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("export_zip_patch", "preset", "debug", "path", "patches", "flags"), &Self::export_zip_patch, DEFVAL(PackedStringArray()), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("clear_messages"), &Self::clear_messages);
	ClassRegistry::bind_method(D_METHOD("add_message", "type", "category", "message"), &Self::add_message);
	ClassRegistry::bind_method(D_METHOD("get_message_count"), &Self::get_message_count);
	ClassRegistry::bind_method(D_METHOD("get_message_type", "index"), &Self::_get_message_type);
	ClassRegistry::bind_method(D_METHOD("get_message_category", "index"), &Self::_get_message_category);
	ClassRegistry::bind_method(D_METHOD("get_message_text", "index"), &Self::_get_message_text);
	ClassRegistry::bind_method(D_METHOD("get_worst_message_type"), &Self::get_worst_message_type);

	ClassRegistry::bind_method(D_METHOD("ssh_run_on_remote", "host", "port", "ssh_arg", "cmd_args", "output", "port_fwd"), &Self::_ssh_run_on_remote, DEFVAL(Array()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("ssh_run_on_remote_no_wait", "host", "port", "ssh_args", "cmd_args", "port_fwd"), &Self::_ssh_run_on_remote_no_wait, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("ssh_push_to_remote", "host", "port", "scp_args", "src_file", "dst_file"), &Self::ssh_push_to_remote);

	ClassRegistry::bind_method(D_METHOD("get_internal_export_files", "preset", "debug"), &Self::get_internal_export_files);
	ClassRegistry::bind_static_method("EditorExportPlatform", D_METHOD("get_forced_export_files", "preset"), &Self::get_forced_export_files, DEFVAL(Ref<EditorExportPreset>()));

	BIND_ENUM_VALUE(EXPORT_MESSAGE_NONE);
	BIND_ENUM_VALUE(EXPORT_MESSAGE_INFO);
	BIND_ENUM_VALUE(EXPORT_MESSAGE_WARNING);
	BIND_ENUM_VALUE(EXPORT_MESSAGE_ERROR);

	BIND_FLAG_VALUE(DEBUG_FLAG_DUMB_CLIENT);
	BIND_FLAG_VALUE(DEBUG_FLAG_REMOTE_DEBUG);
	BIND_FLAG_VALUE(DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST);
	BIND_FLAG_VALUE(DEBUG_FLAG_VIEW_COLLISIONS);
	BIND_FLAG_VALUE(DEBUG_FLAG_VIEW_NAVIGATION);
}
