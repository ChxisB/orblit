/**************************************************************************/
/*  object.h                                                              */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/list.h"
#include "core/containers/safe_refcount.h"
#include "core/native_extension/native_extension_interface.gen.h"
#include "core/object/class_descriptor.h"
#include "core/object/method_info.h"
#include "core/object/object_id.h"
#include "core/object/property_info.h"
#include "core/os/mutex.h"
#include "core/os/spin_lock.h"
#include "core/variant/variant.h"

#define ADD_SIGNAL(m_signal) get_class_descriptor_static_mutable().add_signal(m_signal)
#define ADD_PROPERTY(m_property, m_setter, m_getter) ::ClassRegistry::add_property(get_static_class_name(), m_property, StringName(m_setter), StringName(m_getter))
#define ADD_PROPERTYI(m_property, m_setter, m_getter, m_index) ::ClassRegistry::add_property(get_static_class_name(), m_property, StringName(m_setter), StringName(m_getter), m_index)
#define ADD_PROPERTY_DEFAULT(m_property, m_default) ::ClassRegistry::set_property_default_value(get_static_class_name(), m_property, m_default)
#define ADD_GROUP(m_name, m_prefix) ::ClassRegistry::add_property_group(get_static_class_name(), m_name, m_prefix)
#define ADD_GROUP_INDENT(m_name, m_prefix, m_depth) ::ClassRegistry::add_property_group(get_static_class_name(), m_name, m_prefix, m_depth)
#define ADD_SUBGROUP(m_name, m_prefix) ::ClassRegistry::add_property_subgroup(get_static_class_name(), m_name, m_prefix)
#define ADD_SUBGROUP_INDENT(m_name, m_prefix, m_depth) ::ClassRegistry::add_property_subgroup(get_static_class_name(), m_name, m_prefix, m_depth)
#define ADD_LINKED_PROPERTY(m_property, m_linked_property) ::ClassRegistry::add_linked_property(get_static_class_name(), m_property, m_linked_property)

#ifdef TOOLS_ENABLED
#define ADD_CLASS_DEPENDENCY(m_class) ::ClassRegistry::add_class_dependency(get_static_class_name(), m_class)
#else
#define ADD_CLASS_DEPENDENCY(m_class)
#endif

#define ADD_ARRAY_COUNT(m_label, m_count_property, m_count_property_setter, m_count_property_getter, m_prefix) ClassRegistry::add_property_array_count(get_static_class_name(), m_label, m_count_property, StringName(m_count_property_setter), StringName(m_count_property_getter), m_prefix)
#define ADD_ARRAY_COUNT_WITH_USAGE_FLAGS(m_label, m_count_property, m_count_property_setter, m_count_property_getter, m_prefix, m_property_usage_flags) ClassRegistry::add_property_array_count(get_static_class_name(), m_label, m_count_property, StringName(m_count_property_setter), StringName(m_count_property_getter), m_prefix, m_property_usage_flags)
#define ADD_ARRAY(m_array_path, m_prefix) ClassRegistry::add_property_array(get_static_class_name(), m_array_path, m_prefix)

// Helper macro to use with PROPERTY_HINT_ARRAY_TYPE for arrays of specific resources:
// PropertyInfo(Variant::ARRAY, "fallbacks", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("Font")
#define MAKE_RESOURCE_TYPE_HINT(m_type) vformat("%s/%s:%s", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, m_type)

// API used to extend in NativeExtension and other C compatible compiled languages.
class MethodBind;
class NativeExtension;

struct ObjectNativeExtension {
	NativeExtension *library = nullptr;
	ObjectNativeExtension *parent = nullptr;
	List<ObjectNativeExtension *> children;
	StringName parent_class_name;
	StringName class_name;
	bool editor_class = false;
	bool reloadable = false;
	bool is_virtual = false;
	bool is_abstract = false;
	bool is_exposed = true;
#ifdef TOOLS_ENABLED
	bool is_runtime = false;
	bool is_placeholder = false;
#endif
	NativeExtensionClassSet set;
	NativeExtensionClassGet get;
	NativeExtensionClassGetPropertyList get_property_list;
	NativeExtensionClassFreePropertyList2 free_property_list2;
	NativeExtensionClassPropertyCanRevert property_can_revert;
	NativeExtensionClassPropertyGetRevert property_get_revert;
	NativeExtensionClassValidateProperty validate_property;
	NativeExtensionClassNotification2 notification2;
	NativeExtensionClassToString to_string;
	NativeExtensionClassReference reference;
	NativeExtensionClassReference unreference;
	NativeExtensionClassGetRID get_rid;

	void *class_userdata = nullptr;

	NativeExtensionClassCreateInstance3 create_instance3;
	NativeExtensionClassFreeInstance free_instance;
	NativeExtensionClassGetVirtual2 get_virtual2;
	NativeExtensionClassGetVirtualCallData2 get_virtual_call_data2;
	NativeExtensionClassCallVirtualWithData call_virtual_with_data;
	NativeExtensionClassRecreateInstance recreate_instance;

#ifdef TOOLS_ENABLED
	void *tracking_userdata = nullptr;
	void (*track_instance)(void *in_userdata, void *in_instance) = nullptr;
	void (*untrack_instance)(void *in_userdata, void *in_instance) = nullptr;
#endif

	/// A type for this Object extension.
	/// This is not exposed through the NativeExtension API (yet) so it is inferred from above parameters.
	/// The ClassDescriptor's lifetime is (usually) owned by ClassRegistry.
	const ClassDescriptor *class_descriptor = nullptr;
};

#define ORBLIT_VIRTUAL_CALL(m_name, ...) _orblit_virtual_##m_name##_call(__VA_ARGS__)
#define ORBLIT_VIRTUAL_CALL_PTR(m_obj, m_name, ...) m_obj->_orblit_virtual_##m_name##_call(__VA_ARGS__)

