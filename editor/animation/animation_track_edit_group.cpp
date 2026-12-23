/**************************************************************************/
/*  animation_track_edit_group.cpp                                        */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/animation/animation_track_overlays.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"

namespace {

constexpr float KEY_ICON_OPACITY = 0.3;

void select_scene_entity(Entity *in_root, const EntityPath &in_path) {
	EditorSelection *selection = EditorNode::get_singleton()->get_editor_selection();
	selection->clear();
	Entity *entity = in_root->get_entity_or_null(in_path);
	if (entity) {
		selection->add_entity(entity);
	}
}

} //namespace

// Theme values and extents shared by the parts of one header draw.
struct AnimationTrackEditGroup::HeaderStyle {
	Ref<StyleBox> box;
	float v_margin_offset = 0;
	int limit = 0;
	int limit_end = 0;
};

AnimationTrackEditGroup::HeaderStyle AnimationTrackEditGroup::_load_header_style() const {
	HeaderStyle style;
	style.box = get_theme_stylebox(CACHED_NAME("header"), CACHED_NAME("AnimationTrackEditGroup"));
	style.v_margin_offset = style.box->get_content_margin(SIDE_TOP) - style.box->get_content_margin(SIDE_BOTTOM);
	style.limit = timeline->get_name_limit();
	style.limit_end = get_size().width - timeline->get_buttons_width();
	return style;
}

Ref<Texture2D> AnimationTrackEditGroup::_get_fold_icon() const {
	const bool folded = editor->get_current_animation()->editor_is_group_folded(node_name);
	return get_theme_icon(folded ? CACHED_NAME("arrow_collapsed") : CACHED_NAME("arrow"), CACHED_NAME("Tree"));
}

AnimationTrackOverlays::TimeView AnimationTrackEditGroup::_get_time_view(const HeaderStyle &in_style) const {
	AnimationTrackOverlays::TimeView view;
	view.length = editor->get_current_animation()->get_length();
	view.scroll = timeline->get_value();
	view.scale = timeline->get_zoom_scale();
	view.limit = in_style.limit;
	view.limit_end = in_style.limit_end;
	return view;
}

void AnimationTrackEditGroup::_draw_hover_feedback() {
	// Only the part of the header that holds the name reacts to the pointer.
	const int limit = timeline->get_name_limit();
	const Ref<StyleBox> hover_box = get_theme_stylebox(SCENE_NAME(hover), CACHED_NAME("AnimationTrackEditGroup"));
	draw_style_box(hover_box, Rect2(Point2(1 * EDSCALE, 0), Size2(limit - 1 * EDSCALE, get_size().height)));
}

void AnimationTrackEditGroup::_draw_borders(const HeaderStyle &in_style) {
	const Color h_line_color = get_theme_color(CACHED_NAME("h_line_color"), CACHED_NAME("AnimationTrackEditGroup"));
	const Color v_line_color = get_theme_color(CACHED_NAME("v_line_color"), CACHED_NAME("AnimationTrackEditGroup"));
	const float width = Math::round(EDSCALE);
	const float height = get_size().height;

	draw_line(Point2(), Point2(get_size().width, 0), h_line_color, width);
	draw_line(Point2(in_style.limit, 0), Point2(in_style.limit, height), v_line_color, width);
	const float buttons_x = get_size().width - timeline->get_buttons_width();
	draw_line(Point2(buttons_x, 0), Point2(buttons_x, height), v_line_color, width);
}

void AnimationTrackEditGroup::_draw_title(const HeaderStyle &in_style) {
	const StringName &owner = CACHED_NAME("AnimationTrackEditGroup");
	const int h_separation = get_theme_constant(CACHED_NAME("h_separation"), owner);
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const float height = get_size().height;

	Color color = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	Entity *target = root ? root->get_entity_or_null(node) : nullptr;
	if (target && EditorNode::get_singleton()->get_editor_selection()->is_selected(target)) {
		color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	}

	const Ref<Texture2D> fold_icon = _get_fold_icon();
	const Size2 fold_size = fold_icon->get_size();
	int ofs = in_style.box->get_margin(SIDE_LEFT);
	draw_texture_rect(fold_icon, Rect2(Point2(ofs, (height - fold_size.y) / 2 + in_style.v_margin_offset).round(), fold_size));

	ofs += h_separation + fold_size.x;
	draw_texture_rect(icon, Rect2(Point2(ofs, (height - icon_size.y) / 2 + in_style.v_margin_offset).round(), icon_size));

	ofs += h_separation + icon_size.x;
	const float baseline = (height - font->get_height(font_size)) / 2 + font->get_ascent(font_size) + in_style.v_margin_offset;
	draw_string(font, Point2(ofs, baseline).round(), node_name, HORIZONTAL_ALIGNMENT_LEFT, in_style.limit - ofs, font_size, color);
}

void AnimationTrackEditGroup::_draw_play_position(const HeaderStyle &in_style) {
	const int px = (-timeline->get_value() + timeline->get_play_position()) * timeline->get_zoom_scale() + in_style.limit;
	if (px < in_style.limit || px >= in_style.limit_end) {
		return;
	}
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	draw_line(Point2(px, 0), Point2(px, get_size().height), accent, Math::round(2 * EDSCALE));
}

