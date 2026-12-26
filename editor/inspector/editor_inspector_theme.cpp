/**************************************************************************/
/*  editor_inspector_theme.cpp                                            */

#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/style_box_flat.h" // IWYU pragma: keep. `Ref` assignment needs the type.
#include "scene/scene_string_names.h"

namespace {

// Reads items of one theme type for one control.
class ThemeReader {
	Control *control;
	StringName type;

public:
	ThemeReader(Control *in_control, const StringName &in_type) :
			control(in_control), type(in_type) {}

	int constant(const StringName &in_item) const { return control->get_theme_constant(in_item, type); }
	Color color(const StringName &in_item) const { return control->get_theme_color(in_item, type); }
	Ref<Font> font(const StringName &in_item) const { return control->get_theme_font(in_item, type); }
	int font_size(const StringName &in_item) const { return control->get_theme_font_size(in_item, type); }
	Ref<Texture2D> icon(const StringName &in_item) const { return control->get_theme_icon(in_item, type); }
	Ref<StyleBox> style(const StringName &in_item) const { return control->get_theme_stylebox(in_item, type); }
	// Editor icons are found by name alone, so the type is unused.
	Ref<Texture2D> editor_icon(const StringName &in_item) const { return control->get_editor_theme_icon(in_item); }
};

int base_spacing_padding() {
	return int(GET_EDITOR_SETTING("interface/theme/base_spacing")) * 2;
}

// A control inside another inspector shares that inspector's cache.
bool is_nested_in_inspector(const EditorInspector *in_parent, const Control *in_control) {
	return in_parent && in_parent != in_control;
}

} // namespace

void EditorInspector::initialize_section_theme(EditorInspectorSection::ThemeCache &in_cache, Control *in_control) {
	EditorInspector *parent_inspector = _get_control_parent_inspector(in_control);
	if (is_nested_in_inspector(parent_inspector, in_control)) {
		in_cache = parent_inspector->section_theme_cache;
		return;
	}

	const ThemeReader tree(in_control, CACHED_NAME("Tree"));
	const ThemeReader editor(in_control, EditorStringName(Editor));
	const ThemeReader fonts(in_control, EditorStringName(EditorFonts));
	const ThemeReader section(in_control, CACHED_NAME("EditorInspectorSection"));
	const ThemeReader container(in_control, CACHED_NAME("EditorPropertyContainer"));
	const ThemeReader flat_button(in_control, SCENE_NAME(FlatButton));

	EditorInspectorSection::ThemeCache &cache = in_cache;

	cache.font = tree.font(SCENE_NAME(font));
	cache.font_size = tree.font_size(SCENE_NAME(font_size));
	cache.bold_font = fonts.font(CACHED_NAME("bold"));
	cache.bold_font_size = fonts.font_size(CACHED_NAME("bold_size"));
	cache.light_font = fonts.font(CACHED_NAME("main"));
	cache.light_font_size = fonts.font_size(CACHED_NAME("main_size"));

	cache.arrow = tree.icon(CACHED_NAME("arrow"));
	cache.arrow_collapsed = tree.icon(CACHED_NAME("arrow_collapsed"));
	cache.arrow_collapsed_mirrored = tree.icon(CACHED_NAME("arrow_collapsed_mirrored"));
	cache.help_icon = editor.editor_icon(CACHED_NAME("Help"));
	cache.icon_copy = editor.editor_icon(CACHED_NAME("ActionCopy"));
	cache.icon_copy_path = editor.editor_icon(CACHED_NAME("CopyEntityPath"));
	cache.icon_gui_animation_key = editor.editor_icon(CACHED_NAME("Key"));
	cache.icon_gui_revert = editor.editor_icon(CACHED_NAME("ReloadSmall"));
	cache.icon_paste = editor.editor_icon(CACHED_NAME("ActionPaste"));

	cache.font_color = editor.color(SCENE_NAME(font_color));
	cache.font_disabled_color = editor.color(CACHED_NAME("font_disabled_color"));
	cache.font_hover_mono_color = editor.color(CACHED_NAME("mono_color")) * Color(1, 1, 1, 0.925);
	cache.prop_subsection = editor.color(CACHED_NAME("prop_subsection"));
	cache.warning_color = editor.color(CACHED_NAME("warning_color"));

	cache.horizontal_separation = section.constant(CACHED_NAME("h_separation"));
	cache.indent_size = section.constant(CACHED_NAME("indent_size"));
	cache.inspector_margin = editor.constant(CACHED_NAME("inspector_margin"));
	cache.padding_size = base_spacing_padding();
	cache.vertical_separation = container.constant(CACHED_NAME("separation"));

	const ThemeReader check_button(in_control, CACHED_NAME("CheckButton"));
	cache.switch_on = check_button.icon(CACHED_NAME("checked"));
	cache.switch_off = check_button.icon(CACHED_NAME("unchecked"));
	cache.switch_on_mirrored = check_button.icon(CACHED_NAME("checked_mirrored"));
	cache.switch_off_mirrored = check_button.icon(CACHED_NAME("unchecked_mirrored"));

	cache.indent_box = section.style(CACHED_NAME("indent_box"));
	cache.icon_hover = flat_button.style(SCENE_NAME(hover));
}

