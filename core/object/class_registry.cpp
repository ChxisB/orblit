/**************************************************************************/
/*  class_registry.cpp                                                    */

#include "class_registry.h"

#include "core/config/engine.h"
#include "core/containers/sort_array.h"
#include "core/object/ref_counted.h"
#include "core/version.h"

#define RETURN_IF_NO_CLASS(m_type, m_class) RETURN_IF_NULL_MSG(m_type, vformat("Cannot get class \"%s\".", m_class))

#ifdef DEBUG_ENABLED

MethodDefinition D_METHODP(const char *in_name_arg, const char *const **in_args, uint32_t in_argcount) {
	MethodDefinition md;
	md.name = StringName(in_name_arg);
	md.args.resize(in_argcount);
	for (uint32_t i = 0; i < in_argcount; i++) {
		md.args.write[i] = StringName(*in_args[i]);
	}
	return md;
}

#endif // DEBUG_ENABLED

ClassRegistry::APIType ClassRegistry::current_api = API_CORE;
HashMap<ClassRegistry::APIType, uint32_t> ClassRegistry::api_hashes_cache;

void ClassRegistry::set_current_api(APIType in_api) {
	ASSERT_IN_DEV_BUILD(!api_hashes_cache.has(in_api)); // This API type may not be suitable for caching of hash if it can change later.
	current_api = in_api;
}

ClassRegistry::APIType ClassRegistry::get_current_api() {
	return current_api;
}

HashMap<StringName, ClassRegistry::ClassInfo> ClassRegistry::classes;
HashMap<StringName, StringName> ClassRegistry::resource_base_extensions;

#ifdef TOOLS_ENABLED
HashMap<StringName, ObjectNativeExtension> ClassRegistry::placeholder_extensions;

class PlaceholderExtensionInstance {
	StringName class_name;
	HashMap<StringName, Variant> properties;

	// Checks if a property is from a runtime class, and not a non-runtime base class.
	bool is_runtime_property(const StringName &in_property_name) {
		StringName current_class_name = class_name;

		while (ClassRegistry::is_class_runtime(current_class_name)) {
			if (ClassRegistry::has_property(current_class_name, in_property_name, true)) {
				return true;
			}

			current_class_name = ClassRegistry::get_parent_class(current_class_name);
		}

		return false;
	}

public:
	PlaceholderExtensionInstance(const StringName &in_class_name) {
		class_name = in_class_name;
	}

	void set(const StringName &in_name_arg, const Variant &in_value, bool &out_valid) {
		out_valid = is_runtime_property(in_name_arg);
		if (out_valid) {
			properties[in_name_arg] = in_value;
		}
	}

	Variant get(const StringName &in_name_arg, bool &out_valid) {
		const Variant *value = properties.getptr(in_name_arg);
		Variant ret;

		if (value) {
			ret = *value;
			out_valid = true;
		} else {
			out_valid = is_runtime_property(in_name_arg);
			if (out_valid) {
				ret = ClassRegistry::class_get_default_property_value(class_name, in_name_arg);
			}
		}

		return ret;
	}

	static NativeExtensionBool placeholder_instance_set(NativeExtensionClassInstancePtr in_instance, NativeExtensionConstStringNamePtr in_name_arg, NativeExtensionConstVariantPtr in_value) {
		PlaceholderExtensionInstance *self = (PlaceholderExtensionInstance *)in_instance;
		const StringName &name = *(StringName *)in_name_arg;
		const Variant &value = *(const Variant *)in_value;

		bool valid = false;
		self->set(name, value, valid);

		return valid;
	}

	static NativeExtensionBool placeholder_instance_get(NativeExtensionClassInstancePtr in_instance, NativeExtensionConstStringNamePtr in_name_arg, NativeExtensionVariantPtr out_ret) {
		PlaceholderExtensionInstance *self = (PlaceholderExtensionInstance *)in_instance;
		const StringName &name = *(StringName *)in_name_arg;
		Variant *value = (Variant *)out_ret;

		bool valid = false;
		*value = self->get(name, valid);

		return valid;
	}

	static const NativeExtensionPropertyInfo *placeholder_instance_get_property_list(NativeExtensionClassInstancePtr in_instance, uint32_t *out_count) {
		*out_count = 0;
		return nullptr;
	}

	static void placeholder_instance_free_property_list(NativeExtensionClassInstancePtr in_instance, const NativeExtensionPropertyInfo *in_list_arg, uint32_t in_count) {
	}

	static NativeExtensionBool placeholder_instance_property_can_revert(NativeExtensionClassInstancePtr in_instance, NativeExtensionConstStringNamePtr in_name_arg) {
		return false;
	}

	static NativeExtensionBool placeholder_instance_property_get_revert(NativeExtensionClassInstancePtr in_instance, NativeExtensionConstStringNamePtr in_name_arg, NativeExtensionVariantPtr out_ret) {
		return false;
	}

	static NativeExtensionBool placeholder_instance_validate_property(NativeExtensionClassInstancePtr in_instance, NativeExtensionPropertyInfo *in_property) {
		return false;
	}

	static void placeholder_instance_notification(NativeExtensionClassInstancePtr in_instance, int32_t in_what, NativeExtensionBool in_reversed) {
	}

	static void placeholder_instance_to_string(NativeExtensionClassInstancePtr in_instance, NativeExtensionBool *out_is_valid, NativeExtensionStringPtr in_out_arg) {
		*out_is_valid = true;
	}

	static void placeholder_instance_reference(NativeExtensionClassInstancePtr in_instance) {
	}

	static void placeholder_instance_unreference(NativeExtensionClassInstancePtr in_instance) {
	}

	static uint64_t placeholder_instance_get_rid(NativeExtensionClassInstancePtr in_instance) {
		return 0;
	}

	static NativeExtensionObjectPtr placeholder_class_create_instance(void *in_class_userdata, NativeExtensionBool in_notify_postinitialize) {
		ClassRegistry::ClassInfo *ti = (ClassRegistry::ClassInfo *)in_class_userdata;

		// Find the closest native parent, that isn't a runtime class.
		ClassRegistry::ClassInfo *native_parent = ti->inherits_ptr;
		while (native_parent->native_extension || native_parent->is_runtime) {
			native_parent = native_parent->inherits_ptr;
		}
		RETURN_VALUE_IF_NULL(native_parent->creation_func, nullptr);

		// Construct a placeholder.
		Object *obj = native_parent->creation_func(static_cast<bool>(in_notify_postinitialize));

		// Classes descending from RefCounted are expected to be returned with a refcount of 1.
		if (RefCounted *ref_counted = Object::cast_to<RefCounted>(obj)) {
			ref_counted->init_ref();
		}

		// ClassRegistry::set_object_extension_instance() won't be called for placeholders.
		// We need need to make sure that all the things it would have done (even if
		// done in a different way to support placeholders) will also be done here.

		obj->_extension = ClassRegistry::get_placeholder_extension(ti->class_descriptor->get_name());
		obj->_extension_instance = heap_new(PlaceholderExtensionInstance(ti->class_descriptor->get_name()));

		obj->_reset_class_descriptor();

#ifdef TOOLS_ENABLED
		if (obj->_extension->track_instance) {
			obj->_extension->track_instance(obj->_extension->tracking_userdata, obj);
		}
#endif

		return obj;
	}

	static NativeExtensionObjectPtr placeholder_class_recreate_instance(void *in_class_userdata, NativeExtensionObjectPtr in_object) {
		ClassRegistry::ClassInfo *ti = (ClassRegistry::ClassInfo *)in_class_userdata;
		return heap_new(PlaceholderExtensionInstance(ti->class_descriptor->get_name()));
	}

	static void placeholder_class_free_instance(void *in_class_userdata, NativeExtensionClassInstancePtr in_instance) {
		PlaceholderExtensionInstance *instance = (PlaceholderExtensionInstance *)in_instance;
		heap_delete(instance);
	}

	static NativeExtensionClassCallVirtual placeholder_class_get_virtual(void *in_class_userdata, NativeExtensionConstStringNamePtr in_name_arg, uint32_t in_hash) {
		return nullptr;
	}
};
#endif

bool ClassRegistry::_is_parent_class(const StringName &in_class, const StringName &in_inherits) {
	const ClassInfo *c = classes.getptr(in_class);
	return c ? c->class_descriptor->get_name_hierarchy().has(in_inherits) : false;
}

bool ClassRegistry::is_parent_class(const StringName &in_class, const StringName &in_inherits) {
	Locker::Lock lock(Locker::STATE_READ);

	return _is_parent_class(in_class, in_inherits);
}

