/**************************************************************************/
/*  animation_track_editor_notifications.cpp                              */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/animation/tween.h"
#include "scene/ui/option_button.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/view_panner.h"

namespace {

struct IdText {
	int id;
	String text;
};

void set_item_texts(OptionButton *in_options, std::initializer_list<IdText> in_items) {
	for (const IdText &item : in_items) {
		in_options->set_item_text(in_options->get_item_index(item.id), item.text);
	}
}

} //namespace

void AnimationTrackEditor::_apply_panning_settings() {
	const int scheme = GET_EDITOR_SETTING("editors/panning/animation_editors_panning_scheme");
	panner->setup((ViewPanner::ControlScheme)scheme, ED_GET_SHORTCUT("canvas_item_editor/pan_view"), bool(GET_EDITOR_SETTING("editors/panning/simple_panning")));
	panner->setup_warped_panning(this, GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
}

void AnimationTrackEditor::_apply_button_icons() {
	struct ButtonIcon {
		Button *button;
		const char *icon;
	};
	const ButtonIcon icons[] = {
		{ add_animation_player, "Add" },
		{ bezier_edit_icon, "EditBezier" },
		{ snap_timeline, "SnapTimeline" },
		{ snap_keys, "SnapKeys" },
		{ insert_at_current_time, "InsertAtCurrentTime" },
		{ fps_compat, "FPS" },
		{ view_group, view_group->is_pressed() ? "AnimationTrackList" : "AnimationTrackGroup" },
		{ function_name_toggler, "MemberMethod" },
		{ selected_filter, "AnimationFilter" },
		{ alphabetic_sorting, "Sort" },
		{ imported_anim_warning, "NodeWarning" },
		{ dummy_player_warning, "NodeWarning" },
		{ inactive_player_warning, "NodeWarning" },
		{ auto_fit, "AnimationAutoFit" },
		{ auto_fit_bezier, "AnimationAutoFitBezier" },
	};
	for (const ButtonIcon &entry : icons) {
		entry.button->set_button_icon(get_editor_theme_icon(StringName(entry.icon)));
	}
	zoom_icon->set_texture(get_editor_theme_icon(CACHED_NAME("Zoom")));

	PopupMenu *menu = edit->get_popup();
	menu->set_item_icon(menu->get_item_index(EDIT_ADD_RESET_KEY), get_editor_theme_icon(CACHED_NAME("MoveUp")));
	menu->set_item_icon(menu->get_item_index(EDIT_APPLY_RESET), get_editor_theme_icon(CACHED_NAME("Reload")));

	const struct {
		Animation::HandleMode mode;
		const char *icon;
	} handle_icons[] = {
		{ Animation::HANDLE_MODE_FREE, "BezierHandlesFree" },
		{ Animation::HANDLE_MODE_LINEAR, "BezierHandlesLinear" },
		{ Animation::HANDLE_MODE_BALANCED, "BezierHandlesBalanced" },
		{ Animation::HANDLE_MODE_MIRRORED, "BezierHandlesMirror" },
	};
	for (const auto &handle : handle_icons) {
		bezier_key_mode->set_item_icon(bezier_key_mode->get_item_index(handle.mode), get_editor_theme_icon(StringName(handle.icon)));
	}
}

void AnimationTrackEditor::_apply_theme() {
	_apply_button_icons();

	const StringName theme_type = CACHED_NAME("AnimationTrackEditor");
	timeline_vbox->add_theme_constant_override("separation", get_theme_constant(CACHED_NAME("timeline_v_separation"), theme_type));
	track_vbox->add_theme_constant_override("separation", get_theme_constant(CACHED_NAME("track_v_separation"), theme_type));
	function_name_toggler->add_theme_color_override("icon_pressed_color", get_theme_color("icon_disabled_color", EditorStringName(Editor)));
	_update_timeline_margins();
}

void AnimationTrackEditor::_apply_translations() {
	set_item_texts(bezier_key_mode, {
											{ Animation::HANDLE_MODE_FREE, TTR("Free", "Bezier Handle Mode") },
											{ Animation::HANDLE_MODE_LINEAR, TTR("Linear", "Bezier Handle Mode") },
											{ Animation::HANDLE_MODE_BALANCED, TTR("Balanced", "Bezier Handle Mode") },
											{ Animation::HANDLE_MODE_MIRRORED, TTR("Mirrored", "Bezier Handle Mode") },
									});
	bezier_key_mode->set_tooltip_text(TTR("Bezier Default Mode") + "\n" + TTR("Set the default handle mode of new bezier keys."));

	// The Sine entry gets no text here.
	set_item_texts(transition_selection, {
												 { Tween::TRANS_LINEAR, TTR("Linear", "Transition Type") },
												 { Tween::TRANS_QUINT, TTR("Quint", "Transition Type") },
												 { Tween::TRANS_QUART, TTR("Quart", "Transition Type") },
												 { Tween::TRANS_QUAD, TTR("Quad", "Transition Type") },
												 { Tween::TRANS_EXPO, TTR("Expo", "Transition Type") },
												 { Tween::TRANS_ELASTIC, TTR("Elastic", "Transition Type") },
												 { Tween::TRANS_CUBIC, TTR("Cubic", "Transition Type") },
												 { Tween::TRANS_CIRC, TTR("Circ", "Transition Type") },
												 { Tween::TRANS_BOUNCE, TTR("Bounce", "Transition Type") },
												 { Tween::TRANS_BACK, TTR("Back", "Transition Type") },
												 { Tween::TRANS_SPRING, TTR("Spring", "Transition Type") },
										 });
	set_item_texts(ease_selection, {
										   { Tween::EASE_IN, TTR("Ease In", "Ease Type") },
										   { Tween::EASE_OUT, TTR("Ease Out", "Ease Type") },
										   { Tween::EASE_IN_OUT, TTR("Ease In-Out", "Ease Type") },
										   { Tween::EASE_OUT_IN, TTR("Ease Out-In", "Ease Type") },
								   });
	_update_nearest_fps_label();
}

void AnimationTrackEditor::_connect_editor_signals() {
	EditorNode *editor_node = EditorNode::get_singleton();
	Entity *scene_root = editor_node->get_scene_root();
	scene_root->connect("child_entered_stage", member_callable(this, &AnimationTrackEditor::_root_node_changed).bind(false));
	scene_root->connect("child_exiting_stage", member_callable(this, &AnimationTrackEditor::_root_node_changed).bind(true));

	editor_node->connect("scene_changed", member_callable(this, &AnimationTrackEditor::_scene_changed));
	editor_node->get_editor_selection()->connect("selection_changed", member_callable(this, &AnimationTrackEditor::_selection_changed));
}

void AnimationTrackEditor::_notification(int in_what) {
	switch (in_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/panning")) {
				_apply_panning_settings();
			}
			break;
		case NOTIFICATION_THEME_CHANGED:
			_apply_theme();
			break;
		case NOTIFICATION_START:
			_connect_editor_signals();
			_apply_panning_settings();
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			update_keying();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			_apply_translations();
			break;
	}
}
