/**************************************************************************/
/*  animation_track_editor_timeline.cpp                                   */

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/string/translation_system.h"
#include "editor/animation/animation_timeline_math.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/resources/font.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/view_panner.h"

using namespace AnimationTimelineMath;

namespace {

void show_timeline_item(CanvasItem *in_item, bool in_shown) {
	if (in_shown) {
		in_item->show();
	} else {
		in_item->hide();
	}
}

Animation::LoopMode get_next_loop_mode(Animation::LoopMode in_mode) {
	switch (in_mode) {
		case Animation::LOOP_NONE:
			return Animation::LOOP_LINEAR;
		case Animation::LOOP_LINEAR:
			return Animation::LOOP_PINGPONG;
		case Animation::LOOP_PINGPONG:
			return Animation::LOOP_NONE;
	}
	return in_mode;
}

// A zero-length animation still needs a visible time area, so it is drawn as the smallest step.
float get_display_length(const Animation &in_anim) {
	const float length_seconds = in_anim.get_length();
	return length_seconds <= 0 ? SECOND_DECIMAL : length_seconds;
}

String get_loop_locked_message(const String &in_animation_path) {
	const String owner_path = in_animation_path.get_slice("::", 0);
	const bool imported = FileAccess::exists(owner_path + ".import");
	const bool in_scene = ResourceLoader::get_resource_type(owner_path) == "Prefab";

	if (imported) {
		return in_scene ? TTR("Can't change loop mode on animation instanced from an imported scene.\n\nTo change this animation's loop mode, navigate to the scene's Advanced Import settings and select the animation.\nYou can then change the loop mode from the inspector menu.") : TTR("Can't change loop mode on animation instanced from an imported resource.");
	}
	return in_scene ? TTR("Can't change loop mode on animation embedded in another scene.\n\nYou must open this scene and change the animation's loop mode from there.") : TTR("Can't change loop mode on animation embedded in another resource.");
}

} //namespace

// Colors, margins and fonts the ruler needs, read once per draw.
struct AnimationTimelineEdit::RulerStyle {
	struct Tick {
		Color line_color;
		Color text_color;
		int line_margin = 0;
		int line_width = 0;
		int text_margin = 0;
	};

	Ref<Font> font;
	int font_size = 0;
	Tick primary;
	Tick secondary;
	Ref<StyleBox> unavailable_box;
	Ref<StyleBox> available_box;
	Color base_line_color;
	// Width of the time area and height of the control, in pixels.
	int view_px = 0;
	int height = 0;
};

void AnimationTimelineEdit::_zoom_changed(double) {
	const int view_px = get_size().width - get_buttons_width() - get_name_limit();
	ZoomView view;
	view.left = get_value();
	view.width_before = view_px / last_zoom_scale;
	view.width_after = view_px / get_zoom_scale();

	ZoomAnchor anchor;
	if (zoom_callback_occurred) {
		// The wheel zooms around the pointer, so the time under it stays put.
		anchor = get_pointer_zoom_anchor(view, (zoom_scroll_origin.x - get_name_limit()) / view_px);
		zoom_callback_occurred = false;
	} else {
		anchor = get_playhead_zoom_anchor(view, get_play_position());
	}

	const double scroll_to = CLAMP(anchor.pivot - anchor.offset, hscroll->get_min(), hscroll->get_max());
	hscroll->set_value(scroll_to);
	// A page change right after this would move the scrollbar again, so keep the target.
	hscroll_on_zoom_buffer = scroll_to;
	last_zoom_scale = get_zoom_scale();

	queue_redraw();
	play_position->queue_redraw();
	emit_signal(CACHED_NAME("zoom_changed"));
}

float AnimationTimelineEdit::get_zoom_scale() const {
	return _get_zoom_scale(zoom->get_value());
}

float AnimationTimelineEdit::_get_zoom_scale(double in_zoom_value) const {
	return AnimationTimelineMath::get_zoom_scale(in_zoom_value, zoom->get_max());
}

