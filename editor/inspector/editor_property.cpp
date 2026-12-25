/**************************************************************************/
/*  editor_property.cpp                                                   */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/scene_string_names.h"
#include "scene/ui/separator.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"

namespace {

// A rectangle loses width at its outer edge. A right to left layout keeps the opposite edge fixed.
void take_width(Rect2 &io_rect, real_t in_width, bool in_rtl) {
	io_rect.size.x -= in_width;
	if (in_rtl) {
		io_rect.position.x += in_width;
	}
}

// The tooltip text and the accessibility text both put a custom description after the other lines.
void append_description(String &io_text, const String &in_description) {
	if (in_description.is_empty()) {
		return;
	}
	if (!io_text.is_empty()) {
		io_text += '\n';
	}
	io_text += in_description;
}

// A node that has a scene state of its own may carry a value that differs from the class default.
bool is_value_potential_override(Entity *in_node, const String &in_property) {
	// A value can override another when the node is foreign (inherited or an instance), because the original may come
	// from another scene. It can also when the node belongs to the scene and the original comes from a script.
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	Vector<SceneState::PackState> states_stack = PropertyUtils::get_node_states_stack(in_node, edited_scene);
	if (!states_stack.is_empty()) {
		return true;
	}
	bool is_valid_default = false;
	bool is_class_default = false;
	PropertyUtils::get_property_default_value(in_node, in_property, &is_valid_default, &states_stack, false, nullptr, &is_class_default);
	return !is_class_default;
}

bool is_scene_root(const Entity *in_node) {
	for (int i = 0; i < EditorNode::get_editor_data().get_edited_scene_count(); ++i) {
		if (EditorNode::get_editor_data().get_edited_scene_root(i) == in_node) {
			return true;
		}
	}
	return false;
}

// Offers a property editor to the first category above the container that holds it.
void register_with_category(EditorProperty *in_property, Entity *in_container, Entity *in_child) {
	for (int i = in_child->get_index() - 1; i >= 0; i--) {
		EditorInspectorCategory *category = Object::cast_to<EditorInspectorCategory>(in_container->get_child(i));
		if (category) {
			category->register_property(in_property);
			return;
		}
	}
}

} // namespace

Variant EditorPropertyRevert::get_property_revert_value(Object *in_object, const StringName &in_property, bool *out_is_valid) {
	if (!in_object->property_can_revert(in_property)) {
		return PropertyUtils::get_property_default_value(in_object, in_property, out_is_valid);
	}
	if (out_is_valid) {
		*out_is_valid = true;
	}
	return in_object->property_get_revert(in_property);
}

bool EditorPropertyRevert::can_property_revert(Object *in_object, const StringName &in_property, const Variant *in_custom_current_value) {
	bool is_valid_revert = false;
	const Variant revert_value = get_property_revert_value(in_object, in_property, &is_valid_revert);
	if (!is_valid_revert) {
		return false;
	}
	const Variant current_value = in_custom_current_value ? *in_custom_current_value : in_object->get(in_property);
	return PropertyUtils::is_property_value_different(in_object, current_value, revert_value);
}

String EditorProperty::get_property_warning(Object *in_object, const StringName &in_property) {
	const Variant name = in_property;
	const Variant *arguments[1] = { &name };
	Callable::CallError call_error;
	const String warning = in_object->callp(CACHED_NAME("_get_property_warning"), arguments, 1, call_error);
	return call_error.error == Callable::CallError::CALL_OK ? warning : String();
}

void EditorProperty::emit_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field, bool in_changing) {
	Variant args[4] = { in_property, in_value, in_field, in_changing };
	const Variant *argptrs[4] = { &args[0], &args[1], &args[2], &args[3] };

	cache[in_property] = in_value;
	emit_signalp(CACHED_NAME("property_changed"), (const Variant **)argptrs, 4);
}

String EditorProperty::get_tooltip_string(const String &in_string_arg) const {
	// A long tooltip is cut, so that it does not cover the screen.
	constexpr int TOOLTIP_MAX_LENGTH = 100;
	const String shown = in_string_arg.left(TOOLTIP_MAX_LENGTH).strip_edges();
	return in_string_arg.length() > TOOLTIP_MAX_LENGTH ? shown + "..." : shown;
}

Size2 EditorProperty::_get_children_minimum_size() const {
	Size2 minimum;
	for (int i = 0; i < get_child_count(); i++) {
		Control *child = as_sortable_control(get_child(i));
		const bool is_side_part = child == bottom_editor || child == left_container || child == right_container;
		if (child && !is_side_part) {
			minimum = minimum.max(child->get_combined_minimum_size());
		}
	}
	return minimum;
}

Size2 EditorProperty::get_minimum_size() const {
	if (theme_cache.font.is_null()) {
		// The theme is not there yet.
		return Vector2();
	}

	Size2 minimum = _get_children_minimum_size();
	const bool label_empty = label.is_empty();
	if (!label_empty) {
		// Text clipping is off when the width is 0 or less, so one more pixel is added.
		minimum.width += theme_cache.font_offset + theme_cache.horizontal_separation + 1;
	}

	// The revert button always counts. Values change all the time, and the width should not follow them.
	const struct {
		bool shown;
		const Ref<Texture2D> &icon;
	} side_icons[] = {
		{ !is_read_only(), theme_cache.revert_icon },
		{ pinned, theme_cache.pin_icon },
		{ keying, theme_cache.key_icon },
		{ deletable, theme_cache.delete_icon },
		{ checkable, theme_cache.checked_icon },
	};
	const int icon_gap = theme_cache.padding + theme_cache.horizontal_separation;
	for (const auto &side : side_icons) {
		if (side.shown) {
			minimum.width += side.icon->get_width() + icon_gap;
		}
	}

	for (const Control *container : { (const Control *)left_container, (const Control *)right_container }) {
		const Size2 container_minimum = container->get_combined_minimum_size();
		minimum.width += container_minimum.x;
		minimum.height = MAX(minimum.height, container_minimum.y);
	}

	if (bottom_editor != nullptr && bottom_editor->is_visible()) {
		_add_bottom_editor_height(minimum, label_empty);
	}
	minimum.height = MAX(minimum.height, theme_cache.inspector_property_height);
	return minimum;
}

void EditorProperty::_add_bottom_editor_height(Size2 &io_minimum, bool in_label_empty) const {
	// Without a label, the row above the bottom editor takes no height of its own.
	if (io_minimum.height > 0 || !in_label_empty) {
		io_minimum.height = MAX(io_minimum.height, theme_cache.inspector_property_height);
	}
	io_minimum.height += in_label_empty ? 0 : _get_v_separation();
	const Size2 bottom_minimum = bottom_editor->get_combined_minimum_size();
	io_minimum.height += bottom_minimum.height;
	io_minimum.width = MAX(io_minimum.width, bottom_minimum.width);
}

