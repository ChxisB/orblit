/**************************************************************************/
/*  resource_saver.cpp                                                    */

#include "resource_saver.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"

Ref<ResourceFormatSaver> ResourceSaver::saver[MAX_SAVERS];

int ResourceSaver::saver_count = 0;
bool ResourceSaver::timestamp_on_save = false;
ResourceSavedCallback ResourceSaver::save_callback = nullptr;
ResourceSaverGetResourceIDForPath ResourceSaver::save_get_id_for_path = nullptr;

Error ResourceFormatSaver::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Error err = ERR_METHOD_NOT_FOUND;
	ORBLIT_VIRTUAL_CALL(_save, in_resource, in_path, in_flags_arg, err);
	return err;
}

Error ResourceFormatSaver::set_uid(const String &in_path, ResourceUID::ID in_uid) {
	Error err = ERR_FILE_UNRECOGNIZED;
	ORBLIT_VIRTUAL_CALL(_set_uid, in_path, in_uid, err);
	return err;
}

bool ResourceFormatSaver::recognize(const Ref<Resource> &in_resource) const {
	bool success = false;
	ORBLIT_VIRTUAL_CALL(_recognize, in_resource, success);
	return success;
}

void ResourceFormatSaver::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	PackedStringArray exts;
	if (ORBLIT_VIRTUAL_CALL(_get_recognized_extensions, in_resource, exts)) {
		const String *r = exts.ptr();
		for (int i = 0; i < exts.size(); ++i) {
			in_extensions->push_back(r[i]);
		}
	}
}

bool ResourceFormatSaver::recognize_path(const Ref<Resource> &in_resource, const String &in_path) const {
	bool ret = false;
	if (ORBLIT_VIRTUAL_CALL(_recognize_path, in_resource, in_path, ret)) {
		return ret;
	}

	String extension = in_path.get_extension();

	List<String> extensions;
	get_recognized_extensions(in_resource, &extensions);

	for (const String &E : extensions) {
		if (E.nocasecmp_to(extension) == 0) {
			return true;
		}
	}

	return false;
}

void ResourceFormatSaver::register_members() {
	ORBLIT_VIRTUAL_BIND(_save, "resource", "path", "flags");
	ORBLIT_VIRTUAL_BIND(_set_uid, "path", "uid");
	ORBLIT_VIRTUAL_BIND(_recognize, "resource");
	ORBLIT_VIRTUAL_BIND(_get_recognized_extensions, "resource");
	ORBLIT_VIRTUAL_BIND(_recognize_path, "resource", "path");
}

Error ResourceSaver::save(RequiredParam<Resource> in_resource, const String &in_path, uint32_t in_flags_arg) {
	EXTRACT_PARAM_OR_FAIL_V_MSG(resource, in_resource, ERR_INVALID_PARAMETER, vformat("Can't save empty resource to path '%s'.", in_path));
	String path = in_path;
	if (path.is_empty()) {
		path = resource->get_path();
	}
	RETURN_VALUE_IF_MSG(path.is_empty(), ERR_INVALID_PARAMETER, "Can't save resource to empty path. Provide non-empty path or a Resource with non-empty resource_path.");

	Error err = ERR_FILE_UNRECOGNIZED;

	for (int i = 0; i < saver_count; i++) {
		if (!saver[i]->recognize(resource)) {
			continue;
		}

		if (!saver[i]->recognize_path(resource, path)) {
			continue;
		}

		String old_path = resource->get_path();

		String local_path = ProjectSettings::get_singleton()->localize_path(path);

		if (in_flags_arg & FLAG_CHANGE_PATH) {
			resource->set_path(local_path);
		}

		err = saver[i]->save(resource, path, in_flags_arg);

		if (err == OK) {
#ifdef TOOLS_ENABLED

			((Resource *)resource.ptr())->set_edited(false);
			if (timestamp_on_save) {
				uint64_t mt = FileAccess::get_modified_time(path);

				((Resource *)resource.ptr())->set_last_modified_time(mt);
			}
#endif

			if (in_flags_arg & FLAG_CHANGE_PATH) {
				resource->set_path(old_path);
			}

			if (save_callback && path.begins_with("res://")) {
				save_callback(resource, path);
			}

			return OK;
		}
	}

	return err;
}

Error ResourceSaver::set_uid(const String &in_path, ResourceUID::ID in_uid) {
	String path = in_path;

	RETURN_VALUE_IF_MSG(path.is_empty(), ERR_INVALID_PARAMETER, "Can't update UID to empty path. Provide non-empty path.");

	Error err = ERR_FILE_UNRECOGNIZED;

	for (int i = 0; i < saver_count; i++) {
		err = saver[i]->set_uid(path, in_uid);
		if (err == OK) {
			break;
		}
	}

	return err;
}

