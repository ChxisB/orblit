/**************************************************************************/
/*  filesystem_dock_list.cpp                                              */

#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/ui_build_helpers.h"
#include "scene/ui/box_container.h"
#include "scene/ui/line_edit.h"

Control *FileSystemTree::make_custom_tooltip(const String &in_text) const {
	TreeItem *item = get_item_at_position(get_local_mouse_position());
	return item ? FileSystemDock::get_singleton()->create_tooltip_for_path(item->get_metadata(0)) : nullptr;
}

static constexpr int COUNT_PAD = 8;

void FileSystemTree::set_file_count(TreeItem *in_item, int in_count) {
	in_item->set_meta(CACHED_NAME("file_count"), in_count);
}

String FileSystemTree::get_count_text(const TreeItem *in_item) {
	const int count = in_item->get_meta(CACHED_NAME("file_count"), 0);
	return count > 0 ? itos(count) : String();
}

int FileSystemTree::_get_row_tail_width(const TreeItem *in_item) const {
	const String text = get_count_text(in_item);
	if (text.is_empty()) {
		return 0;
	}
	const Ref<Font> font = get_theme_font(SCENE_NAME(font));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size));
	return font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x + 2 * EDSCALE_RND(COUNT_PAD);
}

// The count sits at the far end of the row, so counts line up down the tree.
void FileSystemTree::_draw_row_tail(const TreeItem *in_item, const RID &in_canvas_item, const Rect2 &in_row) const {
	const String text = get_count_text(in_item);
	if (text.is_empty()) {
		return;
	}
	const Ref<Font> font = get_theme_font(SCENE_NAME(font));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size));
	const real_t pad = EDSCALE_RND(COUNT_PAD);
	const real_t width = font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;
	const real_t x = is_layout_rtl() ? in_row.position.x + pad : in_row.get_end().x - pad - width;
	const real_t baseline = in_row.position.y + (in_row.size.y - font->get_height(font_size)) / 2 + font->get_ascent(font_size);
	const Color color = get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor));
	font->draw_string(in_canvas_item, Point2(x, baseline).round(), text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, color);
}

// A file's tile stands a little outside its thumbnail.
static Rect2 _file_tile_rect(const Rect2 &in_icon_box) {
	return in_icon_box.grow(EDSCALE_RND(4));
}

void FileSystemList::_draw_tile_backdrop(const ItemTile &in_tile) {
	// A theme with no tiles leaves the grid bare.
	if (!has_theme_stylebox(CACHED_NAME("tile"))) {
		return;
	}
	const bool picked = is_selected(in_tile.index);
	draw_style_box(get_theme_stylebox(picked ? CACHED_NAME("tile_selected") : CACHED_NAME("tile")), _file_tile_rect(in_tile.icon_box));
	// A name with its own colour reads better without the fill.
	if (picked && get_item_custom_fg_color(in_tile.index) == Color()) {
		_draw_name_pill(in_tile);
	}
}

void FileSystemList::_draw_name_pill(const ItemTile &in_tile) {
	const Size2 text = get_theme_font(SCENE_NAME(font))->get_string_size(get_item_text(in_tile.index), HORIZONTAL_ALIGNMENT_LEFT, -1, get_theme_font_size(SCENE_NAME(font_size)));
	Rect2 pill = in_tile.label_box;
	pill.size.width = MIN(text.width + EDSCALE_RND(16), pill.size.width);
	pill.position.x += Math::floor((in_tile.label_box.size.width - pill.size.width) / 2);
	draw_style_box(get_theme_stylebox(CACHED_NAME("name_selected")), pill);
}

// The kind of file sits on a disc in the tile's lower corner.
void FileSystemList::_draw_tile_badge(const ItemTile &in_tile, const Ref<Texture2D> &in_tag, const Rect2 &in_default) {
	if (!has_theme_stylebox(CACHED_NAME("badge"))) {
		ItemList::_draw_tile_badge(in_tile, in_tag, in_default);
		return;
	}
	const Rect2 tile = _file_tile_rect(in_tile.icon_box);
	const Size2 inset = Size2(4, 4) * EDSCALE;
	Rect2 disc(Point2(), in_default.size + inset * 2);
	disc.position.x = is_layout_rtl() ? tile.get_end().x - disc.size.x - inset.x : tile.position.x + inset.x;
	disc.position.y = tile.get_end().y - disc.size.y - inset.y;
	draw_style_box(get_theme_stylebox(CACHED_NAME("badge")), disc);
	draw_texture_rect(in_tag, Rect2(disc.position + inset, in_default.size));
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
