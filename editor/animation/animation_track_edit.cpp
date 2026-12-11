/**************************************************************************/
/*  animation_track_edit.cpp                                              */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/string/translation_system.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/animation/animation_track_overlays.h"
#include "editor/animation/animation_track_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/animation/animation_player.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"

using namespace AnimationTrackRules;

namespace {

// A key hit must be found this far left of the name column, so a key at time zero stays clickable.
constexpr float NO_KEY_DISTANCE = 1e20;

bool is_edit_menu_track_icon_only(Animation::TrackType in_type) {
	return in_type == Animation::TYPE_VALUE || in_type == Animation::TYPE_BEZIER || in_type == Animation::TYPE_BLEND_SHAPE;
}

String get_group_row_label(const Animation &in_anim, int in_track, const EntityPath &in_path) {
	switch (in_anim.track_get_type(in_track)) {
		case Animation::TYPE_METHOD:
			return TTR("Functions:");
		case Animation::TYPE_AUDIO:
			return TTR("Audio Clips:");
		case Animation::TYPE_ANIMATION:
			return TTR("Animation Clips:");
		default:
			return in_path.get_concatenated_subnames();
	}
}

const StringName &get_update_mode_icon_name(int in_mode) {
	switch (in_mode) {
		case Animation::UPDATE_DISCRETE:
			return CACHED_NAME("TrackDiscrete");
		case Animation::UPDATE_CAPTURE:
			return CACHED_NAME("TrackCapture");
		default:
			return CACHED_NAME("TrackContinuous");
	}
}

const StringName &get_interpolation_icon_name(int in_menu_index) {
	switch (in_menu_index) {
		case 1:
			return CACHED_NAME("InterpLinear");
		case 2:
			return CACHED_NAME("InterpCubic");
		case 3:
			return CACHED_NAME("InterpMakima");
		case 4:
			return CACHED_NAME("InterpLinearAngle");
		case 5:
			return CACHED_NAME("InterpCubicAngle");
		case 6:
			return CACHED_NAME("InterpMakimaAngle");
		default:
			return CACHED_NAME("InterpRaw");
	}
}

const StringName &get_track_type_icon_name(Animation::TrackType in_type) {
	switch (in_type) {
		case Animation::TYPE_POSITION_3D:
			return CACHED_NAME("KeyTrackPosition");
		case Animation::TYPE_ROTATION_3D:
			return CACHED_NAME("KeyTrackRotation");
		case Animation::TYPE_SCALE_3D:
			return CACHED_NAME("KeyTrackScale");
		case Animation::TYPE_BLEND_SHAPE:
			return CACHED_NAME("KeyTrackBlendShape");
		case Animation::TYPE_METHOD:
			return CACHED_NAME("KeyCall");
		case Animation::TYPE_BEZIER:
			return CACHED_NAME("KeyBezier");
		case Animation::TYPE_AUDIO:
			return CACHED_NAME("KeyAudio");
		case Animation::TYPE_ANIMATION:
			return CACHED_NAME("KeyAnimation");
		default:
			return CACHED_NAME("KeyValue");
	}
}

bool is_animation_track_drag(const Dictionary &in_data) {
	return in_data.has("type") && String(in_data["type"]) == "animation_track";
}

// One undoable change of a setting that every key of a track shares.
struct TrackSettingChange {
	String title;
	StringName method;
	Variant next;
	Variant previous;
	bool refreshes_player = true;
};

void commit_track_setting(Animation *in_animation, int in_track, const TrackSettingChange &in_change) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(in_change.title);
	history->add_do_method(in_animation, in_change.method, in_track, in_change.next);
	history->add_undo_method(in_animation, in_change.method, in_track, in_change.previous);
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	if (in_change.refreshes_player && player_editor) {
		history->add_do_method(player_editor, "_animation_update_key_frame");
		history->add_undo_method(player_editor, "_animation_update_key_frame");
	}
	history->commit_action();
}

struct ShortcutRequest {
	const char *shortcut;
	const char *signal;
	// The duplicate and paste requests also carry an offset, which -1 leaves to the editor.
	bool carries_offset;
};

} //namespace

// Theme values and extents shared by the parts of one row draw.
struct AnimationTrackEdit::RowStyle {
	Color line_color;
	int separation = 0;
	int outer_margin = 0;
	// The time area runs from the name column to the button column.
	int limit = 0;
	int limit_end = 0;
	Ref<Texture2D> arrow;
};

AnimationTrackEdit::RowStyle AnimationTrackEdit::_load_row_style() const {
	const StringName &owner = CACHED_NAME("AnimationTrackEdit");
	RowStyle style;
	style.line_color = get_theme_color(CACHED_NAME("h_line_color"), owner);
	style.separation = get_theme_constant(CACHED_NAME("h_separation"), owner);
	style.outer_margin = get_theme_constant(CACHED_NAME("outer_margin"), owner);
	style.limit = timeline->get_name_limit();
	style.limit_end = get_size().width - timeline->get_buttons_width();
	style.arrow = get_theme_icon(CACHED_NAME("select_arrow"), CACHED_NAME("Tree"));
	return style;
}

AnimationTrackOverlays::TimeView AnimationTrackEdit::_get_time_view(const RowStyle &in_style) const {
	AnimationTrackOverlays::TimeView view;
	view.length = animation->get_length();
	view.scroll = timeline->get_value();
	view.scale = timeline->get_zoom_scale();
	view.limit = in_style.limit;
	view.limit_end = in_style.limit_end;
	return view;
}

void AnimationTrackEdit::_draw_row_background() {
	const StringName &owner = CACHED_NAME("AnimationTrackEdit");
	// The rows start one pixel in, so the side borders are not painted over.
	const Rect2 area(Point2(1 * EDSCALE, 0), get_size() - Size2(1 * EDSCALE, 0));

	if (track % 2 == 1) {
		// Alternate rows are tinted to make long lists of tracks easier to follow.
		draw_style_box(get_theme_stylebox(CACHED_NAME("odd"), owner), area);
	}
	if (hovered) {
		draw_style_box(get_theme_stylebox(SCENE_NAME(hover), owner), area);
	}
	if (has_focus()) {
		draw_style_box(get_theme_stylebox(CACHED_NAME("focus"), owner), area);
	}
}