void EditorProperty::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED:
			EditorInspector::initialize_property_theme(theme_cache, this);
			break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_accessibility_element();
			break;
		case NOTIFICATION_SORT_CHILDREN:
			_sort_row_children();
			break;
		case NOTIFICATION_DRAW:
			_draw_row();
			break;
		case NOTIFICATION_ENTER_STAGE:
			_join_inspector();
			break;
		case NOTIFICATION_EXIT_STAGE:
			if (has_borders) {
				get_parent()->disconnect(SCENE_NAME(theme_changed), member_callable(this, &EditorProperty::_update_property_bg));
			}
			break;
		case NOTIFICATION_MOUSE_EXIT_SELF:
		case NOTIFICATION_MOUSE_EXIT:
			_clear_hover();
			break;
	}
}

bool EditorProperty::_wants_accessibility_description() const {
	return bool(GET_EDITOR_SETTING("interface/accessibility/property_descriptions")) && !get_tooltip_text().is_empty();
}

String EditorProperty::_get_accessibility_description() const {
	const String tooltip = get_tooltip_text();
	if (!has_doc_tooltip) {
		return tooltip;
	}
	const EditorInspector *inspector = get_parent_inspector();
	String prologue;
	if (inspector) {
		append_description(prologue, inspector->get_custom_property_description(tooltip));
	}
	return EditorHelpBit::get_as_plain_text(tooltip, prologue);
}

void EditorProperty::_update_accessibility_element() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	accessibility->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);
	if (_wants_accessibility_description()) {
		accessibility->update_set_description(element, _get_accessibility_description());
	}
	accessibility->update_set_name(element, vformat(TTR("Property: %s"), label));
	accessibility->update_set_popup_type(element, AccessibilitySystemEnums::AccessibilityPopupType::POPUP_MENU);
	accessibility->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SHOW_CONTEXT_MENU, member_callable(this, &EditorProperty::_accessibility_action_menu));
	accessibility->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &EditorProperty::_accessibility_action_click));
	accessibility->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_READONLY, read_only);
	if (checkable) {
		accessibility->update_set_checked(element, checked);
	}
}

void EditorProperty::_join_inspector() {
	EditorInspector *parent_inspector = get_parent_inspector();
	EditorInspector *inspector = parent_inspector ? parent_inspector->get_root_inspector() : nullptr;
	set_shortcut_context(inspector);

	if (has_borders) {
		get_parent()->connect(SCENE_NAME(theme_changed), member_callable(this, &EditorProperty::_update_property_bg));
		_update_property_bg();
	}

	// Sections and categories on the way up to the inspector list the editors below them.
	Entity *container = get_parent();
	Entity *child = nullptr;
	for (; container && container != inspector; child = container, container = container->get_parent()) {
		if (child && container->get_meta(CACHED_NAME("_has_categories"), false).operator bool()) {
			register_with_category(this, container, child);
			return;
		}
		EditorInspectorSection *section = Object::cast_to<EditorInspectorSection>(container);
		if (section) {
			section->register_property(this);
		}
	}
}

void EditorProperty::_clear_hover() {
	if (!(keying_hover || revert_hover || check_hover || delete_hover)) {
		return;
	}
	keying_hover = revert_hover = check_hover = delete_hover = false;
	queue_redraw();
}

EditorProperty::ChildMeasure EditorProperty::_measure_row_children(const Size2 &in_size, const Size2 &in_left, const Size2 &in_right) const {
	ChildMeasure measure;
	measure.room = in_size.width * (1.0 - split_ratio) - name_fixed_size;
	measure.height = theme_cache.inspector_property_height;
	for (int i = 0; i < get_child_count(); i++) {
		Control *child = as_sortable_control(get_child(i));
		if (!child || child == bottom_editor) {
			continue;
		}
		Size2 child_minimum;
		if (child == left_container) {
			child_minimum = in_left;
		} else if (child == right_container) {
			child_minimum = in_right;
		} else {
			child_minimum = child->get_combined_minimum_size();
			measure.min_width = MAX(measure.min_width, child_minimum.width);
			measure.room = MAX(measure.room, measure.min_width);
			measure.none = false;
		}
		measure.height = MAX(measure.height, child_minimum.height);
	}
	return measure;
}

Rect2 EditorProperty::_place_value_rect(const Size2 &in_size, const ChildMeasure &in_measure) {
	const bool rtl = is_layout_rtl();
	if (in_measure.none) {
		text_size = in_size.width;
		return Rect2(in_size.width - 1, 0, 1, in_measure.height);
	}
	if (!draw_label) {
		text_size = 0;
		return Rect2(1, 0, in_size.width - 1, in_measure.height);
	}
	text_size = MAX(0, in_size.width - (in_measure.room + theme_cache.horizontal_separation));
	const real_t left = rtl ? 1 : in_size.width - in_measure.room;
	return Rect2(left, 0, in_measure.room, in_measure.height);
}

void EditorProperty::_reserve_icon_room(Rect2 &io_rect, bool in_no_children) {
	const bool rtl = is_layout_rtl();
	const int separation = theme_cache.horizontal_separation;
	const int half_padding = theme_cache.padding / 2;
	if (keying) {
		const Ref<Texture2D> &key = use_keying_next() ? theme_cache.key_next_icon : theme_cache.key_icon;
		take_width(io_rect, key->get_width() + half_padding + separation, rtl);
		if (in_no_children) {
			// The full padding keeps the text away from the revert button.
			text_size -= key->get_width() + half_padding * (2 * EDSCALE) + separation;
		}
	}
	if (deletable) {
		const int delete_width = theme_cache.delete_icon->get_width() + half_padding;
		take_width(io_rect, delete_width + separation, rtl);
		if (in_no_children) {
			text_size -= delete_width + separation;
		}
	}
	// The outer side needs a gap whenever one of the two icons is there.
	if (keying || deletable) {
		take_width(io_rect, separation, rtl);
	}
}

void EditorProperty::_fit_value_rect(Rect2 &io_rect, const Size2 &in_size, const Size2 &in_left, real_t in_min_width) {
	const bool rtl = is_layout_rtl();
	// The value editors keep their minimum width.
	const real_t shortfall = io_rect.size.x - in_min_width;
	if (shortfall < 0) {
		text_size += shortfall;
		io_rect.size.x = in_min_width;
		if (!rtl) {
			io_rect.position.x += shortfall;
		}
	}
	// The left container keeps its minimum width as well.
	if (rtl) {
		const real_t left_width = in_size.x - (io_rect.position.x + io_rect.size.x);
		if (left_width < in_left.width) {
			io_rect.size.x -= in_left.width - left_width;
		}
	} else if (io_rect.position.x < in_left.width) {
		const real_t missing = in_left.width - io_rect.position.x;
		io_rect.position.x += missing;
		io_rect.size.width -= missing;
	}
}