// This function only sorts items added by this function.
// If `in_classes` is not empty before calling and a global sort is needed, caller must handle that separately.
void ClassRegistry::get_class_list(LocalVector<StringName> &in_classes) {
	Locker::Lock lock(Locker::STATE_READ);

	if (classes.is_empty()) {
		return;
	}

	in_classes.reserve(in_classes.size() + classes.size());
	for (const KeyValue<StringName, ClassInfo> &cls : classes) {
		in_classes.push_back(cls.key);
	}

	SortArray<StringName, StringName::AlphCompare> sorter;
	sorter.sort(&in_classes[in_classes.size() - classes.size()], classes.size());
}

#ifdef TOOLS_ENABLED
// This function only sorts items added by this function.
// If `in_classes` is not empty before calling and a global sort is needed, caller must handle that separately.
void ClassRegistry::get_extensions_class_list(LocalVector<StringName> &in_classes) {
	Locker::Lock lock(Locker::STATE_READ);

	uint32_t original_size = in_classes.size();

	for (const KeyValue<StringName, ClassInfo> &E : classes) {
		if (E.value.api != API_EXTENSION && E.value.api != API_EDITOR_EXTENSION) {
			continue;
		}
		in_classes.push_back(E.key);
	}

	// Nothing appended.
	if (in_classes.size() == original_size) {
		return;
	}

	SortArray<StringName, StringName::AlphCompare> sorter;
	sorter.sort(&in_classes[original_size], in_classes.size() - original_size);
}

void ClassRegistry::get_extension_class_list(const Ref<NativeExtension> &in_extension, List<StringName> *in_classes) {
	Locker::Lock lock(Locker::STATE_READ);

	for (const KeyValue<StringName, ClassInfo> &E : classes) {
		if (E.value.api != API_EXTENSION && E.value.api != API_EDITOR_EXTENSION) {
			continue;
		}
		if (!E.value.native_extension || E.value.native_extension->library != in_extension.ptr()) {
			continue;
		}
		in_classes->push_back(E.key);
	}

	in_classes->sort_custom<StringName::AlphCompare>();
}
#endif

void ClassRegistry::get_inheriters_from_class(const StringName &in_class, LocalVector<StringName> &in_classes) {
	Locker::Lock lock(Locker::STATE_READ);

	for (const KeyValue<StringName, ClassInfo> &E : classes) {
		if (E.key != in_class && _is_parent_class(E.key, in_class)) {
			in_classes.push_back(E.key);
		}
	}
}

void ClassRegistry::get_direct_inheriters_from_class(const StringName &in_class, List<StringName> *in_classes) {
	Locker::Lock lock(Locker::STATE_READ);

	for (const KeyValue<StringName, ClassInfo> &E : classes) {
		if (E.value.class_descriptor->get_super_type_name() == in_class) {
			in_classes->push_back(E.key);
		}
	}
}

StringName ClassRegistry::get_parent_class_nocheck(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	return ti ? ti->class_descriptor->get_super_type_name() : StringName();
}

bool ClassRegistry::get_inheritance_chain_nocheck(const StringName &in_class, Vector<StringName> &out_result) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	if (!ti) {
		return false;
	}

	out_result.append_array(ti->class_descriptor->get_name_hierarchy());

	return true;
}

StringName ClassRegistry::_get_parent_class(const StringName &in_class) {
	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, StringName(), vformat("Cannot get class '%s'.", String(in_class)));
	return ti->class_descriptor->get_super_type_name();
}

StringName ClassRegistry::get_parent_class(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	return _get_parent_class(in_class);
}

ClassRegistry::APIType ClassRegistry::get_api_type(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);

	RETURN_VALUE_IF_NULL_MSG(ti, API_NONE, vformat("Cannot get class '%s'.", String(in_class)));
	return ti->api;
}

uint32_t ClassRegistry::get_api_hash(APIType in_api) {
#ifdef DEBUG_ENABLED
	Locker::Lock lock(Locker::STATE_WRITE);

	if (api_hashes_cache.has(in_api)) {
		return api_hashes_cache[in_api];
	}

	uint64_t hash = hash_murmur3_one_64(HashMapHasherDefault::hash(ORBLIT_VERSION_FULL_CONFIG));

	List<StringName> class_list;
	for (const KeyValue<StringName, ClassInfo> &E : classes) {
		class_list.push_back(E.key);
	}
	// Must be alphabetically sorted for hash to compute.
	class_list.sort_custom<StringName::AlphCompare>();

	for (const StringName &E : class_list) {
		ClassInfo *t = classes.getptr(E);
		RETURN_VALUE_IF_NULL_MSG(t, 0, vformat("Cannot get class '%s'.", String(E)));
		if (t->api != in_api || !t->exposed) {
			continue;
		}
		hash = hash_murmur3_one_64(t->class_descriptor->get_name().hash(), hash);
		hash = hash_murmur3_one_64(t->class_descriptor->get_super_type_name().hash(), hash);

		LocalVector<StringName> methods;
		LocalVector<StringName> constants;
		LocalVector<StringName> signals;
		LocalVector<StringName> setgets;

		for (const KeyValue<StringName, ClassDescriptor::Member> &kv : t->class_descriptor->members(true)) {
			if (kv.value.type == ClassDescriptor::Member::Type::METHOD) {
				String name = kv.key.string();

				CONTINUE_IF(name.is_empty());

				if (name[0] == '_') {
					continue; // Ignore non-virtual methods that start with an underscore
				}

				methods.push_back(kv.key);
			} else if (kv.value.type == ClassDescriptor::Member::Type::INTEGER_CONSTANT) {
				constants.push_back(kv.key);
			} else if (kv.value.type == ClassDescriptor::Member::Type::SIGNAL) {
				signals.push_back(kv.key);
			} else if (kv.value.type == ClassDescriptor::Member::Type::PROPERTY) {
				setgets.push_back(kv.key);
			}
		}

		{ //methods
			methods.sort_custom<StringName::AlphCompare>();

			for (const StringName &F : methods) {
				const MethodBind *mb = t->class_descriptor->members(true)[F].payload.method;
				hash = hash_murmur3_one_64(mb->get_name().hash(), hash);
				hash = hash_murmur3_one_64(mb->get_argument_count(), hash);
				hash = hash_murmur3_one_64(mb->get_argument_type(-1), hash); //return

				for (int i = 0; i < mb->get_argument_count(); i++) {
					const PropertyInfo info = mb->get_argument_info(i);
					hash = hash_murmur3_one_64(info.type, hash);
					hash = hash_murmur3_one_64(info.name.hash(), hash);
					hash = hash_murmur3_one_64(info.hint, hash);
					hash = hash_murmur3_one_64(info.hint_string.hash(), hash);
				}

				hash = hash_murmur3_one_64(mb->get_default_argument_count(), hash);

				for (int i = 0; i < mb->get_argument_count(); i++) {
					if (mb->has_default_argument(i)) {
						Variant da = mb->get_default_argument(i);
						hash = hash_murmur3_one_64(da.hash(), hash);
					}
				}

				hash = hash_murmur3_one_64(mb->get_hint_flags(), hash);
			}
		}

		{ //constants
			constants.sort_custom<StringName::AlphCompare>();

			for (const StringName &F : constants) {
				hash = hash_murmur3_one_64(F.hash(), hash);
				hash = hash_murmur3_one_64(uint64_t(t->class_descriptor->members(true)[F].payload.integer_constant.value), hash);
			}
		}

		{ //signals
			signals.sort_custom<StringName::AlphCompare>();

			for (const StringName &F : signals) {
				const MethodInfo &mi = *t->class_descriptor->members(true)[F].payload.signal;
				hash = hash_murmur3_one_64(F.hash(), hash);
				for (const PropertyInfo &pi : mi.arguments) {
					hash = hash_murmur3_one_64(pi.type, hash);
				}
			}
		}

		{
			setgets.sort_custom<StringName::AlphCompare>();

			for (const StringName &F : setgets) {
				const ClassDescriptor::Member &member = t->class_descriptor->members(true)[F];
				const ClassDescriptor::Member::Property &psg = member.payload.property;

				hash = hash_murmur3_one_64(F.hash(), hash);
				hash = hash_murmur3_one_64((psg.setter ? psg.setter->get_name() : StringName()).hash(), hash);
				hash = hash_murmur3_one_64((psg.getter ? psg.getter->get_name() : StringName()).hash(), hash);
			}
		}

		//property list
		for (const PropertyInfo *F : t->class_descriptor->get_ordered_self_properties()) {
			hash = hash_murmur3_one_64(F->name.hash(), hash);
			hash = hash_murmur3_one_64(F->type, hash);
			hash = hash_murmur3_one_64(F->hint, hash);
			hash = hash_murmur3_one_64(F->hint_string.hash(), hash);
			hash = hash_murmur3_one_64(F->usage, hash);
		}
	}

	hash = hash_fmix32(hash);

	// Extension API changes at runtime; let's just not cache them by now.
	if (in_api != API_EXTENSION && in_api != API_EDITOR_EXTENSION) {
		api_hashes_cache[in_api] = hash;
	}

	return hash;
#else
	return 0;
#endif // DEBUG_ENABLED
}