void AnimationTrackEdit::_draw_name_column(const RowStyle &in_style) {
	const Animation::TrackType type = animation->track_get_type(track);
	const Ref<Texture2D> check = get_theme_icon(animation->track_is_enabled(track) ? CACHED_NAME("checked") : CACHED_NAME("unchecked"), CACHED_NAME("CheckBox"));
	const float row_height = get_size().height;

	int ofs = in_group ? in_style.outer_margin : 0;
	check_rect = Rect2(Point2(ofs, (row_height - check->get_height()) / 2).round(), check->get_size());
	draw_texture(check, check_rect.position);
	ofs += check->get_width() + in_style.separation;

	const Ref<Texture2D> key_type_icon = _get_key_type_icon();
	draw_texture(key_type_icon, Point2(ofs, (row_height - key_type_icon->get_height()) / 2).round());
	ofs += key_type_icon->get_width() + in_style.separation;

	const EntityPath anim_path = animation->track_get_path(track);
	Entity *node = root ? root->get_entity_or_null(anim_path) : nullptr;

	Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	Color text_color = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	if (node && EditorNode::get_singleton()->get_editor_selection()->is_selected(node)) {
		text_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	}

	String text;
	if (in_group) {
		text = get_group_row_label(*animation.ptr(), track, anim_path);
		const bool monospace = GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols");
		if (monospace && is_edit_menu_track_icon_only(type)) {
			font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
			font_size = get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts));
		}
		text_color.a *= 0.7;
	} else if (node) {
		const Ref<Texture2D> icon = EditorNode::get_singleton()->get_object_icon(node);
		const Vector2 icon_size = Vector2(1, 1) * get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));

		icon_rect = Rect2(Point2(ofs, (row_height - check->get_height()) / 2).round(), icon_size);
		draw_texture_rect(icon, icon_rect);
		icon_cache = icon;

		text = String() + node->get_name() + ":" + anim_path.get_concatenated_subnames();
		ofs += in_style.separation + icon_size.x;
	} else {
		icon_cache = key_type_icon;
		text = String(anim_path);
	}

	path_cache = text;
	const float room = in_style.limit - ofs - in_style.separation;
	path_rect = Rect2(ofs, 0, room, row_height);

	const Vector2 baseline = Point2(ofs, (row_height - font->get_height(font_size)) / 2 + font->get_ascent(font_size)).floor();
	draw_string(font, baseline, text, HORIZONTAL_ALIGNMENT_LEFT, room, font_size, text_color);
	draw_line(Point2(in_style.limit, 0), Point2(in_style.limit, row_height), in_style.line_color, Math::round(EDSCALE));
}

void AnimationTrackEdit::_draw_keys(const RowStyle &in_style) {
	const float scale = timeline->get_zoom_scale();

	// A key being moved may pass its neighbors, so the draw order follows screen position and not the index.
	Vector<Pair<float, int>> by_screen_position;
	for (int i = 0; i < animation->track_get_key_count(track); i++) {
		float time_offset = animation->track_get_key_time(track, i) - timeline->get_value();
		if (editor->is_key_selected(track, i) && editor->is_moving_selection()) {
			time_offset += editor->get_moving_selection_offset();
		}
		by_screen_position.push_back(Pair<float, int>(time_offset * scale + in_style.limit, i));
	}
	by_screen_position.sort();

	const int last = by_screen_position.size() - 1;
	for (int n = 0; n <= last; n++) {
		const int key = by_screen_position[n].second;
		const int x = int(by_screen_position[n].first);
		const bool selected = editor->is_key_selected(track, key);
		if (n == last) {
			draw_key(key, scale, x, selected, in_style.limit, in_style.limit_end);
			continue;
		}

		const float next_x = by_screen_position[n + 1].first;
		draw_key_link(key, by_screen_position[n + 1].second, scale, x, int(next_x), in_style.limit, in_style.limit_end);
		draw_key(key, scale, x, selected, in_style.limit, MIN(next_x, in_style.limit_end));
	}
}

// Lays out one button of the right-hand column: an icon and a dropdown arrow, with a divider after it.
// The result is where a click opens the button's menu, or an empty rect when the button is inert.
Rect2 AnimationTrackEdit::_place_button(const RowStyle &in_style, int &io_ofs, const Ref<Texture2D> &in_icon, const ButtonParts &in_parts) {
	const float row_height = get_size().height;

	Rect2 click_area(io_ofs, Math::round((row_height - in_icon->get_height()) / 2), in_icon->get_width(), in_icon->get_height());
	if (in_parts.show_icon) {
		draw_texture(in_icon, click_area.position);
	}
	// The click area spans the whole row height, so it is easier to hit.
	click_area.position.y = 0;
	click_area.size.y = row_height;

	io_ofs += in_icon->get_width() + in_style.separation / 2;
	click_area.size.x += in_style.separation / 2;

	const Ref<Texture2D> &arrow = in_style.arrow;
	if (in_parts.show_arrow) {
		draw_texture(arrow, Vector2(io_ofs, (row_height - arrow->get_height()) / 2).round());
		click_area.size.x += arrow->get_width();
	} else {
		click_area = Rect2();
	}

	io_ofs += arrow->get_width();
	const float divider_x = io_ofs + in_style.separation * 0.5;
	draw_line(Point2(divider_x, 0), Point2(divider_x, row_height), in_style.line_color, Math::round(EDSCALE));
	io_ofs += in_style.separation;
	return click_area;
}

void AnimationTrackEdit::_draw_update_button(const RowStyle &in_style, int &io_ofs) {
	const Animation::TrackType type = animation->track_get_type(track);
	Animation::UpdateMode mode = Animation::UPDATE_CONTINUOUS;
	if (type == Animation::TYPE_VALUE) {
		mode = animation->value_track_get_update_mode(track);
	}
	const Ref<Texture2D> icon = get_editor_theme_icon(get_update_mode_icon_name(mode));

	if (type == Animation::TYPE_AUDIO) {
		// The blend toggle sits where the update mode would, centered on the same spot.
		const Ref<Texture2D> blend = get_editor_theme_icon(animation->audio_track_is_use_blend(track) ? CACHED_NAME("UseBlendEnable") : CACHED_NAME("UseBlendDisable"));
		const Vector2 icon_origin(io_ofs, Math::round((get_size().height - icon->get_height()) / 2));
		draw_texture(blend, icon_origin + (icon->get_size() - blend->get_size()) / 2);
	}

	ButtonParts parts;
	parts.show_icon = !animation->track_is_compressed(track) && type == Animation::TYPE_VALUE;
	parts.show_arrow = !read_only && (type == Animation::TYPE_VALUE || type == Animation::TYPE_AUDIO);
	update_mode_rect = _place_button(in_style, io_ofs, icon, parts);
}

void AnimationTrackEdit::_draw_interpolation_button(const RowStyle &in_style, int &io_ofs) {
	const bool usable = !animation->track_is_compressed(track) && has_interpolation(animation->track_get_type(track));
	const Ref<Texture2D> icon = get_editor_theme_icon(get_interpolation_icon_name(get_interpolation_menu_index(animation->track_get_interpolation_type(track))));

	ButtonParts parts;
	parts.show_icon = usable;
	parts.show_arrow = usable && !read_only;
	interp_mode_rect = _place_button(in_style, io_ofs, icon, parts);
}

void AnimationTrackEdit::_draw_loop_wrap_button(const RowStyle &in_style, int &io_ofs) {
	const bool usable = !animation->track_is_compressed(track) && has_interpolation(animation->track_get_type(track));
	const Ref<Texture2D> icon = get_editor_theme_icon(animation->track_get_interpolation_loop_wrap(track) ? CACHED_NAME("InterpWrapLoop") : CACHED_NAME("InterpWrapClamp"));

	ButtonParts parts;
	parts.show_icon = usable;
	parts.show_arrow = usable && !read_only;
	loop_wrap_rect = _place_button(in_style, io_ofs, icon, parts);
}

