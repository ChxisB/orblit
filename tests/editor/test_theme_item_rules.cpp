/**************************************************************************/
/*  test_theme_item_rules.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_theme_item_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/ui/theme_item_rules.h"

namespace TestThemeItemRules {

using namespace ThemeItemRules;

static List<StringName> names_of(std::initializer_list<const char *> in_names) {
	List<StringName> names;
	for (const char *name : in_names) {
		names.push_back(StringName(name));
	}
	return names;
}

TEST_CASE("[Editor][Theme] Every kind has an icon, a title and method names") {
	CHECK(String(get_icon_name(Theme::DATA_TYPE_COLOR)) == "Color");
	CHECK(String(get_icon_name(Theme::DATA_TYPE_SOUND)) == "AudioStream");
	CHECK(String(get_group_title(Theme::DATA_TYPE_FONT_SIZE)) == "Font Sizes");
	CHECK(get_method_name("set", Theme::DATA_TYPE_FONT_SIZE) == StringName("set_font_size"));
	CHECK(get_method_name("clear", Theme::DATA_TYPE_STYLEBOX) == StringName("clear_stylebox"));
	CHECK(get_method_name("rename", Theme::DATA_TYPE_ICON) == StringName("rename_icon"));
}

TEST_CASE("[Editor][Theme] The empty value matches the kind") {
	CHECK(get_empty_value(Theme::DATA_TYPE_COLOR) == Variant(Color()));
	CHECK(get_empty_value(Theme::DATA_TYPE_CONSTANT) == Variant(0));
	CHECK(get_empty_value(Theme::DATA_TYPE_FONT_SIZE) == Variant(-1));
	CHECK(get_empty_value(Theme::DATA_TYPE_STYLEBOX).get_type() == Variant::OBJECT);
	CHECK(get_empty_value(Theme::DATA_TYPE_MAX).get_type() == Variant::NIL);
}

TEST_CASE("[Editor][Theme] Resource kinds are the four that hold objects") {
	CHECK_FALSE(is_resource_kind(Theme::DATA_TYPE_COLOR));
	CHECK_FALSE(is_resource_kind(Theme::DATA_TYPE_CONSTANT));
	CHECK_FALSE(is_resource_kind(Theme::DATA_TYPE_FONT_SIZE));
	CHECK(is_resource_kind(Theme::DATA_TYPE_FONT));
	CHECK(is_resource_kind(Theme::DATA_TYPE_ICON));
	CHECK(is_resource_kind(Theme::DATA_TYPE_STYLEBOX));
	CHECK(is_resource_kind(Theme::DATA_TYPE_SOUND));
}

TEST_CASE("[Editor][Theme] Item lists follow the kinds of a theme") {
	Ref<Theme> theme;
	theme.instantiate();
	theme->set_color("accent", "Panel", Color(1, 0, 0));
	theme->set_constant("margin", "Panel", 4);
	theme->set_constant("gap", "Panel", 2);

	CHECK(list_items_of_kind(theme.ptr(), "Panel", Theme::DATA_TYPE_COLOR).size() == 1);
	CHECK(list_items_of_kind(theme.ptr(), "Panel", Theme::DATA_TYPE_CONSTANT).size() == 2);
	CHECK(list_items_of_kind(theme.ptr(), "Panel", Theme::DATA_TYPE_ICON).is_empty());
	CHECK(list_items_of_kind(theme.ptr(), "Other", Theme::DATA_TYPE_COLOR).is_empty());

	const Vector<ItemRef> everything = list_all_items(theme.ptr(), "Panel");
	REQUIRE(everything.size() == 3);
	CHECK(everything[0].data_type == Theme::DATA_TYPE_COLOR);
	CHECK(everything[1].data_type == Theme::DATA_TYPE_CONSTANT);
}

TEST_CASE("[Editor][Theme] Class items and custom items split a type") {
	Ref<Theme> default_theme;
	default_theme.instantiate();
	default_theme->set_color("accent", "Panel", Color());
	default_theme->set_constant("margin", "Panel", 1);

	Ref<Theme> theme;
	theme.instantiate();
	theme->set_color("accent", "Panel", Color(1, 0, 0));
	theme->set_color("extra", "Panel", Color(0, 1, 0));

	const Vector<ItemRef> class_items = list_class_items(theme.ptr(), default_theme.ptr(), "Panel");
	REQUIRE(class_items.size() == 1);
	CHECK(class_items[0].name == StringName("accent"));

	const Vector<ItemRef> custom_items = list_custom_items(theme.ptr(), default_theme.ptr(), "Panel");
	REQUIRE(custom_items.size() == 1);
	CHECK(custom_items[0].name == StringName("extra"));
}

TEST_CASE("[Editor][Theme] Rows merge sorted and mark the items the theme holds") {
	const Vector<ItemRow> rows = merge_item_rows(names_of({ "zeta", "alpha", "alpha" }), names_of({ "beta", "zeta" }));
	REQUIRE(rows.size() == 3);
	CHECK(rows[0].name == StringName("alpha"));
	CHECK_FALSE(rows[0].is_own);
	CHECK(rows[1].name == StringName("beta"));
	CHECK(rows[1].is_own);
	CHECK(rows[2].name == StringName("zeta"));
	CHECK(rows[2].is_own);
}

TEST_CASE("[Editor][Theme] The default item type follows variation bases") {
	Ref<Theme> default_theme;
	default_theme.instantiate();
	default_theme->set_type_variation("FlatButton", "Button");

	Ref<Theme> theme;
	theme.instantiate();

	CHECK(get_default_item_type(theme.ptr(), default_theme.ptr(), "Label") == StringName("Label"));
	CHECK(get_default_item_type(theme.ptr(), default_theme.ptr(), "FlatButton") == StringName("Button"));

	theme->set_type_variation("FlatButton", "Panel");
	CHECK(get_default_item_type(theme.ptr(), default_theme.ptr(), "FlatButton") == StringName("Panel"));
}

TEST_CASE("[Editor][Theme] Undo values and clearing follow what the theme holds") {
	Ref<Theme> theme;
	theme.instantiate();
	theme->set_color("accent", "Panel", Color(1, 0, 0));

	// A color that is missing reads as the empty color, so undo restores it by setting it.
	CHECK(get_undo_value(theme.ptr(), Theme::DATA_TYPE_COLOR, "accent", "Panel") == Variant(Color(1, 0, 0)));
	CHECK(get_undo_value(theme.ptr(), Theme::DATA_TYPE_COLOR, "missing", "Panel") == Variant(Color()));
	CHECK_FALSE(undo_clears_item(theme.ptr(), Theme::DATA_TYPE_COLOR, "missing", "Panel"));

	// A missing icon is removed again by the undo. A missing sound is set back to an empty sound.
	CHECK(undo_clears_item(theme.ptr(), Theme::DATA_TYPE_ICON, "missing", "Panel"));
	CHECK_FALSE(undo_clears_item(theme.ptr(), Theme::DATA_TYPE_SOUND, "missing", "Panel"));
	CHECK(get_undo_value(theme.ptr(), Theme::DATA_TYPE_ICON, "missing", "Panel").get_type() == Variant::OBJECT);
}

TEST_CASE("[Editor][Theme] Overrides copy plain values and leave resources empty") {
	Ref<Theme> default_theme;
	default_theme.instantiate();
	default_theme->set_constant("margin", "Panel", 7);

	CHECK(get_override_value(default_theme.ptr(), Theme::DATA_TYPE_CONSTANT, "margin", "Panel") == Variant(7));
	CHECK(get_override_value(default_theme.ptr(), Theme::DATA_TYPE_ICON, "margin", "Panel").get_type() == Variant::OBJECT);
}

TEST_CASE("[Editor][Theme] Copying fills only the items the target lacks") {
	Ref<Theme> source;
	source.instantiate();
	source->set_color("accent", "Base", Color(1, 0, 0));
	source->set_constant("margin", "Base", 5);

	Ref<Theme> target;
	target.instantiate();
	target->set_constant("margin", "Custom", 9);

	copy_missing_items(source.ptr(), target.ptr(), "Base", "Custom");

	CHECK(target->get_constant("margin", "Custom") == 9);
	CHECK(target->has_color("accent", "Custom"));
	CHECK(target->get_color("accent", "Custom") == Color());
}

} // namespace TestThemeItemRules

#endif // TOOLS_ENABLED
