/**************************************************************************/
/*  class_descriptor.h                                                    */

#pragma once

#include "core/containers/a_hash_map.h"
#include "core/containers/vector.h"
#include "core/object/method_info.h"
#include "core/string/string_name.h"

class MethodBind;

class ClassDescriptor {
public:
	enum class InitState {
		UNINITIALIZED,
		MUTABLE,
		FINALIZED,
	};

	struct EnumInfo {
		StringName name;
		AHashMap<StringName, int64_t> values;
		bool is_bitfield = false;
	};

	struct Member {
		enum class Type {
			PROPERTY,
			INTEGER_CONSTANT,
			ENUM,
			METHOD,
			SIGNAL
		};

		struct Property {
			const PropertyInfo *property_info;
			const MethodBind *setter;
			const MethodBind *getter;
			int index;
		};

		struct IntegerConstant {
			int64_t value;
			const EnumInfo *enum_info;
		};

		union Payload {
			Property property;
			IntegerConstant integer_constant;
			const EnumInfo *enum_info;
			const MethodBind *method;
			const MethodInfo *signal;
		};

		Type type;
		Payload payload;

		Member &operator=(const Member &) = default;

		static Member create_property(const Property &in_property) {
			Payload payload;
			payload.property = in_property;
			return Member(Type::PROPERTY, payload);
		}

		static Member create_integer_constant(IntegerConstant in_constant) {
			Payload payload;
			payload.integer_constant = in_constant;
			return Member(Type::INTEGER_CONSTANT, payload);
		}

		static Member create_enum(const EnumInfo *in_enum_info) {
			Payload payload;
			payload.enum_info = in_enum_info;
			return Member(Type::ENUM, payload);
		}

		static Member create_method(const MethodBind *in_method) {
			Payload payload;
			payload.method = in_method;
			return Member(Type::METHOD, payload);
		}

		static Member create_signal(const MethodInfo *in_method) {
			Payload payload;
			payload.signal = in_method;
			return Member(Type::SIGNAL, payload);
		}

		Member(const Member &) = default;
		Member(Type in_type_arg, const Payload &in_payload) : type(in_type_arg), payload(in_payload) {}
	};

protected:
	const ClassDescriptor *super_type;
	mutable InitState init_state = InitState::UNINITIALIZED;
	uint64_t owning_thread_id = 0;

	StringName name;
	/// Contains all the class names in order:
	/// `name` is the first element and `Object` is the last (for `Object` types).
	Vector<StringName> name_hierarchy;

	/// This needs to be tracked separately because
	/// bind_method supports binding non-owned methods.
	LocalVector<MethodBind *> owned_method_map;

	/// Contains all members that can be obtained or set with dot notation (`object.member`).
	AHashMap<StringName, Member> _members;
	AHashMap<StringName, Member> _self_members;
	LocalVector<const PropertyInfo *> ordered_self_properties;

public:
	ClassDescriptor(const ClassDescriptor *in_super_type, StringName in_name_arg);
	~ClassDescriptor();

	InitState get_init_state() const { return init_state; }
	void initialize();

	const ClassDescriptor *get_super_type() const { return super_type; }
	const StringName &get_name() const { return name; }
	const StringName &get_super_type_name() const {
		return super_type ? super_type->name : StringName::EMPTY;
	}
	const Vector<StringName> &get_name_hierarchy() const { return name_hierarchy; }

	// Binding

	void bind_integer_constant(const StringName &in_enum, const StringName &in_name_arg, int64_t in_constant, bool in_is_bitfield = false);
	// Minimal footprint helper for codebase callers. Helps avoid binary size.
	void bind_integer_constant_raw(const char *in_enum_qualified_name, const char *in_value_name, int64_t in_constant, bool in_is_bitfield = false);

	void add_signal(MethodInfo in_signal);

	bool bind_method(MethodBind *in_method, bool in_take_ownership = true);
	// Drops the values that can hold objects. An unloaded extension cannot free them later.
	void release_default_arguments();

	void set_method_flags(const StringName &in_method, int in_flags_arg);

	void add_property(const PropertyInfo &in_pinfo, const StringName &in_setter, const StringName &in_getter, int in_index);
	void add_to_ordered_properties(const PropertyInfo &in_pinfo);
	const LocalVector<const PropertyInfo *> &get_ordered_self_properties() const { return ordered_self_properties; }

	// Access
	const AHashMap<StringName, Member> &members(bool in_no_inheritance = false) const { return in_no_inheritance ? _self_members : _members; }
	const EnumInfo *get_integer_constant_enum(const StringName &in_name_arg, bool in_no_inheritance = false) const;
};