void AnimationTimelineEdit::_anim_length_changed(double in_new_len) {
	if (editing) {
		return;
	}

	// The spin box shows frames while fps is on, but the animation always stores seconds.
	double seconds = MAX(SECOND_DECIMAL, in_new_len);
	if (use_fps && animation->get_step() > 0) {
		seconds *= animation->get_step();
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	editing = true;
	history->create_action(TTR("Change Animation Length"), UndoRedo::MERGE_ENDS);
	history->add_undo_method(animation.ptr(), "set_length", animation->get_length());
	history->add_do_method(animation.ptr(), "set_length", seconds);
	history->commit_action();
	editing = false;
	queue_redraw();

	emit_signal(CACHED_NAME("length_changed"), seconds);
}

void AnimationTimelineEdit::_anim_loop_pressed() {
	if (read_only) {
		EditorNode::get_singleton()->show_warning(get_loop_locked_message(animation->get_path()));
		update_values();
		return;
	}

	const Animation::LoopMode current = animation->get_loop_mode();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Change Animation Loop"));
	undo_redo->add_do_method(animation.ptr(), "set_loop_mode", get_next_loop_mode(current));
	undo_redo->add_do_method(this, "update_values");
	undo_redo->add_undo_method(animation.ptr(), "set_loop_mode", current);
	undo_redo->add_undo_method(this, "update_values");
	undo_redo->commit_action();
}

int AnimationTimelineEdit::get_buttons_width() const {
	// The icons are the ones every track row reserves for its right-hand buttons.
	int total = get_theme_constant(CACHED_NAME("outer_margin"), CACHED_NAME("AnimationTrackEdit"));
	total += get_editor_theme_icon(CACHED_NAME("TrackContinuous"))->get_width();
	total += get_editor_theme_icon(CACHED_NAME("InterpRaw"))->get_width();
	total += get_editor_theme_icon(CACHED_NAME("InterpWrapClamp"))->get_width();
	total += get_editor_theme_icon(CACHED_NAME("Remove"))->get_width();

	const int separation = get_theme_constant(CACHED_NAME("h_separation"), CACHED_NAME("AnimationTrackEdit"));
	const int dropdown_arrow = get_theme_icon(CACHED_NAME("select_arrow"), CACHED_NAME("Tree"))->get_width();
	return total + (dropdown_arrow + separation) * 4;
}

int AnimationTimelineEdit::get_name_limit() const {
	const int hsize_width = get_editor_theme_icon(CACHED_NAME("Hsize"))->get_width();
	const int filter_width = filter_track->is_visible() ? filter_track->get_custom_minimum_size().width : 0;
	const int least = add_track->get_minimum_size().width + hsize_width + filter_width + 16 * EDSCALE;

	return MIN(MAX(name_limit, least), get_size().width - get_buttons_width() - 1);
}

void AnimationTimelineEdit::_update_theme_items() {
	add_track->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	loop->set_button_icon(get_editor_theme_icon(CACHED_NAME("Loop")));
	time_icon->set_texture(get_editor_theme_icon(CACHED_NAME("Time")));
	time_icon->set_custom_minimum_size(Size2((get_editor_theme_icon(CACHED_NAME("Time"))->get_size().width + 16) * EDSCALE, 0));
	filter_track->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));

	struct TrackKind {
		const char *icon;
		const char *label;
	};
	// Labels are translation keys. The order matches the `track_added` indices.
	static const TrackKind KINDS[] = {
		{ "KeyValue", TTRC("Property Track...") },
		{ "KeyXPosition", TTRC("3D Position Track...") },
		{ "KeyXRotation", TTRC("3D Rotation Track...") },
		{ "KeyXScale", TTRC("3D Scale Track...") },
		{ "KeyBlendShape", TTRC("Blend Shape Track...") },
		{ "KeyCall", TTRC("Call Method Track...") },
		{ "KeyBezier", TTRC("Bezier Curve Track...") },
		{ "KeyAudio", TTRC("Audio Playback Track...") },
		{ "KeyAnimation", TTRC("Animation Playback Track...") },
	};
	PopupMenu *menu = add_track->get_popup();
	menu->clear();
	for (const TrackKind &kind : KINDS) {
		menu->add_icon_item(get_editor_theme_icon(kind.icon), kind.label);
	}

	timeline_resize_rect.size = get_editor_theme_icon(CACHED_NAME("TimelineHandle"))->get_size();
}

