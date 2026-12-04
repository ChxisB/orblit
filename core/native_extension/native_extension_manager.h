/**************************************************************************/
/*  native_extension_manager.h                                            */

#pragma once

#include "core/native_extension/native_extension.h"
#include "core/variant/native_ptr.h"

ORBLIT_VIRTUAL_NATIVE_PTR(NativeExtensionInitializationFunction)

class NativeExtensionManager : public Object {
	ORBLIT_CLASS(NativeExtensionManager, Object);

	int32_t level = -1;
	HashMap<String, Ref<NativeExtension>> native_extension_map;
	HashMap<String, String> native_extension_class_icon_paths;

	bool startup_callback_called = false;
	bool shutdown_callback_called = false;

	static void register_members();

	static inline NativeExtensionManager *singleton = nullptr;

public:
	enum LoadStatus {
		LOAD_STATUS_OK,
		LOAD_STATUS_FAILED,
		LOAD_STATUS_ALREADY_LOADED,
		LOAD_STATUS_NOT_LOADED,
		LOAD_STATUS_NEEDS_RESTART,
	};

private:
	LoadStatus _load_extension_internal(const Ref<NativeExtension> &in_extension, bool in_first_load);
	void _finish_load_extension(const Ref<NativeExtension> &in_extension);
	LoadStatus _unload_extension_internal(const Ref<NativeExtension> &in_extension);

#ifdef TOOLS_ENABLED
	static void _reload_all_scripts();
#endif

public:
	LoadStatus load_extension(const String &in_path);
	LoadStatus load_extension_from_function(const String &in_path, NativeExtensionPtr<const NativeExtensionInitializationFunction> in_init_func);
	LoadStatus load_extension_with_loader(const String &in_path, const Ref<NativeExtensionLoader> &in_loader);
	LoadStatus reload_extension(const String &in_path);
	LoadStatus unload_extension(const String &in_path);
	bool is_extension_loaded(const String &in_path) const;
	Vector<String> get_loaded_extensions() const;
	Ref<NativeExtension> get_extension(const String &in_path);

	bool class_has_icon_path(const String &in_class) const;
	String class_get_icon_path(const String &in_class) const;

	void initialize_extensions(NativeExtension::InitializationLevel in_level);
	void deinitialize_extensions(NativeExtension::InitializationLevel in_level);

#ifdef TOOLS_ENABLED
	void track_instance_binding(void *in_token, Object *in_object);
	void untrack_instance_binding(void *in_token, Object *in_object);
#endif

	static NativeExtensionManager *get_singleton();

	void load_extensions();
	void reload_extensions();
	bool ensure_extensions_loaded(const HashSet<String> &in_extensions);

	void startup();
	void shutdown();
	void frame();

	NativeExtensionManager();
	~NativeExtensionManager();
};

DECLARE_VARIANT_ENUM(NativeExtensionManager::LoadStatus)
