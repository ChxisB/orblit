/**************************************************************************/
/*  editor_inspector_section.cpp                                          */

#include "editor_inspector.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/timer.h"
#include "scene/ui/popup_menu.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"

namespace {

// The description of a checkable section reads like the one of a property.
String describe_for_access(const EditorInspector *in_inspector, const String &in_tooltip) {
	String symbol = in_tooltip;
	const String prologue = in_inspector ? in_inspector->get_custom_property_description(in_tooltip) : String();
	return EditorHelpBit::get_as_plain_text(symbol, prologue);
}

// Icons in the header get a little brighter while the pointer is over them.
const Color HOVER_TINT(1.2f, 1.2f, 1.2f);

const BitField<TextSystem::JustificationFlag> TITLE_JUSTIFY = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_CONSTRAIN_ELLIPSIS;

} // namespace

EditorInspectorSection::EditorInspectorSection() {
	set_focus_mode(FOCUS_ACCESSIBILITY);

	vbox = heap_new(VBoxContainer);
	vbox->set_theme_type_variation(CACHED_NAME("EditorPropertyContainer"));
	_create_unfold_timer();
}

EditorInspectorSection::~EditorInspectorSection() {
	if (checkable && InspectorDock::get_singleton()) {
		InspectorDock::get_inspector_singleton()->disconnect("property_edited", member_callable(this, &EditorInspectorSection::_property_edited));
	}
	// Once the box is a child, the tree frees it.
	if (!vbox_added) {
		heap_delete(vbox);
	}
}

void EditorInspectorSection::_create_unfold_timer() {
	dropping_unfold_timer = heap_new(Timer);
	dropping_unfold_timer->set_one_shot(true);
	dropping_unfold_timer->set_wait_time(GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds"));
	add_child(dropping_unfold_timer);
	dropping_unfold_timer->connect("timeout", member_callable(this, &EditorInspectorSection::unfold));
}

void EditorInspectorSection::register_members() {
	ClassRegistry::bind_method(D_METHOD("setup", "section", "label", "object", "bg_color", "foldable", "indent_depth", "level"), &EditorInspectorSection::setup, DEFVAL(0), DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("get_vbox"), &EditorInspectorSection::get_vbox);
	ClassRegistry::bind_method(D_METHOD("unfold"), &EditorInspectorSection::unfold);
	ClassRegistry::bind_method(D_METHOD("fold"), &EditorInspectorSection::fold);

	// The signal order is part of the extension API dump.
	ADD_SIGNAL(MethodInfo("section_toggled_by_user", PropertyInfo(Variant::STRING_NAME, "property"), PropertyInfo(Variant::BOOL, "value")));
	ADD_SIGNAL(MethodInfo("property_keyed", PropertyInfo(Variant::STRING_NAME, "property")));
}

void EditorInspectorSection::_refresh_theme() {
	EditorInspector::initialize_section_theme(theme_cache, this);

	bg_color = theme_cache.prop_subsection;
	bg_color.a /= level;
}

void EditorInspectorSection::_apply_timer_settings() {
	if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/editor/timers")) {
		dropping_unfold_timer->set_wait_time(GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds"));
	}
}

void EditorInspectorSection::_pointer_entered() {
	if (dropping_for_unfold) {
		dropping_unfold_timer->start();
	}
	queue_redraw();
}

void EditorInspectorSection::_pointer_left() {
	if (dropping_for_unfold) {
		dropping_unfold_timer->stop();
	}
	_clear_hover();
}

void EditorInspectorSection::_clear_hover() {
	if (!(header_hover || revert_hover || check_hover || keying_hover)) {
		return;
	}
	header_hover = revert_hover = check_hover = keying_hover = false;
	queue_redraw();
}

void EditorInspectorSection::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_accessibility_element();
			break;
		case NOTIFICATION_THEME_CHANGED:
			_refresh_theme();
			break;
		case NOTIFICATION_SORT_CHILDREN:
			_arrange_children();
			break;
		case NOTIFICATION_DRAW:
			_draw_section();
			break;
		case NOTIFICATION_DRAG_BEGIN:
		case NOTIFICATION_DRAG_END:
			dropping_for_unfold = (in_what == NOTIFICATION_DRAG_BEGIN);
			break;
		case NOTIFICATION_MOUSE_ENTER:
			_pointer_entered();
			break;
		case NOTIFICATION_MOUSE_EXIT_SELF:
		case NOTIFICATION_MOUSE_EXIT:
			_pointer_left();
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			_apply_timer_settings();
			break;
	}
}