void AnimationTimelineEdit::_update_panning_setup() {
	const int scheme = GET_EDITOR_SETTING("editors/panning/animation_editors_panning_scheme");
	panner->setup(ViewPanner::ControlScheme(scheme), ED_GET_SHORTCUT("canvas_item_editor/pan_view"), bool(GET_EDITOR_SETTING("editors/panning/simple_panning")));
	panner->setup_warped_panning(this, GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
}

void AnimationTimelineEdit::_layout_buttons() {
	const int buttons_width = get_buttons_width();
	len_hb->set_position(Vector2(get_size().width - buttons_width, 0));
	len_hb->set_size(Size2(buttons_width, get_size().height));

	_layout_name_column();
}

void AnimationTimelineEdit::_release_drag() {
	if (resizing_timeline) {
		_commit_timeline_resize();
		return;
	}
	if (dragging_hsize || dragging_timeline) {
		_stop_dragging();
	}
}

void AnimationTimelineEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED:
			_update_theme_items();
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/panning")) {
				_update_panning_setup();
			}
			break;
		case NOTIFICATION_START:
			_update_panning_setup();
			break;
		case NOTIFICATION_RESIZED:
			_layout_buttons();
			break;
		case NOTIFICATION_DRAW:
			_draw_timeline();
			break;
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT:
			_release_drag();
			break;
	}
}

AnimationTimelineEdit::RulerStyle AnimationTimelineEdit::_load_ruler_style() const {
	const StringName &OWNER = CACHED_NAME("AnimationTimelineEdit");
	RulerStyle style;
	style.font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	style.font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	style.unavailable_box = get_theme_stylebox(CACHED_NAME("time_unavailable"), OWNER);
	style.available_box = get_theme_stylebox(CACHED_NAME("time_available"), OWNER);
	style.base_line_color = get_theme_color(CACHED_NAME("h_line_color"), OWNER);

	style.primary.line_color = get_theme_color(CACHED_NAME("v_line_primary_color"), OWNER);
	style.primary.text_color = get_theme_color(CACHED_NAME("font_primary_color"), OWNER);
	style.primary.line_margin = get_theme_constant(CACHED_NAME("v_line_primary_margin"), OWNER);
	style.primary.line_width = get_theme_constant(CACHED_NAME("v_line_primary_width"), OWNER);
	style.primary.text_margin = get_theme_constant(CACHED_NAME("text_primary_margin"), OWNER);

	style.secondary.line_color = get_theme_color(CACHED_NAME("v_line_secondary_color"), OWNER);
	style.secondary.text_color = get_theme_color(CACHED_NAME("font_secondary_color"), OWNER);
	style.secondary.line_margin = get_theme_constant(CACHED_NAME("v_line_secondary_margin"), OWNER);
	style.secondary.line_width = get_theme_constant(CACHED_NAME("v_line_secondary_width"), OWNER);
	style.secondary.text_margin = get_theme_constant(CACHED_NAME("text_secondary_margin"), OWNER);

	style.view_px = get_size().width - get_buttons_width() - get_name_limit();
	style.height = get_size().height;
	return style;
}

void AnimationTimelineEdit::_update_scroll_range(int in_view_px, float in_scale) {
	const TimeBounds bounds = get_content_bounds(*animation.ptr());
	// Room past the last key, so the end of the animation can be dragged into view.
	const float slack = (in_view_px / in_scale) * 0.5;

	set_min(bounds.min);
	set_max(bounds.max + slack);
	show_timeline_item(hscroll, in_view_px / in_scale < (bounds.max + slack - bounds.min));
	set_page(in_view_px / in_scale);

	if (hscroll->is_visible() && hscroll_on_zoom_buffer >= 0) {
		hscroll->set_value(hscroll_on_zoom_buffer);
		hscroll_on_zoom_buffer = -1.0;
	}
}

