/**************************************************************************/
/*  class_descriptor.cpp                                                  */

#include "class_descriptor.h"

#include "core/object/method_bind.h"
#include "core/os/memory.h"
#include "core/os/thread.h"

static_assert(std::is_same_v<Thread::ID, uint64_t>);

ClassDescriptor::ClassDescriptor(const ClassDescriptor *in_super_type, StringName in_name_arg) :
		super_type(in_super_type), name(std::move(in_name_arg)) {
	name_hierarchy.push_back(name);

	if (super_type) {
		for (const StringName &ancestor_name : super_type->name_hierarchy) {
			name_hierarchy.push_back(ancestor_name);
		}
	}
}

ClassDescriptor::~ClassDescriptor() {
	for (const KeyValue<StringName, Member> &kv : _self_members) {
		if (kv.value.type == Member::Type::ENUM) {
			heap_delete(const_cast<EnumInfo *>(kv.value.payload.enum_info));
		} else if (kv.value.type == Member::Type::SIGNAL) {
			heap_delete(const_cast<MethodInfo *>(kv.value.payload.signal));
		}
	}
	for (MethodBind *bind : owned_method_map) {
		heap_delete(bind);
	}
	for (const PropertyInfo *property : ordered_self_properties) {
		heap_delete(const_cast<PropertyInfo *>(property));
	}
}

void ClassDescriptor::release_default_arguments() {
	for (MethodBind *bind : owned_method_map) {
		bind->set_default_arguments(Vector<Variant>());
	}
	for (KeyValue<StringName, Member> &kv : _self_members) {
		if (kv.value.type == Member::Type::SIGNAL) {
			// This descriptor created the signal info, as the destructor shows.
			const_cast<MethodInfo *>(kv.value.payload.signal)->default_arguments.clear();
		}
	}
}

void ClassDescriptor::initialize() {
	RETURN_IF(init_state != InitState::UNINITIALIZED);
	owning_thread_id = Thread::get_caller_id();

	if (super_type) {
		if (super_type->init_state != InitState::FINALIZED) {
			if (super_type->owning_thread_id != Thread::get_caller_id()) {
				PRINT_WARNING("Finalizing a ClassDescriptor from a subtype from another thread.");
			}
			// Now that a subtype is registered, the supertype cannot change anymore.
			// Otherwise, our caches would become invalid.
			// This shouldn't be a problem, since classes should register all their
			// parts in register_members, which is called on registration.
			super_type->init_state = InitState::FINALIZED;
		}

		_members = super_type->_members;
	}

	init_state = InitState::MUTABLE;
}

void ClassDescriptor::bind_integer_constant(const StringName &in_enum, const StringName &in_name_arg, int64_t in_constant, bool in_is_bitfield) {
	RETURN_IF(Thread::get_caller_id() != owning_thread_id);
	RETURN_IF(init_state != InitState::MUTABLE);
	RETURN_IF_MSG(_members.has(in_name_arg), vformat("Object '%s' already has member '%s'.", get_name(), in_name_arg));

	EnumInfo *enum_info = nullptr;

	String enum_name = in_enum;
	if (!enum_name.is_empty()) {
		if (enum_name.contains_char('.')) {
			enum_name = enum_name.get_slicec('.', 1);
		}

		const Member *enum_member = _self_members.getptr(enum_name);
		RETURN_IF_MSG(!enum_member && _members.has(enum_name), vformat("Cannot bind integer constant '%s' to enum '%s' from class '%s' because the enum belongs to a parent class.", in_name_arg, enum_name, get_name()));
		RETURN_IF_MSG(enum_member && enum_member->type != Member::Type::ENUM, vformat("Object '%s' already has member '%s'.", get_name(), enum_name));

		if (enum_member) {
			enum_info = const_cast<EnumInfo *>(enum_member->payload.enum_info);
			enum_info->values.insert(in_name_arg, in_constant);
			enum_info->is_bitfield = in_is_bitfield;
		} else {
			enum_info = heap_new(EnumInfo);
			enum_info->name = enum_name;
			enum_info->is_bitfield = in_is_bitfield;
			enum_info->values.insert(in_name_arg, in_constant);
			_self_members.insert(enum_name, Member::create_enum(enum_info));
			_members.insert(enum_name, Member::create_enum(enum_info));
		}
	}

	Member::IntegerConstant entry{ in_constant, enum_info };
	_members.insert(in_name_arg, Member::create_integer_constant(entry));
	_self_members.insert(in_name_arg, Member::create_integer_constant(entry));
}

void ClassDescriptor::bind_integer_constant_raw(const char *in_enum_qualified_name, const char *in_name_arg, int64_t in_constant, bool in_is_bitfield) {
	String enum_name = OrblitTypeInfo::Internal::enum_qualified_name_to_class_info_name(in_enum_qualified_name);
	String value_name = String(in_name_arg).get_slice("::", 1);
	bind_integer_constant(enum_name, value_name, in_constant, in_is_bitfield);
}