void EditorInspector::initialize_category_theme(EditorInspectorCategory::ThemeCache &in_cache, Control *in_control) {
	EditorInspector *parent_inspector = _get_control_parent_inspector(in_control);
	if (is_nested_in_inspector(parent_inspector, in_control)) {
		in_cache = parent_inspector->category_theme_cache;
		return;
	}

	const ThemeReader tree(in_control, CACHED_NAME("Tree"));
	const ThemeReader editor(in_control, EditorStringName(Editor));
	const ThemeReader fonts(in_control, EditorStringName(EditorFonts));
	const ThemeReader styles(in_control, EditorStringName(EditorStyles));
	const ThemeReader category(in_control, CACHED_NAME("EditorInspectorCategory"));
	const ThemeReader container(in_control, CACHED_NAME("EditorPropertyContainer"));

	EditorInspectorCategory::ThemeCache &cache = in_cache;

	cache.background = category.style(CACHED_NAME("bg"));
	cache.bold_font = fonts.font(CACHED_NAME("bold"));
	cache.bold_font_size = fonts.font_size(CACHED_NAME("bold_size"));
	cache.font_color = tree.color(SCENE_NAME(font_color));

	cache.class_icon_size = editor.constant(CACHED_NAME("class_icon_size"));
	cache.horizontal_separation = tree.constant(CACHED_NAME("h_separation"));
	cache.vertical_separation = container.constant(CACHED_NAME("separation"));

	cache.icon_favorites = editor.editor_icon(CACHED_NAME("Favorites"));
	cache.icon_unfavorite = editor.editor_icon(CACHED_NAME("Unfavorite"));
	cache.icon_help = editor.editor_icon(CACHED_NAME("Help"));
	cache.icon_copy = editor.editor_icon(CACHED_NAME("ActionCopy"));
	cache.icon_paste = editor.editor_icon(CACHED_NAME("ActionPaste"));

	cache.class_font = fonts.font(CACHED_NAME("source"));
	cache.class_font_size = fonts.font_size(CACHED_NAME("source_size"));
	cache.class_color = category.color(CACHED_NAME("class_color"));
	cache.changed_color = category.color(CACHED_NAME("changed_color"));
	cache.icon_open = tree.icon(CACHED_NAME("arrow"));
	cache.icon_folded = tree.icon(CACHED_NAME("arrow_collapsed"));
	cache.icon_chip = category.style(CACHED_NAME("icon_chip"));
	cache.changed_pill = category.style(CACHED_NAME("changed_pill"));

	if (in_control != parent_inspector) {
		return;
	}
	// Only initialize for the inspector, as stand-alone categories won't need it.
	cache.sub_inspector_background = styles.style("sub_inspector_category_bg");
	for (int i = 0; i <= 16; i++) {
		cache.sub_inspector_color_background[i] = styles.style("sub_inspector_color_category_bg" + itos(i));
	}
}

