/**************************************************************************/
/*  editor_quick_open_items.cpp                                           */

#include "editor_quick_open_items.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_quick_open_rules.h"
#include "scene/resources/style_box.h"
#include "scene/ui/texture_rect.h"

void HighlightedLabel::add_highlight(const Vector2i &in_interval) {
	if (in_interval.y > 0) {
		highlights.append(in_interval);
		queue_redraw();
	}
}

void HighlightedLabel::reset_highlights() {
	highlights.clear();
	queue_redraw();
}

void HighlightedLabel::_notification(int in_what) {
	if (in_what == NOTIFICATION_DRAW) {
		_draw_highlights();
	}
}

void HighlightedLabel::_draw_highlights() {
	if (highlights.is_empty()) {
		return;
	}

	Vector2 origin;
	int line_limit = 0;
	int line_spacing = 0;
	get_layout_data(origin, line_limit, line_spacing);

	for (const Vector2i &characters : highlights) {
		_draw_highlight(characters, origin, line_limit, line_spacing);
	}
}

// One run of characters may cross lines, so every shown line is asked for its share.
void HighlightedLabel::_draw_highlight(const Vector2i &in_characters, Vector2 in_line_origin, int in_line_limit, int in_line_spacing) {
	for (int i = get_lines_skipped(); i < in_line_limit; i++) {
		const RID line = get_line_rid(i);
		const Rect2 line_rect = get_line_rect(i);
		for (const Vector2 &range : TS->shaped_text_get_selection(line, in_characters.x, in_characters.x + in_characters.y)) {
			const Size2 size(MIN(range.y - range.x, line_rect.size.x - range.x), line_rect.size.y);
			if (size.x > 0) {
				const Rect2 box(in_line_origin + line_rect.position + Vector2(range.x, 0), size);
				draw_rect(box, Color(1, 1, 1, 0.07), true);
				draw_rect(box, Color(0.5, 0.7, 1.0, 0.4), false, 1);
			}
		}
		in_line_origin.y += in_line_spacing + TS->shaped_text_get_ascent(line) + TS->shaped_text_get_descent(line);
	}
}

static TextureRect *create_quick_open_thumbnail(int in_side) {
	TextureRect *thumbnail = heap_new(TextureRect);
	thumbnail->set_custom_minimum_size(Size2i(in_side, in_side));
	thumbnail->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	thumbnail->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	return thumbnail;
}

// Names and folders that do not fit end in an ellipsis.
static HighlightedLabel *create_quick_open_label() {
	HighlightedLabel *label = heap_new(HighlightedLabel);
	label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	return label;
}

static void add_quick_open_name_highlights(HighlightedLabel &out_label, const Ref<FuzzySearchMatch> &in_match) {
	for (const FuzzyTokenMatch &token : in_match->get_token_matches()) {
		for (const Vector2i &characters : token.substrings) {
			out_label.add_highlight(QuickOpenRules::get_file_name_highlight(characters, in_match->get_dir_index()));
		}
	}
}

static void add_quick_open_folder_highlights(HighlightedLabel &out_label, const Ref<FuzzySearchMatch> &in_match) {
	for (const FuzzyTokenMatch &token : in_match->get_token_matches()) {
		for (const Vector2i &characters : token.substrings) {
			out_label.add_highlight(QuickOpenRules::get_folder_highlight(characters, in_match->get_dir_index()));
		}
	}
}

QuickOpenResultListItem::QuickOpenResultListItem() {
	add_theme_constant_override("margin_left", 8 * EDSCALE);
	add_theme_constant_override("margin_right", 8 * EDSCALE);
	set_h_size_flags(Control::SIZE_EXPAND_FILL);

	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override(CACHED_NAME("separation"), 4 * EDSCALE);
	add_child(row);

	thumbnail = create_quick_open_thumbnail(36 * EDSCALE);
	thumbnail->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	thumbnail->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	row->add_child(thumbnail);

	// The name sits over its folder, pulled close so both fit beside the thumbnail.
	VBoxContainer *lines = heap_new(VBoxContainer);
	lines->add_theme_constant_override(CACHED_NAME("separation"), -8 * EDSCALE);
	lines->set_v_size_flags(Control::SIZE_FILL);
	lines->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	row->add_child(lines);

	name = create_quick_open_label();
	name->set_horizontal_alignment(HorizontalAlignment::HORIZONTAL_ALIGNMENT_LEFT);
	lines->add_child(name);

	path = create_quick_open_label();
	path->add_theme_font_size_override(SCENE_NAME(font_size), 12 * EDSCALE);
	lines->add_child(path);
}

void QuickOpenResultListItem::set_content(const QuickOpenResultCandidate &in_candidate, bool in_highlight) {
	const String file_path = ResourceUID::get_singleton()->get_id_path(in_candidate.uid);
	thumbnail->set_texture(in_candidate.thumbnail);
	name->set_text(file_path.get_file());
	name->reset_highlights();
	path->set_text(file_path.get_base_dir());
	path->reset_highlights();

	if (in_highlight && in_candidate.result.is_valid()) {
		add_quick_open_name_highlights(*name, in_candidate.result);
		add_quick_open_folder_highlights(*path, in_candidate.result);
	}
}

void QuickOpenResultListItem::reset() {
	thumbnail->set_texture(nullptr);
	for (HighlightedLabel *label : { name, path }) {
		label->set_text("");
		label->reset_highlights();
	}
}