const ClassDescriptor::EnumInfo *ClassDescriptor::get_integer_constant_enum(const StringName &in_name_arg, bool in_no_inheritance) const {
	const Member *member = members(in_no_inheritance).getptr(in_name_arg);
	if (!member || member->type != Member::Type::INTEGER_CONSTANT) {
		return nullptr;
	}
	return member->payload.integer_constant.enum_info;
}

void ClassDescriptor::add_signal(MethodInfo in_signal) {
	RETURN_IF(Thread::get_caller_id() != owning_thread_id);
	RETURN_IF(init_state != InitState::MUTABLE);

	const StringName signal_name(in_signal.name);
	RETURN_IF_MSG(_members.has(signal_name), vformat("Object '%s' already has member '%s'.", get_name(), signal_name));

	const MethodInfo *ptr = heap_new(MethodInfo(std::move(in_signal)));

	_members.insert(ptr->name, Member::create_signal(ptr));
	_self_members.insert(ptr->name, Member::create_signal(ptr));
}

bool ClassDescriptor::bind_method(MethodBind *in_method, bool in_take_ownership) {
	RETURN_VALUE_IF(Thread::get_caller_id() != owning_thread_id, false);
	RETURN_VALUE_IF(init_state != InitState::MUTABLE, false);

	if (_members.has(in_method->get_name())) {
		PRINT_ERROR(vformat("Object '%s' already has member '%s'.", get_name(), in_method->get_name()));
		if (in_take_ownership) {
			heap_delete(in_method);
		}
		return false;
	}

	if (in_take_ownership) {
		owned_method_map.push_back(in_method);
	}
	_members.insert(in_method->get_name(), Member::create_method(in_method));
	_self_members.insert(in_method->get_name(), Member::create_method(in_method));

	return true;
}

void ClassDescriptor::set_method_flags(const StringName &in_method, int in_flags_arg) {
	RETURN_IF(Thread::get_caller_id() != owning_thread_id);
	RETURN_IF(init_state != InitState::MUTABLE);

	const Member *member = _self_members.getptr(in_method);
	RETURN_IF_NULL(member);
	RETURN_IF(member->type != Member::Type::METHOD);

	const_cast<MethodBind *>(member->payload.method)->set_hint_flags(in_flags_arg);
}

void ClassDescriptor::add_property(const PropertyInfo &in_pinfo, const StringName &in_setter, const StringName &in_getter,
		int in_index) {
	RETURN_IF(Thread::get_caller_id() != owning_thread_id);
	RETURN_IF(init_state != InitState::MUTABLE);

	RETURN_IF_MSG(_members.has(in_pinfo.name), vformat("Object '%s' already has member '%s'.", get_name(), in_pinfo.name));

	const MethodBind *mb_set = nullptr;
	if (in_setter) {
		const Member *set_member = _members.getptr(in_setter);

		RETURN_IF_MSG(!set_member || set_member->type != Member::Type::METHOD, vformat("Invalid setter '%s::%s' for property '%s'.", get_name(), in_setter, in_pinfo.name));

		mb_set = set_member->payload.method;

		int exp_args = 1 + (in_index >= 0 ? 1 : 0);
		RETURN_IF_MSG(mb_set->get_argument_count() != exp_args, vformat("Invalid function for setter '%s::%s' for property '%s'.", get_name(), in_setter, in_pinfo.name));
	}

	const MethodBind *mb_get = nullptr;
	if (in_getter) {
		const Member *get_member = _members.getptr(in_getter);

		RETURN_IF_MSG(!get_member || get_member->type != Member::Type::METHOD, vformat("Invalid getter '%s::%s' for property '%s'.", get_name(), in_getter, in_pinfo.name));

		mb_get = get_member->payload.method;

		int exp_args = 0 + (in_index >= 0 ? 1 : 0);
		RETURN_IF_MSG(mb_get->get_argument_count() != exp_args, vformat("Invalid function for getter '%s::%s' for property '%s'.", get_name(), in_getter, in_pinfo.name));
	}

	PropertyInfo *info = heap_new(PropertyInfo(in_pinfo));

	Member::Property psg;
	psg.property_info = info;
	psg.setter = mb_set;
	psg.getter = mb_get;
	psg.index = in_index;

	_members.insert(in_pinfo.name, Member::create_property(psg));
	_self_members.insert(in_pinfo.name, Member::create_property(psg));
	ordered_self_properties.push_back(info);
}

void ClassDescriptor::add_to_ordered_properties(const PropertyInfo &in_pinfo) {
	RETURN_IF(Thread::get_caller_id() != owning_thread_id);
	RETURN_IF(init_state != InitState::MUTABLE);

	PropertyInfo *info = heap_new(PropertyInfo(in_pinfo));
	ordered_self_properties.push_back(info);
}