void EditorInspector::initialize_property_theme(EditorProperty::ThemeCache &in_cache, Control *in_control) {
	EditorInspector *parent_inspector = _get_control_parent_inspector(in_control);
	if (is_nested_in_inspector(parent_inspector, in_control)) {
		in_cache = parent_inspector->property_theme_cache;
		return;
	}

	const ThemeReader tree(in_control, CACHED_NAME("Tree"));
	const ThemeReader editor(in_control, EditorStringName(Editor));
	const ThemeReader styles(in_control, EditorStringName(EditorStyles));
	const ThemeReader property(in_control, CACHED_NAME("EditorProperty"));
	const ThemeReader container(in_control, CACHED_NAME("EditorPropertyContainer"));
	const ThemeReader flat_button(in_control, SCENE_NAME(FlatButton));

	EditorProperty::ThemeCache &cache = in_cache;

	cache.background = property.style(CACHED_NAME("bg"));
	cache.background_selected = property.style(CACHED_NAME("bg_selected"));
	cache.child_background = property.style(CACHED_NAME("child_bg"));
	cache.hover = flat_button.style(SCENE_NAME(hover));

	cache.checked_icon = editor.editor_icon(CACHED_NAME("GuiChecked"));
	cache.copy_icon = editor.editor_icon(CACHED_NAME("ActionCopy"));
	cache.copy_node_path_icon = editor.editor_icon(CACHED_NAME("CopyEntityPath"));
	cache.delete_icon = editor.editor_icon(CACHED_NAME("Close"));
	cache.favorite_icon = editor.editor_icon(CACHED_NAME("Favorites"));
	cache.help_icon = editor.editor_icon(CACHED_NAME("Help"));
	cache.key_icon = editor.editor_icon(CACHED_NAME("Key"));
	cache.key_next_icon = editor.editor_icon(CACHED_NAME("KeyNext"));
	cache.override_icon = editor.editor_icon(CACHED_NAME("Override"));
	cache.paste_icon = editor.editor_icon(CACHED_NAME("ActionPaste"));
	cache.pin_icon = editor.editor_icon(CACHED_NAME("Pin"));
	cache.remove_icon = editor.editor_icon(CACHED_NAME("Remove"));
	cache.revert_icon = editor.editor_icon(CACHED_NAME("ReloadSmall"));
	cache.unchecked_icon = editor.editor_icon(CACHED_NAME("GuiUnchecked"));
	cache.unfavorite_icon = editor.editor_icon(CACHED_NAME("Unfavorite"));

	cache.font = tree.font(SCENE_NAME(font));
	cache.font_size = tree.font_size(SCENE_NAME(font_size));
	cache.font_offset = property.constant(CACHED_NAME("font_offset"));
	cache.horizontal_separation = tree.constant(CACHED_NAME("h_separation"));
	cache.inspector_property_height = editor.constant(CACHED_NAME("inspector_property_height"));
	cache.padding = base_spacing_padding();
	cache.vertical_separation = container.constant(CACHED_NAME("separation"));

	cache.property_color = property.color(CACHED_NAME("property_color"));
	cache.readonly_property_color = property.color(CACHED_NAME("readonly_color"));
	cache.readonly_warning_color = property.color(CACHED_NAME("readonly_warning_color"));
	cache.warning_color = property.color(CACHED_NAME("warning_color"));
	cache.property_color_w = editor.color(CACHED_NAME("property_color_w"));
	cache.property_color_x = editor.color(CACHED_NAME("property_color_x"));
	cache.property_color_y = editor.color(CACHED_NAME("property_color_y"));
	cache.property_color_z = editor.color(CACHED_NAME("property_color_z"));
	cache.sub_inspector_property_color = styles.color(CACHED_NAME("sub_inspector_property_color"));
	cache.changed_color = editor.color(CACHED_NAME("accent_color"));

	if (in_control != parent_inspector) {
		return;
	}
	// Only initialize for the inspector, as stand-alone properties won't need it.
	for (int i = 0; i <= 16; i++) {
		cache.sub_inspector_background[i] = styles.style("sub_inspector_property_bg" + itos(i));
	}
}