void EditorInspectorSection::_update_accessibility_element() {
	const RID element = get_accessibility_element();
	if (element.is_null()) {
		return;
	}

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);

	const String tooltip = get_tooltip_text();
	if (bool(GET_EDITOR_SETTING("interface/accessibility/property_descriptions")) && !tooltip.is_empty()) {
		access->update_set_description(element, checkable ? describe_for_access(_get_parent_inspector(), tooltip) : tooltip);
	}

	access->update_set_name(element, vformat(TTR("Section: %s"), label));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_COLLAPSE, member_callable(this, &EditorInspectorSection::_accessibility_action_collapse));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_EXPAND, member_callable(this, &EditorInspectorSection::_accessibility_action_expand));
}

void EditorInspectorSection::_accessibility_action_collapse(const Variant &in_data_arg) {
	fold();
}

void EditorInspectorSection::_accessibility_action_expand(const Variant &in_data_arg) {
	unfold();
}

EditorInspector *EditorInspectorSection::_get_parent_inspector() const {
	for (Entity *ancestor = get_parent(); ancestor; ancestor = ancestor->get_parent()) {
		if (EditorInspector *inspector = Object::cast_to<EditorInspector>(ancestor)) {
			return inspector;
		}
	}
	return nullptr;
}

Control *EditorInspectorSection::make_custom_tooltip(const String &in_text) const {
	if (!checkable) {
		return Container::make_custom_tooltip(in_text);
	}

	String prologue;
	const String warning = EditorProperty::get_property_warning(object, related_enable_property);
	if (!warning.is_empty()) {
		prologue = "[b][color=" + theme_cache.warning_color.to_html(false) + "]" + warning + "[/color][/b]";
	}

	const EditorInspector *inspector = _get_parent_inspector();
	const String description = inspector ? inspector->get_custom_property_description(in_text) : String();
	if (!description.is_empty()) {
		prologue += prologue.is_empty() ? description : ("\n" + description);
	}

	if (in_text.is_empty() && prologue.is_empty()) {
		return nullptr;
	}
	return EditorHelpBitTooltip::make_tooltip(const_cast<EditorInspectorSection *>(this), in_text, prologue);
}

int EditorInspectorSection::_get_indent_width() const {
	int width = 0;
	if (indent_depth <= 0) {
		return width;
	}
	if (theme_cache.indent_size > 0) {
		width = indent_depth * theme_cache.indent_size;
	}
	if (theme_cache.indent_box.is_valid()) {
		width += theme_cache.indent_box->get_margin(SIDE_LEFT) + theme_cache.indent_box->get_margin(SIDE_RIGHT);
	}
	return width;
}

bool EditorInspectorSection::_can_click_unfold() const {
	const bool blocked_by_checkbox = checkable && !checked && !checkbox_only;
	return vbox->get_child_count(false) != 0 && !blocked_by_checkbox;
}

Ref<Texture2D> EditorInspectorSection::_get_arrow() {
	if (!foldable) {
		return Ref<Texture2D>();
	}
	if (object->editor_is_section_unfolded(section)) {
		return theme_cache.arrow;
	}
	return is_layout_rtl() ? theme_cache.arrow_collapsed_mirrored : theme_cache.arrow_collapsed;
}

Ref<Texture2D> EditorInspectorSection::_get_checkbox() {
	if (!checkable) {
		return Ref<Texture2D>();
	}
	return checked ? theme_cache.icon_gui_checked : theme_cache.icon_gui_unchecked;
}

int EditorInspectorSection::_get_header_height() {
	int height = theme_cache.bold_font->get_height(theme_cache.bold_font_size);
	const Ref<Texture2D> arrow = _get_arrow();
	if (arrow.is_valid()) {
		height = MAX(height, arrow->get_height());
	}
	return height + theme_cache.vertical_separation;
}