bool ClassRegistry::class_exists(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);
	return classes.has(in_class);
}

Object *ClassRegistry::_instantiate_from_native_extension(ObjectNativeExtension *in_object_native_extension, bool in_notify_postinitialize, bool in_with_refcount) {
	if (in_with_refcount) {
		if (in_object_native_extension->create_instance3 != nullptr) {
			// Caller expects refcount=1, creation func returns with refcount=1. It's a match.
			return (Object *)in_object_native_extension->create_instance3(in_object_native_extension->class_userdata, in_notify_postinitialize);
		}
	} else {
		if (in_object_native_extension->create_instance3 != nullptr) {
			Object *object = (Object *)in_object_native_extension->create_instance3(in_object_native_extension->class_userdata, in_notify_postinitialize);
			if (object != nullptr && object->is_ref_counted()) {
				// Caller expects no refcount, but refcount was already incremented by creation func.
				// Must fall back to RefCounted's refcount_init trick.
				((RefCounted *)object)->deinit_ref();
			}
			return object;
		}
	}

	RETURN_VALUE_AFTER_ERROR_MSG(nullptr, vformat("Internal error; ObjectNativeExtension of %s has neither create_instance2 nor create_instance3.", in_object_native_extension->class_name));
}

Object *ClassRegistry::_instantiate_internal(const StringName &in_class, bool in_require_real_class, bool in_notify_postinitialize, bool in_exposed_only, bool in_with_refcount) {
	ClassInfo *ti;
	{
		Locker::Lock lock(Locker::STATE_READ);
		ti = classes.getptr(in_class);
		RETURN_VALUE_IF_NULL_MSG(ti, nullptr, vformat("Cannot get class '%s'.", String(in_class)));
		RETURN_VALUE_IF_MSG(ti->disabled, nullptr, vformat("Class '%s' is disabled.", String(in_class)));
		if (in_exposed_only) {
			RETURN_VALUE_IF_MSG(!ti->exposed, nullptr, vformat("Class '%s' isn't exposed.", String(in_class)));
		}
		RETURN_VALUE_IF_NULL_MSG(ti->creation_func, nullptr, vformat("Class '%s' or its base class cannot be instantiated.", String(in_class)));
	}

#ifdef TOOLS_ENABLED
	if ((ti->api == API_EDITOR || ti->api == API_EDITOR_EXTENSION) && !Engine::get_singleton()->is_editor_hint()) {
		PRINT_ERROR(vformat("Class '%s' can only be instantiated by editor.", String(in_class)));
		return nullptr;
	}
#endif

#ifdef TOOLS_ENABLED
	// Try to create placeholder.
	if (!in_require_real_class && ti->is_runtime && Engine::get_singleton()->is_editor_hint()) {
		bool can_create_placeholder = false;
		if (ti->native_extension) {
			if (ti->native_extension->create_instance3) {
				can_create_placeholder = true;
			}
		} else if (!ti->inherits_ptr || !ti->inherits_ptr->creation_func) {
			PRINT_ERROR(vformat("Cannot make a placeholder instance of runtime class %s because its parent cannot be constructed.", ti->class_descriptor->get_name()));
		} else {
			can_create_placeholder = true;
		}

		if (can_create_placeholder) {
			ObjectNativeExtension *extension = get_placeholder_extension(ti->class_descriptor->get_name());
			return _instantiate_from_native_extension(extension, in_notify_postinitialize, in_with_refcount);
		}
	}
#endif // TOOLS_ENABLED

	if (ti->native_extension && ti->native_extension->create_instance3) {
		ObjectNativeExtension *extension = ti->native_extension;
		return _instantiate_from_native_extension(extension, in_notify_postinitialize, in_with_refcount);
	} else {
		Object *object = ti->creation_func(in_notify_postinitialize);
		if (in_with_refcount && object != nullptr && object->is_ref_counted()) {
			// creation_func creates the object with an (effective) refcount of 1,
			// so establish the expected refcount=1 now.
			((RefCounted *)object)->init_ref();
		}
		return object;
	}
}

bool ClassRegistry::_can_instantiate(ClassInfo *in_class_info, bool in_exposed_only) {
	if (!in_class_info) {
		return false;
	}

	if (in_exposed_only && !in_class_info->exposed) {
		return false;
	}

	if (in_class_info->disabled || !in_class_info->creation_func) {
		return false;
	}

	if (!in_class_info->native_extension) {
		return true;
	}

	if (in_class_info->native_extension->create_instance3) {
		return true;
	}

	return false;
}

Object *ClassRegistry::instantiate(const StringName &in_class) {
	return _instantiate_internal(in_class);
}

Object *ClassRegistry::instantiate_no_placeholders(const StringName &in_class) {
	return _instantiate_internal(in_class, true);
}

Object *ClassRegistry::instantiate_without_postinitialization(const StringName &in_class) {
	return _instantiate_internal(in_class, true, false);
}

Object *ClassRegistry::instantiate_without_postinitialization_with_refcount(const StringName &in_class) {
	return _instantiate_internal(in_class, true, false, true, true);
}

#ifdef TOOLS_ENABLED
ObjectNativeExtension *ClassRegistry::get_placeholder_extension(const StringName &in_class) {
	ObjectNativeExtension *placeholder_extension = placeholder_extensions.getptr(in_class);
	if (placeholder_extension) {
		return placeholder_extension;
	}

	ClassInfo *ti;
	{
		Locker::Lock lock(Locker::STATE_READ);
		ti = classes.getptr(in_class);
		RETURN_VALUE_IF_NULL_MSG(ti, nullptr, vformat("Cannot get class '%s'.", String(in_class)));
		RETURN_VALUE_IF_MSG(ti->disabled, nullptr, vformat("Class '%s' is disabled.", String(in_class)));
	}

	// Make a "fake" extension to act as a placeholder.
	placeholder_extensions[in_class] = ObjectNativeExtension();
	placeholder_extension = placeholder_extensions.getptr(in_class);

	placeholder_extension->is_runtime = true;
	placeholder_extension->is_placeholder = true;

	if (ti->native_extension) {
		placeholder_extension->library = ti->native_extension->library;
		placeholder_extension->parent = ti->native_extension->parent;
		placeholder_extension->children = ti->native_extension->children;
		placeholder_extension->parent_class_name = ti->native_extension->parent_class_name;
		placeholder_extension->class_name = ti->native_extension->class_name;
		placeholder_extension->editor_class = ti->native_extension->editor_class;
		placeholder_extension->reloadable = ti->native_extension->reloadable;
		placeholder_extension->is_virtual = ti->native_extension->is_virtual;
		placeholder_extension->is_abstract = ti->native_extension->is_abstract;
		placeholder_extension->is_exposed = ti->native_extension->is_exposed;

		placeholder_extension->tracking_userdata = ti->native_extension->tracking_userdata;
		placeholder_extension->track_instance = ti->native_extension->track_instance;
		placeholder_extension->untrack_instance = ti->native_extension->untrack_instance;
	} else {
		placeholder_extension->library = nullptr;
		placeholder_extension->parent = nullptr;
		placeholder_extension->parent_class_name = ti->class_descriptor->get_super_type_name();
		placeholder_extension->class_name = ti->class_descriptor->get_name();
		placeholder_extension->editor_class = ti->api == API_EDITOR;
		placeholder_extension->reloadable = false;
		placeholder_extension->is_virtual = ti->is_virtual;
		placeholder_extension->is_abstract = false;
		placeholder_extension->is_exposed = ti->exposed;
	}

	placeholder_extension->set = &PlaceholderExtensionInstance::placeholder_instance_set;
	placeholder_extension->get = &PlaceholderExtensionInstance::placeholder_instance_get;
	placeholder_extension->get_property_list = &PlaceholderExtensionInstance::placeholder_instance_get_property_list;
	placeholder_extension->free_property_list2 = &PlaceholderExtensionInstance::placeholder_instance_free_property_list;
	placeholder_extension->property_can_revert = &PlaceholderExtensionInstance::placeholder_instance_property_can_revert;
	placeholder_extension->property_get_revert = &PlaceholderExtensionInstance::placeholder_instance_property_get_revert;
	placeholder_extension->validate_property = &PlaceholderExtensionInstance::placeholder_instance_validate_property;
	placeholder_extension->notification2 = &PlaceholderExtensionInstance::placeholder_instance_notification;
	placeholder_extension->to_string = &PlaceholderExtensionInstance::placeholder_instance_to_string;
	placeholder_extension->reference = &PlaceholderExtensionInstance::placeholder_instance_reference;
	placeholder_extension->unreference = &PlaceholderExtensionInstance::placeholder_instance_unreference;
	placeholder_extension->get_rid = &PlaceholderExtensionInstance::placeholder_instance_get_rid;

	placeholder_extension->class_userdata = ti;
	placeholder_extension->create_instance3 = &PlaceholderExtensionInstance::placeholder_class_create_instance;
	placeholder_extension->free_instance = &PlaceholderExtensionInstance::placeholder_class_free_instance;
	placeholder_extension->get_virtual2 = &PlaceholderExtensionInstance::placeholder_class_get_virtual;
	placeholder_extension->get_virtual_call_data2 = nullptr;
	placeholder_extension->call_virtual_with_data = nullptr;
	placeholder_extension->recreate_instance = &PlaceholderExtensionInstance::placeholder_class_recreate_instance;

	placeholder_extension->class_descriptor = ti->class_descriptor;

	return placeholder_extension;
}
#endif