void AnimationTimelineEdit::_draw_time_area(const RulerStyle &in_style, float in_scale) {
	const int view_px = in_style.view_px;
	const int end_px = (get_display_length(*animation.ptr()) - get_value()) * in_scale;
	const int begin_px = -get_value() * in_scale;

	draw_style_box(in_style.unavailable_box, Rect2(Point2(get_name_limit(), 0), Point2(view_px - 1, in_style.height)));

	if (begin_px < view_px && end_px > 0) {
		const int from_px = MAX(begin_px, 0);
		const int to_px = MIN(end_px, view_px);
		draw_style_box(in_style.available_box, Rect2(Point2(get_name_limit() + from_px, 0), Point2(to_px - from_px, in_style.height)));
	}
}

void AnimationTimelineEdit::_draw_tick(int in_x, const String &in_label, bool in_secondary, const RulerStyle &in_style) {
	const RulerStyle::Tick &tick = in_secondary ? in_style.secondary : in_style.primary;
	const int line_x = get_name_limit() + in_x;
	draw_line(Point2(line_x, tick.line_margin), Point2(line_x, in_style.height - tick.line_margin), tick.line_color, tick.line_width);

	const Ref<Font> &font = in_style.font;
	const float baseline = (in_style.height - font->get_height(in_style.font_size)) / 2 + font->get_ascent(in_style.font_size);
	draw_string(font, Point2(line_x + tick.text_margin, baseline).floor(), in_label, HORIZONTAL_ALIGNMENT_LEFT, in_style.view_px - in_x, in_style.font_size, tick.text_color);
}

void AnimationTimelineEdit::_draw_frame_ticks(const RulerStyle &in_style, float in_scale) {
	const float frame_length = animation->get_step();
	if (frame_length <= 0) {
		return;
	}

	// Labels may not overlap, so a tick is skipped while the previous label still covers its pixel.
	int free_from_px = -10000000;
	for (int px = 0; px < in_style.view_px; px++) {
		const float time = get_value() + double(px) / in_scale;
		const float previous_time = get_value() + (double(px) - 1.0) / in_scale;

		const int frame = int(Math::floor(time / frame_length));
		if (frame == int(Math::floor(previous_time / frame_length)) || px < free_from_px) {
			continue;
		}

		const bool whole_second = Math::floor(previous_time) != Math::floor(time);
		const String label = itos(frame);
		_draw_tick(px, label, !whole_second, in_style);

		const int text_margin = whole_second ? in_style.primary.text_margin : in_style.secondary.text_margin;
		free_from_px = px + in_style.font->get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, in_style.font_size).x + text_margin;
	}
}

void AnimationTimelineEdit::_draw_second_ticks(const RulerStyle &in_style, float in_scale) {
	RulerLabelMetrics metrics;
	metrics.period_width = in_style.font->get_char_size('.', in_style.font_size).width;
	metrics.max_digit_width = in_style.font->get_char_size('0', in_style.font_size).width;
	for (int digit = 1; digit <= 9; digit++) {
		metrics.max_digit_width = MAX(metrics.max_digit_width, in_style.font->get_char_size('0' + digit, in_style.font_size).width);
	}
	const int widest_seconds = int(Math::ceil(in_style.view_px / in_scale));
	metrics.widest_label = String::num(widest_seconds).length() * Math::ceil(metrics.max_digit_width);
	metrics.margin = MAX(in_style.secondary.text_margin, in_style.primary.text_margin);

	const RulerStep ruler = get_ruler_step(in_scale, metrics);
	for (int px = 0; px < in_style.view_px; px++) {
		const float time = get_value() + double(px) / in_scale;
		const float previous_time = get_value() + (double(px) - 1.0) / in_scale;

		const int units = int(Math::floor(time * RULER_UNITS_PER_SECOND));
		const int previous_units = int(Math::floor(previous_time * RULER_UNITS_PER_SECOND));
		const bool crossed_step = (units / ruler.step) != (previous_units / ruler.step);
		if (!crossed_step && !(previous_units < 0 && units >= 0)) {
			continue;
		}

		// Left of zero the tick belongs to the unit the pointer just left.
		const int tick_units = units < 0 ? previous_units : units;
		const int snapped = tick_units - (tick_units % ruler.step);
		const bool secondary = (snapped % (ruler.decade * 10)) != 0;
		_draw_tick(px, String::num(snapped / double(RULER_UNITS_PER_SECOND), ruler.decimals), secondary, in_style);
	}
}

