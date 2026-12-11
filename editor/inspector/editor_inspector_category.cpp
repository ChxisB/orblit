/**************************************************************************/
/*  editor_inspector_category.cpp                                         */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/popup_menu.h"
#include "systems/display/accessibility_system.h"

namespace {

// Only a category named after a script class carries a path to load.
Ref<Script> load_category_script(const PropertyInfo &in_info) {
	const bool names_script_path = !in_info.hint_string.is_empty();
	if (names_script_path && !EditorNode::get_editor_data().is_type_recognized(in_info.name) && ResourceLoader::exists(in_info.hint_string, "Script")) {
		return ResourceLoader::load(in_info.hint_string, "Script");
	}
	return Ref<Script>();
}

} // namespace

void EditorInspectorCategory::register_members() {
	ADD_SIGNAL(MethodInfo("unfavorite_all"));
}

EditorInspectorCategory::EditorInspectorCategory() {
	set_focus_mode(FOCUS_ACCESSIBILITY);
}

void EditorInspectorCategory::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			connect(SCENE_NAME(theme_changed), member_callable(this, &EditorInspectorCategory::_theme_changed));
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			if (VBoxContainer *parent_box = Object::cast_to<VBoxContainer>(get_parent())) {
				parent_box->set_meta(CACHED_NAME("_has_categories"), true);
			}
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			_update_accessibility_element();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (is_favorite) {
				label = TTR("Favorites");
			}
			queue_accessibility_update();
		} break;

		case NOTIFICATION_DRAW: {
			_draw_header();
		} break;
	}
}

void EditorInspectorCategory::_update_accessibility_element() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);

	const String tooltip = get_tooltip_text();
	if (bool(GET_EDITOR_SETTING("interface/accessibility/property_descriptions")) && !tooltip.is_empty()) {
		String symbol = tooltip;
		String prologue;
		const bool is_doc_entry = !doc_class_name.is_empty();
		access->update_set_description(element, is_doc_entry ? EditorHelpBit::get_as_plain_text(symbol, prologue) : tooltip);
	}

	access->update_set_name(element, vformat(TTR("Category: %s"), label));
	access->update_set_popup_type(element, AccessibilitySystemEnums::AccessibilityPopupType::POPUP_MENU);
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SHOW_CONTEXT_MENU, member_callable(this, &EditorInspectorCategory::_accessibility_action_menu));
}

void EditorInspectorCategory::_accessibility_action_menu(const Variant &in_data_arg) {
	_popup_context_menu(get_screen_position());
}

Ref<StyleBox> EditorInspectorCategory::_get_background() const {
	if (color_level == -1) {
		return theme_cache.background;
	}
	if (color_level == 0) {
		return theme_cache.sub_inspector_background;
	}
	return theme_cache.sub_inspector_color_background[color_level];
}

void EditorInspectorCategory::_draw_header() {
	const Size2 whole = get_size();
	const Ref<StyleBox> background = _get_background();
	draw_style_box(background, Rect2(Vector2(), whole));

	const bool rtl = is_layout_rtl();
	const bool has_icon = icon.is_valid();
	const int gap = theme_cache.horizontal_separation;
	const int icon_extent = theme_cache.class_icon_size;
	const int icon_slot = gap + icon_extent;
	const Ref<Font> &font = theme_cache.bold_font;
	const int font_size = theme_cache.bold_font_size;

	int title_width = font->get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).width;
	if (has_icon) {
		title_width += icon_slot;
	}
	title_width = MIN(title_width, whole.width - background->get_minimum_size().width);

	// The content margins of the box can be uneven. Shift the row so it sits in the visible middle.
	const float margin_shift = background->get_content_margin(SIDE_TOP) - background->get_content_margin(SIDE_BOTTOM);
	int left = (whole.width - title_width) / 2;

	if (has_icon) {
		Point2 icon_pos = Point2(left, (whole.height - icon_extent) / 2 + margin_shift).round();
		if (rtl) {
			icon_pos.x = whole.width - icon_pos.x - icon_extent;
		}
		draw_texture_rect(icon, Rect2(icon_pos, Size2(icon_extent, icon_extent)));

		left += icon_slot;
		title_width -= icon_slot;
	}
	if (rtl) {
		left = whole.width - left - title_width;
	}

	// A text line gives real font metrics, so the title stays centered for any font and size.
	Ref<TextLine> line;
	line.instantiate();
	line->add_string(label, font, font_size);
	line->set_width(title_width);
	line->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	const float top = (whole.height - line->get_size().height) / 2 + margin_shift;
	line->draw(get_canvas_item(), Point2(left, top).round(), theme_cache.font_color);
}

Size2 EditorInspectorCategory::get_minimum_size() const {
	float height = 0;
	if (theme_cache.bold_font.is_valid()) {
		height = theme_cache.bold_font->get_height(theme_cache.bold_font_size);
	}
	if (icon.is_valid()) {
		height = MAX(theme_cache.class_icon_size, height);
	}
	height += theme_cache.vertical_separation;

	const Ref<StyleBox> background = _get_background();
	if (background.is_valid()) {
		height += background->get_content_margin(SIDE_BOTTOM) + background->get_content_margin(SIDE_TOP);
	}

	Size2 result;
	result.height = height;
	return result;
}

Control *EditorInspectorCategory::make_custom_tooltip(const String &in_text) const {
	if (doc_class_name.is_empty()) {
		// Not a doc entry, so the default tooltip is used.
		return nullptr;
	}
	return EditorHelpBitTooltip::make_tooltip(const_cast<EditorInspectorCategory *>(this), in_text);
}