Size2 EditorInspectorSection::get_minimum_size() const {
	Size2 content;
	for (int i = 0; i < get_child_count(); i++) {
		if (Control *child = as_sortable_control(get_child(i))) {
			content = content.max(child->get_combined_minimum_size());
		}
	}

	if (theme_cache.font.is_valid()) {
		content.width += theme_cache.inspector_margin;
		content.height += theme_cache.font->get_height(theme_cache.font_size) + theme_cache.vertical_separation;
	}

	if (indent_depth > 0) {
		if (theme_cache.indent_size > 0) {
			content.width += indent_depth * theme_cache.indent_size;
		}
		if (theme_cache.indent_box.is_valid()) {
			content.width += theme_cache.indent_box->get_margin(SIDE_LEFT) + theme_cache.indent_box->get_margin(SIDE_RIGHT);
		}
	}
	return content;
}

void EditorInspectorSection::_arrange_children() {
	if (!vbox_added) {
		return;
	}

	const int left_margin = theme_cache.inspector_margin + _get_indent_width();
	const Size2 room = get_size() - Vector2(left_margin, 0);
	const Vector2 origin = Vector2(is_layout_rtl() ? 0 : left_margin, _get_header_height());
	for (int i = 0; i < get_child_count(); i++) {
		if (Control *child = as_sortable_control(get_child(i))) {
			fit_child_in_rect(child, Rect2(origin, room));
		}
	}
}

void EditorInspectorSection::_draw_section() {
	HeaderLayout layout;
	layout.indent = _get_indent_width();
	layout.rtl = is_layout_rtl();
	layout.can_unfold = _can_click_unfold();
	layout.height = _get_header_height();
	layout.outer = Math::round(2 * EDSCALE);
	layout.start = layout.indent + layout.outer;
	layout.end = layout.outer;

	_draw_header_background(layout);
	_draw_header_arrow(layout);
	_draw_header_icon(keying ? theme_cache.icon_gui_animation_key : Ref<Texture2D>(), keying_hover, keying_rect, layout);
	_draw_header_checkbox(layout);
	_draw_header_icon(can_revert ? theme_cache.icon_gui_revert : Ref<Texture2D>(), revert_hover, revert_rect, layout);

	const int title_room = _draw_change_count(layout, get_size().width - (layout.start + layout.end));
	_draw_header_title(layout, title_room);
	_draw_indent_guide(layout);
}

void EditorInspectorSection::_draw_header_background(const HeaderLayout &in_layout) {
	const int width = get_size().width - in_layout.indent;
	const int left = in_layout.rtl ? 0 : in_layout.indent;

	Color fill = bg_color;
	fill.a *= 0.4;
	if (header_hover) {
		const bool pressing = Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT);
		fill = fill.lightened(pressing ? -0.05 : 0.2);
	}
	draw_rect(Rect2(Vector2(left, 0.0), Vector2(width, in_layout.height)), fill);
}

void EditorInspectorSection::_draw_header_arrow(HeaderLayout &io_layout) {
	const Ref<Texture2D> arrow = _get_arrow();
	if (arrow.is_null()) {
		return;
	}
	if (io_layout.can_unfold) {
		const float x = io_layout.rtl ? get_size().width - (io_layout.start + arrow->get_width()) : io_layout.start;
		const float y = (io_layout.height - arrow->get_height()) / 2;
		draw_texture(arrow, Point2(x, y), Color(1, 1, 1, header_hover ? 1.0 : 0.85));
	}
	io_layout.start += arrow->get_width() + theme_cache.horizontal_separation;
}

void EditorInspectorSection::_draw_header_icon(const Ref<Texture2D> &in_icon, bool in_hover, Rect2 &out_rect, HeaderLayout &io_layout) {
	if (in_icon.is_null()) {
		out_rect = Rect2();
		return;
	}

	const int half_pad = theme_cache.padding_size / 2;
	const float x = io_layout.rtl ? io_layout.end + half_pad : (get_size().width - in_icon->get_width() - io_layout.end - half_pad);
	out_rect = Rect2(x - half_pad, 0, in_icon->get_width() + theme_cache.padding_size, io_layout.height);

	Color tint(1, 1, 1);
	if (in_hover) {
		tint = HOVER_TINT;
		draw_style_box(theme_cache.icon_hover, out_rect);
	}
	draw_texture(in_icon, Point2(x, (io_layout.height - in_icon->get_height()) / 2), tint);
	io_layout.end += out_rect.size.width + theme_cache.horizontal_separation;
}