void AnimationTrackEdit::_draw_remove_button(const RowStyle &in_style, int in_ofs) {
	const Ref<Texture2D> icon = get_editor_theme_icon(animation->track_is_compressed(track) ? CACHED_NAME("Lock") : CACHED_NAME("Remove"));
	remove_rect.position.x = in_ofs + ((get_size().width - in_ofs) - icon->get_width()) - in_style.outer_margin;
	remove_rect.position.y = Math::round((get_size().height - icon->get_height()) / 2);
	remove_rect.size = icon->get_size();

	if (read_only) {
		draw_texture(icon, remove_rect.position, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	} else {
		draw_texture(icon, remove_rect.position);
	}
}

void AnimationTrackEdit::_draw_buttons(const RowStyle &in_style) {
	draw_line(Point2(in_style.limit_end, 0), Point2(in_style.limit_end, get_size().height), in_style.line_color, Math::round(EDSCALE));

	int ofs = in_style.limit_end + in_style.separation;
	_draw_update_button(in_style, ofs);
	_draw_interpolation_button(in_style, ofs);
	_draw_loop_wrap_button(in_style, ofs);
	_draw_remove_button(in_style, ofs);
}

void AnimationTrackEdit::_draw_row_edges(const RowStyle &in_style) {
	const float line_width = Math::round(EDSCALE);
	const Vector2 bottom_left(in_group ? timeline->get_name_limit() : 0, get_size().height);
	draw_line(bottom_left, get_size(), in_style.line_color, line_width);

	if (dropping_at == 0) {
		return;
	}
	// A drop indicator sits on the edge the dragged track would be inserted at.
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	if (dropping_at < 0) {
		draw_line(Vector2(0, 0), Vector2(get_size().width, 0), accent, line_width);
	} else {
		draw_line(Vector2(0, get_size().height), get_size(), accent, line_width);
	}
}

void AnimationTrackEdit::_draw_row() {
	if (animation.is_null() || animation->get_track_count() == 0) {
		return;
	}
	RETURN_IF_BAD_INDEX(track, animation->get_track_count());

	const RowStyle style = _load_row_style();
	_draw_row_background();

	const AnimationTrackOverlays::TimeView view = _get_time_view(style);
	AnimationTrackOverlays::draw_unavailable_area(*this, view);
	_draw_name_column(style);
	AnimationTrackOverlays::draw_section_preview(*this, view, *animation.ptr(), *editor);
	AnimationTrackOverlays::draw_marker_lines(*this, view, *animation.ptr(), *editor);

	draw_bg(style.limit, style.limit_end);
	_draw_keys(style);
	draw_fg(style.limit, style.limit_end);

	_draw_buttons(style);
	_draw_row_edges(style);
}

void AnimationTrackEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED:
			if (animation.is_valid()) {
				RETURN_IF_BAD_INDEX(track, animation->get_track_count());
				type_icon = _get_key_type_icon();
				selected_icon = get_editor_theme_icon(CACHED_NAME("KeySelected"));
			}
			break;
		case NOTIFICATION_DRAW:
			_draw_row();
			break;
		case NOTIFICATION_MOUSE_ENTER:
			hovered = true;
			queue_redraw();
			break;
		case NOTIFICATION_MOUSE_EXIT:
			hovered = false;
			// Leaving the row also ends any key hover.
			hovering_key_idx = -1;
			queue_redraw();
			cancel_drop();
			break;
		case NOTIFICATION_DRAG_END:
			cancel_drop();
			break;
	}
}

int AnimationTrackEdit::get_key_height() const {
	return animation.is_null() ? 0 : type_icon->get_height();
}

Rect2 AnimationTrackEdit::get_key_rect(int in_index, float in_pixels_sec) {
	if (animation.is_null()) {
		return Rect2();
	}
	// Twice as wide as the icon and centered, so keys are easy to click.
	const int icon_width = type_icon->get_width();
	return Rect2(-icon_width / 2 - icon_width * 0.5, 0, icon_width * 2, get_size().height);
}

bool AnimationTrackEdit::is_key_selectable_by_distance() const {
	return true;
}

void AnimationTrackEdit::draw_key_link(int in_index_from, int in_index_to, float in_pixels_sec, int in_x_arg, int in_next_x, int in_clip_left, int in_clip_right) {
	if (in_next_x < in_clip_left || in_x_arg > in_clip_right) {
		return;
	}
	if (animation->track_get_type(get_track()) == Animation::TrackType::TYPE_METHOD) {
		return;
	}
	// Only equal neighbors are linked, which shows that the value holds between them.
	if (animation->track_get_key_value(get_track(), in_index_from) != animation->track_get_key_value(get_track(), in_index_to)) {
		return;
	}

	Color color = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	color.a = 0.5;
	const int mid_y = get_size().height / 2;
	draw_line(Point2(MAX(in_x_arg, in_clip_left) + 1, mid_y), Point2(MIN(in_next_x, in_clip_right), mid_y), color, Math::round(2 * EDSCALE));
}

Ref<Texture2D> AnimationTrackEdit::_pick_key_icon(int in_index, bool in_selected) const {
	Ref<Texture2D> icon = in_selected ? selected_icon : type_icon;
	if (animation->track_get_type(track) != Animation::TYPE_VALUE) {
		return icon;
	}

	// A key with non-linear easing gets its own icon.
	if (!Math::is_equal_approx(animation->track_get_key_transition(track, in_index), real_t(1.0))) {
		icon = get_editor_theme_icon(in_selected ? CACHED_NAME("KeyEasedSelected") : CACHED_NAME("KeyValueEased"));
	}

	// A value the property cannot take is flagged, unless the key is selected.
	Variant::Type expected = Variant::NIL;
	if (!in_selected && !_is_value_key_valid(animation->track_get_key_value(track, in_index), expected)) {
		icon = get_editor_theme_icon(CACHED_NAME("KeyInvalid"));
	}
	return icon;
}

void AnimationTrackEdit::_draw_method_label(int in_index, int in_x, int in_icon_width, int in_clip_right) {
	Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	if (GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols")) {
		font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
		font_size = get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts));
	}

	Color color = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	color.a = 0.5;

	const int room = editor->is_function_name_pressed() ? 0 : MAX(0, in_clip_right - in_x - in_icon_width * 2);
	if (room <= 0) {
		return;
	}

	const String text = format_method_call(animation->track_get_key_value(track, in_index));
	const float baseline = int(get_size().height - font->get_height(font_size)) / 2 + font->get_ascent(font_size);
	draw_string(font, Vector2(in_x + in_icon_width, baseline), text, HORIZONTAL_ALIGNMENT_LEFT, room, font_size, color);
}

void AnimationTrackEdit::draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) {
	if (animation.is_null() || in_x_arg < in_clip_left || in_x_arg > in_clip_right) {
		return;
	}

	const Ref<Texture2D> icon = _pick_key_icon(in_index, in_selected);
	const Vector2 origin(in_x_arg - icon->get_width() / 2, (get_size().height - icon->get_height()) / 2);

	if (animation->track_get_type(track) == Animation::TYPE_METHOD) {
		_draw_method_label(in_index, in_x_arg, icon->get_width(), in_clip_right);
	}

	// The hovered key is tinted. The tint works on dark and light themes, selected or not.
	const bool hovering = in_index == hovering_key_idx;
	draw_texture(icon, origin, hovering ? get_theme_color(CACHED_NAME("folder_icon_color"), CACHED_NAME("FileDialog")) : Color(1, 1, 1));
}

void AnimationTrackEdit::draw_rect_clipped(const Rect2 &in_rect_arg, const Color &in_color, bool in_filled) {
	const int clip_left = timeline->get_name_limit();
	const int clip_right = get_size().width - timeline->get_buttons_width();
	if (in_rect_arg.position.x > clip_right || in_rect_arg.position.x + in_rect_arg.size.x < clip_left) {
		return;
	}

	const Rect2 clip_area(clip_left, 0, clip_right - clip_left, get_size().height);
	draw_rect(clip_area.intersection(in_rect_arg), in_color, in_filled);
}

void AnimationTrackEdit::draw_bg(int in_clip_left, int in_clip_right) {
}