#ifdef DEBUG_ENABLED
#define ORBLIT_VIRTUAL_BIND(m_name, ...) ::ClassRegistry::add_virtual_method(get_static_class_name(), _orblit_virtual_##m_name##_get_method_info(), true, sarray(__VA_ARGS__));
#else
#define ORBLIT_VIRTUAL_BIND(m_name, ...)
#endif // DEBUG_ENABLED
#define ORBLIT_VIRTUAL_IS_OVERRIDDEN(m_name) _orblit_virtual_##m_name##_overridden()
#define ORBLIT_VIRTUAL_IS_OVERRIDDEN_PTR(m_obj, m_name) m_obj->_orblit_virtual_##m_name##_overridden()

/*
 * The following is an incomprehensible blob of hacks and workarounds to
 * compensate for many of the fallacies in C++. As a plus, this macro pretty
 * much alone defines the object model.
 */

/// Provides `Object` functionality, such as being able to use `Object::cast_to()`.
/// Use this for `Object` subclasses that are not registered in `ClassRegistry` (use `ORBLIT_CLASS` otherwise).
#define ORBLIT_SOFTCLASS(m_class, m_inherits) \
public: \
	using self_type = m_class; \
	using super_type = m_inherits; \
	static _FORCE_INLINE_ void *get_class_ptr_static() { \
		static int ptr; \
		return &ptr; \
	} \
	virtual bool is_class_ptr(void *in_ptr_arg) const override { \
		return (in_ptr_arg == get_class_ptr_static()) || m_inherits::is_class_ptr(in_ptr_arg); \
	} \
\
protected: \
	_FORCE_INLINE_ bool (Object::*_get_get() const)(const StringName &in_name_arg, Variant &) const { \
		return (bool (Object::*)(const StringName &, Variant &) const) & m_class::_get; \
	} \
	virtual bool _getv(const StringName &in_name_arg, Variant &out_ret) const override { \
		if (m_class::_get_get() != m_inherits::_get_get()) { \
			if (_get(in_name_arg, out_ret)) { \
				return true; \
			} \
		} \
		return m_inherits::_getv(in_name_arg, out_ret); \
	} \
	_FORCE_INLINE_ bool (Object::*_get_set() const)(const StringName &in_name_arg, const Variant &in_property) { \
		return (bool (Object::*)(const StringName &, const Variant &)) & m_class::_set; \
	} \
	virtual bool _setv(const StringName &in_name_arg, const Variant &in_property) override { \
		if (m_inherits::_setv(in_name_arg, in_property)) { \
			return true; \
		} \
		if (m_class::_get_set() != m_inherits::_get_set()) { \
			return _set(in_name_arg, in_property); \
		} \
		return false; \
	} \
	_FORCE_INLINE_ void (Object::*_get_validate_property() const)(PropertyInfo & in_property) const { \
		return (void (Object::*)(PropertyInfo &) const) & m_class::_validate_property; \
	} \
	virtual void _validate_propertyv(PropertyInfo &in_property) const override { \
		m_inherits::_validate_propertyv(in_property); \
		if (m_class::_get_validate_property() != m_inherits::_get_validate_property()) { \
			_validate_property(in_property); \
		} \
	} \
	_FORCE_INLINE_ bool (Object::*_get_property_can_revert() const)(const StringName &in_name_arg) const { \
		return (bool (Object::*)(const StringName &) const) & m_class::_property_can_revert; \
	} \
	virtual bool _property_can_revertv(const StringName &in_name_arg) const override { \
		if (m_class::_get_property_can_revert() != m_inherits::_get_property_can_revert()) { \
			if (_property_can_revert(in_name_arg)) { \
				return true; \
			} \
		} \
		return m_inherits::_property_can_revertv(in_name_arg); \
	} \
	_FORCE_INLINE_ bool (Object::*_get_property_get_revert() const)(const StringName &in_name_arg, Variant &) const { \
		return (bool (Object::*)(const StringName &, Variant &) const) & m_class::_property_get_revert; \
	} \
	virtual bool _property_get_revertv(const StringName &in_name_arg, Variant &out_ret) const override { \
		if (m_class::_get_property_get_revert() != m_inherits::_get_property_get_revert()) { \
			if (_property_get_revert(in_name_arg, out_ret)) { \
				return true; \
			} \
		} \
		return m_inherits::_property_get_revertv(in_name_arg, out_ret); \
	} \
	_FORCE_INLINE_ void (Object::*_get_notification() const)(int) { \
		return (void (Object::*)(int)) & m_class::_notification; \
	} \
	virtual void _notification_forwardv(int in_notification) override { \
		m_inherits::_notification_forwardv(in_notification); \
		if (m_class::_get_notification() != m_inherits::_get_notification()) { \
			_notification(in_notification); \
		} \
	} \
	virtual void _notification_backwardv(int in_notification) override { \
		if (m_class::_get_notification() != m_inherits::_get_notification()) { \
			_notification(in_notification); \
		} \
		m_inherits::_notification_backwardv(in_notification); \
	} \
\
private:

/// Provides `Object` functionality, such as being able to use `Object::cast_to()`, and `ClassRegistry` integration.
/// Use this for `Object` subclasses that are registered in `ClassRegistry` (use `ORBLIT_SOFTCLASS` otherwise).
#define ORBLIT_CLASS(m_class, m_inherits) \
	ORBLIT_SOFTCLASS(m_class, m_inherits) \
private: \
	void operator=(const m_class &in_rval) = delete; \
	friend class ::ClassRegistry; \
