/**************************************************************************/
/*  font_dictionary_objects.h                                             */

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"

// The stand-ins that the rows of the font editors edit. Each row is a property
// of one of these, and the property's name carries the key of the dictionary.

// Language and script overrides, keyed by locale or script code.
class EditorPropertyFontMetaObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyFontMetaObject, RefCounted);

	Dictionary overrides;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;

public:
	void set_dict(const Dictionary &in_overrides) { overrides = in_overrides; }
	[[nodiscard]] Dictionary get_dict() const { return overrides; }
};

// Variation coordinates and OpenType features, keyed by tag. A row can revert
// to the default of its axis once the font's list of axes is set.
class EditorPropertyFontOTObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyFontOTObject, RefCounted);

	Dictionary values;
	Dictionary axes;

	[[nodiscard]] static int _tag_of(const String &in_property);

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

public:
	void set_dict(const Dictionary &in_values) { values = in_values; }
	[[nodiscard]] Dictionary get_dict() const { return values; }

	// Each axis maps a tag to its minimum, maximum and default.
	void set_defaults(const Dictionary &in_axes) { axes = in_axes; }
};
