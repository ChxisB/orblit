/**************************************************************************/
/*  theme_item_rules.cpp                                                  */

#include "editor/scene/ui/theme_item_rules.h"

#include <iterator>

namespace ThemeItemRules {

namespace {

struct KindLook {
	const char *icon;
	const char *group_title;
	const char *method_suffix;
};

// The rows follow the order of Theme::DataType.
const KindLook kind_looks[] = {
	{ "Color", TTRC("Colors"), "color" },
	{ "MemberConstant", TTRC("Constants"), "constant" },
	{ "FontItem", TTRC("Fonts"), "font" },
	{ "FontSize", TTRC("Font Sizes"), "font_size" },
	{ "ImageTexture", TTRC("Icons"), "icon" },
	{ "StyleBoxFlat", TTRC("Styleboxes"), "stylebox" },
	{ "AudioStream", TTRC("Sounds"), "sound" },
};
static_assert(std::size(kind_looks) == Theme::DATA_TYPE_MAX, "Every theme data type needs a look.");

struct RowOrder {
	bool operator()(const ItemRow &in_left, const ItemRow &in_right) const {
		return StringName::AlphCompare()(in_left.name, in_right.name);
	}
};

int find_row(const Vector<ItemRow> &in_rows, const StringName &in_name) {
	for (int i = 0; i < in_rows.size(); i++) {
		if (in_rows[i].name == in_name) {
			return i;
		}
	}
	return -1;
}

void append_names(Vector<ItemRef> &out_items, Theme::DataType in_data_type, const List<StringName> &in_names) {
	for (const StringName &name : in_names) {
		out_items.push_back({ in_data_type, name });
	}
}

} // namespace

const char *get_icon_name(Theme::DataType in_data_type) {
	return kind_looks[in_data_type].icon;
}

const char *get_group_title(Theme::DataType in_data_type) {
	return kind_looks[in_data_type].group_title;
}

StringName get_method_name(const char *in_verb, Theme::DataType in_data_type) {
	return StringName(String(in_verb) + "_" + kind_looks[in_data_type].method_suffix);
}

Variant get_empty_value(Theme::DataType in_data_type) {
	switch (in_data_type) {
		case Theme::DATA_TYPE_COLOR:
			return Color();
		case Theme::DATA_TYPE_CONSTANT:
			return 0;
		case Theme::DATA_TYPE_FONT:
			return Ref<Font>();
		case Theme::DATA_TYPE_FONT_SIZE:
			return -1;
		case Theme::DATA_TYPE_ICON:
			return Ref<Texture2D>();
		case Theme::DATA_TYPE_STYLEBOX:
			return Ref<StyleBox>();
		case Theme::DATA_TYPE_SOUND:
			return Ref<AudioStream>();
		case Theme::DATA_TYPE_MAX:
			break;
	}
	return Variant();
}

bool has_own_item(const Theme *in_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type) {
	switch (in_data_type) {
		case Theme::DATA_TYPE_COLOR:
			return in_theme->has_color(in_name, in_type);
		case Theme::DATA_TYPE_CONSTANT:
			return in_theme->has_constant(in_name, in_type);
		case Theme::DATA_TYPE_FONT:
			return in_theme->has_font(in_name, in_type);
		case Theme::DATA_TYPE_FONT_SIZE:
			return in_theme->has_font_size(in_name, in_type);
		case Theme::DATA_TYPE_ICON:
			return in_theme->has_icon(in_name, in_type);
		case Theme::DATA_TYPE_STYLEBOX:
			return in_theme->has_stylebox(in_name, in_type);
		case Theme::DATA_TYPE_SOUND:
			return in_theme->has_sound(in_name, in_type);
		case Theme::DATA_TYPE_MAX:
			break;
	}
	return false;
}

bool is_resource_kind(Theme::DataType in_data_type) {
	return in_data_type != Theme::DATA_TYPE_COLOR && in_data_type != Theme::DATA_TYPE_CONSTANT && in_data_type != Theme::DATA_TYPE_FONT_SIZE && in_data_type != Theme::DATA_TYPE_MAX;
}

Variant get_override_value(const Theme *in_default_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type) {
	// The getters of plain values answer with the empty value on their own when the item is missing.
	if (!is_resource_kind(in_data_type)) {
		return in_default_theme->get_theme_item(in_data_type, in_name, in_type);
	}
	return get_empty_value(in_data_type);
}

Variant get_undo_value(const Theme *in_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type) {
	if (!is_resource_kind(in_data_type) || has_own_item(in_theme, in_data_type, in_name, in_type)) {
		return in_theme->get_theme_item(in_data_type, in_name, in_type);
	}
	return get_empty_value(in_data_type);
}

bool undo_clears_item(const Theme *in_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type) {
	// A sound that did not exist comes back as an empty sound, not as a removed one.
	const bool is_clearable = is_resource_kind(in_data_type) && in_data_type != Theme::DATA_TYPE_SOUND;
	return is_clearable && !has_own_item(in_theme, in_data_type, in_name, in_type);
}

void copy_missing_items(const Theme *in_source, Theme *in_target, const StringName &in_listed_type, const StringName &in_type) {
	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		const Theme::DataType data_type = (Theme::DataType)slot;
		for (const ItemRef &listed : list_items_of_kind(in_source, in_listed_type, data_type)) {
			if (!has_own_item(in_target, data_type, listed.name, in_type)) {
				in_target->set_theme_item(data_type, listed.name, in_type, in_source->get_theme_item(data_type, listed.name, in_type));
			}
		}
	}
}

