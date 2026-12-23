/**************************************************************************/
/*  animation_marker_edit.cpp                                             */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/window.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"

// How marker names are written under their key.
struct AnimationMarkerEdit::LabelStyle {
	Ref<Font> font;
	Color outline;
	int font_size = 0;
	float margin = 0;
};

void AnimationMarkerEdit::register_members() {
	ClassRegistry::bind_method("_clear_selection_for_anim", &AnimationMarkerEdit::_clear_selection_for_anim);
	ClassRegistry::bind_method("_select_key", &AnimationMarkerEdit::_select_key);
	ClassRegistry::bind_method("_deselect_key", &AnimationMarkerEdit::_deselect_key);
}

void AnimationMarkerEdit::_load_icons() {
	type_icon = get_editor_theme_icon(CACHED_NAME("Marker"));
	selected_icon = get_editor_theme_icon(CACHED_NAME("MarkerSelected"));
}

AnimationMarkerRules::MarkerView AnimationMarkerEdit::_get_marker_view() const {
	AnimationMarkerRules::MarkerView view;
	view.scroll = timeline->get_value();
	view.scale = timeline->get_zoom_scale();
	view.name_limit = timeline->get_name_limit();
	return view;
}

AnimationTrackOverlays::TimeView AnimationMarkerEdit::_get_time_view() const {
	AnimationTrackOverlays::TimeView view;
	view.length = animation->get_length();
	view.scroll = timeline->get_value();
	view.scale = timeline->get_zoom_scale();
	view.limit = timeline->get_name_limit();
	view.limit_end = get_size().width - timeline->get_buttons_width();
	return view;
}

void AnimationMarkerEdit::_zoom_changed() {
	queue_redraw();
	play_position->queue_redraw();
}

void AnimationMarkerEdit::_play_position_draw() {
	if (animation.is_null() || play_position_pos < 0) {
		return;
	}

	const float scale = timeline->get_zoom_scale();
	const int limit = timeline->get_name_limit();
	const int x = (play_position_pos - timeline->get_value()) * scale + limit;
	if (x < limit || x >= get_size().width - timeline->get_buttons_width()) {
		return;
	}
	const Color color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	play_position->draw_line(Point2(x, 0), Point2(x, get_size().height), color, Math::round(2 * EDSCALE));
}

void AnimationMarkerEdit::_draw_marker(const AnimationTrackOverlays::TimeView &in_view, const LabelStyle &in_style, const StringName &in_name) {
	const bool is_selected = selection.has(in_name);
	float x = animation->get_marker_time(in_name) - timeline->get_value();
	if (is_selected && moving_selection) {
		x += moving_selection_offset;
	}
	x = x * in_view.scale + in_view.limit;

	draw_key(in_name, in_view.scale, int(x), is_selected, in_view.limit, in_view.limit_end);
	if (!should_show_all_marker_names || int(x) > in_view.limit_end || int(x) < in_view.limit) {
		return;
	}

	const Size2 text_size = in_style.font->get_string_size(in_name, HORIZONTAL_ALIGNMENT_LEFT, -1.0, in_style.font_size);
	const float baseline = get_size().height + text_size.y - in_style.font->get_descent(in_style.font_size);
	// A name near the right edge slides left so that it stays inside the row.
	const float overhang = MAX(0, x + text_size.x - in_view.limit_end);
	const Point2 pos(x - overhang + in_style.margin, baseline + in_style.margin);
	draw_string(in_style.font, pos, in_name, HORIZONTAL_ALIGNMENT_LEFT, -1.0, in_style.font_size, animation->get_marker_color(in_name));
	draw_string_outline(in_style.font, pos, in_name, HORIZONTAL_ALIGNMENT_LEFT, -1.0, in_style.font_size, 1, in_style.outline);
}

void AnimationMarkerEdit::_draw_markers() {
	LabelStyle style;
	style.font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	style.outline = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	style.font_size = 12 * EDSCALE;
	style.margin = 4 * EDSCALE;

	const AnimationTrackOverlays::TimeView view = _get_time_view();
	AnimationTrackOverlays::draw_section_preview(*this, view, *animation.ptr(), *editor);

	draw_bg(view.limit, view.limit_end);
	for (const StringName name : animation->get_marker_names()) {
		_draw_marker(view, style, name);
	}
	draw_fg(view.limit, view.limit_end);
}

void AnimationMarkerEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED:
			if (animation.is_valid()) {
				_load_icons();
			}
			break;
		case NOTIFICATION_DRAW:
			if (animation.is_valid()) {
				_draw_markers();
			}
			break;
		case NOTIFICATION_MOUSE_ENTER:
			hovered = true;
			queue_redraw();
			break;
		case NOTIFICATION_MOUSE_EXIT:
			hovered = false;
			// No key is hovered once the pointer has left the row.
			hovering_marker = StringName();
			queue_redraw();
			break;
	}
}

int AnimationMarkerEdit::get_key_height() const {
	return animation.is_null() ? 0 : type_icon->get_height();
}

Rect2 AnimationMarkerEdit::get_key_rect(float in_pixels_sec) const {
	if (animation.is_null()) {
		return Rect2();
	}

	const Size2 icon_size = type_icon->get_size();
	Rect2 rect(-type_icon->get_width() / 2, get_size().height - icon_size.height, type_icon->get_width(), icon_size.height);
	// The box is twice as wide as the icon, so that the key is easier to hit.
	rect.position.x -= rect.size.x * 0.5;
	rect.size.x *= 2;
	return rect;
}

bool AnimationMarkerEdit::is_key_selectable_by_distance() const {
	return true;
}

void AnimationMarkerEdit::draw_key(const StringName &in_name_arg, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) {
	if (animation.is_null() || in_x_arg < in_clip_left || in_x_arg > in_clip_right) {
		return;
	}

	const Ref<Texture2D> &icon = in_selected ? selected_icon : type_icon;
	const Vector2 top_left(in_x_arg - icon->get_width() / 2, int(get_size().height - icon->get_height()));

	// A selected key keeps the plain icon color. The hover color is tuned to read on dark and light
	// themes, and on selected and unselected icons.
	Color tint = in_selected ? Color(1, 1, 1) : animation->get_marker_color(in_name_arg);
	if (in_name_arg == hovering_marker) {
		tint = get_theme_color(CACHED_NAME("folder_icon_color"), CACHED_NAME("FileDialog"));
	}
	draw_texture(icon, top_left, tint);
}

void AnimationMarkerEdit::draw_bg(int in_clip_left, int in_clip_right) {
}

void AnimationMarkerEdit::draw_fg(int in_clip_left, int in_clip_right) {
}

Size2 AnimationMarkerEdit::get_minimum_size() const {
	const Ref<Texture2D> object_icon = get_editor_theme_icon(CACHED_NAME("Object"));
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const int separation = get_theme_constant(CACHED_NAME("v_separation"), CACHED_NAME("ItemList"));

	const int content_height = MAX(MAX(object_icon->get_height(), font->get_height(font_size)), get_key_height());
	return Vector2(1, content_height + separation);
}

Ref<Animation> AnimationMarkerEdit::get_animation() const {
	return animation;
}

void AnimationMarkerEdit::set_animation(const Ref<Animation> &in_animation, bool in_read_only) {
	if (animation.is_valid()) {
		_clear_selection_for_anim(animation);
	}
	animation = in_animation;
	read_only = in_read_only;
	_load_icons();
	queue_redraw();
}

void AnimationMarkerEdit::set_timeline(AnimationTimelineEdit *in_timeline) {
	timeline = in_timeline;
	timeline->connect("zoom_changed", member_callable(this, &AnimationMarkerEdit::_zoom_changed));
	timeline->connect("name_limit_changed", member_callable(this, &AnimationMarkerEdit::_zoom_changed));
}

void AnimationMarkerEdit::set_editor(AnimationTrackEditor *in_editor_arg) {
	editor = in_editor_arg;
}

void AnimationMarkerEdit::set_play_position(float in_pos_arg) {
	play_position_pos = in_pos_arg;
	play_position->queue_redraw();
}

void AnimationMarkerEdit::update_play_position() {
	play_position->queue_redraw();
}

void AnimationMarkerEdit::set_use_fps(bool in_use_fps) {
	if (!key_edit) {
		return;
	}
	key_edit->use_fps = in_use_fps;
	key_edit->notify_property_list_changed();
}

HBoxContainer *AnimationMarkerEdit::_create_hbox_labeled_control(const String &in_text, Control *in_control) const {
	HBoxContainer *row = heap_new(HBoxContainer);
	Label *label = heap_new(Label);
	label->set_text(in_text);
	row->add_child(label);
	row->add_child(in_control);
	row->set_h_size_flags(SIZE_EXPAND_FILL);
	// The label and the control share the row equally.
	for (Control *part : { static_cast<Control *>(label), in_control }) {
		part->set_h_size_flags(SIZE_EXPAND_FILL);
		part->set_stretch_ratio(1.0);
	}
	return row;
}