void AnimationTimelineEdit::_draw_timeline() {
	if (animation.is_null()) {
		return;
	}

	const RulerStyle style = _load_ruler_style();
	const float scale = get_zoom_scale();

	const Ref<Texture2D> hsize_icon = get_editor_theme_icon(CACHED_NAME("Hsize"));
	hsize_rect = Rect2(get_name_limit() - hsize_icon->get_width() - 8 * EDSCALE, (get_size().height - hsize_icon->get_height()) / 2, hsize_icon->get_width(), hsize_icon->get_height());
	draw_texture(hsize_icon, hsize_rect.position);

	_update_scroll_range(style.view_px, scale);
	_draw_time_area(style, scale);

	if (use_fps) {
		_draw_frame_ticks(style, scale);
	} else {
		_draw_second_ticks(style, scale);
	}

	draw_line(Vector2(0, get_size().height), get_size(), style.base_line_color, Math::round(EDSCALE));

	// The handle that drags the animation length sits on the end of the time area.
	const int end_px = (get_display_length(*animation.ptr()) - get_value()) * scale;
	const int handle_x = get_name_limit() + end_px - timeline_resize_rect.size.width * 0.5;
	timeline_resize_rect.position.x = handle_x;
	if (handle_x >= get_name_limit() && handle_x < style.view_px + get_buttons_width()) {
		draw_texture(get_editor_theme_icon(CACHED_NAME("TimelineHandle")), Point2(handle_x, 0));
	}

	update_values();
}

void AnimationTimelineEdit::set_animation(const Ref<Animation> &in_animation, bool in_read_only) {
	animation = in_animation;
	read_only = in_read_only;

	length->set_read_only(read_only);

	const bool has_animation = animation.is_valid();
	show_timeline_item(len_hb, has_animation);
	show_timeline_item(filter_track, has_animation);
	show_timeline_item(add_track, has_animation && !read_only);
	show_timeline_item(play_position, has_animation);
	queue_redraw();
}

Size2 AnimationTimelineEdit::get_minimum_size() const {
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));

	Size2 minimum = filter_track->get_minimum_size();
	minimum.height = MAX(minimum.height, font->get_height(font_size));
	minimum.width = get_buttons_width() + add_track->get_minimum_size().width + get_editor_theme_icon(CACHED_NAME("Hsize"))->get_width() + 2 + 8 * EDSCALE;
	return minimum;
}

void AnimationTimelineEdit::set_zoom(Range *in_zoom) {
	zoom = in_zoom;
	zoom->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationTimelineEdit::_zoom_changed));
}

void AnimationTimelineEdit::auto_fit() {
	if (animation.is_null()) {
		return;
	}

	const TimeBounds extent = get_key_extent(*animation.ptr());
	// Keep 5% free at the end so the last key and its bezier handles stay visible.
	int usable_px = get_size().width - get_buttons_width() - get_name_limit();
	usable_px *= 0.95;

	ZoomRange range;
	range.min = zoom->get_min();
	range.max = zoom->get_max();
	range.step = zoom->get_step();
	const float fitted = get_fit_zoom_value(extent.max - extent.min, usable_px, range);

	// Setting the zoom emits value_changed, which redraws the timeline. The scroll to the start has to wait
	// for that, because the scrollbar range only updates once the new zoom applies.
	hscroll->set_value(hscroll->get_min());
	zoom->set_value(fitted);
	member_callable(this, &AnimationTimelineEdit::_scroll_to_start).call_deferred();
}

void AnimationTimelineEdit::_scroll_to_start() {
	hscroll->set_value(hscroll->get_min());
}

void AnimationTimelineEdit::set_editor(AnimationTrackEditor *in_editor_arg) {
	editor = in_editor_arg;
}