void EditorProperty::_sort_row_children() {
	const Size2 size = get_size();
	const bool rtl = is_layout_rtl();
	const Size2 left_minimum = left_container->get_combined_minimum_size();
	const Size2 right_minimum = right_container->get_combined_minimum_size();
	right_child_rect = Rect2();
	bottom_child_rect = Rect2();

	const ChildMeasure measure = _measure_row_children(size, left_minimum, right_minimum);
	Rect2 value_rect = _place_value_rect(size, measure);
	take_width(value_rect, right_minimum.width, rtl);

	Rect2 bottom_rect;
	if (bottom_editor) {
		bottom_rect.size = Size2(size.width, bottom_editor->get_combined_minimum_size().height);
		// Without a label or a side control, the bottom editor starts at the top.
		const bool row_is_empty = measure.none && label.is_empty() && left_container->get_child_count() == 0 && right_container->get_child_count() == 0;
		if (!row_is_empty) {
			bottom_rect.position = Point2(0, value_rect.size.height + (label.is_empty() ? 0 : _get_v_separation()));
		}
	}
	_reserve_icon_room(value_rect, measure.none);
	_fit_value_rect(value_rect, size, left_minimum, measure.min_width);

	for (int i = 0; i < get_child_count(); i++) {
		Control *child = as_sortable_control(get_child(i));
		const bool is_side_part = child == bottom_editor || child == left_container || child == right_container;
		if (child && !is_side_part) {
			fit_child_in_rect(child, value_rect);
			right_child_rect = value_rect;
		}
	}
	if (bottom_editor) {
		bottom_child_rect = bottom_rect;
		fit_child_in_rect(bottom_editor, bottom_rect);
	}

	Size2 right_size = right_minimum;
	right_size.y = MAX(right_size.y, value_rect.size.y);
	fit_child_in_rect(right_container, Rect2(rtl ? 0 : size.width - right_size.width, 0, right_size.width, right_size.y));

	Size2 left_size = left_minimum;
	const real_t value_end = value_rect.size.x + right_size.x;
	left_size.y = MAX(left_size.y, value_rect.size.y);
	fit_child_in_rect(left_container, Rect2(rtl ? value_end : 0, 0, size.x - value_end, left_size.y));

	queue_redraw();
}

Size2 EditorProperty::_get_row_size() const {
	Size2 size = get_size();
	if (label_reference && !bottom_editor) {
		size.height = label_reference->get_size().height;
	}
	if (bottom_editor) {
		size.height = bottom_editor->get_offset(SIDE_TOP) - _get_v_separation();
	}
	size.height = MAX(size.height, left_container->get_size().height);
	// A row without a label has no height of its own.
	if (label.is_empty()) {
		size.height = 0;
	}
	return size;
}

Color EditorProperty::_get_label_color() const {
	const bool nested = sub_inspector_color_level >= 0;
	Color color = nested ? theme_cache.sub_inspector_property_color : theme_cache.property_color;
	if (is_read_only()) {
		color = nested ? theme_cache.sub_inspector_property_color : theme_cache.readonly_property_color;
	}
	if (draw_warning || draw_prop_warning) {
		color = is_read_only() ? theme_cache.readonly_warning_color : theme_cache.warning_color;
	}
	if (label.contains_char('.')) {
		// FIXME: Only project settings feature tag overrides need this half transparent look,
		// so it belongs in the project settings editor.
		color.a = 0.5;
	}
	return color;
}

void EditorProperty::_draw_row_backgrounds(const Size2 &in_size) {
	if (!label.is_empty()) {
		const bool nested = sub_inspector_color_level >= 0 && theme_cache.sub_inspector_background[sub_inspector_color_level].is_valid();
		const Ref<StyleBox> &box = nested ? theme_cache.sub_inspector_background[sub_inspector_color_level] : (selected ? theme_cache.background_selected : theme_cache.background);
		draw_style_box(box, Rect2(Vector2(), in_size));
	}
	if (!draw_background) {
		return;
	}
	if (draw_top_bg && right_child_rect != Rect2()) {
		draw_style_box(theme_cache.child_background, right_child_rect);
	}
	if (bottom_child_rect != Rect2()) {
		draw_style_box(theme_cache.child_background, bottom_child_rect);
	}
}

void EditorProperty::_draw_icon_button(const Ref<Texture2D> &in_icon, const Rect2 &in_rect, real_t in_mirror_width, bool in_hover, real_t in_height) {
	const bool rtl = is_layout_rtl();
	const Point2 mirrored = Point2(get_size().width - in_rect.position.x - in_mirror_width, in_rect.position.y);
	Color tint(1, 1, 1);
	if (in_hover) {
		tint = Color(1.2, 1.2, 1.2);
		draw_style_box(theme_cache.hover, rtl ? Rect2(mirrored, in_rect.size) : in_rect);
	}
	const Point2 icon_offset = (Point2(theme_cache.padding, in_height - in_icon->get_height()) / 2).round();
	draw_texture(in_icon, (rtl ? mirrored : in_rect.position) + icon_offset, tint);
}

void EditorProperty::_draw_check_box(const Size2 &in_size, RowCursor &io_cursor) {
	if (!checkable) {
		check_rect = Rect2();
		return;
	}
	const Ref<Texture2D> &box = checked ? theme_cache.checked_icon : theme_cache.unchecked_icon;
	const int padding = theme_cache.padding;
	check_rect = Rect2(io_cursor.offset, 0, box->get_width() + padding, in_size.height);
	_draw_icon_button(box, check_rect, box->get_width() + padding + EDSCALE, check_hover, in_size.height);

	const int taken = box->get_width() + padding + theme_cache.horizontal_separation;
	io_cursor.offset += taken;
	io_cursor.text_limit -= taken;
}

void EditorProperty::_draw_revert_button(const Size2 &in_size, RowCursor &io_cursor) {
	if (!can_revert || is_read_only()) {
		revert_rect = Rect2();
		return;
	}
	const int half_padding = theme_cache.padding / 2;
	const int button_width = theme_cache.revert_icon->get_width() + half_padding + theme_cache.horizontal_separation;
	io_cursor.text_limit -= button_width;
	revert_rect = Rect2(io_cursor.offset + io_cursor.text_limit, 0, button_width, in_size.height);
	_draw_icon_button(theme_cache.revert_icon, revert_rect, button_width, revert_hover, in_size.height);
	io_cursor.text_limit -= half_padding;
}

void EditorProperty::_draw_pin(const Size2 &in_size, const Color &in_color, RowCursor &io_cursor) {
	if (pin_hidden || !pinned) {
		return;
	}
	const bool rtl = is_layout_rtl();
	const Ref<Texture2D> &pin = theme_cache.pin_icon;
	const int gap = theme_cache.horizontal_separation;
	const int icon_room = gap + pin->get_width();
	const HorizontalAlignment alignment = rtl ? HORIZONTAL_ALIGNMENT_RIGHT : HORIZONTAL_ALIGNMENT_LEFT;
	const int text_width = theme_cache.font->get_string_size(label, alignment, io_cursor.text_limit - icon_room, theme_cache.font_size).x;
	const int top = (in_size.height - pin->get_height()) / 2;
	const real_t left = rtl ? in_size.width - io_cursor.offset - text_width - icon_room : io_cursor.offset + text_width + gap;
	draw_texture(pin, Vector2(left, top), in_color);
	io_cursor.text_limit -= icon_room;
}

void EditorProperty::_draw_label_text(const Size2 &in_size, const Color &in_color, const RowCursor &in_cursor) {
	const bool rtl = is_layout_rtl();
	const Ref<Font> &font = theme_cache.font;
	const int font_size = theme_cache.font_size;
	const int top = (in_size.height - font->get_height(font_size)) / 2;
	const real_t baseline = top + font->get_ascent(font_size);
	const real_t left = rtl ? in_size.width - in_cursor.offset - in_cursor.text_limit : in_cursor.offset;
	draw_string(font, Point2(left, baseline), label, rtl ? HORIZONTAL_ALIGNMENT_RIGHT : HORIZONTAL_ALIGNMENT_LEFT, in_cursor.text_limit, font_size, in_color);
}

