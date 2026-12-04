/**************************************************************************/
/*  class_registry.h                                                      */

#pragma once

#include "core/containers/a_hash_map.h"
#include "core/containers/hash_set.h"
#include "core/object/method_bind.h"
#include "core/object/method_bind_common.h"
#include "core/object/object.h"
#include "core/os/rw_lock.h"
#include "core/string/print_string.h"

#include <type_traits>

template <typename T, typename = void>
struct is_class_enabled;

template <>
struct is_class_enabled<Object> : std::true_type {};

template <typename T>
struct is_class_enabled<T, std::enable_if_t<std::is_base_of_v<Object, T>>> {
	static constexpr bool value = is_class_enabled<typename T::super_type>::value;
};

template <typename T>
inline constexpr bool is_class_enabled_v = is_class_enabled<T>::value;

#define ORBLIT_IS_CLASS_ENABLED(m_class) is_class_enabled_v<m_class>

#include "core/disabled_classes.gen.h" // IWYU pragma: keep.

#define DEFVAL(m_defval) (m_defval)
#define DEFVAL_ARRAY DEFVAL(ClassRegistry::default_array_arg)

#ifdef DEBUG_ENABLED

struct MethodDefinition {
	StringName name;
	Vector<StringName> args;
	MethodDefinition() {}
	MethodDefinition(const char *in_name_arg) :
			name(in_name_arg) {}
	MethodDefinition(const StringName &in_name_arg) :
			name(in_name_arg) {}

	// Need to be declared because ~MethodDefinition is specified.
	MethodDefinition(const MethodDefinition &) = default;
	MethodDefinition(MethodDefinition &&) = default;
	MethodDefinition &operator=(const MethodDefinition &) = default;
	MethodDefinition &operator=(MethodDefinition &&) = default;

	// This is _NO_INLINE_ to save on binary size.
	_NO_INLINE_ ~MethodDefinition() = default;
};

MethodDefinition D_METHODP(const char *in_name_arg, const char *const **in_args, uint32_t in_argcount);

template <typename... VarArgs>
MethodDefinition D_METHOD(const char *in_name_arg, const VarArgs... in_args) {
	const char *args[sizeof...(in_args) + 1] = { in_args..., nullptr }; // +1 makes sure zero sized arrays are also supported.
	const char *const *argptrs[sizeof...(in_args) + 1];
	for (uint32_t i = 0; i < sizeof...(in_args); i++) {
		argptrs[i] = &args[i];
	}

	return D_METHODP(in_name_arg, sizeof...(in_args) == 0 ? nullptr : (const char *const **)argptrs, sizeof...(in_args));
}

#else

// When DEBUG_ENABLED is set this will let the engine know
// the argument names for easier debugging.
#define D_METHOD(m_c, ...) m_c

#endif // DEBUG_ENABLED

class ClassRegistry {
	friend class Object;
	friend class ClassDescriptor;

public:
	enum APIType {
		API_CORE,
		API_EDITOR,
		API_EXTENSION,
		API_EDITOR_EXTENSION,
		API_NONE
	};

public:
	struct ClassInfo {
		APIType api = API_NONE;
		ClassInfo *inherits_ptr = nullptr;
		void *class_ptr = nullptr;
		ClassDescriptor *class_descriptor = nullptr;

		ObjectNativeExtension *native_extension = nullptr;

#ifdef DEBUG_ENABLED
		List<MethodInfo> virtual_methods;
		HashMap<StringName, MethodInfo> virtual_methods_map;
		HashMap<StringName, Vector<Error>> method_error_values;
		HashMap<StringName, List<StringName>> linked_properties;
#endif // DEBUG_ENABLED

#ifdef TOOLS_ENABLED
		List<StringName> dependency_list;
#endif

		bool disabled = false;
		bool exposed = false;
		bool reloadable = false;
		bool is_virtual = false;
		bool is_runtime = false;
		// The bool argument indicates the need to postinitialize.
		Object *(*creation_func)(bool) = nullptr;
	};

