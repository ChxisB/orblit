/**************************************************************************/
/*  animation_bezier_editor_draw_rows.cpp                                 */

#include "editor/animation/animation_bezier_draw_context.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/text_line.h"

namespace {

bool all_tracks_in(const Vector<int> &in_tracks, const HashSet<int> &in_set) {
	for (const int track : in_tracks) {
		if (!in_set.has(track)) {
			return false;
		}
	}
	return true;
}

} //namespace

AnimationBezierTrackEdit::RowIconRects AnimationBezierTrackEdit::_get_row_icon_rects(const DrawContext &in_ctx, int in_row_top) const {
	// The buttons run leftward from the name column: remove, lock, visibility, solo.
	const int gap = in_ctx.h_separation;
	RowIconRects rects;

	const Ref<Texture2D> &remove = in_ctx.remove_icon;
	rects.remove = Rect2(in_ctx.limit - gap - remove->get_width(), in_row_top, remove->get_width(), remove->get_height());

	const Ref<Texture2D> &lock = in_ctx.lock_icon;
	rects.lock = Rect2(rects.remove.position.x - gap - lock->get_width(), in_row_top, lock->get_width(), lock->get_height());

	const Ref<Texture2D> &eye_icon = in_ctx.visible_icon;
	rects.visibility = Rect2(rects.lock.position.x - gap - eye_icon->get_width(), in_row_top, eye_icon->get_width(), eye_icon->get_height());

	const Ref<Texture2D> &solo = in_ctx.solo_icon;
	rects.solo = Rect2(rects.visibility.position.x - gap - solo->get_width(), in_row_top, solo->get_width(), solo->get_height());
	return rects;
}

RBMap<int, Rect2> AnimationBezierTrackEdit::_make_icon_map(const RowIconRects &in_rects) {
	RBMap<int, Rect2> icons;
	icons[REMOVE_ICON] = in_rects.remove;
	icons[LOCK_ICON] = in_rects.lock;
	icons[VISIBILITY_ICON] = in_rects.visibility;
	icons[SOLO_ICON] = in_rects.solo;
	return icons;
}

void AnimationBezierTrackEdit::_draw_row_buttons(const DrawContext &in_ctx, const RowIconRects &in_rects, bool in_locked, bool in_hidden, const Color &in_modulate) {
	// Removing is not possible in a read only animation, which the dimmed icon shows.
	draw_texture(in_ctx.remove_icon, in_rects.remove.position, read_only ? in_ctx.disabled_color : in_modulate);
	draw_texture(in_locked ? in_ctx.lock_icon : in_ctx.unlock_icon, in_rects.lock.position, in_modulate);
	draw_texture(in_hidden ? in_ctx.hidden_icon : in_ctx.visible_icon, in_rects.visibility.position, in_modulate);
	draw_texture(in_ctx.solo_icon, in_rects.solo.position, in_modulate);
}

void AnimationBezierTrackEdit::_draw_track_list(DrawContext &in_ctx) {
	for (const TrackGroup &group : _get_track_groups()) {
		_draw_node_row(in_ctx, group);
		_draw_track_rows(in_ctx, group);
	}
}

void AnimationBezierTrackEdit::_draw_node_row(DrawContext &in_ctx, const TrackGroup &in_group) {
	const EntityPath path = animation->track_get_path(in_group.tracks[0]);
	if (!root || !root->has_entity(path)) {
		return;
	}
	Entity *node = root->get_entity(path);
	if (!node) {
		return;
	}

	const int gap = in_ctx.h_separation;
	const Ref<Texture2D> node_icon = EditorNode::get_singleton()->get_object_icon(node);
	const int buttons_width = in_ctx.solo_icon->get_width() + in_ctx.visible_icon->get_width() + in_ctx.lock_icon->get_width() + in_ctx.remove_icon->get_width();
	const int name_room = in_ctx.limit - gap - (node_icon->get_width() + buttons_width) - gap * 5;

	TextLine name_line = TextLine(node->get_name(), in_ctx.font, in_ctx.font_size);
	name_line.set_width(name_room);
	const int row_height = MAX(name_line.get_size().y, node_icon->get_height());

	draw_texture(node_icon, Point2(gap, in_ctx.row_top + int(row_height - node_icon->get_height()) / 2.0));
	in_ctx.margin = node_icon->get_width();

	const Vector2 name_pos = Point2(gap + node_icon->get_width() + gap, in_ctx.row_top).floor();
	name_line.draw(get_canvas_item(), name_pos, in_ctx.text_color);

	const RowIconRects rects = _get_row_icon_rects(in_ctx, in_ctx.row_top);
	_draw_row_buttons(in_ctx, rects, all_tracks_in(in_group.tracks, locked_tracks), all_tracks_in(in_group.tracks, hidden_tracks), Color(1, 1, 1, 1));
	node_icons[in_group.base_path.trim_suffix(":")] = _make_icon_map(rects);

	in_ctx.row_top += row_height + in_ctx.v_separation;
	track_v_scroll_max += row_height + in_ctx.v_separation;
}

void AnimationBezierTrackEdit::_draw_track_rows(DrawContext &in_ctx, const TrackGroup &in_group) {
	Ref<Font> row_font = in_ctx.font;
	int row_font_size = in_ctx.font_size;
	if (GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols")) {
		row_font = in_ctx.symbol_font;
		row_font_size = in_ctx.symbol_font_size;
	}

	const int gap = in_ctx.h_separation;
	const float buttons_width = in_ctx.remove_icon->get_width() + in_ctx.lock_icon->get_width() + in_ctx.visible_icon->get_width() + in_ctx.solo_icon->get_width() + gap * 3;
	const Color button_tint(1, 1, 1, 0.75);

	for (const int track : in_group.tracks) {
		const String subpath = String(animation->track_get_path(track)).replace_first(in_group.base_path, "");

		TextLine name_line = TextLine(subpath, row_font, row_font_size);
		name_line.set_width(in_ctx.limit - in_ctx.margin - buttons_width - gap * 2);
		const float line_height = name_line.get_size().y;

		const RowIconRects rects = _get_row_icon_rects(in_ctx, in_ctx.row_top);
		const Rect2 row_rect(in_ctx.margin, in_ctx.row_top, rects.solo.position.x - gap - in_ctx.solo_icon->get_width(), line_height + in_ctx.v_separation);

		const float hue = AnimationBezierRules::get_track_hue(subpath);
		const bool locked = locked_tracks.has(track);
		if (track != selected_track) {
			Color swatch;
			swatch.set_hsv(hue, locked ? 0 : 0.2, locked ? 0.4 : 0.8);
			swatch.a = 0.5;
			draw_rect(Rect2(0, in_ctx.row_top, in_ctx.margin - gap, line_height * 0.8), swatch);
			in_ctx.subtrack_colors[track] = swatch;
			subtracks[track] = row_rect;
		} else {
			draw_rect(row_rect, in_ctx.track_focus_color);
			in_ctx.selected_track_color.set_hsv(hue, locked ? 0.0 : 0.8, locked ? 0.4 : 0.8);
		}

		Color name_tint = in_ctx.text_color;
		name_tint.a *= 0.7;
		name_line.draw(get_canvas_item(), Point2(in_ctx.margin + gap, in_ctx.row_top), name_tint);

		_draw_row_buttons(in_ctx, rects, locked, hidden_tracks.has(track), button_tint);
		subtrack_icons[track] = _make_icon_map(rects);

		in_ctx.row_top += line_height + in_ctx.v_separation;
		track_v_scroll_max += line_height + in_ctx.v_separation;
	}
}