const ClassDescriptor *ClassRegistry::get_class_descriptor(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);
	ClassInfo *type = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL(type, nullptr);
	return type->class_descriptor;
}

void ClassRegistry::set_object_extension_instance(Object *in_object, const StringName &in_class, NativeExtensionClassInstancePtr in_instance) {
	RETURN_IF_NULL(in_object);
	ClassInfo *ti;
	{
		Locker::Lock lock(Locker::STATE_READ);
		ti = classes.getptr(in_class);
		RETURN_IF_NULL_MSG(ti, vformat("Cannot get class '%s'.", String(in_class)));
		RETURN_IF_MSG(ti->disabled, vformat("Class '%s' is disabled.", String(in_class)));
		RETURN_IF_NULL_MSG(ti->native_extension, vformat("Class '%s' has no native extension.", String(in_class)));
	}

	in_object->_extension = ti->native_extension;
	in_object->_extension_instance = in_instance;

	in_object->_reset_class_descriptor();

#ifdef TOOLS_ENABLED
	if (in_object->_extension->track_instance) {
		in_object->_extension->track_instance(in_object->_extension->tracking_userdata, in_object);
	}
#endif
}

bool ClassRegistry::can_instantiate(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, false, vformat("Cannot get class '%s'.", String(in_class)));
#ifdef TOOLS_ENABLED
	if ((ti->api == API_EDITOR || ti->api == API_EDITOR_EXTENSION) && !Engine::get_singleton()->is_editor_hint()) {
		return false;
	}
#endif
	return _can_instantiate(ti);
}

bool ClassRegistry::is_abstract(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, false, vformat("Cannot get class '%s'.", String(in_class)));

	if (ti->creation_func != nullptr) {
		return false;
	}
	if (!ti->native_extension) {
		return true;
	}
	return ti->native_extension->create_instance3 == nullptr;
}

bool ClassRegistry::is_virtual(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, false, vformat("Cannot get class '%s'.", String(in_class)));

#ifdef TOOLS_ENABLED
	if ((ti->api == API_EDITOR || ti->api == API_EDITOR_EXTENSION) && !Engine::get_singleton()->is_editor_hint()) {
		return false;
	}
#endif
	return (_can_instantiate(ti) && ti->is_virtual);
}

bool ClassRegistry::is_native_extension(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);
	ClassInfo *ti = classes.getptr(in_class);
	if (ti) {
		return ti->native_extension;
	}
	return false;
}

void ClassRegistry::_add_class(ClassDescriptor &in_class, const ClassDescriptor *in_inherits) {
	Locker::Lock lock(Locker::STATE_WRITE);

	const StringName &name = in_class.get_name();

	RETURN_IF_MSG(classes.has(name), vformat("Class '%s' already exists.", name));

	classes[name] = ClassInfo();
	ClassInfo &ti = classes[name];
	ti.class_descriptor = &in_class;
	ti.api = current_api;

	if (in_inherits) {
		RETURN_IF(!classes.has(ti.class_descriptor->get_super_type_name())); //it MUST be registered.
		ti.inherits_ptr = &classes[ti.class_descriptor->get_super_type_name()];
	} else {
		ti.inherits_ptr = nullptr;
	}
}

static MethodInfo info_from_bind(const MethodBind *in_method) {
	MethodInfo minfo;
	minfo.name = in_method->get_name();
	minfo.id = in_method->get_method_id();

	for (int i = 0; i < in_method->get_argument_count(); i++) {
		minfo.arguments.push_back(in_method->get_argument_info(i));
	}

	minfo.return_val = in_method->get_return_info();
	minfo.flags = in_method->get_hint_flags();

	for (int i = 0; i < in_method->get_argument_count(); i++) {
		if (in_method->has_default_argument(i)) {
			minfo.default_arguments.push_back(in_method->get_default_argument(i));
		}
	}

	return minfo;
}

void ClassRegistry::get_method_list(const StringName &in_class, List<MethodInfo> *in_methods, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NULL(type);

	do {
		if (type->disabled) {
			type = type->inherits_ptr;
			continue;
		}

		for (const KeyValue<StringName, ClassDescriptor::Member> &kv : type->class_descriptor->members(true)) {
			if (kv.value.type == ClassDescriptor::Member::Type::METHOD) {
				in_methods->push_back(info_from_bind(kv.value.payload.method));
			}
		}
		type = type->inherits_ptr;
	} while (type && !in_no_inheritance);

#ifdef DEBUG_ENABLED
	ClassRegistry::get_virtual_methods(in_class, in_methods, in_no_inheritance);
#endif
}

void ClassRegistry::get_method_list_with_hashes(const StringName &in_class, List<Pair<MethodInfo, uint32_t>> *in_methods, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NULL(type);

	while (type) {
		if (type->disabled) {
			if (in_no_inheritance) {
				break;
			}

			type = type->inherits_ptr;
			continue;
		}
		for (const KeyValue<StringName, ClassDescriptor::Member> &kv : type->class_descriptor->members(true)) {
			if (kv.value.type == ClassDescriptor::Member::Type::METHOD) {
				in_methods->push_back(Pair(info_from_bind(kv.value.payload.method), kv.value.payload.method->get_hash()));
			}
		}
#ifdef DEBUG_ENABLED
		for (const MethodInfo &E : type->virtual_methods) {
			Pair<MethodInfo, uint32_t> pair(E, E.get_method_hash());
			in_methods->push_back(pair);
		}
#endif
		if (in_no_inheritance) {
			break;
		}

		type = type->inherits_ptr;
	}
}

bool ClassRegistry::get_method_info(const StringName &in_class, const StringName &in_method, MethodInfo *out_info_arg, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);

	while (type) {
		if (type->disabled) {
			if (in_no_inheritance) {
				break;
			}

			type = type->inherits_ptr;
			continue;
		}

#ifdef DEBUG_ENABLED
		const ClassDescriptor::Member *member = type->class_descriptor->members(true).getptr(in_method);
		if (member && member->type == ClassDescriptor::Member::Type::METHOD) {
			if (out_info_arg != nullptr) {
				*out_info_arg = info_from_bind(member->payload.method);
			}
			return true;
		} else if (type->virtual_methods_map.has(in_method)) {
			if (out_info_arg) {
				*out_info_arg = type->virtual_methods_map[in_method];
			}
			return true;
		}
#else
		const ClassDescriptor::Member *member = type->class_descriptor->members(true).getptr(in_method);
		if (member && member->type == ClassDescriptor::Member::Type::METHOD) {
			if (out_info_arg) {
				*out_info_arg = info_from_bind(member->payload.method);
			}
			return true;
		}
#endif // DEBUG_ENABLED

		if (in_no_inheritance) {
			break;
		}

		type = type->inherits_ptr;
	}

	return false;
}

const MethodBind *ClassRegistry::get_method(const StringName &in_class, const StringName &in_name_arg) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	if (!type) {
		return nullptr;
	}

	const ClassDescriptor::Member *member = type->class_descriptor->members().getptr(in_name_arg);
	return member && member->type == ClassDescriptor::Member::Type::METHOD ? member->payload.method : nullptr;
}

const MethodBind *ClassRegistry::get_method_by_hash(const StringName &in_class, const StringName &in_name_arg, uint64_t in_hash, bool *out_method_exists) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);

	while (type) {
		const ClassDescriptor::Member *member = type->class_descriptor->members(true).getptr(in_name_arg);
		if (member && member->type == ClassDescriptor::Member::Type::METHOD) {
			if (out_method_exists) {
				*out_method_exists = true;
			}
			if (member->payload.method->get_hash() == in_hash) {
				return member->payload.method;
			}
		}
		type = type->inherits_ptr;
	}
	return nullptr;
}

void ClassRegistry::bind_integer_constant(const StringName &in_class, const StringName &in_enum, const StringName &in_name_arg, int64_t in_constant, bool in_is_bitfield) {
	Locker::Lock lock(Locker::STATE_WRITE);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	type->class_descriptor->bind_integer_constant(in_enum, in_name_arg, in_constant, in_is_bitfield);
}

void ClassRegistry::get_integer_constant_list(const StringName &in_class, List<String> *in_constants, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	for (const KeyValue<StringName, ClassDescriptor::Member> &kv : type->class_descriptor->members(in_no_inheritance)) {
		if (kv.value.type == ClassDescriptor::Member::Type::INTEGER_CONSTANT) {
			in_constants->push_back(kv.key);
		}
	}
}