void EditorInspectorSection::_draw_header_checkbox(HeaderLayout &io_layout) {
	const Ref<Texture2D> box = _get_checkbox();
	if (box.is_null()) {
		check_rect = Rect2();
		return;
	}

	const Ref<Font> &small_font = theme_cache.light_font;
	const int small_size = theme_cache.light_font_size;
	const String caption = TTR("On");
	const Size2 caption_size = small_font->get_string_size(caption, HORIZONTAL_ALIGNMENT_LEFT, -1.0f, small_size);
	const float gap = 2 * EDSCALE;

	Point2 box_at;
	Point2 caption_at;
	if (io_layout.rtl) {
		caption_at.x = io_layout.end;
		box_at.x = io_layout.end + caption_size.width + gap;
	} else {
		caption_at.x = get_size().width - (io_layout.end + caption_size.width);
		box_at.x = caption_at.x - box->get_width() - gap;
	}
	box_at.y = (io_layout.height - box->get_height()) / 2;
	caption_at.y = small_font->get_ascent(small_size) + (io_layout.height - small_font->get_height(small_size)) / 2;
	check_rect = Rect2(box_at.x, 0, box->get_width() + caption_size.width + gap, io_layout.height);

	Color caption_color = theme_cache.font_color;
	Color box_tint(1, 1, 1);
	if (check_hover) {
		box_tint = HOVER_TINT;
		caption_color = checked ? theme_cache.font_hover_pressed_color : theme_cache.font_hover_color;
	} else if (checked) {
		caption_color = theme_cache.font_pressed_color;
	}

	draw_texture(box, box_at, box_tint);
	draw_string(small_font, caption_at, caption, HORIZONTAL_ALIGNMENT_LEFT, -1.0f, small_size, caption_color, TextSystem::JUSTIFICATION_NONE);
	io_layout.end += caption_size.width + box->get_width() + 6 * EDSCALE;
}

int EditorInspectorSection::_draw_change_count(HeaderLayout &io_layout, int in_available) {
	const bool folded = (foldable || !checkbox_only) && !vbox->is_visible();
	if (!folded || revertable_properties.is_empty()) {
		return in_available;
	}

	const Ref<Font> &small_font = theme_cache.light_font;
	const int small_size = theme_cache.light_font_size;
	const int change_total = revertable_properties.size();
	const int title_width = theme_cache.bold_font->get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, in_available, theme_cache.bold_font_size, TITLE_JUSTIFY).x;

	// Use the short form "(3)" when the long form "(3 changes)" would crowd the title.
	String text = vformat(TTRN("(%d change)", "(%d changes)", change_total), change_total);
	int text_width = small_font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1.0f, small_size, TextSystem::JUSTIFICATION_NONE).x;
	if (title_width + io_layout.outer + text_width > in_available) {
		text = vformat("(%d)", change_total);
		text_width = small_font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1.0f, small_size, TextSystem::JUSTIFICATION_NONE).x;
	}

	const float y = small_font->get_ascent(small_size) + (io_layout.height - small_font->get_height(small_size)) / 2;
	Point2 at = Point2(io_layout.end, y).round();
	if (!io_layout.rtl) {
		at.x = get_size().width - (at.x + text_width);
	}
	draw_string(small_font, at, text, HORIZONTAL_ALIGNMENT_LEFT, -1.0f, small_size, theme_cache.font_disabled_color, TextSystem::JUSTIFICATION_NONE);

	io_layout.end += text_width + io_layout.outer;
	return in_available - (text_width + io_layout.outer);
}