	template <typename T>
	static Object *creator(bool in_notify_postinitialize) {
		// Cannot use heap_new here because heap_new calls _postinitialize automatically.
		Object *ret = new (DefaultAllocator{}) T;
		ret->_initialize();
		if (in_notify_postinitialize) {
			ret->_postinitialize();
		}
		return ret;
	}

	// We need a recursive r/w lock because there are various code paths
	// that may in turn invoke other entry points with require locking.
	class Locker {
	public:
		enum State {
			STATE_UNLOCKED,
			STATE_READ,
			STATE_WRITE,
		};

	private:
		inline static RWLock lock;
		inline thread_local static State thread_state = STATE_UNLOCKED;

	public:
		class Lock {
			State state = STATE_UNLOCKED;

		public:
			explicit Lock(State in_state_arg);
			~Lock();
		};
	};

	static HashMap<StringName, ClassInfo> classes;
	static HashMap<StringName, StringName> resource_base_extensions;

#ifdef TOOLS_ENABLED
	static HashMap<StringName, ObjectNativeExtension> placeholder_extensions;
#endif

#ifdef DEBUG_ENABLED
	static MethodBind *bind_methodfi(uint32_t in_flags_arg, MethodBind *in_bind, const MethodDefinition &in_method_name, const Variant **in_defs, int in_defcount);
#else
	static MethodBind *bind_methodfi(uint32_t in_flags_arg, MethodBind *in_bind, const char *in_method_name, const Variant **in_defs, int in_defcount);
#endif // DEBUG_ENABLED

	static APIType current_api;
	static HashMap<APIType, uint32_t> api_hashes_cache;

	static void _add_class(ClassDescriptor &in_class, const ClassDescriptor *in_inherits);

	static HashMap<StringName, HashMap<StringName, Variant>> default_values;
	static HashSet<StringName> default_values_cached;

	// Native structs, used by binder
	struct NativeStruct {
		String ccode; // C code to create the native struct, fields separated by ; Arrays accepted (even containing other structs), also function pointers. All types must be Orblit types.
		uint64_t struct_size; // local size of struct, for comparison
	};
	static HashMap<StringName, NativeStruct> native_structs;

	static Array default_array_arg;
	static bool is_default_array_arg(const Array &in_array);

	// Types added here will be automatically cleaned up on engine shutdown.
	// Only add types that aren't cleaned up in another way.
	static LocalVector<ClassDescriptor **> class_descriptor_autorelease_pool;

private:
	// Non-locking variants of get_parent_class and is_parent_class.
	static StringName _get_parent_class(const StringName &in_class);
	static bool _is_parent_class(const StringName &in_class, const StringName &in_inherits);
	static MethodBind *_bind_vararg_method(MethodBind *in_bind, const StringName &in_name_arg, const Vector<Variant> &in_default_args);

	static Object *_instantiate_from_native_extension(ObjectNativeExtension *in_object_native_extension, bool in_notify_postinitialize, bool in_with_refcount);
	static Object *_instantiate_internal(const StringName &in_class, bool in_require_real_class = false, bool in_notify_postinitialize = true, bool in_exposed_only = true, bool in_with_refcount = false);

	static bool _can_instantiate(ClassInfo *in_class_info, bool in_exposed_only = true);

public:
	template <typename T>
	static void register_class(bool in_virtual = false) {
		Locker::Lock lock(Locker::STATE_WRITE);
		static_assert(std::is_same_v<typename T::self_type, T>, "Class not declared properly, please use ORBLIT_CLASS.");
		T::initialize_class();
		ClassInfo *t = classes.getptr(T::get_static_class_name());
		RETURN_IF_NULL(t);
		t->creation_func = &creator<T>;
		t->exposed = true;
		t->is_virtual = in_virtual;
		t->class_ptr = T::get_class_ptr_static();
		t->api = current_api;
		T::register_custom_data_to_otdb();
	}

	template <typename T>
	static void register_abstract_class() {
		Locker::Lock lock(Locker::STATE_WRITE);
		static_assert(std::is_same_v<typename T::self_type, T>, "Class not declared properly, please use ORBLIT_CLASS.");
		T::initialize_class();
		ClassInfo *t = classes.getptr(T::get_static_class_name());
		RETURN_IF_NULL(t);
		t->exposed = true;
		t->class_ptr = T::get_class_ptr_static();
		t->api = current_api;
		//nothing
	}