int64_t ClassRegistry::get_integer_constant(const StringName &in_class, const StringName &in_name_arg, bool *in_success_arg) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	if (type) {
		const ClassDescriptor::Member *member = type->class_descriptor->members().getptr(in_name_arg);
		if (member && member->type == ClassDescriptor::Member::Type::INTEGER_CONSTANT) {
			if (in_success_arg) {
				*in_success_arg = true;
			}
			return member->payload.integer_constant.value;
		}
	}

	if (in_success_arg) {
		*in_success_arg = false;
	}
	return 0;
}

bool ClassRegistry::has_integer_constant(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL(type, false);

	const ClassDescriptor::Member *member = type->class_descriptor->members(in_no_inheritance).getptr(in_name_arg);
	return member && member->type == ClassDescriptor::Member::Type::INTEGER_CONSTANT;
}

StringName ClassRegistry::get_integer_constant_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL(type, StringName());

	const ClassDescriptor::EnumInfo *enum_info = type->class_descriptor->get_integer_constant_enum(in_name_arg, in_no_inheritance);
	return enum_info ? enum_info->name : StringName();
}

void ClassRegistry::get_enum_list(const StringName &in_class, List<StringName> *in_enums, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	if (!type) {
		// TODO This should probably error, but didn't previously.
		// Making this error leads to a few prints during unit tests.
		return;
	}

	for (const KeyValue<StringName, ClassDescriptor::Member> &kv : type->class_descriptor->members(in_no_inheritance)) {
		if (kv.value.type == ClassDescriptor::Member::Type::ENUM) {
			in_enums->push_back(kv.key);
		}
	}
}

void ClassRegistry::get_enum_constants(const StringName &in_class, const StringName &in_enum, List<StringName> *in_constants, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	const ClassDescriptor::Member *member = type->class_descriptor->members(in_no_inheritance).getptr(in_enum);
	RETURN_IF_NULL(member);
	RETURN_IF(member->type != ClassDescriptor::Member::Type::ENUM);

	for (const KeyValue<StringName, int64_t> &kv : member->payload.enum_info->values) {
		in_constants->push_back(kv.key);
	}
}

void ClassRegistry::set_method_error_return_values(const StringName &in_class, const StringName &in_method, const Vector<Error> &in_values_arg) {
#ifdef DEBUG_ENABLED
	Locker::Lock lock(Locker::STATE_WRITE);
	ClassInfo *type = classes.getptr(in_class);

	RETURN_IF_NO_CLASS(type, in_class);

	type->method_error_values[in_method] = in_values_arg;
#endif // DEBUG_ENABLED
}

Vector<Error> ClassRegistry::get_method_error_return_values(const StringName &in_class, const StringName &in_method) {
#ifdef DEBUG_ENABLED
	Locker::Lock lock(Locker::STATE_READ);
	ClassInfo *type = classes.getptr(in_class);

	RETURN_VALUE_IF_NULL(type, Vector<Error>());

	if (!type->method_error_values.has(in_method)) {
		return Vector<Error>();
	}
	return type->method_error_values[in_method];
#else
	return Vector<Error>();
#endif // DEBUG_ENABLED
}

bool ClassRegistry::has_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL(type, false);

	const ClassDescriptor::Member *member = type->class_descriptor->members(in_no_inheritance).getptr(in_name_arg);
	return member && member->type == ClassDescriptor::Member::Type::ENUM;
}

bool ClassRegistry::is_enum_bitfield(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL(type, false);

	const ClassDescriptor::Member *member = type->class_descriptor->members(in_no_inheritance).getptr(in_name_arg);
	// FIXME This fails unexpectedly often. Keeping legacy behavior to silently fail for now.
	if (!member || member->type != ClassDescriptor::Member::Type::ENUM) {
		return false;
	}

	return member->payload.enum_info->is_bitfield;
}

void ClassRegistry::add_signal(const StringName &in_class, const MethodInfo &in_signal) {
	Locker::Lock lock(Locker::STATE_WRITE);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	type->class_descriptor->add_signal(in_signal);
}

void ClassRegistry::get_signal_list(const StringName &in_class, List<MethodInfo> *in_signals, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	for (const KeyValue<StringName, ClassDescriptor::Member> &kv : type->class_descriptor->members(in_no_inheritance)) {
		if (kv.value.type == ClassDescriptor::Member::Type::SIGNAL) {
			in_signals->push_back(*kv.value.payload.signal);
		}
	}
}

bool ClassRegistry::has_signal(const StringName &in_class, const StringName &in_signal, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);
	ClassInfo *type = classes.getptr(in_class);
	if (!type) {
		return false;
	}
	const ClassDescriptor::Member *member = type->class_descriptor->members(in_no_inheritance).getptr(in_signal);
	return member && member->type == ClassDescriptor::Member::Type::SIGNAL;
}

bool ClassRegistry::get_signal(const StringName &in_class, const StringName &in_signal, MethodInfo *out_signal) {
	Locker::Lock lock(Locker::STATE_READ);
	ClassInfo *type = classes.getptr(in_class);
	if (!type) {
		return false;
	}
	const ClassDescriptor::Member *member = type->class_descriptor->members().getptr(in_signal);
	if (!member || member->type != ClassDescriptor::Member::Type::SIGNAL) {
		return false;
	}
	*out_signal = *member->payload.signal;
	return true;
}

void ClassRegistry::add_property_group(const StringName &in_class, const String &in_name_arg, const String &in_prefix, int in_indent_depth) {
	Locker::Lock lock(Locker::STATE_READ); // Doesn't modify ClassRegistry stuff.
	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	String prefix = in_prefix;
	if (in_indent_depth > 0) {
		prefix = vformat("%s,%d", in_prefix, in_indent_depth);
	}

	type->class_descriptor->add_to_ordered_properties(PropertyInfo(Variant::NIL, in_name_arg, PROPERTY_HINT_NONE, prefix, PROPERTY_USAGE_GROUP));
}

void ClassRegistry::add_property_subgroup(const StringName &in_class, const String &in_name_arg, const String &in_prefix, int in_indent_depth) {
	Locker::Lock lock(Locker::STATE_READ); // Doesn't modify ClassRegistry stuff.
	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	String prefix = in_prefix;
	if (in_indent_depth > 0) {
		prefix = vformat("%s,%d", in_prefix, in_indent_depth);
	}

	type->class_descriptor->add_to_ordered_properties(PropertyInfo(Variant::NIL, in_name_arg, PROPERTY_HINT_NONE, prefix, PROPERTY_USAGE_SUBGROUP));
}

void ClassRegistry::add_property_array_count(const StringName &in_class, const String &in_label, const StringName &in_count_property, const StringName &in_count_setter, const StringName &in_count_getter, const String &in_array_element_prefix, uint32_t in_count_usage) {
	add_property(in_class, PropertyInfo(Variant::INT, in_count_property, PROPERTY_HINT_NONE, "", in_count_usage | PROPERTY_USAGE_ARRAY, vformat("%s,%s", in_label, in_array_element_prefix)), in_count_setter, in_count_getter);
}

void ClassRegistry::add_property_array(const StringName &in_class, const StringName &in_path, const String &in_array_element_prefix) {
	Locker::Lock lock(Locker::STATE_READ); // Doesn't modify ClassRegistry stuff.
	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	type->class_descriptor->add_to_ordered_properties(PropertyInfo(Variant::NIL, in_path, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_ARRAY, in_array_element_prefix));
}

// NOTE: For implementation simplicity reasons, this method doesn't allow setters to have optional arguments at the end.
void ClassRegistry::add_property(const StringName &in_class, const PropertyInfo &in_pinfo, const StringName &in_setter, const StringName &in_getter, int in_index) {
	Locker::Lock lock(Locker::STATE_READ); // Doesn't modify ClassRegistry stuff.

	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);
	type->class_descriptor->add_property(in_pinfo, in_setter, in_getter, in_index);
}

void ClassRegistry::set_property_default_value(const StringName &in_class, const StringName &in_name_arg, const Variant &in_default) {
	Locker::Lock lock(Locker::STATE_WRITE);

	if (!default_values.has(in_class)) {
		default_values[in_class] = HashMap<StringName, Variant>();
	}
	default_values[in_class][in_name_arg] = in_default;
}

void ClassRegistry::add_linked_property(const StringName &in_class, const String &in_property, const String &in_linked_property) {
#ifdef TOOLS_ENABLED
	Locker::Lock lock(Locker::STATE_READ); // Doesn't modify ClassRegistry stuff.
	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NO_CLASS(type, in_class);

	const ClassDescriptor::Member *member = type->class_descriptor->members(true).getptr(in_property);
	RETURN_IF_NULL(member);
	RETURN_IF(member->type != ClassDescriptor::Member::Type::PROPERTY);

	const ClassDescriptor::Member *linked_property = type->class_descriptor->members(true).getptr(in_linked_property);
	RETURN_IF_NULL(linked_property);
	RETURN_IF(linked_property->type != ClassDescriptor::Member::Type::PROPERTY);

	if (!type->linked_properties.has(in_property)) {
		type->linked_properties.insert(in_property, List<StringName>());
	}
	type->linked_properties[in_property].push_back(in_linked_property);

#endif
}