void AnimationTrackEdit::draw_fg(int in_clip_left, int in_clip_right) {
}

void AnimationTrackEdit::draw_texture_region_clipped(const Ref<Texture2D> &in_texture, const Rect2 &in_rect_arg, const Rect2 &in_region_arg) {
	const int clip_left = timeline->get_name_limit();
	const int clip_right = get_size().width - timeline->get_buttons_width();
	if (clip_left > in_rect_arg.position.x + in_rect_arg.size.x || clip_right < in_rect_arg.position.x) {
		return;
	}

	Rect2 rect = in_rect_arg;
	Rect2 region = in_region_arg;

	// The texture region shrinks by the same share as the rectangle, so the picture is cut, not squeezed.
	if (clip_left > rect.position.x) {
		const int cut_px = clip_left - rect.position.x;
		const int cut_region = cut_px * region.size.x / rect.size.x;
		rect.position.x += cut_px;
		rect.size.x -= cut_px;
		region.position.x += cut_region;
		region.size.x -= cut_region;
	}
	if (clip_right < rect.position.x + rect.size.x) {
		const int cut_px = rect.position.x + rect.size.x - clip_right;
		const int cut_region = cut_px * region.size.x / rect.size.x;
		rect.size.x -= cut_px;
		region.size.x -= cut_region;
	}

	draw_texture_rect_region(in_texture, rect, region);
}

void AnimationTrackEdit::set_animation_and_track(const Ref<Animation> &in_animation, int in_track, bool in_read_only) {
	animation = in_animation;
	read_only = in_read_only;
	track = in_track;
	queue_redraw();

	RETURN_IF_BAD_INDEX(track, animation->get_track_count());

	node_path = animation->track_get_path(in_track);
	type_icon = _get_key_type_icon();
	selected_icon = get_editor_theme_icon(CACHED_NAME("KeySelected"));
}

int AnimationTrackEdit::get_track() const {
	return track;
}

Ref<Animation> AnimationTrackEdit::get_animation() const {
	return animation;
}

EntityPath AnimationTrackEdit::get_path() const {
	return node_path;
}

Size2 AnimationTrackEdit::get_minimum_size() const {
	const Ref<Texture2D> object_icon = get_editor_theme_icon(CACHED_NAME("Object"));
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const int separation = get_theme_constant(CACHED_NAME("v_separation"), CACHED_NAME("ItemList"));

	const int content_height = MAX(MAX(object_icon->get_height(), font->get_height(font_size)), get_key_height());
	return Vector2(1, content_height + separation);
}

void AnimationTrackEdit::set_timeline(AnimationTimelineEdit *in_timeline) {
	timeline = in_timeline;
	timeline->set_track_edit(this);
	timeline->connect("zoom_changed", member_callable(this, &AnimationTrackEdit::_zoom_changed));
	timeline->connect("name_limit_changed", member_callable(this, &AnimationTrackEdit::_zoom_changed));
}

void AnimationTrackEdit::set_editor(AnimationTrackEditor *in_editor_arg) {
	editor = in_editor_arg;
}

void AnimationTrackEdit::set_root(Entity *in_root) {
	root = in_root;
}

void AnimationTrackEdit::_play_position_draw() {
	if (animation.is_null() || play_position_pos < 0) {
		return;
	}

	const int x = (-timeline->get_value() + play_position_pos) * timeline->get_zoom_scale() + timeline->get_name_limit();
	if (x < timeline->get_name_limit() || x >= (get_size().width - timeline->get_buttons_width())) {
		return;
	}
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	play_position->draw_line(Point2(x, 0), Point2(x, get_size().height), accent, Math::round(2 * EDSCALE));
}

void AnimationTrackEdit::set_play_position(float in_pos_arg) {
	play_position_pos = in_pos_arg;
	play_position->queue_redraw();
}

void AnimationTrackEdit::update_play_position() {
	play_position->queue_redraw();
}

void AnimationTrackEdit::_zoom_changed() {
	queue_redraw();
	play_position->queue_redraw();
}

void AnimationTrackEdit::_path_submitted(const String &in_text) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Change Track Path"));
	history->add_do_method(animation.ptr(), "track_set_path", track, in_text);
	history->add_undo_method(animation.ptr(), "track_set_path", track, animation->track_get_path(track));
	history->commit_action();
	path_popup->hide();
}

bool AnimationTrackEdit::_is_value_key_valid(const Variant &in_key_value, Variant::Type &out_valid_type) const {
	const EntityPath key_path = animation->track_get_path(track);
	if (root == nullptr || !root->has_entity_and_resource(key_path)) {
		return false;
	}

	Ref<Resource> resource;
	Vector<StringName> leftover_path;
	Entity *node = root->get_entity_and_resource(key_path, resource, leftover_path);

	Object *owner = node;
	if (resource.is_valid()) {
		owner = resource.ptr();
	}

	bool property_exists = false;
	if (owner) {
		out_valid_type = owner->get_static_property_type_indexed(leftover_path, &property_exists);
	}
	return !property_exists || Variant::can_convert(in_key_value.get_type(), out_valid_type);
}

Ref<Texture2D> AnimationTrackEdit::_get_key_type_icon() const {
	return get_editor_theme_icon(get_track_type_icon_name(animation->track_get_type(track)));
}

Control::CursorShape AnimationTrackEdit::get_cursor_shape(const Point2 &in_pos_arg) const {
	const bool can_look_up = command_or_control_pressed && animation->track_get_type(track) == Animation::TYPE_METHOD && hovering_key_idx != -1;
	return can_look_up ? Control::CURSOR_POINTING_HAND : get_default_cursor_shape();
}

int AnimationTrackEdit::_find_key_at(const Point2 &in_pos) {
	const float scale = timeline->get_zoom_scale();
	const int limit = timeline->get_name_limit();

	int found = -1;
	float found_distance = NO_KEY_DISTANCE;
	// Keys are tested in the opposite order of drawing, so the key on top wins an overlap.
	for (int i = animation->track_get_key_count(track) - 1; i >= 0; i--) {
		Rect2 rect = get_key_rect(i, scale);
		float center_x = animation->track_get_key_time(track, i) - timeline->get_value();
		center_x = center_x * scale + limit;
		rect.position.x += center_x;
		if (!rect.has_point(in_pos)) {
			continue;
		}

		if (!is_key_selectable_by_distance()) {
			return i;
		}
		const float distance = Math::abs(center_x - in_pos.x);
		if (found == -1 || distance < found_distance) {
			found = i;
			found_distance = distance;
		}
	}
	return found;
}