	template <typename T>
	static void register_internal_class() {
		Locker::Lock lock(Locker::STATE_WRITE);
		static_assert(std::is_same_v<typename T::self_type, T>, "Class not declared properly, please use ORBLIT_CLASS.");
		T::initialize_class();
		ClassInfo *t = classes.getptr(T::get_static_class_name());
		RETURN_IF_NULL(t);
		t->exposed = false;
		t->class_ptr = T::get_class_ptr_static();
		t->api = current_api;
		T::register_custom_data_to_otdb();
	}

	template <typename T>
	static void register_runtime_class() {
		Locker::Lock lock(Locker::STATE_WRITE);
		static_assert(std::is_same_v<typename T::self_type, T>, "Class not declared properly, please use ORBLIT_CLASS.");
		T::initialize_class();
		ClassInfo *t = classes.getptr(T::get_static_class_name());
		RETURN_IF_NULL(t);
		RETURN_IF_MSG(t->inherits_ptr && !t->inherits_ptr->creation_func, vformat("Cannot register runtime class '%s' that descends from an abstract parent class.", T::get_static_class_name()));
		t->creation_func = &creator<T>;
		t->exposed = true;
		t->is_virtual = false;
		t->is_runtime = true;
		t->class_ptr = T::get_class_ptr_static();
		t->api = current_api;
		T::register_custom_data_to_otdb();
	}

	static void register_extension_class(ObjectNativeExtension *in_extension);
	static void unregister_extension_class(const StringName &in_class);

	template <typename T>
	static Object *_create_ptr_func(bool in_notify_postinitialize) {
		return T::create(in_notify_postinitialize);
	}

	template <typename T>
	static void register_custom_instance_class() {
		Locker::Lock lock(Locker::STATE_WRITE);
		static_assert(std::is_same_v<typename T::self_type, T>, "Class not declared properly, please use ORBLIT_CLASS.");
		T::initialize_class();
		ClassInfo *t = classes.getptr(T::get_static_class_name());
		RETURN_IF_NULL(t);
		t->creation_func = &_create_ptr_func<T>;
		t->exposed = true;
		t->class_ptr = T::get_class_ptr_static();
		t->api = current_api;
		T::register_custom_data_to_otdb();
	}

	static void get_class_list(LocalVector<StringName> &in_classes);
#ifdef TOOLS_ENABLED
	static void get_extensions_class_list(LocalVector<StringName> &in_classes);
	static void get_extension_class_list(const Ref<NativeExtension> &in_extension, List<StringName> *in_classes);
	static ObjectNativeExtension *get_placeholder_extension(const StringName &in_class);
#endif
	static const ClassDescriptor *get_class_descriptor(const StringName &in_class);
	static void get_inheriters_from_class(const StringName &in_class, LocalVector<StringName> &in_classes);
	static void get_direct_inheriters_from_class(const StringName &in_class, List<StringName> *in_classes);
	static StringName get_parent_class_nocheck(const StringName &in_class);
	static bool get_inheritance_chain_nocheck(const StringName &in_class, Vector<StringName> &out_result);
	static StringName get_parent_class(const StringName &in_class);
	static bool class_exists(const StringName &in_class);
	static bool is_parent_class(const StringName &in_class, const StringName &in_inherits);
	static bool can_instantiate(const StringName &in_class);
	static bool is_abstract(const StringName &in_class);
	static bool is_virtual(const StringName &in_class);
	static bool is_native_extension(const StringName &in_class);
	static Object *instantiate(const StringName &in_class);
	static Object *instantiate_no_placeholders(const StringName &in_class);
	static Object *instantiate_without_postinitialization(const StringName &in_class);
	static Object *instantiate_without_postinitialization_with_refcount(const StringName &in_class);
	static void set_object_extension_instance(Object *in_object, const StringName &in_class, NativeExtensionClassInstancePtr in_instance);

	static APIType get_api_type(const StringName &in_class);