void ClassRegistry::get_property_list(const StringName &in_class, List<PropertyInfo> *in_list_arg, bool in_no_inheritance, const Object *in_validator) {
	Locker::Lock lock(Locker::STATE_READ); // Doesn't modify ClassRegistry stuff.

	ClassInfo *type = classes.getptr(in_class);
	ClassInfo *check = type;
	while (check) {
		for (const PropertyInfo *pi : check->class_descriptor->get_ordered_self_properties()) {
			in_list_arg->push_back(*pi);
			if (in_validator) {
				in_validator->validate_property(in_list_arg->back()->get());
			}
		}

		if (in_no_inheritance) {
			return;
		}
		check = check->inherits_ptr;
	}
}

void ClassRegistry::get_linked_properties_info(const StringName &in_class, const StringName &in_property, List<StringName> *out_properties, bool in_no_inheritance) {
#ifdef TOOLS_ENABLED
	ClassInfo *check = classes.getptr(in_class);
	while (check) {
		if (!check->linked_properties.has(in_property)) {
			return;
		}
		for (const StringName &E : check->linked_properties[in_property]) {
			out_properties->push_back(E);
		}

		if (in_no_inheritance) {
			break;
		}
		check = check->inherits_ptr;
	}
#endif
}

bool ClassRegistry::get_property_info(const StringName &in_class, const StringName &in_property, PropertyInfo *out_info_arg, bool in_no_inheritance, const Object *in_validator) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *class_info = classes.getptr(in_class);
	if (class_info) {
		const ClassDescriptor::Member *member = class_info->class_descriptor->members(in_no_inheritance).getptr(in_property);
		if (member && member->type == ClassDescriptor::Member::Type::PROPERTY) {
			if (out_info_arg) {
				*out_info_arg = *member->payload.property.property_info;
			}
			if (in_validator) {
				in_validator->validate_property(*out_info_arg);
			}
			return true;
		}
	}

	return false;
}

bool ClassRegistry::set_property(Object *in_object, const StringName &in_property, const Variant &in_value, bool *out_valid) {
	RETURN_VALUE_IF_NULL(in_object, false);

	return in_object->set_native(in_property, in_value, out_valid);
}

bool ClassRegistry::get_property(Object *in_object, const StringName &in_property, Variant &out_value_arg) {
	RETURN_VALUE_IF_NULL(in_object, false);

	return in_object->get_native(in_property, out_value_arg);
}

int ClassRegistry::get_property_index(const StringName &in_class, const StringName &in_property, bool *out_is_valid) {
	ClassInfo *class_info = classes.getptr(in_class);
	if (class_info) {
		const ClassDescriptor::Member *member = class_info->class_descriptor->members().getptr(in_property);
		if (member && member->type == ClassDescriptor::Member::Type::PROPERTY) {
			const ClassDescriptor::Member::Property &psg = member->payload.property;
			if (out_is_valid) {
				*out_is_valid = true;
			}

			return psg.index;
		}
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}

	return -1;
}

Variant::Type ClassRegistry::get_property_type(const StringName &in_class, const StringName &in_property, bool *out_is_valid) {
	ClassInfo *class_info = classes.getptr(in_class);
	if (class_info) {
		const ClassDescriptor::Member *member = class_info->class_descriptor->members().getptr(in_property);
		if (member && member->type == ClassDescriptor::Member::Type::PROPERTY) {
			const ClassDescriptor::Member::Property &psg = member->payload.property;
			if (out_is_valid) {
				*out_is_valid = true;
			}

			return psg.property_info->type;
		}
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}

	return Variant::NIL;
}

StringName ClassRegistry::get_property_setter(const StringName &in_class, const StringName &in_property) {
	ClassInfo *class_info = classes.getptr(in_class);
	if (class_info) {
		const ClassDescriptor::Member *member = class_info->class_descriptor->members().getptr(in_property);
		if (member && member->type == ClassDescriptor::Member::Type::PROPERTY) {
			return member->payload.property.setter ? member->payload.property.setter->get_name() : StringName();
		}
	}

	return StringName();
}

StringName ClassRegistry::get_property_getter(const StringName &in_class, const StringName &in_property) {
	ClassInfo *class_info = classes.getptr(in_class);
	if (class_info) {
		const ClassDescriptor::Member *member = class_info->class_descriptor->members().getptr(in_property);
		if (member && member->type == ClassDescriptor::Member::Type::PROPERTY) {
			return member->payload.property.getter ? member->payload.property.getter->get_name() : StringName();
		}
	}

	return StringName();
}

bool ClassRegistry::has_property(const StringName &in_class, const StringName &in_property, bool in_no_inheritance) {
	ClassInfo *class_info = classes.getptr(in_class);
	if (class_info) {
		const ClassDescriptor::Member *member = class_info->class_descriptor->members(in_no_inheritance).getptr(in_property);
		return member ? member->type == ClassDescriptor::Member::Type::PROPERTY : false;
	}

	return false;
}

void ClassRegistry::set_method_flags(const StringName &in_class, const StringName &in_method, int in_flags_arg) {
	Locker::Lock lock(Locker::STATE_WRITE);
	ClassInfo *type = classes.getptr(in_class);
	RETURN_IF_NULL(type);
	type->class_descriptor->set_method_flags(in_method, in_flags_arg);
}

bool ClassRegistry::has_method(const StringName &in_class, const StringName &in_method, bool in_no_inheritance) {
	ClassInfo *type = classes.getptr(in_class);
	if (!type) {
		return false;
	}
	const ClassDescriptor::Member *member = type->class_descriptor->members(in_no_inheritance).getptr(in_method);
	return member && member->type == ClassDescriptor::Member::Type::METHOD;
}

int ClassRegistry::get_method_argument_count(const StringName &in_class, const StringName &in_method, bool *out_is_valid, bool in_no_inheritance) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *type = classes.getptr(in_class);
	if (type) {
		const ClassDescriptor::Member *member = type->class_descriptor->members(in_no_inheritance).getptr(in_method);
		if (member && member->type == ClassDescriptor::Member::Type::METHOD) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return member->payload.method->get_argument_count();
		}
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}

	return 0;
}

void ClassRegistry::bind_method_custom(const StringName &in_class, MethodBind *in_method, bool in_take_ownership) {
	Locker::Lock lock(Locker::STATE_WRITE);

	StringName method_name = in_method->get_name();

	ClassInfo *type = classes.getptr(in_class);
	if (!type) {
		heap_delete(in_method);
		RETURN_AFTER_ERROR_MSG(vformat("Couldn't bind custom method '%s' for instance '%s'.", method_name, in_class));
	}

	type->class_descriptor->bind_method(in_method, in_take_ownership);
}

MethodBind *ClassRegistry::_bind_vararg_method(MethodBind *in_bind, const StringName &in_name_arg, const Vector<Variant> &in_default_args) {
	MethodBind *bind = in_bind;
	bind->set_name(in_name_arg);
	bind->set_default_arguments(in_default_args);

	String instance_type = bind->get_instance_class();

	ClassInfo *type = classes.getptr(instance_type);
	if (!type) {
		heap_delete(bind);
		RETURN_VALUE_IF_NULL(type, nullptr);
	}

	return type->class_descriptor->bind_method(bind) ? bind : nullptr;
}