\
	static ClassDescriptor &get_class_descriptor_static_mutable() { \
		static ClassDescriptor *class_descriptor = nullptr; \
		/* A local static runs its initializer once and makes other threads wait for it. */ \
		[[maybe_unused]] static const bool created = [] { \
			class_descriptor = heap_new(ClassDescriptor(&super_type::get_class_descriptor_static(), StringName(#m_class))); \
			m_class::autorelease_class_descriptor(&class_descriptor); \
			return true; \
		}(); \
		return *class_descriptor; \
	} \
\
public: \
	virtual const ClassDescriptor &_get_typev() const override { \
		return get_class_descriptor_static(); \
	} \
	static const ClassDescriptor &get_class_descriptor_static() { \
		return get_class_descriptor_static_mutable(); \
	} \
	static const StringName &get_static_class_name() { \
		return get_class_descriptor_static().get_name(); \
	} \
\
protected: \
	_FORCE_INLINE_ static void (*_get_register_members())() { \
		return &m_class::register_members; \
	} \
\
public: \
	static void initialize_class() { \
		/* A local static runs its initializer once and makes other threads wait for it. */ \
		[[maybe_unused]] static const bool initialized = [] { \
			m_inherits::initialize_class(); \
			_add_class_to_registry(get_class_descriptor_static_mutable(), &super_type::get_class_descriptor_static()); \
			get_class_descriptor_static_mutable().initialize(); \
			if (m_class::_get_register_members() != m_inherits::_get_register_members()) { \
				register_members(); \
			} \
			return true; \
		}(); \
	} \
\
protected: \
	virtual void _initialize_classv() override { \
		initialize_class(); \
	} \
	_FORCE_INLINE_ void (Object::*_get_get_property_list() const)(List<PropertyInfo> * in_list_arg) const { \
		return (void (Object::*)(List<PropertyInfo> *) const) & m_class::_get_property_list; \
	} \
	virtual void _get_property_listv(List<PropertyInfo> *in_list_arg, bool in_reversed) const override { \
		if (!in_reversed) { \
			m_inherits::_get_property_listv(in_list_arg, in_reversed); \
		} \
		_get_property_list_inner(in_list_arg, get_static_class_name()); \
		if (m_class::_get_get_property_list() != m_inherits::_get_get_property_list()) { \
			_get_property_list(in_list_arg); \
		} \
		if (in_reversed) { \
			m_inherits::_get_property_listv(in_list_arg, in_reversed); \
		} \
	} \
\
private:

#define OBJ_SAVE_TYPE(m_class) \
public: \
	virtual String get_save_class() const override { \
		return #m_class; \
	} \
\
private:

class ClassRegistry;
class ScriptInstance;

/**
 * Base class for all OBJECT Variant types.
 */
class Object {
public:
	typedef Object self_type;

	enum ConnectFlags {
		CONNECT_DEFERRED = 1,
		CONNECT_PERSIST = 2, // Hint for scene to save this connection.
		CONNECT_ONE_SHOT = 4,
		CONNECT_REFERENCE_COUNTED = 8,
		CONNECT_APPEND_SOURCE_OBJECT = 16,
		CONNECT_INHERITED = 32, // Used in editor builds.
	};

	// Store on each object a bitfield to quickly test whether it is derived from some "key" classes
	// that are commonly tested in performance sensitive code.
	// Ensure unsigned to bitpack.
	enum class AncestralClass : unsigned int {
		REF_COUNTED = 1 << 0,
		NODE = 1 << 1,
		RESOURCE = 1 << 2,
		SCRIPT = 1 << 3,

		CANVAS_ITEM = 1 << 4,
		CONTROL = 1 << 5,
		NODE_2D = 1 << 6,
		COLLISION_OBJECT_2D = 1 << 7,
		AREA_2D = 1 << 8,

		NODE_3D = 1 << 9,
		VISUAL_INSTANCE_3D = 1 << 10,
		GEOMETRY_INSTANCE_3D = 1 << 11,
		COLLISION_OBJECT_3D = 1 << 12,
		PHYSICS_BODY_3D = 1 << 13,
		MESH_INSTANCE_3D = 1 << 14,
	};

	static constexpr AncestralClass static_ancestral_class = (AncestralClass)0;

	struct Connection {
		::Signal signal;
		Callable callable;

		uint32_t flags = 0;
		bool operator<(const Connection &in_conn) const;

		operator Variant() const;

		Connection() {}
		Connection(const Variant &in_variant);
	};

private:
#ifdef DEBUG_ENABLED
	friend struct _ObjectDebugLock;
#endif // DEBUG_ENABLED
	friend struct ObjectSignalLock;
	friend bool predelete_handler(Object *);
	friend void postinitialize_handler(Object *);

	ObjectNativeExtension *_extension = nullptr;
	NativeExtensionClassInstancePtr _extension_instance = nullptr;

	struct SignalData {
		struct Slot {
			int reference_count = 0;
			Connection conn;
			List<Connection>::Element *cE = nullptr;
		};

		MethodInfo user;
		HashMap<Callable, Slot> slot_map;
		bool removable = false;
	};
	mutable Mutex *signal_mutex = nullptr;
	HashMap<StringName, SignalData> signal_map;
	List<Connection> connections;
#ifdef DEBUG_ENABLED
	SafeRefCount _lock_index;
#endif // DEBUG_ENABLED
	ObjectID _instance_id;
	bool _predelete();
	void _initialize();
	void _postinitialize();

	uint32_t _ancestry : 15;

	bool _block_signals : 1;
	bool _can_translate : 1;
	bool _emitting : 1;
	bool _predelete_ok : 1;

public:
	bool _is_queued_for_deletion : 1; // Set to true by Stage::queue_delete().

private:
#ifdef TOOLS_ENABLED
	bool _edited : 1;
	uint32_t _edited_version = 0;
	HashSet<String> editor_section_folding;
#endif
	ScriptInstance *script_instance = nullptr;
	HashMap<StringName, Variant> metadata;
	mutable const ClassDescriptor *_class_descriptor_ptr = nullptr;
	void _reset_class_descriptor() const;

	static ClassDescriptor &get_class_descriptor_static_mutable() {
		static ClassDescriptor *class_descriptor = nullptr;
		// A local static runs its initializer once and makes other threads wait for it.
		[[maybe_unused]] static const bool created = [] {
			class_descriptor = heap_new(ClassDescriptor(nullptr, StringName("Object")));
			autorelease_class_descriptor(&class_descriptor);
			return true;
		}();
		return *class_descriptor;
	}

	void _add_user_signal(const String &in_name_arg, const Array &in_args = Array());
	bool _has_user_signal(const StringName &in_name_arg) const;
	void _remove_user_signal(const StringName &in_name_arg);
	Error _emit_signal(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	TypedArray<Dictionary> _get_signal_list() const;
	TypedArray<Dictionary> _get_signal_connection_list(const StringName &in_signal) const;
	TypedArray<Dictionary> _get_incoming_connections() const;
	void _set_bind(const StringName &in_set_arg, const Variant &in_value);
	Variant _get_bind(const StringName &in_name_arg) const;
	void _set_indexed_bind(const EntityPath &in_name_arg, const Variant &in_value);
	Variant _get_indexed_bind(const EntityPath &in_name_arg) const;
	int _get_method_argument_count_bind(const StringName &in_name_arg) const;

	_FORCE_INLINE_ void _construct_object(bool in_reference);

	friend class RefCounted;

	BinaryMutex _instance_binding_mutex;
	struct InstanceBinding {
		void *binding = nullptr;
		void *token = nullptr;
		NativeExtensionInstanceBindingFreeCallback free_callback = nullptr;
		NativeExtensionInstanceBindingReferenceCallback reference_callback = nullptr;
	};
	InstanceBinding *_instance_bindings = nullptr;
	uint32_t _instance_binding_count = 0;

	Object(bool in_reference);

protected:
	StringName _translation_domain;

	_FORCE_INLINE_ bool _instance_binding_reference(bool in_reference) {
		bool can_die = true;
		if (_instance_bindings) {
			MutexLock instance_binding_lock(_instance_binding_mutex);
			for (uint32_t i = 0; i < _instance_binding_count; i++) {
				if (_instance_bindings[i].reference_callback) {
					if (!_instance_bindings[i].reference_callback(_instance_bindings[i].token, _instance_bindings[i].binding, in_reference)) {
						can_die = false;
					}
				}
			}
		}
		return can_die;
	}

	// Used in orblit_virtual.gen.h
	void _orblit_virtual_init_method_ptr(uint32_t in_method_hash, void *&out_fn_ptr, const StringName &in_fn_name) const;

	friend class NativeExtensionMethodBind;
	_ALWAYS_INLINE_ const ObjectNativeExtension *_get_extension() const { return _extension; }
	_ALWAYS_INLINE_ NativeExtensionClassInstancePtr _get_extension_instance() const { return _extension_instance; }
	virtual void _initialize_classv() { initialize_class(); }
	virtual bool _setv(const StringName &in_name_arg, const Variant &in_property) { return false; }
	virtual bool _getv(const StringName &in_name_arg, Variant &out_property) const { return false; }
	virtual void _get_property_listv(List<PropertyInfo> *in_list_arg, bool in_reversed) const {}
	virtual void _validate_propertyv(PropertyInfo &in_property) const {}
	virtual bool _property_can_revertv(const StringName &in_name_arg) const { return false; }
	virtual bool _property_get_revertv(const StringName &in_name_arg, Variant &out_property) const { return false; }

	void _notification_forward(int in_notification);
	void _notification_backward(int in_notification);
	virtual void _notification_forwardv(int in_notification) {}
	virtual void _notification_backwardv(int in_notification) {}
	virtual String _to_string();

	static void register_members();
	bool _set(const StringName &in_name_arg, const Variant &in_property) { return false; }
	bool _get(const StringName &in_name_arg, Variant &out_property) const { return false; }
	void _get_property_list(List<PropertyInfo> *in_list_arg) const {}
	void _validate_property(PropertyInfo &in_property) const {}
	bool _property_can_revert(const StringName &in_name_arg) const { return false; }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return false; }
	void _notification(int in_notification) {}

	// Out-lined helper function to save on binary space.
	_NO_INLINE_ void _get_property_list_inner(List<PropertyInfo> *in_list_arg, const StringName &in_class_name) const;

	_FORCE_INLINE_ static void (*_get_register_members())() {
		return &Object::register_members;
	}
	_FORCE_INLINE_ bool (Object::*_get_get() const)(const StringName &in_name_arg, Variant &out_ret) const {
		return &Object::_get;
	}
	_FORCE_INLINE_ bool (Object::*_get_set() const)(const StringName &in_name_arg, const Variant &in_property) {
		return &Object::_set;
	}
	_FORCE_INLINE_ void (Object::*_get_get_property_list() const)(List<PropertyInfo> *in_list_arg) const {
		return &Object::_get_property_list;
	}
	_FORCE_INLINE_ void (Object::*_get_validate_property() const)(PropertyInfo &in_property) const {
		return &Object::_validate_property;
	}
	_FORCE_INLINE_ bool (Object::*_get_property_can_revert() const)(const StringName &in_name_arg) const {
		return &Object::_property_can_revert;
	}
	_FORCE_INLINE_ bool (Object::*_get_property_get_revert() const)(const StringName &in_name_arg, Variant &) const {
		return &Object::_property_get_revert;
	}
	_FORCE_INLINE_ void (Object::*_get_notification() const)(int) {
		return &Object::_notification;
	}

	Variant _call_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	Variant _call_deferred_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	static void autorelease_class_descriptor(ClassDescriptor **out_type_arg);

	virtual const ClassDescriptor &_get_typev() const { return get_class_descriptor_static(); }

	TypedArray<StringName> _get_meta_list_bind() const;
	TypedArray<Dictionary> _get_property_list_bind() const;
	TypedArray<Dictionary> _get_method_list_bind() const;

	void _clear_internal_resource_paths(const Variant &in_var_arg);

	friend class ::ClassRegistry;
	friend class PlaceholderExtensionInstance;

	static void _add_class_to_registry(ClassDescriptor &in_class, const ClassDescriptor *in_inherits);
	static void _get_property_list_from_registry(const StringName &in_class, List<PropertyInfo> *in_list_arg, bool in_no_inheritance, const Object *in_validator);

	bool _disconnect(const StringName &in_signal, const Callable &in_callable, bool in_force = false);
	void _define_ancestry(AncestralClass in_class) { _ancestry |= (uint32_t)in_class; }
	// Prefer using derives_from.
	bool _has_ancestry(AncestralClass in_class) const { return _ancestry & (uint32_t)in_class; }

	virtual bool _uses_signal_mutex() const;

	// Internal helper to get the current locale, taking into account the translation domain.
	String _get_locale() const;

#ifdef TOOLS_ENABLED
	struct VirtualMethodTracker {
		void **method;
		VirtualMethodTracker *next;
	};

	mutable VirtualMethodTracker *virtual_method_list = nullptr;
#endif

public: // Should be protected, but bug in clang++.
	static void initialize_class();
	_FORCE_INLINE_ static void register_custom_data_to_otdb() {}

public:
	void notify_property_list_changed();

	static void *get_class_ptr_static() {
		static int ptr;
		return &ptr;
	}

	void detach_from_registry();
	_FORCE_INLINE_ ObjectID get_instance_id() const { return _instance_id; }

	template <typename T, typename O>
	static T *cast_to(O *in_object) {
		// This is like dynamic_cast, but faster.
		// The reason is that we can assume no virtual and multiple inheritance.
		return in_object && in_object->template derives_from<T, O>() ? static_cast<T *>(in_object) : nullptr;
	}

	template <typename T, typename O>
	static const T *cast_to(const O *in_object) {
		return in_object && in_object->template derives_from<T, O>() ? static_cast<const T *>(in_object) : nullptr;
	}

	// cast_to versions for types that implicitly convert to Object.
	template <typename T>
	static T *cast_to(Object *in_object) {
		return in_object && in_object->template derives_from<T, Object>() ? static_cast<T *>(in_object) : nullptr;
	}

	template <typename T>
	static const T *cast_to(const Object *in_object) {
		return in_object && in_object->template derives_from<T, Object>() ? static_cast<const T *>(in_object) : nullptr;
	}

	enum {
		NOTIFICATION_POSTINITIALIZE = 0,
		NOTIFICATION_PREDELETE = 1,
		NOTIFICATION_EXTENSION_RELOADED = 2,
		// Internal notification to send after NOTIFICATION_PREDELETE, not bound to scripting.
		NOTIFICATION_PREDELETE_CLEANUP = 3,
	};

	/* TYPE API */
	static const ClassDescriptor &get_class_descriptor_static() { return get_class_descriptor_static_mutable(); }

	const ClassDescriptor &get_class_descriptor() const;

	static const StringName &get_static_class_name() { return get_class_descriptor_static().get_name(); }

	_FORCE_INLINE_ String get_class() const { return get_class_name(); }

	virtual String get_save_class() const { return get_class(); } //class stored when saving

	bool is_class(const StringName &in_class) const;
	virtual bool is_class_ptr(void *in_ptr_arg) const { return get_class_ptr_static() == in_ptr_arg; }

	template <typename T, typename O>
	bool derives_from() const;

	const StringName &get_class_name() const;

	StringName get_class_name_for_extension(const NativeExtension *in_library) const;

	/* IAPI */

	void set(const StringName &in_name_arg, const Variant &in_value, bool *out_valid = nullptr);
	Variant get(const StringName &in_name_arg, bool *out_valid = nullptr) const;
	/// Like set/get but only uses the internal path. Used from ClassRegistry::set_property and for script optimization.
	bool set_native(const StringName &in_name_arg, const Variant &in_value, bool *out_valid = nullptr);
	bool get_native(const StringName &in_name_arg, Variant &out_value_arg, bool *out_valid = nullptr) const;

	void set_indexed(const Vector<StringName> &in_names, const Variant &in_value, bool *out_valid = nullptr);
	Variant get_indexed(const Vector<StringName> &in_names, bool *out_valid = nullptr) const;

	void get_property_list(List<PropertyInfo> *in_list_arg, bool in_reversed = false) const;
	void validate_property(PropertyInfo &in_property) const;
	bool property_can_revert(const StringName &in_name_arg) const;
	Variant property_get_revert(const StringName &in_name_arg) const;

	bool has_method(const StringName &in_method) const;
	int get_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const;
	void get_method_list(List<MethodInfo> *in_list_arg) const;
	Variant callv(const StringName &in_method, const Array &in_args);
	virtual Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	virtual Variant call_const(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	template <typename... VarArgs>
	Variant call(const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		Callable::CallError cerr;
		const Variant ret = callp(in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args), cerr);
		return (cerr.error == Callable::CallError::CALL_OK) ? ret : Variant();
	}

	// Depending on the boolean, we call either the virtual function _notification_backward or _notification_forward.
	// - Forward calls subclasses in descending order (e.g. Object -> Entity -> Entity3D -> extension -> script).
	//   Backward calls subclasses in descending order (e.g. script -> extension -> Entity3D -> Entity -> Object).
	_FORCE_INLINE_ void notification(int in_notification, bool in_reversed = false) {
		if (in_reversed) {
			_notification_backward(in_notification);
		} else {
			_notification_forward(in_notification);
		}
	}

	String to_string();

	// Used mainly by script, get and set all INCLUDING string.
	virtual Variant getvar(const Variant &in_key, bool *out_valid = nullptr) const;
	virtual void setvar(const Variant &in_key, const Variant &in_value, bool *out_valid = nullptr);

	/* SCRIPT */

// When in debug, some non-virtual functions can be overridden.
#ifdef DEBUG_ENABLED
#define DEBUG_VIRTUAL virtual
#else
#define DEBUG_VIRTUAL
#endif // DEBUG_ENABLED

	DEBUG_VIRTUAL void set_script(const Variant &in_script);
	DEBUG_VIRTUAL Variant get_script() const;

	DEBUG_VIRTUAL bool has_meta(const StringName &in_name_arg) const;
	DEBUG_VIRTUAL void set_meta(const StringName &in_name_arg, const Variant &in_value);
	DEBUG_VIRTUAL void remove_meta(const StringName &in_name_arg);
	DEBUG_VIRTUAL Variant get_meta(const StringName &in_name_arg, const Variant &in_default = Variant()) const;
	DEBUG_VIRTUAL void get_meta_list(List<StringName> *in_list_arg) const;
	DEBUG_VIRTUAL void merge_meta_from(const Object *in_src);

#ifdef TOOLS_ENABLED
	void set_edited(bool in_edited);
	bool is_edited() const;
	// This function is used to check when something changed beyond a point, it's used mainly for generating previews.
	uint32_t get_edited_version() const;
#endif

	void set_script_instance(ScriptInstance *in_instance);
	_FORCE_INLINE_ ScriptInstance *get_script_instance() const { return script_instance; }

	void add_user_signal(const MethodInfo &in_signal);

	template <typename... VarArgs>
	Error emit_signal(const StringName &in_name_arg, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		return emit_signalp(in_name_arg, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	DEBUG_VIRTUAL Error emit_signalp(const StringName &in_name_arg, const Variant **in_args, int in_argcount);
	DEBUG_VIRTUAL bool has_signal(const StringName &in_name_arg) const;
	DEBUG_VIRTUAL void get_signal_list(List<MethodInfo> *in_signals) const;
	DEBUG_VIRTUAL void get_signal_connection_list(const StringName &in_signal, List<Connection> *in_connections) const;
	DEBUG_VIRTUAL void get_all_signal_connections(List<Connection> *in_connections) const;
	DEBUG_VIRTUAL int get_persistent_signal_connection_count() const;
	DEBUG_VIRTUAL uint32_t get_signal_connection_flags(const StringName &in_name_arg, const Callable &in_callable) const;
	DEBUG_VIRTUAL void get_signals_connected_to_this(List<Connection> *in_connections) const;

	DEBUG_VIRTUAL Error connect(const StringName &in_signal, const Callable &in_callable, uint32_t in_flags_arg = 0);
	DEBUG_VIRTUAL void disconnect(const StringName &in_signal, const Callable &in_callable);
	DEBUG_VIRTUAL bool is_connected(const StringName &in_signal, const Callable &in_callable) const;
	DEBUG_VIRTUAL bool has_connections(const StringName &in_signal) const;

	void call_deferredp(const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error = false);
	template <typename... VarArgs>
	void call_deferred(const StringName &in_name_arg, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		return call_deferredp(in_name_arg, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	void set_deferred(const StringName &in_property, const Variant &in_value);

	void set_block_signals(bool in_block_arg);
	bool is_blocking_signals() const;

	Variant::Type get_static_property_type(const StringName &in_property, bool *out_valid = nullptr) const;
	Variant::Type get_static_property_type_indexed(const Vector<StringName> &in_path, bool *out_valid = nullptr) const;

	// Translate message (internationalization).
	String tr(const StringName &in_message, const StringName &in_context_arg = "") const;
	String tr_n(const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg = "") const;

	bool is_queued_for_deletion() const;

	_FORCE_INLINE_ void set_message_translation(bool in_enable) { _can_translate = in_enable; }
	_FORCE_INLINE_ bool can_translate_messages() const { return _can_translate; }

	virtual StringName get_translation_domain() const;
	virtual void set_translation_domain(const StringName &in_domain);

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const;
	void editor_set_section_unfold(const String &in_section, bool in_unfolded, bool in_initializing = false);
	bool editor_is_section_unfolded(const String &in_section);
	const HashSet<String> &editor_get_section_folding() const { return editor_section_folding; }
	void editor_clear_section_folding() { editor_section_folding.clear(); }
#endif

	// Used by script languages to store binding data.
	void *get_instance_binding(void *in_token, const NativeExtensionInstanceBindingCallbacks *in_callbacks);
	// Used on creation by binding only.
	void set_instance_binding(void *in_token, void *in_binding, const NativeExtensionInstanceBindingCallbacks *in_callbacks);
	bool has_instance_binding(void *in_token);
	void free_instance_binding(void *in_token);

#ifdef TOOLS_ENABLED
	void clear_internal_extension();
	void reset_internal_extension(ObjectNativeExtension *in_extension);
	bool is_extension_placeholder() const { return _extension && _extension->is_placeholder; }
#endif

	void clear_internal_resource_paths();

	_ALWAYS_INLINE_ bool is_ref_counted() const { return _has_ancestry(AncestralClass::REF_COUNTED); }

	void cancel_free();

	Object();
	virtual ~Object();
};

bool predelete_handler(Object *in_object);
void postinitialize_handler(Object *in_object);

template <typename T, typename O>
bool Object::derives_from() const {
	if constexpr (std::is_base_of_v<T, O>) {
		// We derive statically from T (or are the same class), so casting to it is trivial.
		return true;
	} else {
		static_assert(std::is_base_of_v<Object, O>, "derives_from can only be used with Object subclasses.");
		static_assert(std::is_base_of_v<O, T>, "Cannot cast argument to T because T does not derive from the argument's known class.");
		static_assert(std::is_same_v<std::decay_t<T>, typename T::self_type>, "T must use ORBLIT_CLASS or ORBLIT_SOFTCLASS.");

		// If there is an explicitly set ancestral class on the type, we can use that.
		if constexpr (T::static_ancestral_class != T::super_type::static_ancestral_class) {
			return _has_ancestry(T::static_ancestral_class);
		} else {
			return is_class_ptr(T::get_class_ptr_static());
		}
	}
}

class ObjectRegistry {
// This needs to add up to 63, 1 bit is for reference.
#define OBJECT_REGISTRY_VALIDATOR_BITS 39
#define OBJECT_REGISTRY_VALIDATOR_MASK ((uint64_t(1) << OBJECT_REGISTRY_VALIDATOR_BITS) - 1)
#define OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS 24
#define OBJECT_REGISTRY_SLOT_MAX_COUNT_MASK ((uint64_t(1) << OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS) - 1)
#define OBJECT_REGISTRY_REFERENCE_BIT (uint64_t(1) << (OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS + OBJECT_REGISTRY_VALIDATOR_BITS))

	struct ObjectSlot { // 128 bits per slot.
		uint64_t validator : OBJECT_REGISTRY_VALIDATOR_BITS;
		uint64_t next_free : OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS;
		uint64_t is_ref_counted : 1;
		Object *object = nullptr;
	};

	static SpinLock spin_lock;
	static uint32_t slot_count;
	static uint32_t slot_max;
	static ObjectSlot *object_slots;
	static uint64_t validator_counter;

	friend class Object;
	friend void unregister_core_types();
	static void cleanup();

	static ObjectID add_instance(Object *in_object);
	static void remove_instance(Object *in_object);

	friend void register_core_types();
	static void setup();

public:
	typedef void (*DebugFunc)(Object *in_obj, void *in_user_data);

	_ALWAYS_INLINE_ static Object *get_instance(ObjectID in_instance_id) {
		uint64_t id = in_instance_id;
		uint32_t slot = id & OBJECT_REGISTRY_SLOT_MAX_COUNT_MASK;

		RETURN_VALUE_IF(slot >= slot_max, nullptr); // This should never happen unless RID is corrupted.

		spin_lock.lock();

		uint64_t validator = (id >> OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS) & OBJECT_REGISTRY_VALIDATOR_MASK;

		if (unlikely(object_slots[slot].validator != validator)) {
			spin_lock.unlock();
			return nullptr;
		}

		Object *object = object_slots[slot].object;

		spin_lock.unlock();

		return object;
	}

	template <typename T>
	_ALWAYS_INLINE_ static T *get_instance(ObjectID in_instance_id) {
		return Object::cast_to<T>(get_instance(in_instance_id));
	}

	template <typename T>
	_ALWAYS_INLINE_ static Ref<T> get_ref(ObjectID in_instance_id); // Defined in ref_counted.h

	static void debug_objects(DebugFunc in_func_arg, void *in_user_data);
	static int get_object_count();
};

// Using `RequiredResult<T>` as the return type indicates that null will only be returned in the case of an error.
// This allows NativeExtension language bindings to use the appropriate error handling mechanism for that language
// when null is returned (for example, throwing an exception), rather than simply returning the value.
template <typename T>
class RequiredResult {
	static_assert(!is_fully_defined_v<T> || std::is_base_of_v<Object, T>, "T must be an Object subtype");

public:
	using element_type = T;
	using ptr_type = std::conditional_t<std::is_base_of_v<RefCounted, T>, Ref<T>, T *>;

private:
	ptr_type _value = ptr_type();

public:
	_FORCE_INLINE_ RequiredResult() = default;

	RequiredResult(const RequiredResult &in_other) = default;
	RequiredResult(RequiredResult &&in_other) = default;
	RequiredResult &operator=(const RequiredResult &in_other) = default;
	RequiredResult &operator=(RequiredResult &&in_other) = default;

	_FORCE_INLINE_ RequiredResult(std::nullptr_t) :
			RequiredResult() {}
	_FORCE_INLINE_ RequiredResult &operator=(std::nullptr_t) { _value = nullptr; }

	// These functions should not be called directly, they are only for internal use.
	_FORCE_INLINE_ ptr_type _internal_ptr_dont_use() const { return _value; }
	_FORCE_INLINE_ static RequiredResult<T> _err_return_dont_use() { return RequiredResult<T>(); }

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult(const RequiredResult<T_Other> &in_other) :
			_value(in_other._value) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult &operator=(const RequiredResult<T_Other> &in_other) {
		_value = in_other._value;
		return *this;
	}

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult(T_Other *in_ptr_arg) :
			_value(in_ptr_arg) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult &operator=(T_Other *in_ptr_arg) {
		_value = in_ptr_arg;
		return *this;
	}

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult(const Ref<T_Other> &in_ref) :
			_value(in_ref) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult &operator=(const Ref<T_Other> &in_ref) {
		_value = in_ref;
		return *this;
	}

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult(Ref<T_Other> &&in_ref) :
			_value(std::move(in_ref)) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredResult &operator=(Ref<T_Other> &&in_ref) {
		_value = std::move(in_ref);
		return &this;
	}

	template <typename U = T, std::enable_if_t<std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredResult(const Variant &in_variant) :
			_value(Object::cast_to<T>(in_variant.get_validated_object())) {}
	template <typename U = T, std::enable_if_t<std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredResult &operator=(const Variant &in_variant) {
		_value = Object::cast_to<T>(in_variant.get_validated_object());
		return *this;
	}

	template <typename U = T, std::enable_if_t<!std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredResult(const Variant &in_variant) :
			_value(Object::cast_to<T>(in_variant.operator Object *())) {}
	template <typename U = T, std::enable_if_t<!std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredResult &operator=(const Variant &in_variant) {
		_value = Object::cast_to<T>(in_variant.operator Object *());
		return *this;
	}

	template <typename U = T, std::enable_if_t<std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ T *ptr() const {
		return *_value;
	}

	template <typename U = T, std::enable_if_t<!std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ T *ptr() const {
		return _value;
	}

	_FORCE_INLINE_ operator ptr_type() const {
		return _value;
	}

	template <typename U = T, typename T_Other, std::enable_if_t<std::is_base_of_v<RefCounted, U> && std::is_base_of_v<U, T_Other>, int> = 0>
	_FORCE_INLINE_ operator Ref<T_Other>() const {
		return Ref<T_Other>(_value);
	}

	_FORCE_INLINE_ T *operator*() const {
		return ptr();
	}

	_FORCE_INLINE_ T *operator->() const {
		return ptr();
	}
};

// Using `RequiredParam<T>` as an argument type indicates that passing null as that parameter is an error,
// that will prevent the method from doing its intended function.
// This allows NativeExtension bindings to use language-specific mechanisms to prevent users from passing null,
// because it is never valid to do so.
template <typename T>
class RequiredParam {
	static_assert(!is_fully_defined_v<T> || std::is_base_of_v<Object, T>, "T must be an Object subtype");

public:
	static constexpr bool is_ref = std::is_base_of_v<RefCounted, T>;

	using element_type = T;
	using extracted_type = std::conditional_t<is_ref, const Ref<T> &, T *>;
	using persistent_type = std::conditional_t<is_ref, Ref<T>, T *>;

private:
	T *_value = nullptr;

	_FORCE_INLINE_ RequiredParam() = default;

public:
	// These functions should not be called directly, they are only for internal use.
	_FORCE_INLINE_ extracted_type _internal_ptr_dont_use() const {
		if constexpr (is_ref) {
			// Pretend _value is a Ref, for ease of use with existing `const Ref &` accepting APIs.
			// This only works as long as Ref is internally T *.
			// The double indirection should be optimized away by the compiler.
			static_assert(sizeof(Ref<T>) == sizeof(T *));
			return *((const Ref<T> *)&_value);
		} else {
			return _value;
		}
	}
	_FORCE_INLINE_ bool _is_null_dont_use() const { return _value == nullptr; }
	_FORCE_INLINE_ static RequiredParam<T> _err_return_dont_use() { return RequiredParam<T>(); }

	// Prevent erroneously assigning null values by explicitly removing nullptr constructor/assignment.
	RequiredParam(std::nullptr_t) = delete;
	RequiredParam &operator=(std::nullptr_t) = delete;

	RequiredParam(const RequiredParam &in_other) = default;
	RequiredParam(RequiredParam &&in_other) = default;
	RequiredParam &operator=(const RequiredParam &in_other) = default;
	RequiredParam &operator=(RequiredParam &&in_other) = default;

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam(const RequiredParam<T_Other> &in_other) :
			_value(in_other._internal_ptr_dont_use()) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam &operator=(const RequiredParam<T_Other> &in_other) {
		_value = in_other._internal_ptr_dont_use();
		return *this;
	}

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam(const RequiredResult<T_Other> &in_other) :
			_value(in_other.ptr()) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam &operator=(const RequiredResult<T_Other> &in_other) {
		_value = in_other.ptr();
		return *this;
	}

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam(T_Other *in_ptr_arg) :
			_value(in_ptr_arg) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam &operator=(T_Other *in_ptr_arg) {
		_value = in_ptr_arg;
		return *this;
	}

	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam(const Ref<T_Other> &in_ref) :
			_value(*in_ref) {}
	template <typename T_Other, std::enable_if_t<std::is_base_of_v<T, T_Other>, int> = 0>
	_FORCE_INLINE_ RequiredParam &operator=(const Ref<T_Other> &in_ref) {
		_value = *in_ref;
		return *this;
	}

	template <typename U = T, std::enable_if_t<std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredParam(const Variant &in_variant) :
			_value(Object::cast_to<T>(in_variant.get_validated_object())) {}
	template <typename U = T, std::enable_if_t<std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredParam &operator=(const Variant &in_variant) {
		_value = Object::cast_to<T>(in_variant.get_validated_object());
		return *this;
	}

	template <typename U = T, std::enable_if_t<!std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredParam(const Variant &in_variant) :
			_value(Object::cast_to<T>(in_variant.get_validated_object())) {}
	template <typename U = T, std::enable_if_t<!std::is_base_of_v<RefCounted, U>, int> = 0>
	_FORCE_INLINE_ RequiredParam &operator=(const Variant &in_variant) {
		_value = Object::cast_to<T>(in_variant.get_validated_object());
		return *this;
	}
};

#define TMPL_EXTRACT_PARAM_OR_FAIL(m_name, m_param, m_retval, m_msg, m_editor) \
	if (unlikely(m_param._is_null_dont_use())) { \
		_err_print_error(FUNCTION_STR, __FILE__, __LINE__, "Required object \"" _STR(m_param) "\" is null.", m_msg, m_editor); \
		return m_retval; \
	} \
	typename std::decay_t<decltype(m_param)>::extracted_type m_name = m_param._internal_ptr_dont_use(); \
	static_assert(true)

// These macros are equivalent to the RETURN_IF_NULL*() family of macros, only for RequiredParam<T> instead of raw pointers.
#define EXTRACT_PARAM_OR_FAIL(m_name, m_param) TMPL_EXTRACT_PARAM_OR_FAIL(m_name, m_param, void(), "", false)
#define EXTRACT_PARAM_OR_FAIL_MSG(m_name, m_param, m_msg) TMPL_EXTRACT_PARAM_OR_FAIL(m_name, m_param, void(), m_msg, false)
#define EXTRACT_PARAM_OR_FAIL_EDMSG(m_name, m_param, m_msg) TMPL_EXTRACT_PARAM_OR_FAIL(m_name, m_param, void(), m_msg, true)
#define EXTRACT_PARAM_OR_FAIL_V(m_name, m_param, m_retval) TMPL_EXTRACT_PARAM_OR_FAIL(m_name, m_param, m_retval, "", false)
#define EXTRACT_PARAM_OR_FAIL_V_MSG(m_name, m_param, m_retval, m_msg) TMPL_EXTRACT_PARAM_OR_FAIL(m_name, m_param, m_retval, m_msg, false)
#define EXTRACT_PARAM_OR_FAIL_V_EDMSG(m_name, m_param, m_retval, m_msg) TMPL_EXTRACT_PARAM_OR_FAIL(m_name, m_param, m_retval, m_msg, true)