void AnimationTrackEditGroup::_draw_folded_keys(const HeaderStyle &in_style) {
	const Ref<Animation> animation = editor->get_current_animation();
	for (const AnimationTrackEdit *track_edit : track_edits) {
		const Ref<Texture2D> &key_icon = track_edit->get_key_type_icon();
		const int track = track_edit->get_track();
		const Vector2 icon_top_left(0, (get_size().height - key_icon->get_height()) / 2);

		for (int i = 0; i < animation->track_get_key_count(track); ++i) {
			const float time_offset = animation->track_get_key_time(track, i) - timeline->get_value();
			const int x = int(time_offset * timeline->get_zoom_scale() + in_style.limit);
			if (x < in_style.limit || x > in_style.limit_end) {
				continue;
			}
			draw_texture(key_icon, icon_top_left + Vector2(x - key_icon->get_width() / 2, 0), Color(1, 1, 1, KEY_ICON_OPACITY));
		}
	}
}

void AnimationTrackEditGroup::_draw_header() {
	const HeaderStyle style = _load_header_style();
	draw_style_box(style.box, Rect2(Point2(), get_size()));
	if (hovered) {
		_draw_hover_feedback();
	}

	const AnimationTrackOverlays::TimeView view = _get_time_view(style);
	const Ref<Animation> current = editor->get_current_animation();
	const Animation &animation = *current.ptr();
	AnimationTrackOverlays::draw_unavailable_area(*this, view);
	AnimationTrackOverlays::draw_section_preview(*this, view, animation, *editor);
	AnimationTrackOverlays::draw_marker_lines(*this, view, animation, *editor);

	_draw_borders(style);
	_draw_title(style);
	_draw_play_position(style);
	if (animation.editor_is_group_folded(node_name)) {
		_draw_folded_keys(style);
	}
}

void AnimationTrackEditGroup::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		icon_size = Vector2(1, 1) * get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	} else if (in_what == NOTIFICATION_DRAW) {
		_draw_header();
	} else if (in_what == NOTIFICATION_MOUSE_EXIT && hovered) {
		hovered = false;
		queue_redraw();
	}
}

void AnimationTrackEditGroup::_toggle_fold() {
	const Ref<Animation> animation = editor->get_current_animation();
	const bool folded = !animation->editor_is_group_folded(node_name);
	animation->editor_set_group_folded(node_name, folded);

	for (AnimationTrackEdit *track_edit : track_edits) {
		track_edit->set_visible(!folded);
	}
	queue_redraw();
}

void AnimationTrackEditGroup::_press_at(const Point2 &in_pos) {
	const int left_margin = get_theme_stylebox(CACHED_NAME("header"), CACHED_NAME("AnimationTrackEditGroup"))->get_margin(SIDE_LEFT);
	const int fold_width = _get_fold_icon()->get_size().width;
	const float height = get_size().height;

	if (Rect2(0, 0, left_margin + fold_width, height).has_point(in_pos)) {
		_toggle_fold();
	} else if (Rect2(0, 0, timeline->get_name_limit(), height).has_point(in_pos)) {
		select_scene_entity(root, node);
	}
}

void AnimationTrackEditGroup::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->is_pressed() && button->get_button_index() == MouseButton::LEFT) {
		_press_at(button->get_position());
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (!motion.is_valid()) {
		return;
	}
	const bool was_hovered = hovered;
	hovered = Rect2(0, 0, timeline->get_name_limit(), get_size().height).has_point(motion->get_position());
	if (was_hovered != hovered) {
		queue_redraw();
	}
}

void AnimationTrackEditGroup::set_type_and_name(const Ref<Texture2D> &in_type_arg, const String &in_name_arg, const EntityPath &in_node_arg) {
	icon = in_type_arg;
	node_name = in_name_arg;
	node = in_node_arg;
	queue_redraw();
	update_minimum_size();
}

Size2 AnimationTrackEditGroup::get_minimum_size() const {
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const int separation = get_theme_constant(CACHED_NAME("v_separation"), CACHED_NAME("ItemList"));

	const Ref<StyleBox> &header_style = get_theme_stylebox(CACHED_NAME("header"), CACHED_NAME("AnimationTrackEditGroup"));
	const int vertical_margins = header_style->get_content_margin(SIDE_TOP) + header_style->get_content_margin(SIDE_BOTTOM);

	return Vector2(0, MAX(font->get_height(font_size), icon_size.y) + separation + vertical_margins);
}

String AnimationTrackEditGroup::get_node_name() const {
	return node_name;
}

void AnimationTrackEditGroup::set_timeline(AnimationTimelineEdit *in_timeline) {
	timeline = in_timeline;
	// Both signals only move the columns, so one redraw handler serves them.
	for (const char *signal : { "zoom_changed", "name_limit_changed" }) {
		timeline->connect(signal, member_callable(this, &AnimationTrackEditGroup::_zoom_changed));
	}
}

void AnimationTrackEditGroup::set_root(Entity *in_root) {
	root = in_root;
	queue_redraw();
}

void AnimationTrackEditGroup::set_editor(AnimationTrackEditor *in_editor_arg) {
	editor = in_editor_arg;
}

void AnimationTrackEditGroup::_zoom_changed() {
	queue_redraw();
}

AnimationTrackEditGroup::AnimationTrackEditGroup() {
	set_mouse_filter(MOUSE_FILTER_PASS);
}