#ifdef DEBUG_ENABLED
MethodBind *ClassRegistry::bind_methodfi(uint32_t in_flags_arg, MethodBind *in_bind, const MethodDefinition &in_method_name, const Variant **in_defs, int in_defcount) {
	StringName mdname = in_method_name.name;
#else
MethodBind *ClassRegistry::bind_methodfi(uint32_t in_flags_arg, MethodBind *in_bind, const char *in_method_name, const Variant **in_defs, int in_defcount) {
	StringName mdname = StringName(in_method_name);
#endif // DEBUG_ENABLED

	Locker::Lock lock(Locker::STATE_WRITE);
	RETURN_VALUE_IF_NULL(in_bind, nullptr);
	in_bind->set_name(mdname);

	String instance_type = in_bind->get_instance_class();

#ifdef DEBUG_ENABLED

	RETURN_VALUE_IF_MSG(has_method(instance_type, mdname), nullptr, vformat("Class '%s' already has a method '%s'.", String(instance_type), String(mdname)));
#endif // DEBUG_ENABLED

	ClassInfo *type = classes.getptr(instance_type);
	if (!type) {
		heap_delete(in_bind);
		RETURN_VALUE_AFTER_ERROR_MSG(nullptr, vformat("Couldn't bind method '%s' for instance '%s'.", mdname, instance_type));
	}

#ifdef DEBUG_ENABLED

	if (in_method_name.args.size() > in_bind->get_argument_count()) {
		heap_delete(in_bind);
		RETURN_VALUE_AFTER_ERROR_MSG(nullptr, vformat("Method definition provides more arguments than the method actually has '%s::%s'.", instance_type, mdname));
	}

	if (in_defcount > in_bind->get_argument_count()) {
		heap_delete(in_bind);
		RETURN_VALUE_AFTER_ERROR_MSG(nullptr, vformat("Method definition for '%s::%s' provides more default arguments than the method has arguments.", instance_type, mdname));
	}

	in_bind->set_argument_names(in_method_name.args);
#endif // DEBUG_ENABLED

	if (!type->class_descriptor->bind_method(in_bind)) {
		return nullptr;
	}

	Vector<Variant> defvals;

	defvals.resize(in_defcount);
	for (int i = 0; i < in_defcount; i++) {
		defvals.write[i] = *in_defs[i];
	}

	in_bind->set_default_arguments(defvals);
	in_bind->set_hint_flags(in_flags_arg);
	return in_bind;
}

void ClassRegistry::add_virtual_method(const StringName &in_class, const MethodInfo &in_method, bool in_virtual, const Vector<String> &in_arg_names, bool in_object_core) {
	RETURN_IF_MSG(!classes.has(in_class), vformat("Request for nonexistent class '%s'.", in_class));

	Locker::Lock lock(Locker::STATE_WRITE);

#ifdef DEBUG_ENABLED
	MethodInfo mi = in_method;
	if (in_virtual) {
		mi.flags |= METHOD_FLAG_VIRTUAL;
	}
	if (in_object_core) {
		mi.flags |= METHOD_FLAG_OBJECT_CORE;
	}

	if (!in_object_core) {
		if (in_arg_names.size() != mi.arguments.size()) {
			PRINT_WARNING(vformat("Mismatch argument name count for virtual method: '%s::%s'.", String(in_class), in_method.name));
		} else {
			for (int64_t i = 0; i < in_arg_names.size(); ++i) {
				mi.arguments.write[i].name = in_arg_names[i];
			}
		}
	}

	if (classes[in_class].virtual_methods_map.has(in_method.name)) {
		// overloading not supported
		RETURN_AFTER_ERROR_MSG(vformat("Virtual method already bound '%s::%s'.", String(in_class), in_method.name));
	}
	classes[in_class].virtual_methods.push_back(mi);
	classes[in_class].virtual_methods_map[in_method.name] = mi;

#endif // DEBUG_ENABLED
}

void ClassRegistry::get_virtual_methods(const StringName &in_class, List<MethodInfo> *in_methods, bool in_no_inheritance) {
	RETURN_IF_MSG(!classes.has(in_class), vformat("Request for nonexistent class '%s'.", in_class));

#ifdef DEBUG_ENABLED

	ClassInfo *type = classes.getptr(in_class);
	ClassInfo *check = type;
	while (check) {
		for (const MethodInfo &E : check->virtual_methods) {
			in_methods->push_back(E);
		}

		if (in_no_inheritance) {
			return;
		}
		check = check->inherits_ptr;
	}

#endif // DEBUG_ENABLED
}

void ClassRegistry::add_extension_class_virtual_method(const StringName &in_class, const NativeExtensionClassVirtualMethodInfo *in_method_info) {
	RETURN_IF_MSG(!classes.has(in_class), vformat("Request for nonexistent class '%s'.", in_class));

#ifdef DEBUG_ENABLED
	PackedStringArray arg_names;

	MethodInfo mi;
	mi.name = *reinterpret_cast<StringName *>(in_method_info->name);
	mi.return_val = PropertyInfo(in_method_info->return_value);
	mi.return_val_metadata = in_method_info->return_value_metadata;
	mi.flags = in_method_info->method_flags;
	for (int i = 0; i < (int)in_method_info->argument_count; i++) {
		PropertyInfo arg(in_method_info->arguments[i]);
		mi.arguments.push_back(arg);
		mi.arguments_metadata.push_back(in_method_info->arguments_metadata[i]);
		arg_names.push_back(arg.name);
	}

	add_virtual_method(in_class, mi, true, arg_names);
#endif // DEBUG_ENABLED
}

void ClassRegistry::set_class_enabled(const StringName &in_class, bool in_enable) {
	Locker::Lock lock(Locker::STATE_WRITE);

	RETURN_IF_MSG(!classes.has(in_class), vformat("Request for nonexistent class '%s'.", in_class));
	classes[in_class].disabled = !in_enable;
}

bool ClassRegistry::is_class_enabled(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, false, vformat("Cannot get class '%s'.", String(in_class)));
	return !ti->disabled;
}

bool ClassRegistry::is_class_exposed(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, false, vformat("Cannot get class '%s'.", String(in_class)));
	return ti->exposed;
}

bool ClassRegistry::is_class_reloadable(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, false, vformat("Cannot get class '%s'.", String(in_class)));
	return ti->reloadable;
}

bool ClassRegistry::is_class_runtime(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_VALUE_IF_NULL_MSG(ti, false, vformat("Cannot get class '%s'.", String(in_class)));
	return ti->is_runtime;
}

#ifdef TOOLS_ENABLED
void ClassRegistry::add_class_dependency(const StringName &in_class, const StringName &in_dependency) {
	Locker::Lock lock(Locker::STATE_WRITE);

	RETURN_IF_MSG(!classes.has(in_class), vformat("Request for nonexistent class '%s'.", in_class));
	if (classes[in_class].dependency_list.find(in_dependency)) {
		RETURN_AFTER_ERROR();
	}

	classes[in_class].dependency_list.push_back(in_dependency);
}

void ClassRegistry::get_class_dependencies(const StringName &in_class, List<StringName> *out_rependencies) {
	Locker::Lock lock(Locker::STATE_READ);

	ClassInfo *ti = classes.getptr(in_class);
	RETURN_IF_NULL_MSG(ti, vformat("Cannot get class '%s'.", String(in_class)));

	for (const StringName &dep : ti->dependency_list) {
		out_rependencies->push_back(dep);
	}
}
#endif // TOOLS_ENABLED

void ClassRegistry::add_resource_base_extension(const StringName &in_extension, const StringName &in_class) {
	if (resource_base_extensions.has(in_extension)) {
		return;
	}

	resource_base_extensions[in_extension] = in_class;
}

void ClassRegistry::get_resource_base_extensions(List<String> *in_extensions) {
	for (const KeyValue<StringName, StringName> &E : resource_base_extensions) {
		in_extensions->push_back(E.key);
	}
}

bool ClassRegistry::is_resource_extension(const StringName &in_extension) {
	return resource_base_extensions.has(in_extension);
}

void ClassRegistry::get_extensions_for_type(const StringName &in_class, List<String> *in_extensions) {
	for (const KeyValue<StringName, StringName> &E : resource_base_extensions) {
		if (is_parent_class(in_class, E.value) || is_parent_class(E.value, in_class)) {
			in_extensions->push_back(E.key);
		}
	}
}

HashMap<StringName, HashMap<StringName, Variant>> ClassRegistry::default_values;
HashSet<StringName> ClassRegistry::default_values_cached;

// Building the object and reading its properties runs arbitrary code. That code
// can wait on a thread that wants the registry lock, so the caller holds no lock.
static HashMap<StringName, Variant> _read_default_values(const StringName &in_class) {
	HashMap<StringName, Variant> values;
	Object *c = nullptr;
	bool cleanup_c = false;

	if (Engine::get_singleton()->has_singleton(in_class)) {
		c = Engine::get_singleton()->get_singleton_object(in_class);
	} else if (ClassRegistry::can_instantiate(in_class) && !ClassRegistry::is_virtual(in_class)) { // Keep this condition in sync with doc_tools.cpp get_documentation_default_value.
		c = ClassRegistry::instantiate_no_placeholders(in_class);
		cleanup_c = true;
	}
	if (!c) {
		return values;
	}

	List<PropertyInfo> plist;
	c->get_property_list(&plist);
	for (const PropertyInfo &E : plist) {
		if ((E.usage & (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR)) && !values.has(E.name)) {
			values[E.name] = c->get(E.name);
		}
	}

	if (cleanup_c) {
		heap_delete(c);
	}
	return values;
}