void EditorInspectorSection::_draw_header_title(const HeaderLayout &in_layout, int in_available) {
	const Ref<Font> &font = theme_cache.bold_font;
	const int font_size = theme_cache.bold_font_size;

	const float y = font->get_ascent(font_size) + (in_layout.height - font->get_height(font_size)) / 2;
	Point2 at = Point2(in_layout.start, y).round();
	if (in_layout.rtl) {
		at.x = in_layout.end;
	}

	Color color = theme_cache.font_color;
	if (!EditorProperty::get_property_warning(object, related_enable_property).is_empty()) {
		color = theme_cache.warning_color;
	}
	if (header_hover) {
		color = theme_cache.font_hover_mono_color;
	}
	const HorizontalAlignment align = in_layout.rtl ? HORIZONTAL_ALIGNMENT_RIGHT : HORIZONTAL_ALIGNMENT_LEFT;
	draw_string(font, at, label, align, in_available, font_size, color, TITLE_JUSTIFY);
}

void EditorInspectorSection::_draw_indent_guide(const HeaderLayout &in_layout) {
	const Ref<StyleBoxFlat> &guide = theme_cache.indent_box;
	if (guide.is_null() || in_layout.indent <= 0) {
		return;
	}

	Rect2 area = Rect2(Vector2(), Vector2(indent_depth * theme_cache.indent_size, get_size().height));
	area.position.x = in_layout.rtl ? get_size().width - in_layout.indent + guide->get_margin(SIDE_RIGHT) : guide->get_margin(SIDE_LEFT);
	draw_style_box(guide, area);
}

void EditorInspectorSection::_track_hover(bool &io_flag, bool in_now) {
	if (io_flag == in_now) {
		return;
	}
	io_flag = in_now;
	queue_redraw();
}

void EditorInspectorSection::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	const bool can_unfold = _can_click_unfold();

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		const Vector2 at = motion->get_position();
		_track_hover(revert_hover, revert_rect.has_point(at));
		_track_hover(check_hover, check_rect.has_point(at));
		_track_hover(keying_hover, keying_rect.has_point(at));
		_track_hover(header_hover, foldable && can_unfold && (get_local_mouse_position().y < _get_header_height()));
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && foldable && can_unfold && key->is_action("ui_accept", true)) {
		accept_event();
		if (object->editor_is_section_unfolded(section)) {
			fold();
		} else {
			unfold();
		}
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null()) {
		return;
	}
	if (!button->is_pressed()) {
		queue_redraw();
		return;
	}
	if (button->get_button_index() == MouseButton::LEFT) {
		_on_left_click(button->get_position(), can_unfold);
	} else if (button->get_button_index() == MouseButton::RIGHT) {
		accept_event();
		_update_popup();
		menu->set_position(get_screen_position() + get_local_mouse_position());
		menu->reset_size();
		menu->popup();
	}
}

void EditorInspectorSection::_on_left_click(const Vector2 &in_position, bool in_can_unfold) {
	// A click below the header belongs to the children.
	if (object->editor_is_section_unfolded(section) && in_position.y >= _get_header_height()) {
		return;
	}
	accept_event();

	const bool on_revert = can_revert && revert_rect.has_point(in_position);
	if (on_revert) {
		bool has_revert_value = false;
		EditorPropertyRevert::get_property_revert_value(object, related_enable_property, &has_revert_value);
		if (!has_revert_value) {
			return;
		}
	}

	if (on_revert || (checkable && check_rect.has_point(in_position))) {
		const bool next = !checked;
		_apply_user_check(next, next);
	} else if (keying && keying_rect.has_point(in_position)) {
		emit_signal(CACHED_NAME("property_keyed"), related_enable_property, false);
	} else if (foldable) {
		if (in_can_unfold && !object->editor_is_section_unfolded(section)) {
			unfold();
		} else {
			fold();
		}
	}
}

void EditorInspectorSection::_apply_user_check(bool in_checked, const Variant &in_emitted) {
	checked = in_checked;
	emit_signal(CACHED_NAME("section_toggled_by_user"), related_enable_property, in_emitted);
	if (checked) {
		unfold();
	} else if (!checkbox_only) {
		vbox->hide();
	}
}