void EditorInspectorCategory::set_doc_class_name(const String &in_name_arg) {
	doc_class_name = in_name_arg;
}

void EditorInspectorCategory::set_as_favorite() {
	is_favorite = true;
	_update_icon();
}

void EditorInspectorCategory::set_property_info(const PropertyInfo &in_info) {
	info = in_info;

	const Ref<Script> script = load_category_script(info);
	if (script.is_valid()) {
		const StringName class_name = EditorNode::get_editor_data().script_class_get_name(script->get_path());
		if (class_name != StringName()) {
			label = class_name;
		}
	}
	if (label.is_empty()) {
		label = info.name;
	}
	_update_icon();
}

void EditorInspectorCategory::set_color_level(int in_color_level) {
	RETURN_IF(in_color_level < -1 || in_color_level > 16);
	color_level = in_color_level;
	queue_redraw();
	update_minimum_size();
}

void EditorInspectorCategory::_update_icon() {
	if (is_favorite) {
		icon = theme_cache.icon_favorites;
		return;
	}

	icon = Ref<Texture2D>();
	const Ref<Script> script = load_category_script(info);
	if (script.is_valid()) {
		const StringName class_name = EditorNode::get_editor_data().script_class_get_name(script->get_path());
		icon = (class_name == StringName()) ? EditorNode::get_singleton()->get_object_icon(script.ptr()) : EditorNode::get_singleton()->get_class_icon(class_name);
	}
	if (icon.is_null() && !info.name.is_empty()) {
		icon = EditorNode::get_singleton()->get_class_icon(info.name);
	}
}

void EditorInspectorCategory::_theme_changed() {
	// This runs from the signal because the signal fires before the minimum size is updated.
	EditorInspector::initialize_category_theme(theme_cache, this);
	menu_icon_dirty = true;
	_update_icon();
}

void EditorInspectorCategory::gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> &click = in_event;
	if (click.is_null() || !click->is_pressed() || click->get_button_index() != MouseButton::RIGHT) {
		return;
	}
	_popup_context_menu(get_screen_position() + click->get_position());
}

void EditorInspectorCategory::_copy_category_values() {
	Dictionary values;
	for (const EditorProperty *property : category_properties) {
		values[property->get_edited_property()] = property->get_edited_property_value();
	}
	EditorInspector::set_property_clipboard(EditorInspector::PropertyClipboard::Type::CATEGORY, values);
}

void EditorInspectorCategory::_paste_category_values() {
	if (EditorInspector::get_property_clipboard_type() != EditorInspector::PropertyClipboard::Type::CATEGORY) {
		return;
	}
	const Dictionary values = EditorInspector::get_property_clipboard_value();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Paste category properties"));
	for (EditorProperty *property : category_properties) {
		const StringName &name = property->get_edited_property();
		if (property->is_read_only() || !values.has(name)) {
			continue;
		}
		undo_redo->add_do_property(property->get_edited_object(), name, values[name]);
		undo_redo->add_undo_property(property->get_edited_object(), name, property->get_edited_property_value());
	}
	undo_redo->commit_action();
}

void EditorInspectorCategory::_handle_menu_option(int in_option) {
	switch (in_option) {
		case MENU_UNFAVORITE_ALL: {
			emit_signal(CACHED_NAME("unfavorite_all"));
		} break;

		case MENU_OPEN_DOCS: {
			ScriptEditor::get_singleton()->goto_help("class:" + doc_class_name);
			ScriptEditor::get_singleton()->focus_editor();
		} break;

		case MENU_PASTE_VALUE: {
			_paste_category_values();
		} break;

		case MENU_COPY_VALUE: {
			_copy_category_values();
		} break;
	}
}

void EditorInspectorCategory::_create_menu() {
	menu = heap_new(PopupMenu);

	if (is_favorite) {
		menu->add_item(TTRC("Unfavorite All"), MENU_UNFAVORITE_ALL);
	} else {
		menu->add_icon_item(theme_cache.icon_copy, TTRC("Copy Category Values"), MENU_COPY_VALUE);
		menu->add_icon_item(theme_cache.icon_paste, TTRC("Paste Category Values"), MENU_PASTE_VALUE);
		if (!doc_class_name.is_empty()) {
			menu->add_item(TTRC("Open Documentation"), MENU_OPEN_DOCS);
			menu->set_item_disabled(-1, !EditorHelp::get_doc_data()->class_list.has(doc_class_name));
		}
	}

	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorInspectorCategory::_handle_menu_option));
	add_child(menu);
}

void EditorInspectorCategory::_refresh_menu_icons() {
	if (is_favorite) {
		menu->set_item_icon(menu->get_item_index(MENU_UNFAVORITE_ALL), theme_cache.icon_unfavorite);
	} else if (!doc_class_name.is_empty()) {
		menu->set_item_icon(menu->get_item_index(MENU_OPEN_DOCS), theme_cache.icon_help);
	}
	menu_icon_dirty = false;
}

void EditorInspectorCategory::_popup_context_menu(const Point2i &in_position) {
	if (menu == nullptr) {
		_create_menu();
	}
	if (!is_favorite) {
		const bool can_paste = EditorInspector::get_property_clipboard_type() == EditorInspector::PropertyClipboard::Type::CATEGORY;
		menu->set_item_disabled(MENU_PASTE_VALUE, !can_paste);
	}
	if (menu_icon_dirty) {
		_refresh_menu_icons();
	}

	menu->set_position(in_position);
	menu->reset_size();
	menu->popup();
}
