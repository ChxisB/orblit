/**************************************************************************/
/*  theme_item_rules.h                                                    */

#pragma once

#include "core/containers/list.h"
#include "core/containers/vector.h"
#include "core/string/string_name.h"
#include "core/variant/variant.h"
#include "scene/resources/theme.h"

// The names the theme editors show for each kind of theme item, and which items a bulk removal takes.
// Nothing here touches a widget or the undo history.
namespace ThemeItemRules {

struct ItemRef {
	Theme::DataType data_type = Theme::DATA_TYPE_MAX;
	StringName name;
};

// The name of the editor icon that stands for a kind of item.
const char *get_icon_name(Theme::DataType in_data_type);

// The name of the Theme method that does a verb with one kind of item, like set_font_size or clear_icon.
StringName get_method_name(const char *in_verb, Theme::DataType in_data_type);

// What an item of one kind holds when it is created empty or imported without its data.
Variant get_empty_value(Theme::DataType in_data_type);

// Fonts, icons, styleboxes and sounds are resources. Colors, constants and font sizes are plain values.
bool is_resource_kind(Theme::DataType in_data_type);

// True when the theme itself holds the item. This is the has_* check of the kind, not has_theme_item.
bool has_own_item(const Theme *in_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type);

// The value a default override of an item starts from. Colors, constants and font sizes copy the default theme.
Variant get_override_value(const Theme *in_default_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type);

// The value an undo step restores for an item. A missing item gives the empty value of its kind.
Variant get_undo_value(const Theme *in_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type);

// True when undoing a change must remove an item that the theme did not hold before the change.
bool undo_clears_item(const Theme *in_theme, Theme::DataType in_data_type, const StringName &in_name, const StringName &in_type);

// Copies every item listed for in_listed_type in the source into the target, unless the target holds it already.
// Values are read from and written to in_type.
void copy_missing_items(const Theme *in_source, Theme *in_target, const StringName &in_listed_type, const StringName &in_type);

// One row of the item list in the type editor.
struct ItemRow {
	StringName name;
	bool is_own = false;
};

// Joins the names a default theme registers with the names the edited theme holds, sorted by name.
// A name in both lists counts as held by the edited theme.
Vector<ItemRow> merge_item_rows(const List<StringName> &in_default_names, const List<StringName> &in_own_names);

// The type whose registered items a type shows as defaults. A variation base wins, first from the edited theme
// and then from the default theme. A type without a base uses its own name.
StringName get_default_item_type(const Theme *in_theme, const Theme *in_default_theme, const StringName &in_type);

// The heading above the items of one kind. The text is marked for translation.
const char *get_group_title(Theme::DataType in_data_type);

// Every item of one kind that the theme holds for a type, in the order the theme lists them.
Vector<ItemRef> list_items_of_kind(const Theme *in_theme, const StringName &in_type, Theme::DataType in_data_type);

// The items a default theme registers for the type that the theme also holds.
Vector<ItemRef> list_class_items(const Theme *in_theme, const Theme *in_default_theme, const StringName &in_type);

// The items of the type that the default theme does not register.
Vector<ItemRef> list_custom_items(const Theme *in_theme, const Theme *in_default_theme, const StringName &in_type);

// Every item the theme holds for the type, kind by kind.
Vector<ItemRef> list_all_items(const Theme *in_theme, const StringName &in_type);

} // namespace ThemeItemRules