void EditorProperty::_draw_row() {
	const Size2 size = _get_row_size();
	_draw_row_backgrounds(size);
	const Color color = _get_label_color();

	RowCursor cursor;
	cursor.offset = theme_cache.font_offset;
	cursor.text_limit = text_size - cursor.offset;
	const int left_width = left_container->get_combined_minimum_size().x;
	cursor.offset += left_width;
	cursor.text_limit -= left_width;
	if (can_revert && !is_read_only() && !label.is_empty()) {
		_draw_changed_dot(left_width, size.height);
	}
	_draw_check_box(size, cursor);
	_draw_revert_button(size, cursor);
	_draw_pin(size, color, cursor);
	_draw_label_text(size, color, cursor);

	// The key and delete buttons sit at the right edge, next to the right container.
	int right_offset = size.width;
	right_offset -= right_container->get_minimum_size().x;
	const int half_padding = theme_cache.padding / 2;
	const int padding = theme_cache.padding;
	keying_rect = Rect2();
	delete_rect = Rect2();
	if (keying) {
		const Ref<Texture2D> &key = use_keying_next() ? theme_cache.key_next_icon : theme_cache.key_icon;
		right_offset -= key->get_width() + half_padding + theme_cache.horizontal_separation;
		keying_rect = Rect2(right_offset, 0, key->get_width() + padding, size.height);
		_draw_icon_button(key, keying_rect, key->get_width() + padding, keying_hover, size.height);
	}
	if (deletable) {
		const Ref<Texture2D> &close = theme_cache.delete_icon;
		right_offset -= close->get_width() + half_padding + theme_cache.horizontal_separation;
		delete_rect = Rect2(right_offset, 0, close->get_width() + padding, size.height);
		_draw_icon_button(close, delete_rect, close->get_width() + padding, delete_hover, size.height);
	}
}

void EditorProperty::set_label(const String &in_label) {
	label = in_label;
	queue_redraw();
}

void EditorProperty::set_doc_path(const String &in_doc_path) {
	doc_path = in_doc_path;
}

void EditorProperty::set_internal(bool in_internal) {
	internal = in_internal;
}

void EditorProperty::set_read_only(bool in_read_only) {
	read_only = in_read_only;
	if (!ORBLIT_VIRTUAL_CALL(_set_read_only, in_read_only)) {
		_set_read_only(in_read_only);
	}
}

void EditorProperty::set_draw_label(bool in_draw_label) {
	draw_label = in_draw_label;
	queue_redraw();
	queue_sort();
}

void EditorProperty::set_draw_background(bool in_draw_background) {
	draw_background = in_draw_background;
	queue_redraw();
}

void EditorProperty::set_checkable(bool in_checkable) {
	checkable = in_checkable;
	queue_redraw();
	queue_sort();
}

void EditorProperty::set_checked(bool in_checked) {
	checked = in_checked;
	queue_redraw();
}

void EditorProperty::set_draw_warning(bool in_draw_warning) {
	draw_warning = in_draw_warning;
	queue_redraw();
}

void EditorProperty::set_keying(bool in_keying) {
	keying = in_keying;
	queue_redraw();
	queue_sort();
}

void EditorProperty::set_deletable(bool in_deletable) {
	deletable = in_deletable;
	queue_redraw();
	queue_sort();
}

void EditorProperty::set_label_overlayed(bool in_overlay) {
	label_overlayed = in_overlay;
}

void EditorProperty::set_label_reference(Control *in_control) {
	label_reference = in_control;
}

void EditorProperty::set_use_folding(bool in_use_folding) {
	use_folding = in_use_folding;
}

void EditorProperty::set_selectable(bool in_selectable) {
	selectable = in_selectable;
}

void EditorProperty::set_name_split_ratio(float in_ratio) {
	split_ratio = in_ratio;
}

void EditorProperty::set_name_fixed_size(float in_size_arg) {
	if (name_fixed_size != in_size_arg) {
		name_fixed_size = in_size_arg;
		queue_sort();
	}
}

void EditorProperty::set_favoritable(bool in_favoritable) {
	can_favorite = in_favoritable;
}

void EditorProperty::set_deferred_drag_mode_enabled(bool in_enabled) {
	deferred_drag_mode = in_enabled;
}

void EditorProperty::set_object_and_property(Object *in_object, const StringName &in_property) {
	object = in_object;
	property = in_property;
	_update_flags();
}

void EditorProperty::set_bottom_editor(Control *in_control) {
	if (bottom_editor == in_control) {
		return;
	}
	bottom_editor = in_control;
	if (has_borders) {
		_update_property_bg();
	}
}

String EditorProperty::get_label() const {
	return label;
}

bool EditorProperty::is_read_only() const {
	return read_only;
}

bool EditorProperty::is_draw_label() const {
	return draw_label;
}

bool EditorProperty::is_draw_background() const {
	return draw_background;
}

bool EditorProperty::is_checkable() const {
	return checkable;
}

bool EditorProperty::is_checked() const {
	return checked;
}

bool EditorProperty::is_draw_warning() const {
	return draw_warning;
}

bool EditorProperty::is_keying() const {
	return keying;
}

bool EditorProperty::is_deletable() const {
	return deletable;
}

bool EditorProperty::is_selected() const {
	return selected;
}

bool EditorProperty::is_selectable() const {
	return selectable;
}

bool EditorProperty::is_using_folding() const {
	return use_folding;
}

bool EditorProperty::is_favoritable() const {
	return can_favorite;
}

bool EditorProperty::is_deferred_drag_mode_enabled() const {
	return deferred_drag_mode;
}

float EditorProperty::get_name_split_ratio() const {
	return split_ratio;
}

StringName EditorProperty::get_edited_property() const {
	return property;
}

Object *EditorProperty::get_edited_object() {
	return object;
}

Variant EditorProperty::get_edited_property_display_value() const {
	RETURN_VALUE_IF_NULL(object, Variant());

	Control *control = Object::cast_to<Control>(object);
	MultiEntityEdit *multi = Object::cast_to<MultiEntityEdit>(object);
	if (!control && multi) {
		Entity *root = EditorNode::get_singleton()->get_edited_scene();
		control = Object::cast_to<Control>(root->get_entity_or_null(multi->get_entity(0)));
	}

	// An unchecked or emptied override shows the theme value that is in use, as the set value was just undone.
	const bool shows_theme_value = control && checkable && (!checked || get_edited_property_value() == Variant()) && String(property).begins_with("theme_override_");
	return shows_theme_value ? control->get_used_theme_item(property) : get_edited_property_value();
}

EditorInspector *EditorProperty::get_parent_inspector() const {
	for (Entity *ancestor = get_parent(); ancestor; ancestor = ancestor->get_parent()) {
		EditorInspector *inspector = Object::cast_to<EditorInspector>(ancestor);
		if (inspector) {
			return inspector;
		}
	}
	return nullptr;
}