void AnimationTimelineEdit::set_track_edit(AnimationTrackEdit *in_track_edit) {
	track_edit = in_track_edit;
}

float AnimationTimelineEdit::get_play_position() const {
	return play_position_pos;
}

void AnimationTimelineEdit::update_play_position() {
	play_position->queue_redraw();
}

void AnimationTimelineEdit::set_play_position(float in_pos_arg) {
	play_position_pos = in_pos_arg;
	play_position->queue_redraw();
}

void AnimationTimelineEdit::update_values() {
	if (animation.is_null() || editing) {
		return;
	}

	editing = true;
	const bool in_frames = use_fps && animation->get_step() > 0.0;
	const String unit_tooltip = in_frames ? TTR("Animation length (frames)") : TTR("Animation length (seconds)");
	length->set_step(in_frames ? FPS_DECIMAL : SECOND_DECIMAL);
	length->set_value(in_frames ? animation->get_length() / animation->get_step() : animation->get_length());
	length->set_tooltip_text(unit_tooltip);
	time_icon->set_tooltip_text(unit_tooltip);
	if (in_frames && track_edit) {
		track_edit->editor->_update_key_edit();
		track_edit->editor->marker_edit->_update_key_edit();
	}

	const Animation::LoopMode mode = animation->get_loop_mode();
	loop->set_button_icon(get_editor_theme_icon(mode == Animation::LOOP_PINGPONG ? CACHED_NAME("PingPongLoop") : CACHED_NAME("Loop")));
	loop->set_pressed(mode != Animation::LOOP_NONE);
	editing = false;
}

void AnimationTimelineEdit::_play_position_draw() {
	if (animation.is_null() || play_position_pos < 0) {
		return;
	}

	const int px = (-get_value() + play_position_pos) * get_zoom_scale() + get_name_limit();
	if (px < get_name_limit() || px >= (play_position->get_size().width - get_buttons_width())) {
		return;
	}

	const int line_height = editor->box_selection_container->get_global_position().y - get_global_position().y;
	const Color color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	const Ref<Texture2D> indicator = get_editor_theme_icon(CACHED_NAME("TimelineIndicator"));

	play_position->draw_line(Point2(px, 0), Point2(px, line_height), color, Math::round(2 * EDSCALE));
	play_position->draw_texture(indicator, Point2(px - indicator->get_width() * 0.5, 0), color);
}

void AnimationTimelineEdit::_press_left(const Point2 &in_pos, bool in_alt) {
	if (!resizing_timeline && !dragging_hsize) {
		if (timeline_resize_rect.has_point(in_pos)) {
			resizing_timeline = true;
			timeline_resize_from = timeline_resize_rect.position.x + timeline_resize_rect.size.width / 2 - in_pos.x;
			timeline_resize_at = animation->get_length();
		} else if (hsize_rect.has_point(in_pos)) {
			dragging_hsize = true;
			dragging_hsize_from = in_pos.x;
			dragging_hsize_at = name_limit;
		}
	}

	const bool in_time_area = in_pos.x > get_name_limit() && in_pos.x < (get_size().width - get_buttons_width());
	if (!resizing_timeline && !panner->is_panning() && in_time_area) {
		const int local_x = in_pos.x - get_name_limit();
		const float offset = local_x / get_zoom_scale() + get_value();
		emit_signal(CACHED_NAME("timeline_changed"), offset, in_alt);
		dragging_timeline = true;
	}
}

void AnimationTimelineEdit::_handle_button(const Ref<InputEventMouseButton> &in_button) {
	const MouseButton button = in_button->get_button_index();
	const bool pressed = in_button->is_pressed();

	if (pressed && in_button->is_alt_pressed() && (button == MouseButton::WHEEL_UP || button == MouseButton::WHEEL_DOWN)) {
		// Alt and wheel step through the keys instead of scrolling.
		if (track_edit) {
			if (button == MouseButton::WHEEL_UP) {
				track_edit->get_editor()->goto_prev_step(true);
			} else {
				track_edit->get_editor()->goto_next_step(true);
			}
		}
		accept_event();
	}

	if (button == MouseButton::LEFT) {
		if (pressed) {
			_press_left(in_button->get_position(), in_button->is_alt_pressed());
		} else {
			_release_drag();
		}
	}

	if (pressed && button == MouseButton::RIGHT && resizing_timeline) {
		// A right click cancels the length drag and restores the old length.
		resizing_timeline = false;
		animation->set_length(timeline_resize_at);
	}
}