String AnimationTrackEdit::_describe_key(int in_key) const {
	const Animation &anim = *animation.ptr();
	const String time_line = TTR("Time (s):") + " " + TranslationSystem::get_singleton()->format_number(rtos(Math::snapped(anim.track_get_key_time(track, in_key), SECOND_DECIMAL)), _get_locale()) + "\n";

	switch (anim.track_get_type(track)) {
		case Animation::TYPE_POSITION_3D:
			return time_line + TTR("Position:") + " " + String(Vector3(anim.track_get_key_value(track, in_key)));
		case Animation::TYPE_ROTATION_3D: {
			const Quaternion rotation = anim.track_get_key_value(track, in_key);
			return time_line + TTR("Rotation:") + " " + String(rotation);
		}
		case Animation::TYPE_SCALE_3D:
			return time_line + TTR("Scale:") + " " + String(Vector3(anim.track_get_key_value(track, in_key)));
		case Animation::TYPE_BLEND_SHAPE:
			return time_line + TTR("Blend Shape:") + " " + itos(float(anim.track_get_key_value(track, in_key)));
		case Animation::TYPE_VALUE: {
			const Variant value = anim.track_get_key_value(track, in_key);
			Variant::Type expected = Variant::NIL;
			String text = time_line + TTR("Type:") + " " + Variant::get_type_name(value.get_type()) + "\n" + TTR("Value:") + " " + String(value);
			if (!_is_value_key_valid(value, expected)) {
				text += " " + vformat(TTR("(Invalid, expected type: %s)"), Variant::get_type_name(expected));
			}
			return text + "\n" + TTR("Easing:") + " " + rtos(anim.track_get_key_transition(track, in_key));
		}
		case Animation::TYPE_METHOD:
			return time_line + format_method_call(anim.track_get_key_value(track, in_key));
		case Animation::TYPE_BEZIER: {
			String text = time_line + TTR("Value:") + " " + rtos(anim.bezier_track_get_key_value(track, in_key)) + "\n";
			text += TTR("In-Handle:") + " " + String(anim.bezier_track_get_key_in_handle(track, in_key)) + "\n";
			text += TTR("Out-Handle:") + " " + String(anim.bezier_track_get_key_out_handle(track, in_key)) + "\n";
			return text + vformat(TTR("Handle mode: %s"), get_handle_mode_label(anim.bezier_track_get_key_handle_mode(track, in_key)));
		}
		case Animation::TYPE_AUDIO: {
			String text = time_line + TTR("Stream:") + " " + get_stream_label(anim.audio_track_get_key_stream(track, in_key)) + "\n";
			text += TTR("Start (s):") + " " + rtos(anim.audio_track_get_key_start_offset(track, in_key)) + "\n";
			return text + TTR("End (s):") + " " + rtos(anim.audio_track_get_key_end_offset(track, in_key));
		}
		case Animation::TYPE_ANIMATION:
			return time_line + TTR("Animation Clip:") + " " + String(anim.animation_track_get_key_animation(track, in_key));
	}
	return time_line;
}

String AnimationTrackEdit::get_tooltip(const Point2 &in_pos_arg) const {
	if (check_rect.has_point(in_pos_arg)) {
		return TTR("Toggle this track on/off.");
	}
	if (icon_rect.has_point(in_pos_arg)) {
		return TTR("Select node in scene.");
	}
	// The name area is shifted so it does not cover keys that start at zero.
	if (path_rect.has_point(in_pos_arg + Size2(type_icon->get_width(), 0))) {
		return String(animation->track_get_path(track));
	}
	if (update_mode_rect.has_point(in_pos_arg)) {
		return animation->track_get_type(track) == Animation::TYPE_AUDIO ? TTR("Use Blend") : TTR("Update Mode (How this property is set)");
	}
	if (interp_mode_rect.has_point(in_pos_arg)) {
		return TTR("Interpolation Mode");
	}
	if (loop_wrap_rect.has_point(in_pos_arg)) {
		return TTR("Loop Wrap Mode (Interpolate end with beginning on loop)");
	}
	if (remove_rect.has_point(in_pos_arg)) {
		return TTR("Remove this track.");
	}

	const int limit_end = get_size().width - timeline->get_buttons_width();
	const int hit_start = timeline->get_name_limit() - type_icon->get_width();
	if (in_pos_arg.x >= hit_start && in_pos_arg.x <= limit_end) {
		AnimationTrackEdit *self = const_cast<AnimationTrackEdit *>(this);
		// Without distance picking, the first overlapping key decides the hover, but it has no tooltip.
		const int key = is_key_selectable_by_distance() ? self->_find_key_at(in_pos_arg) : -1;
		if (key != -1) {
			return _describe_key(key);
		}
	}
	return Control::get_tooltip(in_pos_arg);
}

void AnimationTrackEdit::_handle_shortcuts(const Ref<InputEvent> &in_event) {
	static const ShortcutRequest REQUESTS[] = {
		{ "animation_editor/duplicate_selected_keys", "duplicate_request", true },
		{ "animation_editor/cut_selected_keys", "cut_request", false },
		{ "animation_editor/copy_selected_keys", "copy_request", false },
		{ "animation_editor/paste_keys", "paste_request", true },
		{ "animation_editor/delete_selection", "delete_request", false },
	};
	for (const ShortcutRequest &request : REQUESTS) {
		if (!ED_IS_SHORTCUT(request.shortcut, in_event)) {
			continue;
		}
		if (!read_only && request.carries_offset) {
			emit_signal(request.signal, -1.0, false);
		} else if (!read_only) {
			emit_signal(request.signal);
		}
		accept_event();
	}
}

void AnimationTrackEdit::_ensure_menu() {
	if (!menu) {
		menu = heap_new(PopupMenu);
		add_child(menu);
		menu->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationTrackEdit::_menu_selected));
	}
	menu->clear();
}

void AnimationTrackEdit::_popup_menu_below(const Rect2 &in_anchor) {
	menu->reset_size();

	moving_selection_attempt = false;
	moving_selection = false;

	menu->set_position(get_screen_position() + in_anchor.position + Vector2(0, in_anchor.size.height));
	menu->popup();
	accept_event();
}

bool AnimationTrackEdit::_is_angle_property() const {
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	AnimationPlayer *player = player_editor ? player_editor->get_player() : nullptr;
	if (!player) {
		return false;
	}

	const EntityPath track_path = animation->track_get_path(track);
	Entity *player_root = player->get_entity_or_null(player->get_root_node());
	// The animation root may be gone, so it has to be checked before it is asked for the node.
	Entity *target = player_root ? player_root->get_entity_or_null(EntityPath(track_path.get_concatenated_names())) : nullptr;
	if (!target) {
		return false;
	}

	PropertyInfo info;
	ClassRegistry::get_property_info(target->get_class(), track_path.get_concatenated_subnames(), &info);
	return info.type == Variant::FLOAT && info.hint_string.contains("radians_as_degrees");
}

void AnimationTrackEdit::_open_update_mode_menu() {
	_ensure_menu();
	if (animation->track_get_type(track) == Animation::TYPE_AUDIO) {
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("UseBlendEnable")), TTR("Use Blend"), MENU_USE_BLEND_ENABLED);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("UseBlendDisable")), TTR("Don't Use Blend"), MENU_USE_BLEND_DISABLED);
	} else {
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("TrackContinuous")), TTR("Continuous"), MENU_CALL_MODE_CONTINUOUS);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("TrackDiscrete")), TTR("Discrete"), MENU_CALL_MODE_DISCRETE);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("TrackCapture")), TTR("Capture"), MENU_CALL_MODE_CAPTURE);
	}
	_popup_menu_below(update_mode_rect);
}

void AnimationTrackEdit::_open_interpolation_menu() {
	_ensure_menu();
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpRaw")), TTR("Nearest"), MENU_INTERPOLATION_NEAREST);
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpLinear")), TTR("Linear"), MENU_INTERPOLATION_LINEAR);
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpCubic")), TTR("Cubic"), MENU_INTERPOLATION_CUBIC);
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpMakima")), TTR("Makima"), MENU_INTERPOLATION_MAKIMA);
	// Angle interpolation only makes sense for properties that are shown as degrees.
	if (_is_angle_property()) {
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpLinearAngle")), TTR("Linear Angle"), MENU_INTERPOLATION_LINEAR_ANGLE);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpCubicAngle")), TTR("Cubic Angle"), MENU_INTERPOLATION_CUBIC_ANGLE);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpMakimaAngle")), TTR("Makima Angle"), MENU_INTERPOLATION_MAKIMA_ANGLE);
	}
	_popup_menu_below(interp_mode_rect);
}