void EditorProperty::make_passthrough(bool in_passthrough) {
	set_mouse_behavior_recursive(in_passthrough ? MOUSE_BEHAVIOR_DISABLED : MOUSE_BEHAVIOR_INHERITED);
}

void EditorProperty::update_property() {
	ORBLIT_VIRTUAL_CALL(_update_property);
}

void EditorProperty::update_properties_recursive() {
}

void EditorProperty::_set_read_only(bool in_read_only) {
}

StringName EditorProperty::_get_revert_property() const {
	return property;
}

int EditorProperty::_count_colored_levels(ColorationMode in_mode) {
	int levels = 0;
	for (Entity *ancestor = this; ancestor; ancestor = ancestor->get_parent()) {
		EditorProperty *editor = Object::cast_to<EditorProperty>(ancestor);
		if (editor && editor->is_colored(in_mode)) {
			levels++;
			if (levels == 16) {
				break;
			}
		}
	}
	return levels;
}

void EditorProperty::_update_property_bg() {
	// Only the editors of resources, arrays and dictionaries call this. It does nothing sensible for the others.
	if (!is_inside_stage()) {
		return;
	}
	if (!bottom_editor) {
		sub_inspector_color_level = -1;
		queue_redraw();
		return;
	}

	const ColorationMode nested_color_mode = (ColorationMode)(int)GET_EDITOR_SETTING("interface/inspector/nested_color_mode");
	const bool delimitate_all = GET_EDITOR_SETTING("interface/inspector/delimitate_all_container_and_resources");

	sub_inspector_color_level = is_colored(nested_color_mode) ? _count_colored_levels(nested_color_mode) : 0;
	add_theme_style_override(CACHED_NAME("DictionaryAddItem"), get_theme_stylebox("DictionaryAddItem" + itos(sub_inspector_color_level), EditorStringName(EditorStyles)));
	if (delimitate_all || is_colored(nested_color_mode)) {
		bottom_editor->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox("sub_inspector_bg" + itos(sub_inspector_color_level), EditorStringName(EditorStyles)));
	} else {
		bottom_editor->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox("sub_inspector_bg_no_border", EditorStringName(EditorStyles)));
		sub_inspector_color_level = -1;
	}
	queue_redraw();
}

void EditorProperty::update_editor_property_status() {
	if (property == StringName()) {
		return;
	}

	bool new_pinned = false;
	if (can_pin) {
		Entity *node = Object::cast_to<Entity>(object);
		CRASH_IF(!node);
		new_pinned = node->is_property_pinned(property);
	}
	const bool new_warning = object->call(CACHED_NAME("_get_property_warning")).operator bool();
	const Variant current = object->get(_get_revert_property());
	const bool new_can_revert = EditorPropertyRevert::can_property_revert(object, property, &current) && !is_read_only();

	// A checkable property (a theme override, for one) is checked while it holds a value.
	bool new_checked = checked;
	if (checkable) {
		bool valid = false;
		const Variant value = object->get(property, &valid);
		if (valid) {
			new_checked = value.get_type() != Variant::NIL;
		}
	}

	const bool changed = new_can_revert != can_revert || new_pinned != pinned || new_checked != checked || new_warning != draw_prop_warning;
	if (!changed) {
		return;
	}
	if (new_can_revert != can_revert) {
		emit_signal(CACHED_NAME("property_can_revert_changed"), property, new_can_revert);
	}
	checked = new_checked;
	pinned = new_pinned;
	can_revert = new_can_revert;
	draw_prop_warning = new_warning;
	queue_redraw();
}

bool EditorProperty::use_keying_next() const {
	List<PropertyInfo> properties;
	object->get_property_list(&properties, true);
	for (const PropertyInfo &info : properties) {
		if (info.name == property) {
			return info.usage & PROPERTY_USAGE_KEYING_INCREMENTS;
		}
	}
	return false;
}

void EditorProperty::_focusable_focused(int in_index) {
	if (!selectable) {
		return;
	}
	const bool was_selected = selected;
	selected = true;
	selected_focusable = in_index;
	queue_redraw();
	if (!was_selected) {
		emit_signal(CACHED_NAME("selected"), property, selected_focusable);
	}
}

Dictionary EditorProperty::_get_context_data() {
	EditorContextMenuPlugin::OptionsData context_data;
	context_data["property"] = this;
	context_data["object"] = get_edited_object();
	context_data["property_name"] = get_edited_property();
	return context_data;
}

void EditorProperty::add_focusable(Control *in_control) {
	const int index = focusables.size();
	in_control->connect(SCENE_NAME(focus_entered), member_callable(this, &EditorProperty::_focusable_focused).bind(index));
	focusables.push_back(in_control);
}

void EditorProperty::grab_focus(int in_focusable) {
	if (focusables.is_empty()) {
		return;
	}
	if (in_focusable >= 0) {
		RETURN_IF_BAD_INDEX(in_focusable, focusables.size());
	}
	focusables[MAX(in_focusable, 0)]->grab_focus(true);
}

void EditorProperty::select(int in_focusable) {
	const bool was_selected = selected;
	if (!selectable) {
		return;
	}

	if (in_focusable < 0) {
		selected = true;
		queue_redraw();
	} else {
		RETURN_IF_BAD_INDEX(in_focusable, focusables.size());
		focusables[in_focusable]->grab_focus(true);
	}
	if (!was_selected && selected) {
		emit_signal(CACHED_NAME("selected"), property, selected_focusable);
	}
}

void EditorProperty::deselect() {
	selected_focusable = -1;
	selected = false;
	queue_redraw();
}

void EditorProperty::add_inline_control(Control *in_control, InlineControlSide in_side) {
	Entity *previous_parent = in_control->get_parent();
	if (previous_parent != nullptr) {
		previous_parent->remove_child(in_control);
	}
	get_inline_container(in_side)->add_child(in_control);
}

HBoxContainer *EditorProperty::get_inline_container(InlineControlSide in_side) {
	return in_side == INLINE_CONTROL_LEFT ? left_container : right_container;
}

void EditorProperty::_update_hover(const Vector2 &in_position, bool in_button_down) {
	const struct {
		const Rect2 &area;
		bool &hovered;
	} hotspots[] = {
		{ keying_rect, keying_hover },
		{ delete_rect, delete_hover },
		{ revert_rect, revert_hover },
		{ check_rect, check_hover },
	};
	for (const auto &spot : hotspots) {
		const bool now_hovered = spot.area.has_point(in_position) && !in_button_down;
		if (now_hovered != spot.hovered) {
			spot.hovered = now_hovered;
			queue_redraw();
		}
	}
}