void AnimationTimelineEdit::_handle_motion(const Ref<InputEventMouseMotion> &in_motion) {
	const float x = in_motion->get_position().x;
	if (dragging_hsize) {
		name_limit = dragging_hsize_at + int(x - dragging_hsize_from);
		// Read the limit back so it stays inside what the layout allows.
		name_limit = get_name_limit();
		_layout_name_column();
		queue_redraw();
		emit_signal(CACHED_NAME("name_limit_changed"));
		play_position->queue_redraw();
	} else if (resizing_timeline) {
		const int local_x = x + timeline_resize_from - get_name_limit();
		const float offset = local_x / get_zoom_scale() + get_value();
		animation->set_length(editor->snap_time(offset));
	} else if (dragging_timeline) {
		const int local_x = x - get_name_limit();
		const float offset = local_x / get_zoom_scale() + get_value();
		emit_signal(CACHED_NAME("timeline_changed"), offset, in_motion->is_alt_pressed());
	}
}

void AnimationTimelineEdit::_layout_name_column() {
	const int hsize_width = get_editor_theme_icon(CACHED_NAME("Hsize"))->get_width();
	add_track_hb->set_size(Size2(name_limit - ((hsize_width + 16) * EDSCALE), 0));
}

void AnimationTimelineEdit::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (panner->gui_input(in_event, get_global_rect())) {
		accept_event();
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_handle_button(button);
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_handle_motion(motion);
	}
}

void AnimationTimelineEdit::_commit_timeline_resize() {
	resizing_timeline = false;
	const double dragged_length = animation->get_length();
	if (dragged_length == timeline_resize_at) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Change Animation Length"));
	history->add_undo_method(animation.ptr(), "set_length", timeline_resize_at);
	history->add_do_method(animation.ptr(), "set_length", dragged_length);
	// The length already follows the pointer, so the do step must not run again.
	history->commit_action(false);
}

void AnimationTimelineEdit::_stop_dragging() {
	dragging_hsize = false;
	dragging_timeline = false;
}

Control::CursorShape AnimationTimelineEdit::get_cursor_shape(const Point2 &in_pos_arg) const {
	const bool over_handle = hsize_rect.has_point(in_pos_arg) || timeline_resize_rect.has_point(in_pos_arg);
	if (dragging_hsize || resizing_timeline || over_handle) {
		// The name column's width and the timeline length can both be dragged sideways.
		return Control::CURSOR_HSIZE;
	}
	return get_default_cursor_shape();
}

void AnimationTimelineEdit::_pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event) {
	set_value(get_value() - in_scroll_vec.x / get_zoom_scale());
}

void AnimationTimelineEdit::_zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event) {
	zoom_scroll_origin = in_origin;
	zoom_callback_occurred = true;
	get_zoom()->set_value(MAX(0.01, get_zoom()->get_value() - (1.0 - in_zoom_factor)));
}

void AnimationTimelineEdit::set_hscroll(HScrollBar *in_hscroll) {
	hscroll = in_hscroll;
}

bool AnimationTimelineEdit::is_using_fps() const {
	return use_fps;
}

void AnimationTimelineEdit::set_use_fps(bool in_use_fps) {
	use_fps = in_use_fps;
	queue_redraw();
}

void AnimationTimelineEdit::_track_added(int in_track) {
	emit_signal(CACHED_NAME("track_added"), in_track);
}

void AnimationTimelineEdit::_on_filter_text_changed(const String &) {
	emit_signal(CACHED_NAME("filter_changed"));
}

