/**************************************************************************/
/*  filesystem_dock_list.cpp                                              */

#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/widgets/ui_build_helpers.h"
#include "scene/ui/box_container.h"
#include "scene/ui/line_edit.h"

Control *FileSystemTree::make_custom_tooltip(const String &in_text) const {
	TreeItem *item = get_item_at_position(get_local_mouse_position());
	return item ? FileSystemDock::get_singleton()->create_tooltip_for_path(item->get_metadata(0)) : nullptr;
}

Control *FileSystemList::make_custom_tooltip(const String &in_text) const {
	const int index = get_item_at_position(get_local_mouse_position(), true);
	return index == -1 ? nullptr : FileSystemDock::get_singleton()->create_tooltip_for_path(get_item_metadata(index));
}

void FileSystemList::_line_editor_submit(const String &in_text) {
	// The name is committed once. A cancel (ESC, a lost focus or a close from code) commits nothing.
	if (popup_edit_committed || popup_editor->get_hide_reason() == Popup::HIDE_REASON_CANCELED) {
		return;
	}

	popup_edit_committed = true;
	popup_editor->hide();
	emit_signal(CACHED_NAME("item_edited"));
	queue_redraw();
}

void FileSystemList::_text_editor_popup_modal_close() {
	if (popup_edit_committed || popup_editor->get_hide_reason() == Popup::HIDE_REASON_CANCELED) {
		return;
	}
	_line_editor_submit(line_editor->get_text());
}

Rect2 FileSystemList::_get_edit_popup_rect(int in_item) {
	const Vector2 icon_size = get_fixed_icon_size() * get_icon_scale();
	const bool icon_beside_text = get_icon_mode() == ItemList::ICON_MODE_LEFT;

	// The item rect ignores the scroll position, but the popup must sit on the visible item.
	Rect2 rect = get_item_rect(in_item, icon_beside_text);
	if (get_v_scroll_bar()->is_visible()) {
		rect.position.y -= get_v_scroll_bar()->get_value();
	}
	if (get_h_scroll_bar()->is_visible()) {
		rect.position.x -= get_h_scroll_bar()->get_value();
	}

	// The text box covers the text and leaves the icon uncovered.
	Rect2 popup_rect = rect;
	if (icon_beside_text) {
		popup_rect.position.y -= Math::floor((MAX(line_editor->get_minimum_size().height, rect.size.height) - rect.size.height) / 2);
		const real_t icon_width = MAX(theme_cache.h_separation, 0) / 2 + icon_size.x;
		popup_rect.size.x -= icon_width;
		popup_rect.position.x += icon_width;
	} else {
		const real_t icon_height = MAX(theme_cache.v_separation, 0) / 2 + theme_cache.icon_margin + icon_size.y;
		popup_rect.size.y -= icon_height;
		popup_rect.position.y += icon_height;
	}
	return popup_rect;
}

bool FileSystemList::edit_selected() {
	RETURN_VALUE_IF_MSG(!is_anything_selected(), false, "No item selected.");
	const int current_index = get_current();
	RETURN_VALUE_IF_MSG(current_index < 0, false, "No current item selected.");
	ensure_current_is_visible();

	Rect2 popup_rect = _get_edit_popup_rect(current_index);
	if (is_layout_rtl()) {
		popup_rect.position.x = get_size().width - popup_rect.position.x - popup_rect.size.x;
	}
	popup_rect.position += get_screen_position();
	popup_editor->set_position(popup_rect.position);
	popup_editor->set_size(popup_rect.size);

	// The extension stays out of the selection, so typing replaces the name only.
	const String name = get_item_text(current_index);
	line_editor->set_text(name);
	line_editor->select(0, name.rfind_char('.'));

	popup_edit_committed = false;
	popup_editor->popup();
	popup_editor->child_controls_changed();
	line_editor->grab_focus();
	return true;
}

String FileSystemList::get_edit_text() {
	return line_editor->get_text();
}

void FileSystemList::register_members() {
	ADD_SIGNAL(MethodInfo("item_edited"));
}

FileSystemList::FileSystemList() {
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

	popup_editor = add_new_child<Popup>(this);
	popup_editor_vb = add_new_child<VBoxContainer>(popup_editor);
	popup_editor_vb->add_theme_constant_override("separation", 0);
	popup_editor_vb->set_anchors_and_offsets_preset(PRESET_FULL_RECT);

	line_editor = add_new_child<LineEdit>(popup_editor_vb);
	line_editor->set_v_size_flags(SIZE_EXPAND_FILL);
	connect_signal_links(line_editor, { { SCENE_NAME(text_submitted), member_callable(this, &FileSystemList::_line_editor_submit) } });
	connect_signal_links(popup_editor, { { "popup_hide", member_callable(this, &FileSystemList::_text_editor_popup_modal_close) } });
}