void EditorInspectorSection::setup(const String &in_section, const String &in_label, Object *in_object, const Color &in_bg_color, bool in_foldable, int in_indent_depth, int in_level) {
	object = in_object;
	section = in_section;
	label = in_label;
	level = in_level;
	indent_depth = in_indent_depth;
	foldable = in_foldable;
	bg_color = in_bg_color;

	_test_unfold();
	if (foldable) {
		vbox->set_visible(object->editor_is_section_unfolded(section));
	}
}

void EditorInspectorSection::_test_unfold() {
	if (vbox_added) {
		return;
	}
	add_child(vbox);
	move_child(vbox, 0);
	vbox_added = true;
}

String EditorInspectorSection::get_section() const {
	return section;
}

VBoxContainer *EditorInspectorSection::get_vbox() {
	return vbox;
}

void EditorInspectorSection::unfold() {
	const bool locked_by_checkbox = !checkbox_only && checkable && !checked;
	if ((!foldable && !checkable) || locked_by_checkbox) {
		return;
	}

	_test_unfold();
	if (foldable) {
		object->editor_set_section_unfold(section, true);
	}
	vbox->show();
	queue_redraw();
}

void EditorInspectorSection::fold() {
	if (!vbox_added || !foldable) {
		return;
	}

	object->editor_set_section_unfold(section, false);
	vbox->hide();
	queue_redraw();
}

void EditorInspectorSection::set_bg_color(const Color &in_bg_color) {
	bg_color = in_bg_color;
	queue_redraw();
}

void EditorInspectorSection::set_keying(bool in_keying) {
	const bool next = checkable && in_keying;
	if (keying == next) {
		return;
	}
	keying = next;
	if (checkable) {
		queue_redraw();
	}
}

void EditorInspectorSection::reset_timer() {
	if (!dropping_for_unfold || dropping_unfold_timer->is_stopped()) {
		return;
	}
	dropping_unfold_timer->start();
}

void EditorInspectorSection::set_checkable(const String &in_related_check_property, bool in_checkbox_only, bool in_checked) {
	const bool next_checkable = !in_related_check_property.is_empty();
	if (checkable == next_checkable) {
		return;
	}

	checkbox_only = in_checkbox_only;
	checkable = next_checkable;
	checked = in_checked;
	related_enable_property = in_related_check_property;

	if (InspectorDock::get_singleton()) {
		EditorInspector *dock_inspector = InspectorDock::get_inspector_singleton();
		if (checkable) {
			dock_inspector->connect("property_edited", member_callable(this, &EditorInspectorSection::_property_edited));
		} else {
			dock_inspector->disconnect("property_edited", member_callable(this, &EditorInspectorSection::_property_edited));
		}
	}

	if (checkable && !checked && !checkbox_only) {
		vbox->hide();
	}
	queue_redraw();
}

void EditorInspectorSection::set_checked(bool in_checked) {
	if (checked == in_checked) {
		return;
	}

	checked = in_checked;
	if (checkable && !checked && !checkbox_only) {
		vbox->hide();
	} else if (!checkbox_only) {
		unfold();
	}
	queue_redraw();
}

void EditorInspectorSection::set_doc_path(const String &in_doc_path) {
	doc_path = in_doc_path;
}

bool EditorInspectorSection::has_revertable_properties() const {
	return !revertable_properties.is_empty();
}

void EditorInspectorSection::property_can_revert_changed(const String &in_path, bool in_can_revert) {
	const bool had_any = has_revertable_properties();
	if (!in_can_revert) {
		revertable_properties.erase(in_path);
	} else {
		revertable_properties.insert(in_path);
	}
	if (had_any != has_revertable_properties()) {
		queue_redraw();
	}
}

void EditorInspectorSection::_property_edited(const String &in_property) {
	if (related_enable_property.is_empty() || in_property != related_enable_property) {
		return;
	}
	update_property();
}

void EditorInspectorSection::update_property() {
	if (!checkable) {
		return;
	}

	bool valid = false;
	Variant current = object->get(related_enable_property, &valid);
	if (!valid) {
		return;
	}

	set_checked(current.operator bool());

	const bool revertable = EditorPropertyRevert::can_property_revert(object, related_enable_property, &current);
	if (revertable != can_revert) {
		can_revert = revertable;
		queue_redraw();
	}
}