Vector<ItemRow> merge_item_rows(const List<StringName> &in_default_names, const List<StringName> &in_own_names) {
	Vector<ItemRow> rows;
	for (const StringName &registered : in_default_names) {
		if (find_row(rows, registered) < 0) {
			rows.push_back({ registered, false });
		}
	}
	for (const StringName &held : in_own_names) {
		const int existing = find_row(rows, held);
		if (existing >= 0) {
			rows.write[existing].is_own = true;
		} else {
			rows.push_back({ held, true });
		}
	}
	rows.sort_custom<RowOrder>();
	return rows;
}

StringName get_default_item_type(const Theme *in_theme, const Theme *in_default_theme, const StringName &in_type) {
	const StringName own_base = in_theme->get_type_variation_base(in_type);
	if (own_base != StringName()) {
		return own_base;
	}
	const StringName default_base = in_default_theme->get_type_variation_base(in_type);
	return default_base != StringName() ? default_base : in_type;
}

Vector<ItemRef> list_items_of_kind(const Theme *in_theme, const StringName &in_type, Theme::DataType in_data_type) {
	List<StringName> names;
	in_theme->get_theme_item_list(in_data_type, in_type, &names);

	Vector<ItemRef> items;
	append_names(items, in_data_type, names);
	return items;
}

Vector<ItemRef> list_class_items(const Theme *in_theme, const Theme *in_default_theme, const StringName &in_type) {
	Vector<ItemRef> items;
	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		const Theme::DataType data_type = (Theme::DataType)slot;
		for (const ItemRef &registered : list_items_of_kind(in_default_theme, in_type, data_type)) {
			if (in_theme->has_theme_item_nocheck(data_type, registered.name, in_type)) {
				items.push_back(registered);
			}
		}
	}
	return items;
}

Vector<ItemRef> list_custom_items(const Theme *in_theme, const Theme *in_default_theme, const StringName &in_type) {
	Vector<ItemRef> items;
	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		const Theme::DataType data_type = (Theme::DataType)slot;
		for (const ItemRef &held : list_items_of_kind(in_theme, in_type, data_type)) {
			if (!in_default_theme->has_theme_item_nocheck(data_type, held.name, in_type)) {
				items.push_back(held);
			}
		}
	}
	return items;
}

Vector<ItemRef> list_all_items(const Theme *in_theme, const StringName &in_type) {
	Vector<ItemRef> items;
	for (int slot = 0; slot < Theme::DATA_TYPE_MAX; slot++) {
		items.append_array(list_items_of_kind(in_theme, in_type, (Theme::DataType)slot));
	}
	return items;
}

} // namespace ThemeItemRules
