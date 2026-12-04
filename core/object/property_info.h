/**************************************************************************/
/*  property_info.h                                                       */

#pragma once

#include "core/native_extension/native_extension_interface.gen.h"
#include "core/variant/variant.h"

template <typename T>
class TypedArray;

enum PropertyHint {
	PROPERTY_HINT_NONE,
	PROPERTY_HINT_RANGE,
	PROPERTY_HINT_ENUM,
	PROPERTY_HINT_ENUM_SUGGESTION,
	PROPERTY_HINT_EXP_EASING,
	PROPERTY_HINT_LINK,
	PROPERTY_HINT_FLAGS,
	PROPERTY_HINT_LAYERS_2D_RENDER,
	PROPERTY_HINT_LAYERS_2D_PHYSICS,
	PROPERTY_HINT_LAYERS_2D_NAVIGATION,
	PROPERTY_HINT_LAYERS_3D_RENDER,
	PROPERTY_HINT_LAYERS_3D_PHYSICS,
	PROPERTY_HINT_LAYERS_3D_NAVIGATION,
	PROPERTY_HINT_FILE,
	PROPERTY_HINT_DIR,
	PROPERTY_HINT_GLOBAL_FILE,
	PROPERTY_HINT_GLOBAL_DIR,
	PROPERTY_HINT_RESOURCE_TYPE,
	PROPERTY_HINT_MULTILINE_TEXT,
	PROPERTY_HINT_EXPRESSION,
	PROPERTY_HINT_PLACEHOLDER_TEXT,
	PROPERTY_HINT_COLOR_NO_ALPHA,
	PROPERTY_HINT_OBJECT_ID,
	PROPERTY_HINT_TYPE_STRING,
	PROPERTY_HINT_OBJECT_TOO_BIG,
	PROPERTY_HINT_ENTITY_PATH_VALID_TYPES,
	PROPERTY_HINT_SAVE_FILE,
	PROPERTY_HINT_GLOBAL_SAVE_FILE,
	PROPERTY_HINT_INT_IS_POINTER,
	PROPERTY_HINT_ARRAY_TYPE,
	PROPERTY_HINT_LOCALE_ID,
	PROPERTY_HINT_LOCALIZABLE_STRING,
	PROPERTY_HINT_ENTITY_TYPE,
	PROPERTY_HINT_HIDE_QUATERNION_EDIT,
	PROPERTY_HINT_PASSWORD,
	PROPERTY_HINT_LAYERS_AVOIDANCE,
	PROPERTY_HINT_DICTIONARY_TYPE,
	PROPERTY_HINT_TOOL_BUTTON,
	PROPERTY_HINT_ONESHOT,
	PROPERTY_HINT_NO_NODEPATH,
	PROPERTY_HINT_GROUP_ENABLE,
	PROPERTY_HINT_INPUT_NAME,
	PROPERTY_HINT_FILE_PATH,
	PROPERTY_HINT_AUDIO_BUS,
	PROPERTY_HINT_MAX,
};

