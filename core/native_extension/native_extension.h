/**************************************************************************/
/*  native_extension.h                                                    */

#pragma once

#include "core/io/resource.h"
#include "core/native_extension/native_extension_interface.gen.h"
#include "core/native_extension/native_extension_loader.h"

class NativeExtensionMethodBind;

class NativeExtension : public Resource {
	ORBLIT_CLASS(NativeExtension, Resource)

	friend class NativeExtensionManager;

	Ref<NativeExtensionLoader> loader;

	bool reloadable = false;

	struct Extension {
		ObjectNativeExtension native_extension;

#ifdef TOOLS_ENABLED
		bool is_reloading = false;
		HashMap<StringName, NativeExtensionMethodBind *> methods;
		HashSet<ObjectID> instances;

		struct InstanceState {
			List<Pair<String, Variant>> properties;
			bool is_placeholder = false;
		};
		HashMap<ObjectID, InstanceState> instance_state;
#endif
	};

	HashMap<StringName, Extension> extension_classes;

	static void _register_extension_class6(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, NativeExtensionConstStringNamePtr in_parent_class_name, const NativeExtensionClassCreationInfo6 *in_extension_funcs);
	static void _register_extension_class_method(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, const NativeExtensionClassMethodInfo *in_method_info);
	static void _register_extension_class_virtual_method(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, const NativeExtensionClassVirtualMethodInfo *in_method_info);
	static void _register_extension_class_integer_constant(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, NativeExtensionConstStringNamePtr in_enum_name, NativeExtensionConstStringNamePtr in_constant_name, NativeExtensionInt in_constant_value, NativeExtensionBool in_is_bitfield);
	static void _register_extension_class_property(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, const NativeExtensionPropertyInfo *in_info, NativeExtensionConstStringNamePtr in_setter, NativeExtensionConstStringNamePtr in_getter);
	static void _register_extension_class_property_indexed(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, const NativeExtensionPropertyInfo *in_info, NativeExtensionConstStringNamePtr in_setter, NativeExtensionConstStringNamePtr in_getter, NativeExtensionInt in_index);
	static void _register_extension_class_property_group(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, NativeExtensionConstStringNamePtr in_group_name, NativeExtensionConstStringNamePtr in_prefix);
	static void _register_extension_class_property_subgroup(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, NativeExtensionConstStringNamePtr in_subgroup_name, NativeExtensionConstStringNamePtr in_prefix);
	static void _register_extension_class_signal(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name, NativeExtensionConstStringNamePtr in_signal_name, const NativeExtensionPropertyInfo *in_argument_info, NativeExtensionInt in_argument_count);
	static void _unregister_extension_class(NativeExtensionClassLibraryPtr in_library, NativeExtensionConstStringNamePtr in_class_name);
	static void _get_library_path(NativeExtensionClassLibraryPtr in_library, NativeExtensionStringPtr out_path_arg);
	static void _register_get_classes_used_callback(NativeExtensionClassLibraryPtr in_library, NativeExtensionEditorGetClassesUsedCallback in_callback);
	static void _register_main_loop_callbacks(NativeExtensionClassLibraryPtr in_library, const NativeExtensionMainLoopCallbacks *in_callbacks);

	NativeExtensionInitialization initialization;
	int32_t level_initialized = -1;

#ifdef TOOLS_ENABLED
	bool is_reloading = false;
	Vector<ObjectID> instance_bindings;
	NativeExtensionEditorGetClassesUsedCallback get_classes_used_callback = nullptr;

	static void _track_instance(void *in_user_data, void *in_instance);
	static void _untrack_instance(void *in_user_data, void *in_instance);

	void _clear_extension(Extension *in_extension);

	// Only called by NativeExtensionManager during the reload process.
	void prepare_reload();
	void finish_reload();
	void clear_instance_bindings();
#endif

