/**************************************************************************/
/*  editor_inspector_category.cpp                                         */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/scene/stage_kind_names.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/popup_menu.h"
#include "systems/display/accessibility_system.h"

namespace {

// Only a category named after a script class carries a path to load.
Ref<Script> load_category_script(const PropertyInfo &in_info) {
	const bool names_script_path = !in_info.hint_string.is_empty();
	if (names_script_path && ResourceLoader::exists(in_info.hint_string, "Script") && !EditorNode::get_editor_data().is_type_recognized(in_info.name)) {
		return ResourceLoader::load(in_info.hint_string, "Script");
	}
	return Ref<Script>();
}

// The words of a class name in sentence case, so "GPUParticlesAttractor3D"
// reads "GPU particles attractor".
String get_class_words(const String &in_class) {
	const String words = EditorPropertyNameProcessor::get_singleton()->process_name(in_class.to_snake_case(), EditorPropertyNameProcessor::STYLE_CAPITALIZED);
	PackedStringArray parts = words.split(" ", false);
	const int last = parts.size() - 1;
	if (last > 0 && (parts[last] == "2D" || parts[last] == "3D")) {
		parts.remove_at(last);
	}
	for (int i = 1; i < parts.size(); i++) {
		if (parts[i] != parts[i].to_upper()) {
			parts.write[i] = parts[i].to_lower();
		}
	}
	return String(" ").join(parts);
}

Ref<TextLine> make_head_line(const String &in_text, const Ref<Font> &in_font, int in_font_size) {
	Ref<TextLine> line;
	line.instantiate();
	line->add_string(in_text, in_font, in_font_size);
	return line;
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
			_draw_head();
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

Size2 EditorInspectorCategory::_get_chip_size() const {
	const Size2 padding = theme_cache.icon_chip.is_valid() ? theme_cache.icon_chip->get_minimum_size() : Size2();
	return padding + Size2(theme_cache.class_icon_size, theme_cache.class_icon_size);
}

// Where something sits in the head, its distance measured from the reading
// start and its height centered.
Rect2 EditorInspectorCategory::_place_in_head(float in_from, const Size2 &in_size) const {
	const float x = is_layout_rtl() ? get_size().width - in_from - in_size.width : in_from;
	return Rect2(Point2(x, (get_size().height - in_size.height) / 2).round(), in_size);
}

// Returns the width the line took, trimmed to the room it has. A line set to no
// width at all would draw in full, so it is left out.
float EditorInspectorCategory::_draw_head_line(const Ref<TextLine> &in_line, const Color &in_color, float in_from, float in_width) {
	const float width = MIN(in_line->get_size().width, in_width);
	if (width <= 0) {
		return 0;
	}
	in_line->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS_FORCE);
	in_line->set_width(width);
	in_line->draw(get_canvas_item(), _place_in_head(in_from, Size2(width, in_line->get_size().height)).position, in_color);
	return width;
}

// Draws the fold arrow and the changed count at the far end, and returns where
// they begin. The count loses its word when the names need the room.
float EditorInspectorCategory::_draw_head_end(float in_right, float in_names_end) {
	const int gap = theme_cache.horizontal_separation;
	float right = in_right;
	const Ref<Texture2D> &arrow = is_folded() ? theme_cache.icon_folded : theme_cache.icon_open;
	if (can_fold && arrow.is_valid()) {
		right -= arrow->get_width();
		draw_texture_rect(arrow, _place_in_head(right, arrow->get_size()));
		right -= gap;
	}

	const int changed = get_changed_count();
	if (changed == 0) {
		return right;
	}
	const Size2 padding = theme_cache.changed_pill->get_minimum_size();
	Ref<TextLine> line = make_head_line(vformat(TTRN("%d changed", "%d changed", changed), changed), theme_cache.class_font, theme_cache.class_font_size);
	if (right - gap - padding.width - line->get_size().width < in_names_end) {
		line = make_head_line(itos(changed), theme_cache.class_font, theme_cache.class_font_size);
	}
	const Size2 pill = padding + line->get_size();
	right -= pill.width;
	draw_style_box(theme_cache.changed_pill, _place_in_head(right, pill));
	_draw_head_line(line, theme_cache.changed_color, right + theme_cache.changed_pill->get_content_margin(SIDE_LEFT), line->get_size().width);
	return right - gap;
}

// An icon chip, the plain title and the class name, then the changed count and
// the fold arrow.
void EditorInspectorCategory::_draw_head() {
	const Ref<StyleBox> background = _get_background();
	draw_style_box(background, Rect2(Vector2(), get_size()));

	const int gap = theme_cache.horizontal_separation;
	float from = background->get_content_margin(SIDE_LEFT);
	if (icon.is_valid()) {
		const Rect2 chip = _place_in_head(from, _get_chip_size());
		const Size2 icon_size = Size2(theme_cache.class_icon_size, theme_cache.class_icon_size);
		draw_style_box(theme_cache.icon_chip, chip);
		draw_texture_rect(icon, Rect2((chip.get_center() - icon_size / 2).round(), icon_size));
		from += chip.size.width + gap;
	}

	const Ref<TextLine> title = make_head_line(label, theme_cache.bold_font, theme_cache.bold_font_size);
	const Ref<TextLine> class_line = make_head_line(class_text, theme_cache.class_font, theme_cache.class_font_size);
	const float names_end = from + title->get_size().width + gap + class_line->get_size().width;
	const float end = _draw_head_end(get_size().width - background->get_content_margin(SIDE_RIGHT), names_end);
	from += _draw_head_line(title, theme_cache.font_color, from, end - from) + gap;
	// Room for only a letter or two of the class says nothing.
	if (end - from >= theme_cache.class_font_size * 3) {
		_draw_head_line(class_line, theme_cache.class_color, from, end - from);
	}
	if (has_focus(true)) {
		draw_style_box(get_theme_stylebox(CACHED_NAME("focus"), CACHED_NAME("Button")), Rect2(Vector2(), get_size()));
	}
}

Size2 EditorInspectorCategory::get_minimum_size() const {
	float height = 0;
	if (theme_cache.bold_font.is_valid()) {
		height = theme_cache.bold_font->get_height(theme_cache.bold_font_size);
	}
	if (icon.is_valid()) {
		height = MAX(_get_chip_size().height, height);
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

String EditorInspectorCategory::get_plain_name(const String &in_class) {
	// The bases every placed thing shares read better by what their card holds.
	if (in_class == "Entity") {
		return TTR("Entity");
	}
	if (in_class == "Entity3D") {
		return TTR("Position and visibility");
	}
	if (in_class == "VisualInstance3D") {
		return TTR("Appearance");
	}
	const String plain = StageKindNames::get_plain_name(in_class);
	return plain.is_empty() ? get_class_words(in_class) : plain;
}

void EditorInspectorCategory::set_property_info(const PropertyInfo &in_info) {
	info = in_info;
	label = info.name;

	// Without a hint it is a group a script named, which keeps its own words.
	if (!info.hint_string.is_empty()) {
		class_text = info.name;
		const Ref<Script> script = load_category_script(info);
		if (script.is_valid()) {
			const StringName class_name = EditorNode::get_editor_data().script_class_get_name(script->get_path());
			if (class_name != StringName()) {
				class_text = class_name;
			}
		}
		label = get_plain_name(class_text.get_basename());
	}
	_update_icon();
}

void EditorInspectorCategory::set_card(Object *in_object, Control *in_rows, bool in_can_fold) {
	card_object = in_object->get_instance_id();
	card_rows = in_rows;
	can_fold = in_can_fold;
	card_rows->set_visible(!is_folded());
	set_focus_mode(can_fold ? FOCUS_ALL : FOCUS_ACCESSIBILITY);
}

void EditorInspectorCategory::count_property(EditorProperty *in_property) {
	if (in_property->is_read_only()) {
		return;
	}
	counted_properties.push_back(in_property->get_edited_property());
	in_property->connect(CACHED_NAME("property_can_revert_changed"), member_callable(static_cast<CanvasItem *>(this), &CanvasItem::queue_redraw).unbind(2));
}

int EditorInspectorCategory::get_changed_count() const {
	Object *object = ObjectRegistry::get_instance(card_object);
	RETURN_VALUE_IF_NULL(object, 0);

	int changed = 0;
	for (const StringName &name : counted_properties) {
		if (EditorPropertyRevert::can_property_revert(object, name)) {
			changed++;
		}
	}
	return changed;
}

// The object keeps the names of its folded cards beside its open sections.
String EditorInspectorCategory::_get_fold_key() const {
	return "folded_card/" + info.name;
}

bool EditorInspectorCategory::is_folded() const {
	Object *object = ObjectRegistry::get_instance(card_object);
	return can_fold && object != nullptr && object->editor_is_section_unfolded(_get_fold_key());
}

void EditorInspectorCategory::set_folded(bool in_folded) {
	Object *object = ObjectRegistry::get_instance(card_object);
	if (!can_fold || object == nullptr) {
		return;
	}
	object->editor_set_section_unfold(_get_fold_key(), in_folded);
	card_rows->set_visible(!in_folded);
	queue_redraw();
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
	// Class icons come from the running editor.
	if (!EditorNode::get_singleton()) {
		return;
	}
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
	if (can_fold && in_event->is_action_pressed(CACHED_NAME("ui_accept"))) {
		set_folded(!is_folded());
		accept_event();
		return;
	}
	const Ref<InputEventMouseButton> &click = in_event;
	if (click.is_null() || !click->is_pressed()) {
		return;
	}
	if (click->get_button_index() == MouseButton::RIGHT) {
		_popup_context_menu(get_screen_position() + click->get_position());
	} else if (click->get_button_index() == MouseButton::LEFT && can_fold) {
		set_folded(!is_folded());
		accept_event();
	}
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