void QuickOpenResultListItem::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		path->add_theme_color_override(SCENE_NAME(font_color), get_theme_color("font_disabled_color", EditorStringName(Editor)));
	}
}

QuickOpenResultGridItem::QuickOpenResultGridItem() {
	add_theme_constant_override("margin_top", 8 * EDSCALE);
	add_theme_constant_override("margin_left", 2 * EDSCALE);
	add_theme_constant_override("margin_right", 2 * EDSCALE);
	set_custom_minimum_size(Size2i(120 * EDSCALE, 0));

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override(CACHED_NAME("separation"), 0);
	column->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	column->set_h_size_flags(Control::SIZE_FILL);
	add_child(column);

	thumbnail = create_quick_open_thumbnail(64 * EDSCALE);
	column->add_child(thumbnail);

	name = create_quick_open_label();
	name->add_theme_font_size_override(SCENE_NAME(font_size), 13 * EDSCALE);
	name->set_horizontal_alignment(HorizontalAlignment::HORIZONTAL_ALIGNMENT_CENTER);
	column->add_child(name);
}

void QuickOpenResultGridItem::set_content(const QuickOpenResultCandidate &in_candidate, bool in_highlight) {
	const String file_path = ResourceUID::get_singleton()->get_id_path(in_candidate.uid);
	name->set_text(file_path.get_file());
	name->set_tooltip_text(file_path);
	name->reset_highlights();
	if (in_highlight && in_candidate.result.is_valid()) {
		add_quick_open_name_highlights(*name, in_candidate.result);
	}

	thumbnail->set_texture(in_candidate.thumbnail);
	_fit_thumbnail(in_candidate.thumbnail);
}

// Icons and small previews keep their own size, so they are not blurred by scaling.
void QuickOpenResultGridItem::_fit_thumbnail(const Ref<Texture2D> &in_texture) {
	const bool is_icon = in_texture->get_width() < (32 * EDSCALE);
	if (is_icon || in_texture->get_height() <= thumbnail->get_custom_minimum_size().y) {
		thumbnail->set_expand_mode(TextureRect::EXPAND_KEEP_SIZE);
		thumbnail->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
		return;
	}
	thumbnail->set_expand_mode(TextureRect::EXPAND_FIT_WIDTH_PROPORTIONAL);
	thumbnail->set_stretch_mode(TextureRect::STRETCH_SCALE);
}

void QuickOpenResultGridItem::reset() {
	name->set_text("");
	name->reset_highlights();
	thumbnail->set_texture(nullptr);
}

QuickOpenResultItem::QuickOpenResultItem() {
	list_item = heap_new(QuickOpenResultListItem);
	grid_item = heap_new(QuickOpenResultGridItem);
	for (Control *layout : { static_cast<Control *>(list_item), static_cast<Control *>(grid_item) }) {
		layout->hide();
		add_child(layout);
	}

	set_focus_mode(FocusMode::FOCUS_NONE);
	_set_enabled(false);
}

// The layout going out of use is blanked, so it holds no thumbnail.
void QuickOpenResultItem::set_display_mode(QuickOpenDisplayMode in_display_mode) {
	const bool as_list = in_display_mode == QuickOpenDisplayMode::LIST;
	if (as_list) {
		grid_item->reset();
	} else {
		list_item->reset();
	}
	grid_item->set_visible(!as_list);
	list_item->set_visible(as_list);
	queue_redraw();
}

void QuickOpenResultItem::set_content(const QuickOpenResultCandidate &in_candidate) {
	_set_enabled(true);
	if (list_item->is_visible()) {
		list_item->set_content(in_candidate, enable_highlights);
	} else {
		grid_item->set_content(in_candidate, enable_highlights);
	}
	queue_redraw();
}

void QuickOpenResultItem::highlight_item(bool in_enabled) {
	is_selected = in_enabled;

	HighlightedLabel *label = list_item->is_visible() ? list_item->get_name_label() : grid_item->get_name_label();
	if (in_enabled) {
		label->add_theme_color_override(SCENE_NAME(font_color), highlighted_font_color);
	} else {
		label->remove_theme_color_override(SCENE_NAME(font_color));
	}
	queue_redraw();
}

void QuickOpenResultItem::reset() {
	is_selected = false;
	is_hovering = false;
	_set_enabled(false);
	list_item->reset();
	grid_item->reset();
}

void QuickOpenResultItem::_set_enabled(bool in_enabled) {
	set_visible(in_enabled);
	set_input_enabled(in_enabled);
	set_frame_enabled(in_enabled);
}

void QuickOpenResultItem::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			highlighted_font_color = get_theme_color("font_focus_color", EditorStringName(Editor));
			selected_stylebox = get_theme_stylebox("selected", "Tree");
			hovering_stylebox = get_theme_stylebox(CACHED_NAME("hovered"), "Tree");
		} break;
		case NOTIFICATION_MOUSE_ENTER:
		case NOTIFICATION_MOUSE_EXIT: {
			is_hovering = is_visible() && in_what == NOTIFICATION_MOUSE_ENTER;
			queue_redraw();
		} break;
		case NOTIFICATION_DRAW: {
			if (is_selected || is_hovering) {
				draw_style_box(is_selected ? selected_stylebox : hovering_stylebox, Rect2(Point2(), get_size()));
			}
		} break;
	}
}