	static uint32_t get_api_hash(APIType in_api);

	template <typename>
	struct member_function_traits;

	template <typename R, typename T, typename... Args>
	struct member_function_traits<R (T::*)(Args...)> {
		using return_type = R;
	};

	template <typename R, typename T, typename... Args>
	struct member_function_traits<R (T::*)(Args...) const> {
		using return_type = R;
	};

	template <typename R, typename... Args>
	struct member_function_traits<R (*)(Args...)> {
		using return_type = R;
	};

	template <typename N, typename M, typename... VarArgs>
	static MethodBind *bind_method(N in_method_name, M in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		MethodBind *bind = create_method_bind(in_method);
		if constexpr (std::is_same_v<typename member_function_traits<M>::return_type, Object *>) {
			bind->set_return_type_is_raw_object_ptr(true);
		}
		return bind_methodfi(METHOD_FLAGS_DEFAULT, bind, in_method_name, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	template <typename N, typename M, typename... VarArgs>
	static MethodBind *bind_static_method(const StringName &in_class, N in_method_name, M in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		MethodBind *bind = create_static_method_bind(in_method);
		bind->set_instance_class(in_class);
		if constexpr (std::is_same_v<typename member_function_traits<M>::return_type, Object *>) {
			bind->set_return_type_is_raw_object_ptr(true);
		}
		return bind_methodfi(METHOD_FLAGS_DEFAULT, bind, in_method_name, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	template <typename M>
	static MethodBind *bind_vararg_method(uint32_t in_flags_arg, const StringName &in_name_arg, M in_method, const MethodInfo &in_info = MethodInfo(), const Vector<Variant> &in_default_args = Vector<Variant>(), bool in_return_nil_is_variant = true) {
		Locker::Lock lock(Locker::STATE_WRITE);

		MethodBind *bind = create_vararg_method_bind(in_method, in_info, in_return_nil_is_variant);
		RETURN_VALUE_IF_NULL(bind, nullptr);

		if constexpr (std::is_same_v<typename member_function_traits<M>::return_type, Object *>) {
			bind->set_return_type_is_raw_object_ptr(true);
		}
		return _bind_vararg_method(bind, in_name_arg, in_default_args);
	}

	static void bind_method_custom(const StringName &in_class, MethodBind *in_method, bool in_take_ownership = true);

	static void add_signal(const StringName &in_class, const MethodInfo &in_signal);
	static bool has_signal(const StringName &in_class, const StringName &in_signal, bool in_no_inheritance = false);
	static bool get_signal(const StringName &in_class, const StringName &in_signal, MethodInfo *out_signal);
	static void get_signal_list(const StringName &in_class, List<MethodInfo> *in_signals, bool in_no_inheritance = false);

	static void add_property_group(const StringName &in_class, const String &in_name_arg, const String &in_prefix = "", int in_indent_depth = 0);
	static void add_property_subgroup(const StringName &in_class, const String &in_name_arg, const String &in_prefix = "", int in_indent_depth = 0);
	static void add_property_array_count(const StringName &in_class, const String &in_label, const StringName &in_count_property, const StringName &in_count_setter, const StringName &in_count_getter, const String &in_array_element_prefix, uint32_t in_count_usage = PROPERTY_USAGE_DEFAULT);
	static void add_property_array(const StringName &in_class, const StringName &in_path, const String &in_array_element_prefix);
	static void add_property(const StringName &in_class, const PropertyInfo &in_pinfo, const StringName &in_setter, const StringName &in_getter, int in_index = -1);
	static void set_property_default_value(const StringName &in_class, const StringName &in_name_arg, const Variant &in_default);
	static void add_linked_property(const StringName &in_class, const String &in_property, const String &in_linked_property);
	static void get_property_list(const StringName &in_class, List<PropertyInfo> *in_list_arg, bool in_no_inheritance = false, const Object *in_validator = nullptr);
	static bool get_property_info(const StringName &in_class, const StringName &in_property, PropertyInfo *out_info_arg, bool in_no_inheritance = false, const Object *in_validator = nullptr);
	static void get_linked_properties_info(const StringName &in_class, const StringName &in_property, List<StringName> *out_properties, bool in_no_inheritance = false);
	static bool set_property(Object *in_object, const StringName &in_property, const Variant &in_value, bool *out_valid = nullptr);
	static bool get_property(Object *in_object, const StringName &in_property, Variant &out_value_arg);
	static bool has_property(const StringName &in_class, const StringName &in_property, bool in_no_inheritance = false);
	static int get_property_index(const StringName &in_class, const StringName &in_property, bool *out_is_valid = nullptr);
	static Variant::Type get_property_type(const StringName &in_class, const StringName &in_property, bool *out_is_valid = nullptr);
	static StringName get_property_setter(const StringName &in_class, const StringName &in_property);
	static StringName get_property_getter(const StringName &in_class, const StringName &in_property);

	static bool has_method(const StringName &in_class, const StringName &in_method, bool in_no_inheritance = false);
	static void set_method_flags(const StringName &in_class, const StringName &in_method, int in_flags_arg);

	static void get_method_list(const StringName &in_class, List<MethodInfo> *in_methods, bool in_no_inheritance = false);
	static void get_method_list_with_hashes(const StringName &in_class, List<Pair<MethodInfo, uint32_t>> *in_methods_with_hash, bool in_no_inheritance = false);
	static bool get_method_info(const StringName &in_class, const StringName &in_method, MethodInfo *out_info_arg, bool in_no_inheritance = false);
	static int get_method_argument_count(const StringName &in_class, const StringName &in_method, bool *out_is_valid = nullptr, bool in_no_inheritance = false);
	static const MethodBind *get_method(const StringName &in_class, const StringName &in_name_arg);
	static const MethodBind *get_method_by_hash(const StringName &in_class, const StringName &in_name_arg, uint64_t in_hash, bool *out_method_exists = nullptr);

	static void add_virtual_method(const StringName &in_class, const MethodInfo &in_method, bool in_virtual = true, const Vector<String> &in_arg_names = Vector<String>(), bool in_object_core = false);
	static void get_virtual_methods(const StringName &in_class, List<MethodInfo> *in_methods, bool in_no_inheritance = false);
	static void add_extension_class_virtual_method(const StringName &in_class, const NativeExtensionClassVirtualMethodInfo *in_method_info);

	static void bind_integer_constant(const StringName &in_class, const StringName &in_enum, const StringName &in_name_arg, int64_t in_constant, bool in_is_bitfield = false);
	static void get_integer_constant_list(const StringName &in_class, List<String> *in_constants, bool in_no_inheritance = false);
	static int64_t get_integer_constant(const StringName &in_class, const StringName &in_name_arg, bool *in_success_arg = nullptr);
	static bool has_integer_constant(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance = false);

	static StringName get_integer_constant_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance = false);
	static void get_enum_list(const StringName &in_class, List<StringName> *in_enums, bool in_no_inheritance = false);
	static void get_enum_constants(const StringName &in_class, const StringName &in_enum, List<StringName> *in_constants, bool in_no_inheritance = false);
	static bool has_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance = false);
	static bool is_enum_bitfield(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance = false);

	static void set_method_error_return_values(const StringName &in_class, const StringName &in_method, const Vector<Error> &in_values_arg);
	static Vector<Error> get_method_error_return_values(const StringName &in_class, const StringName &in_method);
	static Variant class_get_default_property_value(const StringName &in_class, const StringName &in_property, bool *out_valid = nullptr);

	static void set_class_enabled(const StringName &in_class, bool in_enable);
	static bool is_class_enabled(const StringName &in_class);

	static bool is_class_exposed(const StringName &in_class);
	static bool is_class_reloadable(const StringName &in_class);
	static bool is_class_runtime(const StringName &in_class);

#ifdef TOOLS_ENABLED
	static void add_class_dependency(const StringName &in_class, const StringName &in_dependency);
	static void get_class_dependencies(const StringName &in_class, List<StringName> *out_rependencies);
#endif

	static void add_resource_base_extension(const StringName &in_extension, const StringName &in_class);
	static void get_resource_base_extensions(List<String> *in_extensions);
	static void get_extensions_for_type(const StringName &in_class, List<String> *in_extensions);
	static bool is_resource_extension(const StringName &in_extension);

	static void set_current_api(APIType in_api);
	static APIType get_current_api();
	static void cleanup_defaults();
	static void cleanup();

	static void register_native_struct(const StringName &in_name_arg, const String &in_code_arg, uint64_t in_current_size);
	static void get_native_struct_list(List<StringName> *out_names);
	static String get_native_struct_code(const StringName &in_name_arg);
	static uint64_t get_native_struct_size(const StringName &in_name_arg); // Used for asserting

	static Object *_instantiate_allow_unexposed(const StringName &in_class); // Used to create unexposed classes from NativeExtension, typically for unexposed EditorPlugin.
};

#define BIND_ENUM_VALUE(m_constant) \
	get_class_descriptor_static_mutable().bind_integer_constant_raw(GetTypeInfo<decltype(m_constant)>::enum_qualified_name, #m_constant, static_cast<int64_t>(m_constant), false);
#define BIND_ENUM_CONSTANT_EXT(m_constant, m_bound_name) \
	get_class_descriptor_static_mutable().bind_integer_constant_raw(GetTypeInfo<decltype(m_constant)>::enum_qualified_name, #m_bound_name, static_cast<int64_t>(m_constant));

#define BIND_FLAG_VALUE(m_constant) \
	get_class_descriptor_static_mutable().bind_integer_constant_raw(GetTypeInfo<BitField<decltype(m_constant)>>::enum_qualified_name, #m_constant, static_cast<int64_t>(m_constant), true);
#define BIND_BITFIELD_FLAG_EXT(m_constant, m_bound_name) \
	get_class_descriptor_static_mutable().bind_integer_constant_raw(GetTypeInfo<BitField<decltype(m_constant)>>::enum_qualified_name, #m_bound_name, static_cast<int64_t>(m_constant), true);

#define BIND_CONSTANT(m_constant) \
	get_class_descriptor_static_mutable().bind_integer_constant_raw("", #m_constant, static_cast<int64_t>(m_constant));
#define BIND_CONSTANT_EXT(m_constant, m_bound_name) \
	get_class_descriptor_static_mutable().bind_integer_constant_raw("", #m_bound_name, static_cast<int64_t>(m_constant));

#ifdef DEBUG_ENABLED

#define BIND_METHOD_ERR_RETURN_DOC(m_method, ...) \
	::ClassRegistry::set_method_error_return_values(get_static_class_name(), m_method, Vector<Error>{ __VA_ARGS__ });

#else

#define BIND_METHOD_ERR_RETURN_DOC(m_method, ...)

#endif // DEBUG_ENABLED

#define ORBLIT_REGISTER_CLASS(m_class) \
	if constexpr (ORBLIT_IS_CLASS_ENABLED(m_class)) { \
		::ClassRegistry::register_class<m_class>(); \
	}
#define ORBLIT_REGISTER_VIRTUAL_CLASS(m_class) \
	if constexpr (ORBLIT_IS_CLASS_ENABLED(m_class)) { \
		::ClassRegistry::register_class<m_class>(true); \
	}
#define ORBLIT_REGISTER_ABSTRACT_CLASS(m_class) \
	if constexpr (ORBLIT_IS_CLASS_ENABLED(m_class)) { \
		::ClassRegistry::register_abstract_class<m_class>(); \
	}
#define ORBLIT_REGISTER_INTERNAL_CLASS(m_class) \
	if constexpr (ORBLIT_IS_CLASS_ENABLED(m_class)) { \
		::ClassRegistry::register_internal_class<m_class>(); \
	}
#define ORBLIT_REGISTER_RUNTIME_CLASS(m_class) \
	if constexpr (ORBLIT_IS_CLASS_ENABLED(m_class)) { \
		::ClassRegistry::register_runtime_class<m_class>(); \
	}

#define ORBLIT_REGISTER_NATIVE_STRUCT(m_class, m_code) ClassRegistry::register_native_struct(#m_class, m_code, sizeof(m_class))