void AnimationTrackEdit::_open_loop_wrap_menu() {
	_ensure_menu();
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpWrapClamp")), TTR("Clamp Loop Interp"), MENU_LOOP_CLAMP);
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("InterpWrapLoop")), TTR("Wrap Loop Interp"), MENU_LOOP_WRAP);
	_popup_menu_below(loop_wrap_rect);
}

void AnimationTrackEdit::_toggle_track_enabled() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const bool enabled = animation->track_is_enabled(track);
	history->create_action(TTR("Toggle Track Enabled"));
	history->add_do_method(animation.ptr(), "track_set_enabled", track, !enabled);
	history->add_undo_method(animation.ptr(), "track_set_enabled", track, enabled);
	history->commit_action();
	queue_redraw();
	accept_event();
}

bool AnimationTrackEdit::_press_row_controls(const Point2 &in_pos) {
	if (check_rect.has_point(in_pos)) {
		_toggle_track_enabled();
	}

	if (icon_rect.has_point(in_pos)) {
		EditorSelection *selection = EditorNode::get_singleton()->get_editor_selection();
		selection->clear();
		Entity *node = root->get_entity_or_null(node_path);
		if (node) {
			selection->add_entity(node);
		}
	}

	if (path_rect.has_point(in_pos + Size2(type_icon->get_width(), 0))) {
		clicking_on_name = true;
		accept_event();
	}

	if (update_mode_rect.has_point(in_pos)) {
		_open_update_mode_menu();
	}
	if (interp_mode_rect.has_point(in_pos)) {
		_open_interpolation_menu();
	}
	if (loop_wrap_rect.has_point(in_pos)) {
		_open_loop_wrap_menu();
	}

	if (remove_rect.has_point(in_pos)) {
		emit_signal(CACHED_NAME("remove_request"), track);
		accept_event();
		return true;
	}
	return false;
}

void AnimationTrackEdit::_on_left_press(const Ref<InputEventMouseButton> &in_button) {
	const Point2 pos = in_button->get_position();
	const bool command = in_button->is_command_or_control_pressed();
	const bool plain_click = !in_button->is_alt_pressed() && !in_button->is_shift_pressed() && !command;

	if (in_button->is_double_click() && !moving_selection && plain_click) {
		const int local_x = pos.x - timeline->get_name_limit();
		const float time = local_x / timeline->get_zoom_scale() + timeline->get_value();
		emit_signal(CACHED_NAME("timeline_changed"), time, false);
	}

	if (!read_only && _press_row_controls(pos)) {
		return;
	}

	if (command && _lookup_key(hovering_key_idx)) {
		accept_event();
		return;
	}
	if (_try_select_at_ui_pos(pos, command || in_button->is_shift_pressed(), true)) {
		accept_event();
	}
}

void AnimationTrackEdit::_on_right_press(const Ref<InputEventMouseButton> &in_button) {
	if (moving_selection) {
		// A right click while keys are being dragged cancels the move.
		if (moving_selection_attempt) {
			moving_selection_attempt = false;
			moving_selection = false;
			emit_signal(CACHED_NAME("move_selection_cancel"));
		}
		return;
	}

	const Point2 pos = in_button->get_position();
	const bool in_time_area = pos.x >= timeline->get_name_limit() && pos.x <= get_size().width - timeline->get_buttons_width();
	if (!in_time_area || read_only) {
		return;
	}

	const float offset = (pos.x - timeline->get_name_limit()) / timeline->get_zoom_scale();
	_try_select_at_ui_pos(pos, in_button->is_command_or_control_pressed() || in_button->is_shift_pressed(), false);
	moving_selection_attempt = false;

	insert_at_pos = offset + timeline->get_value();
	// The popup waits one frame, so the selection it shows entries for is up to date.
	member_callable(this, &AnimationTrackEdit::_popup_key_context_menu).call_deferred(hovering_key_idx, get_screen_position() + get_local_mouse_position());
	accept_event();
}

void AnimationTrackEdit::_open_path_editor() {
	if (!path) {
		path_popup = heap_new(Popup);
		path_popup->set_wrap_controls(true);
		add_child(path_popup);
		path = heap_new(LineEdit);
		path_popup->add_child(path);
		path->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
		path->connect(SCENE_NAME(text_submitted), member_callable(this, &AnimationTrackEdit::_path_submitted));
	}

	path->set_text(String(animation->track_get_path(track)));
	const Vector2 text_inset = path->get_theme_stylebox(CoreStringName(normal), CACHED_NAME("LineEdit"))->get_offset();

	moving_selection_attempt = false;
	moving_selection = false;

	path_popup->set_position(get_screen_position() + path_rect.position - text_inset);
	path_popup->set_size(path_rect.size);
	path_popup->popup();
	path->grab_focus();
	path->set_caret_column(path->get_text().length());
	clicking_on_name = false;
}

void AnimationTrackEdit::_on_left_release() {
	if (clicking_on_name) {
		_open_path_editor();
	}
	if (!moving_selection_attempt) {
		return;
	}

	moving_selection_attempt = false;
	if (moving_selection && moving_selection_effective) {
		if (std::abs(editor->get_moving_selection_offset()) > CMP_EPSILON) {
			emit_signal(CACHED_NAME("move_selection_commit"));
		}
	} else if (select_single_attempt != -1) {
		emit_signal(CACHED_NAME("select_key"), select_single_attempt, true);
	}
	moving_selection = false;
	select_single_attempt = -1;
}

void AnimationTrackEdit::_update_key_hover(const Point2 &in_pos) {
	// Compressed keys cannot be edited, so they are never hovered.
	if (animation->track_is_compressed(track)) {
		return;
	}

	const int limit_end = get_size().width - timeline->get_buttons_width();
	const int hit_start = timeline->get_name_limit() - type_icon->get_width();
	if (in_pos.x < hit_start || in_pos.x > limit_end) {
		return;
	}

	// Hover uses the same search as selection, so the key that lights up is the key a click would pick.
	const int previous = hovering_key_idx;
	hovering_key_idx = _find_key_at(in_pos);
	if (hovering_key_idx != previous) {
		queue_redraw();
	}
}

void AnimationTrackEdit::_drag_selected_keys(const Point2 &in_pos) {
	if (!moving_selection) {
		moving_selection = true;
		emit_signal(CACHED_NAME("move_selection_begin"));
	}

	const float scale = timeline->get_zoom_scale();
	const float begin_time = ((moving_selection_mouse_begin_x - timeline->get_name_limit()) / scale) + timeline->get_value();
	const float now_time = ((in_pos.x - timeline->get_name_limit()) / scale) + timeline->get_value();
	const float delta = now_time - begin_time;
	const float snapped_time = editor->snap_time(moving_selection_pivot + delta);

	// A drag that has not moved a full snap step yet reports no offset.
	float offset = 0.0;
	const bool already_moving = std::abs(editor->get_moving_selection_offset()) > CMP_EPSILON;
	const bool crossed_step = (snapped_time > moving_selection_pivot && delta > CMP_EPSILON) || (snapped_time < moving_selection_pivot && delta < -CMP_EPSILON);
	if (already_moving || crossed_step) {
		offset = snapped_time - moving_selection_pivot;
		moving_selection_effective = true;
	}
	emit_signal(CACHED_NAME("move_selection"), offset);
}