void EditorProperty::_key_current_value() {
	emit_signal(CACHED_NAME("property_keyed"), property, use_keying_next());
	if (!use_keying_next()) {
		return;
	}
	const bool is_sprite = object->is_class("Sprite2D") || object->is_class("Sprite3D");
	if (property == "frame_coords" && is_sprite) {
		Vector2i coords = object->get(property);
		coords.x++;
		if (coords.x >= int64_t(object->get("hframes"))) {
			coords.x = 0;
			coords.y++;
		}
		if (coords.x < int64_t(object->get("hframes")) && coords.y < int64_t(object->get("vframes"))) {
			member_callable(this, &EditorProperty::emit_changed).call_deferred(property, coords, "", false);
		}
	} else {
		const int64_t frame_count = int64_t(object->get("hframes")) * int64_t(object->get("vframes"));
		if (int64_t(object->get(property)) + 1 < frame_count) {
			member_callable(this, &EditorProperty::emit_changed).call_deferred(property, object->get(property).operator int64_t() + 1, "", false);
		}
	}
	member_callable(this, &EditorProperty::update_property).call_deferred();
}

bool EditorProperty::_revert_value() {
	get_viewport()->gui_release_focus();
	accept_event();
	bool is_valid_revert = false;
	const Variant revert_value = EditorPropertyRevert::get_property_revert_value(object, property, &is_valid_revert);
	RETURN_VALUE_IF(!is_valid_revert, false);
	emit_changed(_get_revert_property(), revert_value);
	update_property();
	return true;
}

bool EditorProperty::_is_resource_theme_override() const {
	if (!Object::cast_to<Control>(object) || !property_path.begins_with("theme_override_")) {
		return false;
	}
	List<PropertyInfo> properties;
	object->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (info.type == Variant::OBJECT && info.name == property_path) {
			return true;
		}
	}
	return false;
}

void EditorProperty::_toggle_checked() {
	if (!checked && _is_resource_theme_override()) {
		// A resource cannot be created by the check box. Its picker does that.
		EditorToaster::get_singleton()->popup_str(TTR("Toggling the checkbox is disabled for Resource properties. Modify the property using the resource picker instead."), EditorToaster::SEVERITY_WARNING);
		return;
	}
	checked = !checked;
	queue_redraw();
	emit_signal(CACHED_NAME("property_checked"), property, checked);
}

void EditorProperty::_on_left_click(const Vector2 &in_position) {
	select();
	if (keying_rect.has_point(in_position)) {
		accept_event();
		_key_current_value();
	}
	if (delete_rect.has_point(in_position)) {
		accept_event();
		emit_signal(CACHED_NAME("property_deleted"), property);
	}
	if (revert_rect.has_point(in_position)) {
		if (!_revert_value()) {
			return;
		}
	}
	if (check_rect.has_point(in_position)) {
		accept_event();
		_toggle_checked();
	}
}

void EditorProperty::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	if (property == StringName()) {
		return;
	}

	const Ref<InputEventMouse> mouse = in_event;
	if (mouse.is_null()) {
		return;
	}
	Vector2 position = mouse->get_position();
	if (bottom_child_rect.has_point(position)) {
		// A property inside the bottom editor handles its own mouse events, as a sibling would.
		return;
	}
	if (is_layout_rtl()) {
		position.x = get_size().x - position.x;
	}
	_update_hover(position, mouse->get_button_mask().has_flag(MouseButtonMask::LEFT));

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null() || !button->is_pressed()) {
		return;
	}
	if (button->get_button_index() == MouseButton::LEFT) {
		_on_left_click(position);
	} else if (button->get_button_index() == MouseButton::RIGHT) {
		accept_event();
		_update_popup();
		menu->set_position(get_screen_position() + get_local_mouse_position());
		menu->reset_size();
		menu->popup();
		select();
	}
}

void EditorProperty::_accessibility_action_click(const Variant &in_data_arg) {
	select();
	if (checkable) {
		_toggle_checked();
	}
}

void EditorProperty::_accessibility_action_menu(const Variant &in_data_arg) {
	_update_popup();
	menu->set_position(get_screen_position());
	menu->reset_size();
	menu->popup();
}

void EditorProperty::shortcut_input(const Ref<InputEvent> &in_event) {
	if (!selected || !in_event->is_pressed() || in_event->is_echo()) {
		return;
	}

	struct ShortcutAction {
		const char *shortcut;
		MenuItems item;
		bool allowed;
	};
	const ShortcutAction actions[] = {
		{ "property_editor/copy_value", MENU_COPY_VALUE, true },
		{ "property_editor/paste_value", MENU_PASTE_VALUE, !is_read_only() },
		{ "property_editor/copy_property_path", MENU_COPY_PROPERTY_PATH, !internal },
	};
	for (const ShortcutAction &action : actions) {
		if (action.allowed && ED_IS_SHORTCUT(action.shortcut, in_event)) {
			menu_option(action.item);
			accept_event();
			return;
		}
	}

	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	if (!plugins) {
		return;
	}
	const Callable custom_callback = plugins->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_INSPECTOR_PROPERTY, in_event);
	if (custom_callback.is_valid()) {
		plugins->invoke_callback(custom_callback, _get_context_data());
		accept_event();
	}
}

const Color *EditorProperty::_get_property_colors() {
	static Color axis_colors[4];
	axis_colors[0] = theme_cache.property_color_x;
	axis_colors[1] = theme_cache.property_color_y;
	axis_colors[2] = theme_cache.property_color_z;
	axis_colors[3] = theme_cache.property_color_w;
	return axis_colors;
}

Variant EditorProperty::_get_cache_value(const StringName &in_prop, bool &out_valid) const {
	return object->get(in_prop, &out_valid);
}

bool EditorProperty::is_cache_valid() const {
	if (!object) {
		return true;
	}
	for (const KeyValue<StringName, Variant> &entry : cache) {
		bool valid;
		const Variant value = _get_cache_value(entry.key, valid);
		if (!valid || value != entry.value) {
			return false;
		}
	}
	return true;
}

void EditorProperty::update_cache() {
	cache.clear();
	if (!object || property == StringName()) {
		return;
	}
	bool valid;
	const Variant value = _get_cache_value(property, valid);
	if (valid) {
		cache[property] = value;
	}
}

Variant EditorProperty::get_drag_data(const Point2 &in_point) {
	if (property == StringName()) {
		return Variant();
	}

	Label *preview = heap_new(Label);
	preview->set_focus_mode(FOCUS_ACCESSIBILITY);
	preview->set_text(property);
	// The text is a raw property name, so it must not be translated.
	preview->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	set_drag_preview(preview);

	Dictionary drag;
	drag["type"] = "obj_property";
	drag["object"] = object;
	drag["property"] = property;
	drag["value"] = object->get(property);
	return drag;
}

void EditorProperty::expand_all_folding() {
}

void EditorProperty::collapse_all_folding() {
}

void EditorProperty::expand_revertable() {
}

// A changed setting is marked in the gutter before its name. Every row keeps
// that gutter, so names stay in line.
void EditorProperty::_draw_changed_dot(float in_from, float in_height) {
	const float x = in_from + theme_cache.font_offset / 2.0f;
	const Point2 center = Point2(is_layout_rtl() ? get_size().width - x : x, in_height / 2);
	draw_circle(center, 3 * EDSCALE, theme_cache.changed_color, true, -1.0f, true);
}

