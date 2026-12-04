/**************************************************************************/
/*  container_type_validate.h                                             */

#pragma once

#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/variant/variant.h"

struct ContainerType {
	Variant::Type variant_type = Variant::NIL;
	StringName class_name;
	Ref<Script> script;

	_FORCE_INLINE_ bool operator==(const ContainerType &in_type_arg) const {
		return variant_type == in_type_arg.variant_type && class_name == in_type_arg.class_name && script == in_type_arg.script;
	}
	_FORCE_INLINE_ bool operator!=(const ContainerType &in_type_arg) const {
		return variant_type != in_type_arg.variant_type || class_name != in_type_arg.class_name || script != in_type_arg.script;
	}
};

struct ContainerTypeValidate : ContainerType {
	const char *where = "container";

private:
	const Variant *_internal_convert_variant(const Variant &in_variant, Variant &out_tmp_variant, const char *in_operation, bool in_output_errors) const;
	_FORCE_INLINE_ const Variant *_internal_validate(const Variant &in_variant, Variant &out_tmp_variant, const char *in_operation, bool in_output_errors) const {
		if (variant_type == Variant::NIL) {
			return &in_variant;
		}
		if (in_variant.get_type() != variant_type) {
			if (in_variant.get_type() == Variant::NIL && variant_type == Variant::OBJECT) {
				return &in_variant;
			}
			return _internal_convert_variant(in_variant, out_tmp_variant, in_operation, in_output_errors);
		}
		if (variant_type != Variant::OBJECT) {
			return &in_variant;
		}
		return _internal_validate_object(in_variant, in_operation, in_output_errors) ? &in_variant : nullptr;
	}
	bool _internal_validate_object(const Variant &in_variant, const char *in_operation, bool in_output_errors) const;

public:
	// Returns a pointer to a Variant holding a compatible value.
	// Modifies and uses out_tmp_variant if conversions are needed.
	_FORCE_INLINE_ const Variant *validate(const Variant &in_variant, Variant &out_tmp_variant, const char *in_operation = "use") const {
		return _internal_validate(in_variant, out_tmp_variant, in_operation, true);
	}

	_FORCE_INLINE_ bool validate_object(const Variant &in_variant, const char *in_operation = "use") const {
		return _internal_validate_object(in_variant, in_operation, true);
	}

	_FORCE_INLINE_ bool test_validate(const Variant &in_variant) const {
		Variant tmp;
		return _internal_validate(in_variant, tmp, "", false) != nullptr;
	}

	_FORCE_INLINE_ bool can_reference(const ContainerTypeValidate &in_type_arg) const {
		if (variant_type != in_type_arg.variant_type) {
			return false;
		} else if (variant_type != Variant::OBJECT) {
			return true;
		}

		if (class_name == StringName()) {
			return true;
		} else if (in_type_arg.class_name == StringName()) {
			return false;
		} else if (class_name != in_type_arg.class_name && !ClassRegistry::is_parent_class(in_type_arg.class_name, class_name)) {
			return false;
		}

		if (script.is_null()) {
			return true;
		} else if (in_type_arg.script.is_null()) {
			return false;
		} else if (script != in_type_arg.script && !in_type_arg.script->inherits_script(script)) {
			return false;
		}

		return true;
	}
};