void EditorInspectorSection::_update_popup() {
	if (menu == nullptr) {
		menu = heap_new(PopupMenu);
		add_child(menu);
		menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorInspectorSection::menu_option));
	} else {
		menu->clear();
	}

	const EditorInspector::PropertyClipboard::Type clipboard = EditorInspector::get_property_clipboard_type();
	if (checkable) {
		menu->add_icon_item(theme_cache.icon_copy, TTRC("Copy Value"), MENU_COPY_VALUE);
		menu->add_icon_item(theme_cache.icon_paste, TTRC("Paste Value"), MENU_PASTE_VALUE);
		menu->set_item_disabled(-1, clipboard != EditorInspector::PropertyClipboard::Type::PROPERTY);
		menu->add_icon_item(theme_cache.icon_copy_path, TTRC("Copy Property Path"), MENU_COPY_PROPERTY_PATH);
		menu->set_item_disabled(-1, related_enable_property.is_empty());
		menu->add_separator();
	}

	menu->add_icon_item(theme_cache.icon_copy, TTRC("Copy Section Values"), MENU_COPY_SECTION);
	menu->add_icon_item(theme_cache.icon_paste, TTRC("Paste Section Values"), MENU_PASTE_SECTION);
	menu->set_item_disabled(-1, clipboard != EditorInspector::PropertyClipboard::Type::SECTION);

	if (can_revert) {
		menu->add_separator();
		menu->add_icon_item(theme_cache.icon_gui_revert, TTRC("Revert Value"), MENU_REVERT_VALUE);
	}
	if (!doc_path.is_empty() && ScriptEditor::get_singleton() && EditorNode::get_singleton()) {
		menu->add_separator();
		menu->add_icon_item(theme_cache.help_icon, TTRC("Open Documentation"), MENU_OPEN_DOCUMENTATION);
	}
}

void EditorInspectorSection::_copy_section_values() {
	Dictionary values;
	for (const EditorProperty *property : section_properties) {
		values[property->get_edited_property()] = property->get_edited_property_value();
	}
	EditorInspector::set_property_clipboard(EditorInspector::PropertyClipboard::Type::SECTION, values);
}

void EditorInspectorSection::_paste_section_values() {
	if (EditorInspector::get_property_clipboard_type() != EditorInspector::PropertyClipboard::Type::SECTION) {
		return;
	}
	const Dictionary values = EditorInspector::get_property_clipboard_value();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Paste section properties"));
	for (EditorProperty *property : section_properties) {
		const StringName &name = property->get_edited_property();
		if (property->is_read_only() || !values.has(name)) {
			continue;
		}
		undo_redo->add_do_property(property->get_edited_object(), name, values[name]);
		undo_redo->add_undo_property(property->get_edited_object(), name, property->get_edited_property_value());
	}
	undo_redo->commit_action();
}

void EditorInspectorSection::menu_option(int in_option) {
	switch (in_option) {
		case MENU_COPY_VALUE: {
			EditorInspector::set_property_clipboard(EditorInspector::PropertyClipboard::Type::PROPERTY, object->get(related_enable_property));
		} break;

		case MENU_PASTE_VALUE: {
			if (EditorInspector::get_property_clipboard_type() == EditorInspector::PropertyClipboard::Type::PROPERTY) {
				const bool pasted = EditorInspector::get_property_clipboard_value();
				_apply_user_check(pasted, pasted);
			}
		} break;

		case MENU_COPY_PROPERTY_PATH: {
			DisplaySystem::get_singleton()->clipboard_set(related_enable_property);
		} break;

		case MENU_COPY_SECTION: {
			_copy_section_values();
		} break;

		case MENU_PASTE_SECTION: {
			_paste_section_values();
		} break;

		case MENU_REVERT_VALUE: {
			bool has_revert_value = false;
			const Variant original = EditorPropertyRevert::get_property_revert_value(object, related_enable_property, &has_revert_value);
			if (!has_revert_value) {
				return;
			}
			_apply_user_check(original, original);
		} break;

		case MENU_OPEN_DOCUMENTATION: {
			ScriptEditor::get_singleton()->goto_help(doc_path);
			ScriptEditor::get_singleton()->focus_editor();
		} break;
	}
}