void AnimationTimelineEdit::register_members() {
	ADD_SIGNAL(MethodInfo("zoom_changed"));
	ADD_SIGNAL(MethodInfo("name_limit_changed"));
	ADD_SIGNAL(MethodInfo("timeline_changed", PropertyInfo(Variant::FLOAT, "position"), PropertyInfo(Variant::BOOL, "timeline_only")));
	ADD_SIGNAL(MethodInfo("track_added", PropertyInfo(Variant::INT, "track")));
	ADD_SIGNAL(MethodInfo("length_changed", PropertyInfo(Variant::FLOAT, "size")));
	ADD_SIGNAL(MethodInfo("filter_changed"));

	ClassRegistry::bind_method(D_METHOD("update_values"), &AnimationTimelineEdit::update_values);
}

void AnimationTimelineEdit::_build_add_track_row() {
	add_track_hb = heap_new(HBoxContainer);
	add_child(add_track_hb);

	add_track = heap_new(MenuButton);
	add_track->set_tooltip_text(TTRC("Select a new track by type to add to this animation."));
	add_track->set_position(Vector2(0, 0));
	add_track->hide();
	add_track->get_popup()->connect("index_pressed", member_callable(this, &AnimationTimelineEdit::_track_added));
	add_track_hb->add_child(add_track);

	filter_track = heap_new(LineEdit);
	filter_track->set_h_size_flags(SIZE_EXPAND_FILL);
	filter_track->set_custom_minimum_size(Vector2(120 * EDSCALE, 0));
	filter_track->set_placeholder(TTRC("Filter Tracks"));
	filter_track->set_tooltip_text(TTRC("Filter tracks by entering part of their node name or property."));
	filter_track->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationTimelineEdit::_on_filter_text_changed));
	filter_track->set_clear_button_enabled(true);
	filter_track->hide();
	add_track_hb->add_child(filter_track);
}

void AnimationTimelineEdit::_build_length_row() {
	len_hb = heap_new(HBoxContainer);

	Control *spacer = heap_new(Control);
	spacer->set_custom_minimum_size(Vector2(2 * EDSCALE, 0));
	spacer->set_mouse_filter(MOUSE_FILTER_IGNORE);
	len_hb->add_child(spacer);

	time_icon = heap_new(TextureRect);
	time_icon->set_tooltip_text(TTRC("Animation length (seconds)"));
	time_icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	time_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	len_hb->add_child(time_icon);

	length = heap_new(EditorSpinSlider);
	length->set_min(SECOND_DECIMAL);
	length->set_max(36000);
	length->set_step(SECOND_DECIMAL);
	length->set_allow_greater(true);
	length->set_custom_minimum_size(Vector2(70 * EDSCALE, 0));
	length->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	length->set_h_size_flags(SIZE_EXPAND_FILL);
	length->set_tooltip_text(TTRC("Animation length (seconds)"));
	length->set_accessibility_name(TTRC("Animation length (seconds)"));
	length->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationTimelineEdit::_anim_length_changed));
	len_hb->add_child(length);

	loop = heap_new(Button);
	loop->set_flat(true);
	loop->set_tooltip_text(TTRC("Animation Looping"));
	loop->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTimelineEdit::_anim_loop_pressed));
	loop->set_toggle_mode(true);
	len_hb->add_child(loop);

	add_child(len_hb);
	len_hb->hide();
}

AnimationTimelineEdit::AnimationTimelineEdit() {
	name_limit = 150 * EDSCALE;

	play_position = heap_new(Control);
	play_position->set_mouse_filter(MOUSE_FILTER_PASS);
	add_child(play_position);
	play_position->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	play_position->connect(SCENE_NAME(draw), member_callable(this, &AnimationTimelineEdit::_play_position_draw));

	_build_add_track_row();
	_build_length_row();

	panner.instantiate();
	panner->set_scroll_zoom_factor(SCROLL_ZOOM_FACTOR_IN);
	panner->set_callbacks(member_callable(this, &AnimationTimelineEdit::_pan_callback), member_callable(this, &AnimationTimelineEdit::_zoom_callback));
	panner->set_pan_axis(ViewPanner::PAN_AXIS_HORIZONTAL);

	set_layout_direction(Control::LAYOUT_DIRECTION_LTR);
}