void ResourceSaver::set_save_callback(ResourceSavedCallback in_callback) {
	save_callback = in_callback;
}

void ResourceSaver::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) {
	RETURN_IF_MSG(in_resource.is_null(), "It's not a reference to a valid Resource object.");
	for (int i = 0; i < saver_count; i++) {
		saver[i]->get_recognized_extensions(in_resource, in_extensions);
	}
}

void ResourceSaver::add_resource_format_saver(Ref<ResourceFormatSaver> in_format_saver, bool in_at_front) {
	RETURN_IF_MSG(in_format_saver.is_null(), "It's not a reference to a valid ResourceFormatSaver object.");
	RETURN_IF(saver_count >= MAX_SAVERS);

	if (in_at_front) {
		for (int i = saver_count; i > 0; i--) {
			saver[i] = saver[i - 1];
		}
		saver[0] = in_format_saver;
		saver_count++;
	} else {
		saver[saver_count++] = in_format_saver;
	}
}

void ResourceSaver::remove_resource_format_saver(Ref<ResourceFormatSaver> in_format_saver) {
	RETURN_IF_MSG(in_format_saver.is_null(), "It's not a reference to a valid ResourceFormatSaver object.");

	// Find saver
	int i = 0;
	for (; i < saver_count; ++i) {
		if (saver[i] == in_format_saver) {
			break;
		}
	}

	RETURN_IF(i >= saver_count); // Not found

	// Shift next savers up
	for (; i < saver_count - 1; ++i) {
		saver[i] = saver[i + 1];
	}
	saver[saver_count - 1].unref();
	--saver_count;
}

Ref<ResourceFormatSaver> ResourceSaver::_find_custom_resource_format_saver(const String &in_path) {
	for (int i = 0; i < saver_count; ++i) {
		if (saver[i]->get_script_instance() && saver[i]->get_script_instance()->get_script()->get_path() == in_path) {
			return saver[i];
		}
	}
	return Ref<ResourceFormatSaver>();
}

bool ResourceSaver::add_custom_resource_format_saver(const String &in_script_path) {
	if (_find_custom_resource_format_saver(in_script_path).is_valid()) {
		return false;
	}

	Ref<Resource> res = ResourceLoader::load(in_script_path);
	RETURN_VALUE_IF(res.is_null(), false);
	RETURN_VALUE_IF(!res->is_class("Script"), false);

	Ref<Script> s = res;
	StringName ibt = s->get_instance_base_type();
	bool valid_type = ClassRegistry::is_parent_class(ibt, "ResourceFormatSaver");
	RETURN_VALUE_IF_MSG(!valid_type, false, vformat("Failed to add a custom resource saver, script '%s' does not inherit 'ResourceFormatSaver'.", in_script_path));

	Object *obj = ClassRegistry::instantiate(ibt);
	RETURN_VALUE_IF_NULL_MSG(obj, false, vformat("Failed to add a custom resource saver, cannot instantiate '%s'.", ibt));

	Ref<ResourceFormatSaver> crl = Object::cast_to<ResourceFormatSaver>(obj);
	crl->set_script(s);
	ResourceSaver::add_resource_format_saver(crl);

	return true;
}

void ResourceSaver::add_custom_savers() {
	// Custom resource savers exploits global class names

	String custom_saver_base_class = ResourceFormatSaver::get_static_class_name();

	LocalVector<StringName> global_classes;
	ScriptSystem::get_global_class_list(global_classes);

	for (const StringName &class_name : global_classes) {
		StringName base_class = ScriptSystem::get_global_class_native_base(class_name);

		if (base_class == custom_saver_base_class) {
			String path = ScriptSystem::get_global_class_path(class_name);
			add_custom_resource_format_saver(path);
		}
	}
}

void ResourceSaver::remove_custom_savers() {
	Vector<Ref<ResourceFormatSaver>> custom_savers;
	for (int i = 0; i < saver_count; ++i) {
		if (saver[i]->get_script_instance()) {
			custom_savers.push_back(saver[i]);
		}
	}

	for (int i = 0; i < custom_savers.size(); ++i) {
		remove_resource_format_saver(custom_savers[i]);
	}
}

ResourceUID::ID ResourceSaver::get_resource_id_for_path(const String &in_path, bool in_generate) {
	if (save_get_id_for_path) {
		return save_get_id_for_path(in_path, in_generate);
	}
	return ResourceUID::INVALID_ID;
}

void ResourceSaver::set_get_resource_id_for_path(ResourceSaverGetResourceIDForPath in_callback) {
	save_get_id_for_path = in_callback;
}