enum PropertyUsageFlags {
	PROPERTY_USAGE_NONE = 0,
	// 1 << 0
	PROPERTY_USAGE_STORAGE = 1 << 1,
	PROPERTY_USAGE_EDITOR = 1 << 2,
	PROPERTY_USAGE_INTERNAL = 1 << 3,
	PROPERTY_USAGE_CHECKABLE = 1 << 4,
	PROPERTY_USAGE_CHECKED = 1 << 5,
	PROPERTY_USAGE_GROUP = 1 << 6,
	PROPERTY_USAGE_CATEGORY = 1 << 7,
	PROPERTY_USAGE_SUBGROUP = 1 << 8,
	PROPERTY_USAGE_CLASS_IS_BITFIELD = 1 << 9,
	PROPERTY_USAGE_NO_INSTANCE_STATE = 1 << 10,
	PROPERTY_USAGE_RESTART_IF_CHANGED = 1 << 11,
	PROPERTY_USAGE_SCRIPT_VARIABLE = 1 << 12,
	PROPERTY_USAGE_STORE_IF_NULL = 1 << 13,
	PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED = 1 << 14,
	PROPERTY_USAGE_CLASS_IS_ENUM = 1 << 16,
	PROPERTY_USAGE_NIL_IS_VARIANT = 1 << 17,
	PROPERTY_USAGE_ARRAY = 1 << 18,
	PROPERTY_USAGE_ALWAYS_DUPLICATE = 1 << 19,
	PROPERTY_USAGE_NEVER_DUPLICATE = 1 << 20,
	PROPERTY_USAGE_HIGH_END_GFX = 1 << 21,
	PROPERTY_USAGE_ENTITY_PATH_FROM_SCENE_ROOT = 1 << 22,
	PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT = 1 << 23,
	PROPERTY_USAGE_KEYING_INCREMENTS = 1 << 24,
	PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT = 1 << 26,
	PROPERTY_USAGE_EDITOR_BASIC_SETTING = 1 << 27,
	PROPERTY_USAGE_READ_ONLY = 1 << 28,
	PROPERTY_USAGE_SECRET = 1 << 29,

	PROPERTY_USAGE_DEFAULT = PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR,
	PROPERTY_USAGE_NO_EDITOR = PROPERTY_USAGE_STORAGE,
};

struct PropertyInfo {
	Variant::Type type = Variant::NIL;
	String name;
	StringName class_name; // For classes
	PropertyHint hint = PROPERTY_HINT_NONE;
	String hint_string;
	uint32_t usage = PROPERTY_USAGE_DEFAULT;

	// If you are thinking about adding another member to this class, ask the maintainer (Juan) first.

	_FORCE_INLINE_ PropertyInfo added_usage(uint32_t in_fl) const {
		PropertyInfo pi = *this;
		pi.usage |= in_fl;
		return pi;
	}

	operator Dictionary() const;

	static PropertyInfo from_dict(const Dictionary &in_dict_arg);

	PropertyInfo() {}

	PropertyInfo(const Variant::Type in_type_arg, const String &in_name_arg, const PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_string = "", const uint32_t in_usage = PROPERTY_USAGE_DEFAULT, const StringName &in_class_name = StringName()) :
			type(in_type_arg),
			name(in_name_arg),
			hint(in_hint),
			hint_string(in_hint_string),
			usage(in_usage) {
		if (hint == PROPERTY_HINT_RESOURCE_TYPE) {
			class_name = hint_string;
		} else {
			class_name = in_class_name;
		}
	}

	PropertyInfo(const StringName &in_class_name) :
			type(Variant::OBJECT),
			class_name(in_class_name) {}

	explicit PropertyInfo(const NativeExtensionPropertyInfo &in_info) :
			type((Variant::Type)in_info.type),
			name(*reinterpret_cast<StringName *>(in_info.name)),
			class_name(*reinterpret_cast<StringName *>(in_info.class_name)),
			hint((PropertyHint)in_info.hint),
			hint_string(*reinterpret_cast<String *>(in_info.hint_string)),
			usage(in_info.usage) {}

	bool operator==(const PropertyInfo &in_info) const {
		return ((type == in_info.type) &&
				(name == in_info.name) &&
				(class_name == in_info.class_name) &&
				(hint == in_info.hint) &&
				(hint_string == in_info.hint_string) &&
				(usage == in_info.usage));
	}

	bool operator<(const PropertyInfo &in_info) const {
		return name < in_info.name;
	}

	// Need to be declared because ~PropertyInfo is specified.
	PropertyInfo(const PropertyInfo &) = default;
	PropertyInfo(PropertyInfo &&) = default;
	PropertyInfo &operator=(const PropertyInfo &) = default;
	PropertyInfo &operator=(PropertyInfo &&) = default;

	// This is _NO_INLINE_ to save on binary size.
	_NO_INLINE_ ~PropertyInfo() = default;
};

TypedArray<Dictionary> convert_property_list(const List<PropertyInfo> *in_list_arg);
TypedArray<Dictionary> convert_property_list(const Vector<PropertyInfo> &in_vector);