void AnimationTrackEdit::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (in_event->is_pressed()) {
		_handle_shortcuts(in_event);
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		const bool pressed = button->is_pressed();
		const MouseButton index = button->get_button_index();
		if (pressed && index == MouseButton::LEFT) {
			_on_left_press(button);
		} else if (pressed && index == MouseButton::RIGHT) {
			_on_right_press(button);
		} else if (!pressed && index == MouseButton::LEFT) {
			_on_left_release();
		}
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		command_or_control_pressed = motion->is_command_or_control_pressed();
		_update_key_hover(motion->get_position());
		if (motion->get_button_mask().has_flag(MouseButtonMask::LEFT) && moving_selection_attempt) {
			_drag_selected_keys(motion->get_position());
		}
	}
}

bool AnimationTrackEdit::_try_select_at_ui_pos(const Point2 &in_pos_arg, bool in_aggregate, bool in_deselectable) {
	// Compressed keys cannot be selected for editing.
	if (animation->track_is_compressed(track)) {
		return false;
	}

	const int limit_end = get_size().width - timeline->get_buttons_width();
	const int hit_start = timeline->get_name_limit() - type_icon->get_width();
	if (in_pos_arg.x < hit_start || in_pos_arg.x > limit_end) {
		return false;
	}

	const int key = _find_key_at(in_pos_arg);
	if (key == -1) {
		return false;
	}

	if (in_aggregate && editor->is_key_selected(track, key)) {
		if (in_deselectable) {
			emit_signal(CACHED_NAME("deselect_key"), key);
			moving_selection_pivot = 0.0f;
			moving_selection_mouse_begin_x = 0.0f;
		}
	} else {
		if (in_aggregate) {
			emit_signal(CACHED_NAME("select_key"), key, false);
			select_single_attempt = -1;
		} else if (!editor->is_key_selected(track, key)) {
			emit_signal(CACHED_NAME("select_key"), key, true);
			select_single_attempt = -1;
		} else {
			// A plain click on a selected key waits for the release: it is either a drag or a single select.
			select_single_attempt = key;
		}

		moving_selection_attempt = true;
		moving_selection_effective = false;
		moving_selection_pivot = animation->track_get_key_time(track, key);
		moving_selection_mouse_begin_x = in_pos_arg.x;
	}

	if (read_only) {
		moving_selection_attempt = false;
		moving_selection_pivot = 0.0f;
		moving_selection_mouse_begin_x = 0.0f;
	}
	return true;
}

bool AnimationTrackEdit::_lookup_key(int in_key_idx) const {
	if (in_key_idx < 0 || in_key_idx >= animation->track_get_key_count(track)) {
		return false;
	}
	if (animation->track_get_type(track) != Animation::TYPE_METHOD) {
		return false;
	}
	Entity *target = root->get_entity_or_null(animation->track_get_path(track));
	if (!target) {
		return false;
	}

	const StringName method = animation->method_track_get_name(track, in_key_idx);
	// Look through every script in the inheritance chain first.
	Ref<Script> first_script = target->get_script();
	for (Script *script = first_script.ptr(); script; script = script->get_base_script().ptr()) {
		if (script->has_method(method)) {
			ScriptEditor::get_singleton()->script_goto_method(script, method);
			return true;
		}
	}

	if (ClassRegistry::has_method(target->get_class_name(), method)) {
		// A native method has no script, so the class reference is the closest place.
		ScriptEditor::get_singleton()->goto_help(vformat("class_method:%s:%s", target->get_class_name(), method));
	} else {
		PRINT_EDITOR_WARNING(vformat(TTR("Failed to lookup method: \"%s\""), method));
	}
	return true;
}

bool AnimationTrackEdit::_accepts_track_drop(const Dictionary &in_data) const {
	if (!is_animation_track_drag(in_data)) {
		return false;
	}
	// With grouping on, a track may only move inside its own group.
	return !get_editor()->is_grouping_tracks() || in_data["group"] == get_track_group_path(animation->track_get_path(track));
}

Variant AnimationTrackEdit::get_drag_data(const Point2 &in_point) {
	if (!clicking_on_name || (get_editor()->is_sorting_alphabetically() && !get_editor()->is_grouping_tracks())) {
		return Variant();
	}

	Dictionary drag_data;
	drag_data["type"] = "animation_track";
	drag_data["group"] = get_track_group_path(animation->track_get_path(track));
	drag_data["index"] = track;

	Button *preview = heap_new(Button);
	preview->set_flat(true);
	preview->set_text(path_cache);
	preview->set_button_icon(icon_cache);
	preview->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	preview->add_theme_constant_override("icon_max_width", get_theme_constant("class_icon_size", EditorStringName(Editor)));
	set_drag_preview(preview);

	clicking_on_name = false;
	return drag_data;
}

bool AnimationTrackEdit::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	if (!_accepts_track_drop(in_data_arg)) {
		return false;
	}

	dropping_at = in_point.y < get_size().height / 2 ? -1 : 1;
	const_cast<AnimationTrackEdit *>(this)->queue_redraw();
	return true;
}

void AnimationTrackEdit::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	if (!_accepts_track_drop(in_data_arg)) {
		return;
	}

	const Dictionary drag_data = in_data_arg;
	const int from_track = drag_data["index"];
	emit_signal(CACHED_NAME("dropped"), from_track, dropping_at < 0 ? track : track + 1);
}

void AnimationTrackEdit::_popup_key_context_menu(int in_hovering_key_idx, Vector2 in_popup_pos) {
	_ensure_menu();

	if (animation->track_get_type(track) == Animation::TYPE_METHOD && in_hovering_key_idx != -1) {
		lookup_key_idx = in_hovering_key_idx;
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Help")), vformat("%s (%s)", TTR("Go to Definition"), animation->method_track_get_name(track, lookup_key_idx)), MENU_KEY_LOOKUP);
		menu->add_separator();
	}
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Key")), TTR("Insert Key..."), MENU_KEY_INSERT);

	const bool has_selection = editor->is_selection_active();
	if (has_selection) {
		menu->add_separator();
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Duplicate")), TTR("Duplicate Key(s)"), MENU_KEY_DUPLICATE);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ActionCut")), TTR("Cut Key(s)"), MENU_KEY_CUT);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ActionCopy")), TTR("Copy Key(s)"), MENU_KEY_COPY);
	}
	if (editor->is_key_clipboard_active()) {
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ActionPaste")), TTR("Paste Key(s)"), MENU_KEY_PASTE);
	}
	if (has_selection) {
		AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
		AnimationPlayer *player = player_editor ? player_editor->get_player() : nullptr;
		if (player && editor->can_add_reset_key() && animation != player->get_animation(SCENE_NAME(RESET))) {
			menu->add_separator();
			menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("MoveUp")), TTR("Send Key(s) to RESET"), MENU_KEY_ADD_RESET);
		}
		menu->add_separator();
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Remove")), TTR("Delete Key(s)"), MENU_KEY_DELETE);
	}
	menu->reset_size();

	menu->set_position(in_popup_pos);
	menu->popup();
}