void EditorProperty::_update_flags() {
	can_pin = false;
	pin_hidden = true;
	if (read_only) {
		return;
	}

	Entity *node = Object::cast_to<Entity>(object);
	if (!node) {
		return;
	}
	// A node outside of every scene cannot have pinned values, unless it is a scene root.
	if (!node->get_owner() && !is_scene_root(node)) {
		return;
	}
	if (!is_value_potential_override(node, property)) {
		return;
	}
	pin_hidden = false;
	HashSet<StringName> storable_properties;
	node->get_storable_properties(storable_properties);
	can_pin = storable_properties.has(node->get_property_store_alias(property));
}

Control *EditorProperty::make_custom_tooltip(const String &in_text) const {
	String prologue;
	const String custom_warning = EditorProperty::get_property_warning(object, property);
	if (!custom_warning.is_empty()) {
		prologue = "[b][color=" + theme_cache.warning_color.to_html(false) + "]" + custom_warning + "[/color][/b]";
	}

	String symbol;
	if (has_doc_tooltip) {
		symbol = in_text;
		const EditorInspector *inspector = get_parent_inspector();
		if (inspector) {
			append_description(prologue, inspector->get_custom_property_description(in_text));
		}
	}
	if (symbol.is_empty() && prologue.is_empty()) {
		return nullptr;
	}
	return EditorHelpBitTooltip::make_tooltip(const_cast<EditorProperty *>(this), symbol, prologue);
}

void EditorProperty::_paste_value() {
	if (EditorInspector::get_property_clipboard_type() != EditorInspector::PropertyClipboard::Type::PROPERTY) {
		return;
	}
	EditorPropertyResource *resource_editor = Object::cast_to<EditorPropertyResource>(this);
	if (resource_editor) {
		const Ref<Resource> resource = EditorInspector::get_property_clipboard_value();
		if (resource.is_valid() && !resource_editor->get_resource_picker()->is_resource_allowed(resource)) {
			return;
		}
	}
	emit_changed(property, EditorInspector::get_property_clipboard_value());
}

void EditorProperty::menu_option(int in_option) {
	switch (in_option) {
		case MENU_COPY_VALUE:
			EditorInspector::set_property_clipboard(EditorInspector::PropertyClipboard::Type::PROPERTY, object->get(property));
			break;
		case MENU_PASTE_VALUE:
			_paste_value();
			break;
		case MENU_COPY_PROPERTY_PATH:
			DisplaySystem::get_singleton()->clipboard_set(property_path);
			break;
		case MENU_OVERRIDE_FOR_PROJECT:
			emit_signal(CACHED_NAME("property_overridden"));
			break;
		case MENU_FAVORITE_PROPERTY:
			emit_signal(CACHED_NAME("property_favorited"), property, !favorited);
			queue_redraw();
			break;
		case MENU_PIN_VALUE:
			emit_signal(CACHED_NAME("property_pinned"), property, !pinned);
			queue_redraw();
			break;
		case MENU_DELETE:
			accept_event();
			emit_signal(CACHED_NAME("property_deleted"), property);
			break;
		case MENU_REVERT_VALUE:
			_revert_value();
			break;
		case MENU_OPEN_DOCUMENTATION:
			ScriptEditor::get_singleton()->goto_help(doc_path);
			ScriptEditor::get_singleton()->focus_editor();
			break;
		default:
			if (in_option >= EditorContextMenuPlugin::BASE_ID) {
				EditorContextMenuPluginManager::get_singleton()->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_INSPECTOR_PROPERTY, in_option);
			}
	}
}