	NativeExtensionMainLoopStartupCallback startup_callback = nullptr;
	NativeExtensionMainLoopShutdownCallback shutdown_callback = nullptr;
	NativeExtensionMainLoopFrameCallback frame_callback = nullptr;

	static inline HashMap<StringName, NativeExtensionInterfaceFunctionPtr> native_extension_interface_functions;

protected:
	static void register_members();

public:
	HashMap<String, String> class_icon_paths;

	virtual bool editor_can_reload_from_file() override { return false; } // Reloading is handled in a special way.

	static String get_extension_list_config_file();

	const Ref<NativeExtensionLoader> get_loader() const { return loader; }

	Error open_library(const String &in_path, const Ref<NativeExtensionLoader> &in_loader);
	void close_library();
	bool is_library_open() const;

	enum InitializationLevel {
		INITIALIZATION_LEVEL_CORE = NATIVE_EXTENSION_INITIALIZATION_CORE,
		INITIALIZATION_LEVEL_SYSTEMS = NATIVE_EXTENSION_INITIALIZATION_SYSTEMS,
		INITIALIZATION_LEVEL_SCENE = NATIVE_EXTENSION_INITIALIZATION_SCENE,
		INITIALIZATION_LEVEL_EDITOR = NATIVE_EXTENSION_INITIALIZATION_EDITOR
	};

protected:
public:
#ifdef TOOLS_ENABLED
	bool is_reloadable() const { return reloadable; }
	void set_reloadable(bool in_reloadable) { reloadable = in_reloadable; }

	bool has_library_changed() const;

	void track_instance_binding(Object *in_object);
	void untrack_instance_binding(Object *in_object);

	PackedStringArray get_classes_used() const;
#endif

	InitializationLevel get_minimum_library_initialization_level() const;
	void initialize_library(InitializationLevel in_level);
	void deinitialize_library(InitializationLevel in_level);

	static void register_interface_function(const StringName &in_function_name_arg, NativeExtensionInterfaceFunctionPtr in_function_pointer);
	static NativeExtensionInterfaceFunctionPtr get_interface_function(const StringName &in_function_name_arg);
	static void initialize_native_extensions();
	static void finalize_native_extensions();

	~NativeExtension();
};

DECLARE_VARIANT_ENUM(NativeExtension::InitializationLevel)

#ifdef TOOLS_ENABLED
class NativeExtensionEditorPlugins {
private:
	static inline Vector<StringName> extension_classes;

protected:
	friend class EditorNode;

	// Since this in core, we can't directly reference EditorNode, so it will
	// set these function pointers in its constructor.
	typedef void (*EditorPluginRegisterFunc)(const StringName &in_class_name);
	static inline EditorPluginRegisterFunc editor_node_add_plugin = nullptr;
	static inline EditorPluginRegisterFunc editor_node_remove_plugin = nullptr;

public:
	static void add_extension_class(const StringName &in_class_name);
	static void remove_extension_class(const StringName &in_class_name);

	static const Vector<StringName> &get_extension_classes() {
		return extension_classes;
	}
};

class NativeExtensionEditorHelp {
protected:
	friend class EditorHelp;

	// Similarly to EditorNode above, we need to be able to ask EditorHelp to parse
	// new documentation data. Note though that, differently from EditorHelp, this
	// is initialized even _before_ it gets instantiated, as we need to rely on
	// this method while initializing the engine.
	typedef void (*EditorHelpLoadXmlBufferFunc)(const uint8_t *in_buffer_arg, int in_size_arg);
	static inline EditorHelpLoadXmlBufferFunc editor_help_load_xml_buffer = nullptr;

	typedef void (*EditorHelpRemoveClassFunc)(const String &in_class);
	static inline EditorHelpRemoveClassFunc editor_help_remove_class = nullptr;

public:
	static void load_xml_buffer(const uint8_t *in_buffer_arg, int in_size_arg);
	static void remove_class(const String &in_class);
};

#endif // TOOLS_ENABLED