void AnimationMarkerEdit::_build_menu() {
	menu = heap_new(PopupMenu);
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationMarkerEdit::_menu_selected));
	menu->add_shortcut(ED_SHORTCUT("animation_marker_edit/rename_marker", TTRC("Rename Marker"), Key::R), MENU_KEY_RENAME);
	menu->add_shortcut(ED_SHORTCUT("animation_marker_edit/delete_selection", TTRC("Delete Marker(s)"), Key::KEY_DELETE), MENU_KEY_DELETE);
	menu->add_shortcut(ED_SHORTCUT("animation_marker_edit/toggle_marker_names", TTRC("Show All Marker Names"), Key::M), MENU_KEY_TOGGLE_MARKER_NAMES);
}

void AnimationMarkerEdit::_build_insert_dialog() {
	marker_insert_confirm = heap_new(ConfirmationDialog);
	marker_insert_confirm->set_title(TTRC("Insert Marker"));
	marker_insert_confirm->set_hide_on_ok(false);
	marker_insert_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationMarkerEdit::_marker_insert_confirmed));
	add_child(marker_insert_confirm);

	VBoxContainer *content = heap_new(VBoxContainer);
	content->set_anchors_and_offsets_preset(Control::LayoutPreset::PRESET_FULL_RECT);
	marker_insert_confirm->add_child(content);

	marker_insert_new_name = heap_new(LineEdit);
	marker_insert_new_name->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationMarkerEdit::_marker_insert_new_name_changed));
	marker_insert_confirm->register_text_enter(marker_insert_new_name);
	content->add_child(_create_hbox_labeled_control(TTRC("Marker Name"), marker_insert_new_name));

	marker_insert_color = heap_new(ColorPickerButton);
	marker_insert_color->set_edit_alpha(false);
	marker_insert_color->get_popup()->connect("about_to_popup", member_callable(EditorNode::get_singleton(), &EditorNode::setup_color_picker).bind(marker_insert_color->get_picker()));
	content->add_child(_create_hbox_labeled_control(TTRC("Marker Color"), marker_insert_color));

	marker_insert_error_dialog = heap_new(AcceptDialog);
	marker_insert_error_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	marker_insert_error_dialog->set_ok_button_text(TTRC("Close"));
	marker_insert_error_dialog->set_title(TTRC("Error!"));
	marker_insert_confirm->add_child(marker_insert_error_dialog);
}

void AnimationMarkerEdit::_build_rename_dialog() {
	marker_rename_confirm = heap_new(ConfirmationDialog);
	marker_rename_confirm->set_title(TTRC("Rename Marker"));
	marker_rename_confirm->set_hide_on_ok(false);
	marker_rename_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationMarkerEdit::_marker_rename_confirmed));
	add_child(marker_rename_confirm);

	VBoxContainer *content = heap_new(VBoxContainer);
	content->set_anchors_and_offsets_preset(Control::LayoutPreset::PRESET_FULL_RECT);
	marker_rename_confirm->add_child(content);
	Label *prompt = heap_new(Label);
	prompt->set_text(TTRC("Change Marker Name:"));
	content->add_child(prompt);

	marker_rename_new_name = heap_new(LineEdit);
	marker_rename_new_name->set_accessibility_name(TTRC("Change Marker Name:"));
	marker_rename_new_name->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationMarkerEdit::_marker_rename_new_name_changed));
	marker_rename_confirm->register_text_enter(marker_rename_new_name);
	content->add_child(marker_rename_new_name);

	marker_rename_error_dialog = heap_new(AcceptDialog);
	marker_rename_error_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	marker_rename_error_dialog->set_ok_button_text(TTRC("Close"));
	marker_rename_error_dialog->set_title(TTRC("Error!"));
	marker_rename_confirm->add_child(marker_rename_error_dialog);
}

AnimationMarkerEdit::AnimationMarkerEdit() {
	play_position = heap_new(Control);
	play_position->set_mouse_filter(MOUSE_FILTER_PASS);
	add_child(play_position);
	play_position->connect(SCENE_NAME(draw), member_callable(this, &AnimationMarkerEdit::_play_position_draw));
	set_focus_mode(FOCUS_CLICK);
	// The wheel has to reach the scroll area behind the row.
	set_mouse_filter(MOUSE_FILTER_PASS);

	_build_menu();
	_build_insert_dialog();
	_build_rename_dialog();
}