Variant ClassRegistry::class_get_default_property_value(const StringName &in_class, const StringName &in_property, bool *out_valid) {
	bool cached;
	{
		Locker::Lock lock(Locker::STATE_READ);
		cached = default_values_cached.has(in_class);
	}

	if (!cached) {
		const HashMap<StringName, Variant> values = _read_default_values(in_class);
		Locker::Lock lock(Locker::STATE_WRITE);
		// Another thread may have filled the cache while this one read the values.
		if (!default_values_cached.has(in_class)) {
			HashMap<StringName, Variant> &stored = default_values[in_class];
			for (const KeyValue<StringName, Variant> &E : values) {
				if (!stored.has(E.key)) {
					stored[E.key] = E.value;
				}
			}
			default_values_cached.insert(in_class);
		}
	}

	Locker::Lock lock(Locker::STATE_READ);
	if (!default_values.has(in_class)) {
		if (out_valid != nullptr) {
			*out_valid = false;
		}
		return Variant();
	}

	if (!default_values[in_class].has(in_property)) {
		if (out_valid != nullptr) {
			*out_valid = false;
		}
		return Variant();
	}

	if (out_valid != nullptr) {
		*out_valid = true;
	}

	Variant var = default_values[in_class][in_property];

#ifdef DEBUG_ENABLED
	// Some properties may have an instantiated Object as default value,
	// (like Path2D's `curve` used to have), but that's not a good practice.
	// Instead, those properties should use PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT
	// to be auto-instantiated when created in the editor with the following method:
	// EditorNode::get_editor_data().instantiate_object_properties(obj);
	if (var.get_type() == Variant::OBJECT) {
		Object *obj = var.get_validated_object();
		if (obj) {
			PRINT_WARNING(vformat("Instantiated %s used as default value for %s's \"%s\" property.", obj->get_class(), in_class, in_property));
		}
	}
#endif // DEBUG_ENABLED

	return var;
}

void ClassRegistry::register_extension_class(ObjectNativeExtension *in_extension) {
	// The global lock does not stop readers of the registry, so take its own write lock.
	Locker::Lock lock(Locker::STATE_WRITE);

	RETURN_IF_MSG(classes.has(in_extension->class_name), vformat("Class already registered: '%s'.", String(in_extension->class_name)));
	RETURN_IF_MSG(!classes.has(in_extension->parent_class_name), vformat("Parent class name for extension class not found: '%s'.", String(in_extension->parent_class_name)));

	ClassInfo *parent = classes.getptr(in_extension->parent_class_name);

#ifdef TOOLS_ENABLED
	// @todo This is a limitation of the current implementation, but it should be possible to remove.
	RETURN_IF_MSG(in_extension->is_runtime && parent->native_extension && !parent->is_runtime, vformat("Extension runtime class '%s' cannot descend from '%s' which isn't also a runtime class.", String(in_extension->class_name), parent->class_descriptor->get_name()));
#endif

	ClassInfo c;
	c.api = in_extension->editor_class ? API_EDITOR_EXTENSION : API_EXTENSION;
	c.native_extension = in_extension;
	c.is_virtual = in_extension->is_virtual;
	if (!in_extension->is_abstract) {
		// Find the closest ancestor which is either non-abstract or native (or both).
		ClassInfo *concrete_ancestor = parent;
		while (concrete_ancestor->creation_func == nullptr &&
				concrete_ancestor->inherits_ptr != nullptr &&
				concrete_ancestor->native_extension != nullptr) {
			concrete_ancestor = concrete_ancestor->inherits_ptr;
		}
		RETURN_IF_NULL_MSG(concrete_ancestor->creation_func, vformat("Extension class '%s' cannot extend native abstract class '%s'.", String(in_extension->class_name), String(concrete_ancestor->class_descriptor->get_name())));
		c.creation_func = concrete_ancestor->creation_func;
	}
	c.class_ptr = parent->class_ptr;
	c.inherits_ptr = parent;
	c.exposed = in_extension->is_exposed;
	if (c.exposed) {
		// The parent classes should be exposed if it has an exposed child class.
		while (parent && !parent->exposed) {
			parent->exposed = true;
			parent = classes.getptr(parent->class_descriptor->get_super_type_name());
		}
	}
	c.reloadable = in_extension->reloadable;
#ifdef TOOLS_ENABLED
	c.is_runtime = in_extension->is_runtime;
#endif

	c.class_descriptor = heap_new(ClassDescriptor(c.inherits_ptr->class_descriptor, in_extension->class_name));
	c.class_descriptor->initialize();
	in_extension->class_descriptor = c.class_descriptor;

	classes[in_extension->class_name] = c;
}

static LocalVector<ClassDescriptor *> class_descriptor_leaked_autorelease_pool;

void ClassRegistry::unregister_extension_class(const StringName &in_class) {
	Locker::Lock lock(Locker::STATE_WRITE);

	ClassInfo *c = classes.getptr(in_class);
	RETURN_IF_NULL_MSG(c, vformat("Class '%s' does not exist.", String(in_class)));
	// Leak the ClassDescriptor until exit so potential consumers don't have dangling pointers.
	// Its default arguments go now, while the extension can still free the objects in them.
	c->class_descriptor->release_default_arguments();
	class_descriptor_leaked_autorelease_pool.push_back(c->class_descriptor);
	classes.erase(in_class);
	default_values_cached.erase(in_class);
	default_values.erase(in_class);
#ifdef TOOLS_ENABLED
	placeholder_extensions.erase(in_class);
#endif
}

HashMap<StringName, ClassRegistry::NativeStruct> ClassRegistry::native_structs;
void ClassRegistry::register_native_struct(const StringName &in_name_arg, const String &in_code_arg, uint64_t in_current_size) {
	NativeStruct ns;
	ns.ccode = in_code_arg;
	ns.struct_size = in_current_size;
	native_structs[in_name_arg] = ns;
}

void ClassRegistry::get_native_struct_list(List<StringName> *out_names) {
	for (const KeyValue<StringName, NativeStruct> &E : native_structs) {
		out_names->push_back(E.key);
	}
}

String ClassRegistry::get_native_struct_code(const StringName &in_name_arg) {
	RETURN_VALUE_IF(!native_structs.has(in_name_arg), String());
	return native_structs[in_name_arg].ccode;
}

uint64_t ClassRegistry::get_native_struct_size(const StringName &in_name_arg) {
	RETURN_VALUE_IF(!native_structs.has(in_name_arg), 0);
	return native_structs[in_name_arg].struct_size;
}

Object *ClassRegistry::_instantiate_allow_unexposed(const StringName &in_class) {
	return _instantiate_internal(in_class, false, true, false);
}

void ClassRegistry::cleanup_defaults() {
	default_values.clear();
	default_values_cached.clear();
}

LocalVector<ClassDescriptor **> ClassRegistry::class_descriptor_autorelease_pool;
void ClassRegistry::cleanup() {
	//OBJTYPE_LOCK; hah not here

	for (KeyValue<StringName, ClassInfo> &E : classes) {
		if (E.value.native_extension) {
			PRINT_WARNING(vformat("Extension class '%s' is still registered at exit; its NativeExtension did not unregister it.", E.key));
			class_descriptor_leaked_autorelease_pool.push_back(E.value.class_descriptor); // We created it; we need to clear it.
		}
	}

	classes.clear();
	resource_base_extensions.clear();
	native_structs.clear();

	for (ClassDescriptor **type : class_descriptor_autorelease_pool) {
		if (!*type) {
			PRINT_WARNING("ClassDescriptor in autorelease pool was cleaned up before being auto-released. Ignoring.");
			continue;
		}
		heap_delete(*type);
		*type = nullptr;
	}
	class_descriptor_autorelease_pool.clear();

	for (ClassDescriptor *type : class_descriptor_leaked_autorelease_pool) {
		heap_delete(type);
	}
	class_descriptor_leaked_autorelease_pool.clear();
}

// Array to use in optional parameters on methods and the DEFVAL_ARRAY macro.
Array ClassRegistry::default_array_arg = Array::create_read_only();

bool ClassRegistry::is_default_array_arg(const Array &in_array) {
	return in_array.is_same_instance(default_array_arg);
}

//

ClassRegistry::Locker::Lock::Lock(Locker::State in_state_arg) {
	ASSERT_IN_DEV_BUILD(in_state_arg != STATE_UNLOCKED);
	if (in_state_arg == STATE_READ) {
		if (Locker::thread_state == STATE_UNLOCKED) {
			state = STATE_READ;
			Locker::thread_state = STATE_READ;
			Locker::lock.read_lock();
		}
	} else if (in_state_arg == STATE_WRITE) {
		if (Locker::thread_state == STATE_UNLOCKED) {
			state = STATE_WRITE;
			Locker::thread_state = STATE_WRITE;
			Locker::lock.write_lock();
		} else if (Locker::thread_state == STATE_READ) {
			CRASH_ALWAYS_MSG("Lock can't be upgraded from read to write.");
		}
	}
}

ClassRegistry::Locker::Lock::~Lock() {
	if (state == STATE_READ) {
		Locker::lock.read_unlock();
		Locker::thread_state = STATE_UNLOCKED;
	} else if (state == STATE_WRITE) {
		Locker::lock.write_unlock();
		Locker::thread_state = STATE_UNLOCKED;
	}
}

#undef RETURN_IF_NO_CLASS