void AnimationTrackEdit::_menu_selected(int in_index) {
	switch (in_index) {
		case MENU_CALL_MODE_CONTINUOUS:
		case MENU_CALL_MODE_DISCRETE:
		case MENU_CALL_MODE_CAPTURE:
			commit_track_setting(animation.ptr(), track, { TTR("Change Animation Update Mode"), "value_track_set_update_mode", Animation::UpdateMode(in_index), animation->value_track_get_update_mode(track) });
			queue_redraw();
			break;
		case MENU_INTERPOLATION_NEAREST:
		case MENU_INTERPOLATION_LINEAR:
		case MENU_INTERPOLATION_CUBIC:
		case MENU_INTERPOLATION_MAKIMA:
		case MENU_INTERPOLATION_LINEAR_ANGLE:
		case MENU_INTERPOLATION_CUBIC_ANGLE:
		case MENU_INTERPOLATION_MAKIMA_ANGLE:
			commit_track_setting(animation.ptr(), track, { TTR("Change Animation Interpolation Mode"), "track_set_interpolation_type", get_interpolation_for_menu_index(in_index - MENU_INTERPOLATION_NEAREST), animation->track_get_interpolation_type(track) });
			queue_redraw();
			break;
		case MENU_LOOP_WRAP:
		case MENU_LOOP_CLAMP:
			commit_track_setting(animation.ptr(), track, { TTR("Change Animation Loop Mode"), "track_set_interpolation_loop_wrap", in_index == MENU_LOOP_WRAP, animation->track_get_interpolation_loop_wrap(track) });
			queue_redraw();
			break;
		case MENU_USE_BLEND_ENABLED:
		case MENU_USE_BLEND_DISABLED:
			commit_track_setting(animation.ptr(), track, { TTR("Change Animation Use Blend"), "audio_track_set_use_blend", in_index == MENU_USE_BLEND_ENABLED, animation->audio_track_is_use_blend(track), false });
			queue_redraw();
			break;
		case MENU_KEY_INSERT:
			emit_signal(CACHED_NAME("insert_key"), insert_at_pos);
			break;
		case MENU_KEY_DUPLICATE:
			emit_signal(CACHED_NAME("duplicate_request"), insert_at_pos, !editor->is_insert_at_current_time_enabled());
			break;
		case MENU_KEY_CUT:
			emit_signal(CACHED_NAME("cut_request"));
			break;
		case MENU_KEY_COPY:
			emit_signal(CACHED_NAME("copy_request"));
			break;
		case MENU_KEY_PASTE:
			emit_signal(CACHED_NAME("paste_request"), insert_at_pos, !editor->is_insert_at_current_time_enabled());
			break;
		case MENU_KEY_ADD_RESET:
			emit_signal(CACHED_NAME("create_reset_request"));
			break;
		case MENU_KEY_DELETE:
			emit_signal(CACHED_NAME("delete_request"));
			break;
		case MENU_KEY_LOOKUP:
			_lookup_key(lookup_key_idx);
			break;
	}
}

void AnimationTrackEdit::cancel_drop() {
	if (dropping_at == 0) {
		return;
	}
	dropping_at = 0;
	queue_redraw();
}

void AnimationTrackEdit::set_in_group(bool in_enable) {
	in_group = in_enable;
	queue_redraw();
}

void AnimationTrackEdit::append_to_selection(const Rect2 &in_box_arg, bool in_deselection) {
	// Compressed keys cannot be edited.
	if (animation->track_is_compressed(track)) {
		return;
	}

	// The box may start left of the name column, as far as a key at time zero reaches.
	const int hit_start = timeline->get_name_limit() - type_icon->get_width();
	const Rect2 key_area(hit_start, 0, get_size().width - timeline->get_name_limit() - timeline->get_buttons_width(), get_size().height);
	const Rect2 box = key_area.intersection(in_box_arg);

	for (int i = animation->track_get_key_count(track) - 1; i >= 0; i--) {
		Rect2 rect = get_key_rect(i, timeline->get_zoom_scale());
		float center_x = animation->track_get_key_time(track, i) - timeline->get_value();
		center_x = center_x * timeline->get_zoom_scale() + timeline->get_name_limit();
		rect.position.x += center_x;

		if (box.intersects(rect)) {
			if (in_deselection) {
				emit_signal(CACHED_NAME("deselect_key"), i);
			} else {
				emit_signal(CACHED_NAME("select_key"), i, false);
			}
		}
	}
}

void AnimationTrackEdit::register_members() {
	const PropertyInfo track_arg(Variant::INT, "track");
	const PropertyInfo key_index_arg(Variant::INT, "index");
	const PropertyInfo offset_arg(Variant::FLOAT, "offset");
	const PropertyInfo offset_valid_arg(Variant::BOOL, "is_offset_valid");

	ADD_SIGNAL(MethodInfo("timeline_changed", PropertyInfo(Variant::FLOAT, "position"), PropertyInfo(Variant::BOOL, "timeline_only")));
	ADD_SIGNAL(MethodInfo("remove_request", track_arg));
	ADD_SIGNAL(MethodInfo("dropped", PropertyInfo(Variant::INT, "from_track"), PropertyInfo(Variant::INT, "to_track")));
	ADD_SIGNAL(MethodInfo("insert_key", offset_arg));
	ADD_SIGNAL(MethodInfo("select_key", key_index_arg, PropertyInfo(Variant::BOOL, "single")));
	ADD_SIGNAL(MethodInfo("deselect_key", key_index_arg));

	ADD_SIGNAL(MethodInfo("move_selection_begin"));
	ADD_SIGNAL(MethodInfo("move_selection", offset_arg));
	ADD_SIGNAL(MethodInfo("move_selection_commit"));
	ADD_SIGNAL(MethodInfo("move_selection_cancel"));

	ADD_SIGNAL(MethodInfo("duplicate_request", offset_arg, offset_valid_arg));
	ADD_SIGNAL(MethodInfo("create_reset_request"));
	ADD_SIGNAL(MethodInfo("copy_request"));
	ADD_SIGNAL(MethodInfo("cut_request"));
	ADD_SIGNAL(MethodInfo("paste_request", offset_arg, offset_valid_arg));
	ADD_SIGNAL(MethodInfo("delete_request"));
}

AnimationTrackEdit::AnimationTrackEdit() {
	play_position = heap_new(Control);
	play_position->set_mouse_filter(MOUSE_FILTER_PASS);
	add_child(play_position);
	play_position->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	play_position->connect(SCENE_NAME(draw), member_callable(this, &AnimationTrackEdit::_play_position_draw));
	set_focus_mode(FOCUS_CLICK);
	// Scrolling has to work over the row for box selection.
	set_mouse_filter(MOUSE_FILTER_PASS);
}

AnimationTrackEdit *AnimationTrackEditPlugin::create_value_track_edit(Object *in_object, Variant::Type in_type_arg, const String &in_property, PropertyHint in_hint, const String &in_hint_string, int in_usage) {
	ScriptInstance *script = get_script_instance();
	if (!script) {
		return nullptr;
	}
	return Object::cast_to<AnimationTrackEdit>(script->call("create_value_track_edit", in_object, in_type_arg, in_property, in_hint, in_hint_string, in_usage));
}

AnimationTrackEdit *AnimationTrackEditPlugin::create_audio_track_edit() {
	ScriptInstance *script = get_script_instance();
	if (!script) {
		return nullptr;
	}
	return Object::cast_to<AnimationTrackEdit>(script->call("create_audio_track_edit").operator Object *());
}

AnimationTrackEdit *AnimationTrackEditPlugin::create_animation_track_edit(Object *in_object) {
	ScriptInstance *script = get_script_instance();
	if (!script) {
		return nullptr;
	}
	return Object::cast_to<AnimationTrackEdit>(script->call("create_animation_track_edit", in_object).operator Object *());
}
