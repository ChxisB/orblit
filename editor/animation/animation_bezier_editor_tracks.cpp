/**************************************************************************/
/*  animation_bezier_editor_tracks.cpp                                    */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/editor_node.h"

namespace {

bool is_node_selected(Entity *in_node) {
	return in_node && EditorNode::get_singleton()->get_editor_selection()->is_selected(in_node);
}

} //namespace

bool AnimationBezierTrackEdit::_is_track_displayed(int in_track_index) {
	if (animation->track_get_type(in_track_index) != Animation::TrackType::TYPE_BEZIER) {
		return false;
	}
	if (!is_filtered) {
		return true;
	}

	// A track whose node is not in the scene cannot be filtered by selection.
	const String path = String(animation->track_get_path(in_track_index));
	if (!root || !root->has_entity(path)) {
		return true;
	}
	return is_node_selected(root->get_entity(path));
}

bool AnimationBezierTrackEdit::_is_track_curves_displayed(int in_track_index) {
	return _is_track_displayed(in_track_index) && !hidden_tracks.has(in_track_index);
}

Vector<AnimationBezierTrackEdit::TrackGroup> AnimationBezierTrackEdit::_get_track_groups() {
	Vector<TrackGroup> groups;

	for (int track = 0; track < animation->get_track_count(); track++) {
		if (!_is_track_displayed(track)) {
			continue;
		}

		// The node part of the path runs up to and including the colon.
		String base_path = String(animation->track_get_path(track));
		const int colon = base_path.find_char(':');
		if (colon != -1) {
			base_path = base_path.substr(0, colon + 1);
		}

		int group_index = 0;
		while (group_index < groups.size() && groups[group_index].base_path != base_path) {
			group_index++;
		}
		if (group_index == groups.size()) {
			TrackGroup group;
			group.base_path = base_path;
			groups.push_back(group);
		}
		groups.write[group_index].tracks.push_back(track);
	}
	return groups;
}

Vector<int> AnimationBezierTrackEdit::_find_tracks_on_path(const String &in_path) const {
	Vector<int> found;
	for (int track = 0; track < animation->get_track_count(); track++) {
		if (animation->track_get_path(track).get_concatenated_names() == in_path) {
			found.push_back(track);
		}
	}
	return found;
}

void AnimationBezierTrackEdit::_select_first_track_of_selected_node() {
	for (int track = 0; track < animation->get_track_count(); track++) {
		if (animation->track_get_type(track) != Animation::TrackType::TYPE_BEZIER) {
			continue;
		}

		const String path = String(animation->track_get_path(track));
		if (root->has_entity(path) && is_node_selected(root->get_entity(path))) {
			set_animation_and_track(animation, track, read_only);
			return;
		}
	}
}

void AnimationBezierTrackEdit::set_filtered(bool in_filtered) {
	is_filtered = in_filtered;
	if (animation.is_null()) {
		return;
	}

	const String selected_path = String(animation->track_get_path(selected_track));
	if (is_filtered && root && root->has_entity(selected_path) && !is_node_selected(root->get_entity(selected_path))) {
		_select_first_track_of_selected_node();
	}
	queue_redraw();
}

void AnimationBezierTrackEdit::auto_fit_vertically() {
	AnimationBezierRules::KeyExtents extents;
	int fitted_tracks = 0;

	for (int track = 0; track < animation->get_track_count(); track++) {
		if (!_is_track_curves_displayed(track) || locked_tracks.has(track)) {
			continue;
		}

		for (int key = 0; key < animation->track_get_key_count(track); key++) {
			// The handles count too, so a curve that swings wide is not cut off.
			const real_t value = animation->bezier_track_get_key_value(track, key);
			extents.include_value(value);
			extents.include_value(value + animation->bezier_track_get_key_in_handle(track, key).y);
			extents.include_value(value + animation->bezier_track_get_key_out_handle(track, key).y);
		}
		fitted_tracks++;
	}

	// Without a visible track there is nothing to fit to, so the zoom stays.
	if (fitted_tracks == 0) {
		return;
	}
	if (Math::is_finite(extents.min_value) && Math::is_finite(extents.max_value)) {
		_zoom_vertically(extents.min_value, extents.max_value);
		queue_redraw();
	}
}

void AnimationBezierTrackEdit::_zoom_vertically(real_t in_minimum_value, real_t in_maximum_value) {
	const float area_height = get_size().height - timeline->get_size().height;
	const AnimationBezierRules::VerticalFit fit = AnimationBezierRules::get_vertical_fit(in_minimum_value, in_maximum_value, area_height);

	timeline_v_scroll = fit.scroll;
	if (fit.changes_zoom) {
		timeline_v_zoom = fit.zoom;
	}
}

void AnimationBezierTrackEdit::_update_locked_tracks_after(int in_track) {
	locked_tracks = AnimationBezierRules::get_indices_after_removal(locked_tracks, in_track);
}

void AnimationBezierTrackEdit::_update_hidden_tracks_after(int in_track) {
	hidden_tracks = AnimationBezierRules::get_indices_after_removal(hidden_tracks, in_track);
}

bool AnimationBezierTrackEdit::_select_first_bezier_track_outside(const HashSet<int> &in_excluded) {
	for (int track = 0; track < animation->get_track_count(); track++) {
		if (!in_excluded.has(track) && animation->track_get_type(track) == Animation::TrackType::TYPE_BEZIER) {
			set_animation_and_track(animation, track, read_only);
			return true;
		}
	}
	return false;
}

bool AnimationBezierTrackEdit::_lock_track(int in_track) {
	locked_tracks.insert(in_track);
	// The edited track must not stay locked, so the edit moves on.
	return selected_track == in_track && _select_first_bezier_track_outside(locked_tracks);
}

bool AnimationBezierTrackEdit::_unlock_track(int in_track) {
	return locked_tracks.erase(in_track);
}

bool AnimationBezierTrackEdit::_hide_track(int in_track) {
	hidden_tracks.insert(in_track);
	return selected_track == in_track && _select_first_bezier_track_outside(hidden_tracks);
}

bool AnimationBezierTrackEdit::_show_track(int in_track) {
	return hidden_tracks.erase(in_track);
}
