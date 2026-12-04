/**************************************************************************/
/*  resource_saver.h                                                      */

#pragma once

#include "core/io/resource.h"
#include "core/object/orblit_virtual.gen.h"

class ResourceFormatSaver : public RefCounted {
	ORBLIT_CLASS(ResourceFormatSaver, RefCounted);

protected:
	static void register_members();

	ORBLIT_VIRTUAL3R(Error, _save, Ref<Resource>, String, uint32_t)
	ORBLIT_VIRTUAL2R(Error, _set_uid, String, ResourceUID::ID)
	ORBLIT_VIRTUAL1RC(bool, _recognize, Ref<Resource>)
	ORBLIT_VIRTUAL1RC(Vector<String>, _get_recognized_extensions, Ref<Resource>)
	ORBLIT_VIRTUAL2RC(bool, _recognize_path, Ref<Resource>, String)

public:
	virtual Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg = 0);
	virtual Error set_uid(const String &in_path, ResourceUID::ID in_uid);
	virtual bool recognize(const Ref<Resource> &in_resource) const;
	virtual void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const;
	virtual bool recognize_path(const Ref<Resource> &in_resource, const String &in_path) const;

	virtual ~ResourceFormatSaver() {}
};

typedef void (*ResourceSavedCallback)(Ref<Resource> in_resource, const String &in_path);
typedef ResourceUID::ID (*ResourceSaverGetResourceIDForPath)(const String &in_path, bool in_generate);

class ResourceSaver {
	enum {
		MAX_SAVERS = 64
	};

	static Ref<ResourceFormatSaver> saver[MAX_SAVERS];
	static int saver_count;
	static bool timestamp_on_save;
	static ResourceSavedCallback save_callback;
	static ResourceSaverGetResourceIDForPath save_get_id_for_path;

	static Ref<ResourceFormatSaver> _find_custom_resource_format_saver(const String &in_path);

public:
	enum SaverFlags {
		FLAG_NONE = 0,
		FLAG_RELATIVE_PATHS = 1,
		FLAG_BUNDLE_RESOURCES = 2,
		FLAG_CHANGE_PATH = 4,
		FLAG_OMIT_EDITOR_PROPERTIES = 8,
		FLAG_SAVE_BIG_ENDIAN = 16,
		FLAG_COMPRESS = 32,
		FLAG_REPLACE_SUBRESOURCE_PATHS = 64,
	};

	static Error save(RequiredParam<Resource> in_resource, const String &in_path = "", uint32_t in_flags_arg = (uint32_t)FLAG_NONE);
	static void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions);
	static void add_resource_format_saver(Ref<ResourceFormatSaver> in_format_saver, bool in_at_front = false);
	static void remove_resource_format_saver(Ref<ResourceFormatSaver> in_format_saver);

	static Error set_uid(const String &in_path, ResourceUID::ID in_uid);

	static void set_timestamp_on_save(bool in_timestamp) { timestamp_on_save = in_timestamp; }
	static bool get_timestamp_on_save() { return timestamp_on_save; }

	static ResourceUID::ID get_resource_id_for_path(const String &in_path, bool in_generate = false);

	static void set_save_callback(ResourceSavedCallback in_callback);
	static void set_get_resource_id_for_path(ResourceSaverGetResourceIDForPath in_callback);

	static bool add_custom_resource_format_saver(const String &in_script_path);
	static void add_custom_savers();
	static void remove_custom_savers();
};