void EditorProperty::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_label", "text"), &EditorProperty::set_label);
	ClassRegistry::bind_method(D_METHOD("get_label"), &EditorProperty::get_label);

	ClassRegistry::bind_method(D_METHOD("set_read_only", "read_only"), &EditorProperty::set_read_only);
	ClassRegistry::bind_method(D_METHOD("is_read_only"), &EditorProperty::is_read_only);

	ClassRegistry::bind_method(D_METHOD("set_draw_label", "draw_label"), &EditorProperty::set_draw_label);
	ClassRegistry::bind_method(D_METHOD("is_draw_label"), &EditorProperty::is_draw_label);

	ClassRegistry::bind_method(D_METHOD("set_draw_background", "draw_background"), &EditorProperty::set_draw_background);
	ClassRegistry::bind_method(D_METHOD("is_draw_background"), &EditorProperty::is_draw_background);

	ClassRegistry::bind_method(D_METHOD("set_checkable", "checkable"), &EditorProperty::set_checkable);
	ClassRegistry::bind_method(D_METHOD("is_checkable"), &EditorProperty::is_checkable);

	ClassRegistry::bind_method(D_METHOD("set_checked", "checked"), &EditorProperty::set_checked);
	ClassRegistry::bind_method(D_METHOD("is_checked"), &EditorProperty::is_checked);

	ClassRegistry::bind_method(D_METHOD("set_draw_warning", "draw_warning"), &EditorProperty::set_draw_warning);
	ClassRegistry::bind_method(D_METHOD("is_draw_warning"), &EditorProperty::is_draw_warning);

	ClassRegistry::bind_method(D_METHOD("set_keying", "keying"), &EditorProperty::set_keying);
	ClassRegistry::bind_method(D_METHOD("is_keying"), &EditorProperty::is_keying);

	ClassRegistry::bind_method(D_METHOD("set_deletable", "deletable"), &EditorProperty::set_deletable);
	ClassRegistry::bind_method(D_METHOD("is_deletable"), &EditorProperty::is_deletable);

	ClassRegistry::bind_method(D_METHOD("get_edited_property"), &EditorProperty::get_edited_property);
	ClassRegistry::bind_method(D_METHOD("get_edited_object"), &EditorProperty::get_edited_object);

	ClassRegistry::bind_method(D_METHOD("update_property"), &EditorProperty::update_property);

	ClassRegistry::bind_method(D_METHOD("add_focusable", "control"), &EditorProperty::add_focusable);
	ClassRegistry::bind_method(D_METHOD("set_bottom_editor", "editor"), &EditorProperty::set_bottom_editor);

	ClassRegistry::bind_method(D_METHOD("set_selectable", "selectable"), &EditorProperty::set_selectable);
	ClassRegistry::bind_method(D_METHOD("is_selectable"), &EditorProperty::is_selectable);

	ClassRegistry::bind_method(D_METHOD("set_use_folding", "use_folding"), &EditorProperty::set_use_folding);
	ClassRegistry::bind_method(D_METHOD("is_using_folding"), &EditorProperty::is_using_folding);

	ClassRegistry::bind_method(D_METHOD("set_name_split_ratio", "ratio"), &EditorProperty::set_name_split_ratio);
	ClassRegistry::bind_method(D_METHOD("get_name_split_ratio"), &EditorProperty::get_name_split_ratio);

	ClassRegistry::bind_method(D_METHOD("deselect"), &EditorProperty::deselect);
	ClassRegistry::bind_method(D_METHOD("is_selected"), &EditorProperty::is_selected);
	ClassRegistry::bind_method(D_METHOD("select", "focusable"), &EditorProperty::select, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("set_object_and_property", "object", "property"), &EditorProperty::set_object_and_property);
	ClassRegistry::bind_method(D_METHOD("set_label_reference", "control"), &EditorProperty::set_label_reference);

	ClassRegistry::bind_method(D_METHOD("emit_changed", "property", "value", "field", "changing"), &EditorProperty::emit_changed, DEFVAL(StringName()), DEFVAL(false));

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "label"), "set_label", "get_label");
	// Registration order is part of the extension API dump.
	const auto add_flag = [](const char *in_name, const char *in_setter, const char *in_getter) {
		ADD_PROPERTY(PropertyInfo(Variant::BOOL, in_name), in_setter, in_getter);
	};
	add_flag("read_only", "set_read_only", "is_read_only");
	add_flag("draw_label", "set_draw_label", "is_draw_label");
	add_flag("draw_background", "set_draw_background", "is_draw_background");
	add_flag("checkable", "set_checkable", "is_checkable");
	add_flag("checked", "set_checked", "is_checked");
	add_flag("draw_warning", "set_draw_warning", "is_draw_warning");
	add_flag("keying", "set_keying", "is_keying");
	add_flag("deletable", "set_deletable", "is_deletable");
	add_flag("selectable", "set_selectable", "is_selectable");
	add_flag("use_folding", "set_use_folding", "is_using_folding");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "name_split_ratio"), "set_name_split_ratio", "get_name_split_ratio");

	ADD_SIGNAL(MethodInfo("property_changed", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::NIL, "value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), PropertyInfo(Variant::STRING_NAME, "field"), PropertyInfo(Variant::BOOL, "changing")));
	ADD_SIGNAL(MethodInfo("multiple_properties_changed", PropertyInfo(Variant::PACKED_STRING_ARRAY, "properties"), PropertyInfo(Variant::ARRAY, "value")));
	ADD_SIGNAL(MethodInfo("property_keyed", PropertyInfo(Variant::STRING_NAME, "property")));
	ADD_SIGNAL(MethodInfo("property_deleted", PropertyInfo(Variant::STRING_NAME, "property")));
	ADD_SIGNAL(MethodInfo("property_keyed_with_value", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::NIL, "value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
	ADD_SIGNAL(MethodInfo("property_checked", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::BOOL, "checked")));
	ADD_SIGNAL(MethodInfo("property_overridden"));
	ADD_SIGNAL(MethodInfo("property_favorited", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::BOOL, "favorited")));
	ADD_SIGNAL(MethodInfo("property_pinned", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::BOOL, "pinned")));
	ADD_SIGNAL(MethodInfo("property_can_revert_changed", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::BOOL, "can_revert")));
	ADD_SIGNAL(MethodInfo("resource_selected", PropertyInfo(Variant::STRING, "path"), PropertyInfo(Variant::OBJECT, "resource", PROPERTY_HINT_RESOURCE_TYPE, Resource::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("object_id_selected", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("selected", PropertyInfo(Variant::STRING, "path"), PropertyInfo(Variant::INT, "focusable_idx")));

	ORBLIT_VIRTUAL_BIND(_update_property)
	ORBLIT_VIRTUAL_BIND(_set_read_only, "read_only")

	ClassRegistry::bind_method(D_METHOD("_update_editor_property_status"), &EditorProperty::update_editor_property_status);
}

EditorProperty::EditorProperty() {
	set_focus_mode(FOCUS_ACCESSIBILITY);
	set_shortcut_input_enabled(true);

	text_size = 0;
	property_usage = 0;
	selected_focusable = -1;

	for (HBoxContainer **container : { &left_container, &right_container }) {
		*container = heap_new(HBoxContainer);
		(*container)->add_theme_constant_override(CACHED_NAME("separation"), 0);
		add_child(*container);
	}
}

void EditorProperty::_add_favorite_item() {
	if (!can_favorite) {
		return;
	}
	if (favorited) {
		menu->add_icon_item(theme_cache.unfavorite_icon, TTR("Unfavorite Property"), MENU_FAVORITE_PROPERTY);
		menu->set_item_tooltip(menu->get_item_index(MENU_FAVORITE_PROPERTY), TTR("Make this property be put back at its original place."));
		return;
	}
	// TRANSLATORS: This is a menu item to add a property to the favorites.
	menu->add_icon_item(theme_cache.favorite_icon, TTR("Favorite Property"), MENU_FAVORITE_PROPERTY);
	menu->set_item_tooltip(menu->get_item_index(MENU_FAVORITE_PROPERTY), TTR("Make this property be placed at the top for all objects of this class."));
}

void EditorProperty::_add_pin_item() {
	if (pin_hidden) {
		return;
	}
	if (can_pin) {
		menu->add_icon_check_item(theme_cache.pin_icon, TTR("Pin Value"), MENU_PIN_VALUE);
		menu->set_item_checked(menu->get_item_index(MENU_PIN_VALUE), pinned);
	} else {
		menu->add_icon_check_item(theme_cache.pin_icon, vformat(TTR("Pin Value [Disabled because '%s' is editor-only]"), property), MENU_PIN_VALUE);
		menu->set_item_disabled(menu->get_item_index(MENU_PIN_VALUE), true);
	}
	menu->set_item_tooltip(menu->get_item_index(MENU_PIN_VALUE), TTR("Pinning a value forces it to be saved even if it's equal to the default."));
}

void EditorProperty::_update_popup() {
	if (menu) {
		menu->clear();
	} else {
		menu = heap_new(PopupMenu);
		add_child(menu);
		menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorProperty::menu_option));
	}
	menu->add_icon_shortcut(theme_cache.copy_icon, ED_GET_SHORTCUT("property_editor/copy_value"), MENU_COPY_VALUE);
	menu->add_icon_shortcut(theme_cache.paste_icon, ED_GET_SHORTCUT("property_editor/paste_value"), MENU_PASTE_VALUE);
	menu->set_item_disabled(-1, read_only || EditorInspector::get_property_clipboard_type() != EditorInspector::PropertyClipboard::Type::PROPERTY);
	menu->add_icon_shortcut(theme_cache.copy_node_path_icon, ED_GET_SHORTCUT("property_editor/copy_property_path"), MENU_COPY_PROPERTY_PATH);
	menu->set_item_disabled(-1, internal || property_path.is_empty());

	if (can_favorite || !pin_hidden) {
		menu->add_separator();
	}
	_add_favorite_item();
	_add_pin_item();

	if (deletable || can_revert || can_override) {
		menu->add_separator();
		if (can_override) {
			menu->add_icon_item(theme_cache.override_icon, TTRC("Override for Project"), MENU_OVERRIDE_FOR_PROJECT);
		}
		if (deletable) {
			menu->add_icon_item(theme_cache.remove_icon, TTR("Delete Property"), MENU_DELETE);
		}
		if (can_revert) {
			menu->add_icon_item(theme_cache.revert_icon, TTR("Revert Value"), MENU_REVERT_VALUE);
		}
	}
	if (!doc_path.is_empty() && ScriptEditor::get_singleton() && EditorNode::get_singleton()) {
		menu->add_separator();
		menu->add_icon_item(theme_cache.help_icon, TTR("Open Documentation"), MENU_OPEN_DOCUMENTATION);
	}

	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	if (plugins && plugins->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_INSPECTOR_PROPERTY)) {
		plugins->add_options_from_plugins(menu, EditorContextMenuPlugin::CONTEXT_SLOT_INSPECTOR_PROPERTY, _get_context_data());
	}
}
