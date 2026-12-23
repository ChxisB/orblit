/**************************************************************************/
/*  animation_track_editor_setup.cpp                                      */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/animation/animation_track_editor_plugins.h"
#include "editor/editor_node.h"
#include "editor/scene/stage_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/animation/tween.h"
#include "scene/stage/window.h"
#include "scene/ui/check_box.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/slider.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/view_panner.h"

namespace {

Button *make_flat_button(const char *in_tooltip, bool in_toggle) {
	Button *button = heap_new(Button);
	button->set_flat(true);
	if (in_toggle) {
		button->set_toggle_mode(true);
	}
	if (in_tooltip) {
		button->set_tooltip_text(in_tooltip);
	}
	return button;
}

// A button of the status row. It stays hidden until its warning applies.
template <typename Owner, typename Method>
Button *make_warning_button(const char *in_text, const char *in_tooltip, Owner *in_owner, Method in_method) {
	Button *button = heap_new(Button);
	button->hide();
	button->set_text(in_text);
	button->set_tooltip_text(in_tooltip);
	button->connect(SCENE_NAME(pressed), member_callable(in_owner, in_method));
	return button;
}

SpinBox *make_spin_box(double in_min, double in_max, double in_step, const char *in_accessibility_name) {
	SpinBox *box = heap_new(SpinBox);
	box->set_min(in_min);
	box->set_max(in_max);
	box->set_step(in_step);
	box->set_accessibility_name(in_accessibility_name);
	return box;
}

CheckBox *make_check_box(const char *in_text, bool in_pressed) {
	CheckBox *box = heap_new(CheckBox);
	box->set_text(in_text);
	box->set_pressed(in_pressed);
	return box;
}

// The row label next to the box already names it, so the box only needs the accessibility name.
CheckBox *make_bake_option(const char *in_accessibility_name) {
	CheckBox *box = heap_new(CheckBox);
	box->set_accessibility_name(in_accessibility_name);
	box->set_pressed(true);
	return box;
}

OptionButton *make_option_button(const char *in_accessibility_name) {
	OptionButton *options = heap_new(OptionButton);
	options->set_accessibility_name(in_accessibility_name);
	// The item names are translated with a context, so the button must not translate them again.
	options->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	return options;
}

GridContainer *make_two_column_grid(Window *in_dialog) {
	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(2);
	in_dialog->add_child(grid);
	return grid;
}

void add_labelled(GridContainer *in_grid, const char *in_label, Control *in_control) {
	in_grid->add_child(heap_new(Label(in_label)));
	in_grid->add_child(in_control);
}

Button *make_fit_button(const char *in_accessibility_name, const Ref<Shortcut> &in_shortcut, bool in_visible) {
	Button *button = heap_new(Button);
	button->set_flat(true);
	button->set_visible(in_visible);
	button->set_shortcut(in_shortcut);
	button->set_accessibility_name(in_accessibility_name);
	return button;
}

} //namespace

void AnimationTrackEditor::_build_main_panel() {
	MarginContainer *margin = heap_new(MarginContainer);
	margin->set_theme_type_variation("NoBorderAnimation");
	margin->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(margin);

	PanelContainer *main_panel = heap_new(PanelContainer);
	// The panel takes focus so that the shortcuts work while a track row has none.
	main_panel->set_focus_mode(FOCUS_ALL);
	main_panel->set_theme_type_variation("AnimationTrackPanel");
	margin->add_child(main_panel);

	HBoxContainer *timeline_scroll = heap_new(HBoxContainer);
	main_panel->add_child(timeline_scroll);
	timeline_scroll->set_v_size_flags(SIZE_EXPAND_FILL);

	timeline_vbox = heap_new(VBoxContainer);
	timeline_scroll->add_child(timeline_vbox);
	timeline_vbox->set_v_size_flags(SIZE_EXPAND_FILL);
	timeline_vbox->set_h_size_flags(SIZE_EXPAND_FILL);

	info_message_vbox = heap_new(VBoxContainer);
	main_panel->add_child(info_message_vbox);
	info_message_vbox->set_alignment(AlignmentMode::ALIGNMENT_CENTER);
	info_message_vbox->set_v_size_flags(SIZE_EXPAND_FILL);
	info_message_vbox->set_h_size_flags(SIZE_EXPAND_FILL);

	info_message = heap_new(Label);
	info_message_vbox->add_child(info_message);
	info_message->set_focus_mode(FOCUS_ACCESSIBILITY);
	info_message->set_text(TTRC("Select an AnimationPlayer node to create and edit animations."));
	info_message->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	info_message->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	info_message->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	info_message->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	info_message->set_anchors_and_offsets_preset(PRESET_FULL_RECT, PRESET_MODE_KEEP_SIZE, 8 * EDSCALE);

	add_animation_player = heap_new(Button);
	info_message_vbox->add_child(add_animation_player);
	add_animation_player->set_text(TTRC("Add AnimationPlayer"));
	add_animation_player->set_tooltip_text(TTRC("Add a new AnimationPlayer node to the scene."));
	add_animation_player->set_h_size_flags(SIZE_SHRINK_CENTER);
	add_animation_player->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_add_animation_player));
}

void AnimationTrackEditor::_build_timeline() {
	timeline_mc = heap_new(MarginContainer);
	timeline_mc->set_h_size_flags(SIZE_EXPAND_FILL);
	timeline_vbox->add_child(timeline_mc);

	timeline = heap_new(AnimationTimelineEdit);
	timeline_mc->add_child(timeline);
	timeline->set_editor(this);
	timeline->connect("timeline_changed", member_callable(this, &AnimationTrackEditor::_timeline_changed));
	timeline->connect("name_limit_changed", member_callable(this, &AnimationTrackEditor::_name_limit_changed));
	timeline->connect("track_added", member_callable(this, &AnimationTrackEditor::_add_track));
	timeline->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationTrackEditor::_timeline_value_changed));
	timeline->connect("length_changed", member_callable(this, &AnimationTrackEditor::_update_length));
	timeline->connect("filter_changed", member_callable(this, &AnimationTrackEditor::_update_tracks));

	panner.instantiate();
	panner->set_scroll_zoom_factor(AnimationTimelineEdit::SCROLL_ZOOM_FACTOR_IN);
	panner->set_callbacks(member_callable(this, &AnimationTrackEditor::_pan_callback), member_callable(this, &AnimationTrackEditor::_zoom_callback));
}

void AnimationTrackEditor::_build_curve_and_marker_views() {
	box_selection_container = heap_new(Control);
	box_selection_container->set_v_size_flags(SIZE_EXPAND_FILL);
	box_selection_container->set_clip_contents(true);
	timeline_vbox->add_child(box_selection_container);

	bezier_mc = heap_new(MarginContainer);
	bezier_mc->set_v_size_flags(SIZE_EXPAND_FILL);
	bezier_mc->set_theme_type_variation("AnimationBezierMargin");
	timeline_vbox->add_child(bezier_mc);
	bezier_mc->hide();

	bezier_edit = heap_new(AnimationBezierTrackEdit);
	bezier_mc->add_child(bezier_edit);
	bezier_edit->set_editor(this);
	bezier_edit->set_timeline(timeline);
	bezier_edit->connect("timeline_changed", member_callable(this, &AnimationTrackEditor::_timeline_changed));

	// The markers draw on the timeline ruler, one level below its control.
	Entity *ruler = timeline->get_child(0);
	marker_edit = heap_new(AnimationMarkerEdit);
	ruler->add_child(marker_edit);
	// Without this the play position is drawn in the wrong place after some resizes.
	ruler->connect(SCENE_NAME(resized), member_callable(marker_edit, &AnimationMarkerEdit::update_play_position));
	marker_edit->set_editor(this);
	marker_edit->set_timeline(timeline);
	marker_edit->set_anchors_and_offsets_preset(Control::LayoutPreset::PRESET_FULL_RECT);
	marker_edit->set_z_index(1);
	marker_edit->connect(SCENE_NAME(draw), member_callable(this, &AnimationTrackEditor::_redraw_groups));
	marker_edit->connect(SCENE_NAME(draw), member_callable(this, &AnimationTrackEditor::_redraw_tracks));
	marker_edit->connect(SCENE_NAME(draw), member_callable((CanvasItem *)bezier_edit, &CanvasItem::queue_redraw));
}

void AnimationTrackEditor::_build_track_scroll() {
	scroll = heap_new(ScrollContainer);
	scroll->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	box_selection_container->add_child(scroll);
	scroll->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	scroll->set_focus_mode(FOCUS_CLICK);
	scroll->connect(SCENE_NAME(gui_input), member_callable(this, &AnimationTrackEditor::_scroll_input));
	scroll->connect(SCENE_NAME(focus_exited), member_callable(panner.ptr(), &ViewPanner::release_pan_key));

	// The margins are read after the scrollbar theme has changed, which is why this waits a frame.
	scroll->connect(SCENE_NAME(theme_changed), member_callable(this, &AnimationTrackEditor::_update_timeline_margins), CONNECT_DEFERRED);
	ScrollBar *v_bar = scroll->get_v_scroll_bar();
	v_bar->connect(SCENE_NAME(visibility_changed), member_callable(this, &AnimationTrackEditor::_update_timeline_margins));
	v_bar->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationTrackEditor::_v_scroll_changed));
	scroll->get_h_scroll_bar()->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationTrackEditor::_h_scroll_changed));

	timeline_vbox->set_custom_minimum_size(Size2(0, 150) * EDSCALE);

	hscroll = heap_new(HScrollBar);
	hscroll->share(timeline);
	hscroll->hide();
	hscroll->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationTrackEditor::_update_scroll));
	timeline_vbox->add_child(hscroll);
	timeline->set_hscroll(hscroll);

	MarginContainer *rows_margin = heap_new(MarginContainer);
	rows_margin->set_h_size_flags(SIZE_EXPAND_FILL);
	rows_margin->set_theme_type_variation("AnimationTrackMargins");
	scroll->add_child(rows_margin);

	track_vbox = heap_new(VBoxContainer);
	rows_margin->add_child(track_vbox);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
}

void AnimationTrackEditor::_build_status_row(HFlowContainer *in_bar) {
	imported_anim_warning = make_warning_button(TTRC("Imported Animation"), TTRC("Warning: Editing imported animation"), this, &AnimationTrackEditor::_show_imported_anim_warning);
	in_bar->add_child(imported_anim_warning);
	dummy_player_warning = make_warning_button(TTRC("Dummy Player"), TTRC("Warning: Editing dummy AnimationPlayer"), this, &AnimationTrackEditor::_show_dummy_player_warning);
	in_bar->add_child(dummy_player_warning);
	inactive_player_warning = make_warning_button(TTRC("Inactive Player"), TTRC("Warning: AnimationPlayer is inactive"), this, &AnimationTrackEditor::_show_inactive_player_warning);
	in_bar->add_child(inactive_player_warning);

	Control *spacer = heap_new(Control);
	spacer->set_mouse_filter(MOUSE_FILTER_PASS);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	in_bar->add_child(spacer);

	// The item names are filled in when the translation changes.
	bezier_key_mode = make_option_button(TTRC("Bezier Default Mode"));
	for (const int mode : { Animation::HANDLE_MODE_FREE, Animation::HANDLE_MODE_LINEAR, Animation::HANDLE_MODE_BALANCED, Animation::HANDLE_MODE_MIRRORED }) {
		bezier_key_mode->add_item(String(), mode);
	}
	bezier_key_mode->select(Animation::HANDLE_MODE_BALANCED);
	in_bar->add_child(bezier_key_mode);
}

void AnimationTrackEditor::_build_view_tools(HFlowContainer *in_bar) {
	HBoxContainer *tools = heap_new(HBoxContainer);
	in_bar->add_child(tools);
	tools->add_child(heap_new(VSeparator));

	bezier_edit_icon = make_flat_button(TTRC("Toggle between the bezier curve editor and track editor."), true);
	bezier_edit_icon->set_disabled(true);
	bezier_edit_icon->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_toggle_bezier_edit));
	tools->add_child(bezier_edit_icon);

	function_name_toggler = make_flat_button(TTRC("Toggle function names in the track editor."), true);
	function_name_toggler->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_toggle_function_names));
	function_name_toggler->set_shortcut(ED_SHORTCUT("animation_editor/toggle_function_names", TTRC("Toggle method names")));
	function_name_toggler->set_shortcut_in_tooltip(false);
	tools->add_child(function_name_toggler);

	// The filter and the grouping both rebuild the rows, so they share a handler.
	selected_filter = make_flat_button(TTRC("Only show tracks from nodes selected in tree."), true);
	selected_filter->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_view_group_toggle));
	tools->add_child(selected_filter);

	alphabetic_sorting = make_flat_button(TTRC("Sort tracks/groups alphabetically.\nIf disabled, tracks are shown in the order they are added and can be reordered using drag-and-drop."), true);
	alphabetic_sorting->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_update_tracks));
	tools->add_child(alphabetic_sorting);

	view_group = make_flat_button(TTRC("Group tracks by node or display them as plain list."), true);
	view_group->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_view_group_toggle));
	tools->add_child(view_group);

	insert_at_current_time = make_flat_button(TTRC("Insert at current time."), true);
	tools->add_child(insert_at_current_time);
	insert_at_current_time->set_disabled(true);
	insert_at_current_time->set_pressed(GET_EDITOR_SETTING("editors/animation/insert_at_current_time"));
}

void AnimationTrackEditor::_build_snap_tools(HFlowContainer *in_bar) {
	EditorSettings *settings = EditorSettings::get_singleton();

	HBoxContainer *snap_box = heap_new(HBoxContainer);
	in_bar->add_child(snap_box);
	snap_box->add_child(heap_new(VSeparator));

	// Both snap toggles remember their state per project. The handler runs only for later changes.
	snap_timeline = make_flat_button(TTRC("Apply snapping to timeline cursor."), true);
	snap_timeline->set_disabled(true);
	snap_timeline->set_pressed(settings->get_project_metadata("animation_track_editor", "snap_timeline", false));
	snap_box->add_child(snap_timeline);
	snap_timeline->connect(SCENE_NAME(toggled), member_callable(this, &AnimationTrackEditor::_store_snap_states).unbind(1));

	snap_keys = make_flat_button(TTRC("Apply snapping to selected key(s)."), true);
	snap_keys->set_disabled(true);
	snap_keys->set_pressed(settings->get_project_metadata("animation_track_editor", "snap_keys", true));
	snap_box->add_child(snap_keys);
	snap_keys->connect(SCENE_NAME(toggled), member_callable(this, &AnimationTrackEditor::_store_snap_states).unbind(1));

	fps_compat = make_flat_button(TTRC("Apply snapping to the nearest integer FPS."), true);
	snap_box->add_child(fps_compat);
	fps_compat->set_disabled(true);
	fps_compat->set_pressed(true);
	fps_compat->connect(SCENE_NAME(toggled), member_callable(this, &AnimationTrackEditor::_update_fps_compat_mode));

	HBoxContainer *step_box = heap_new(HBoxContainer);
	in_bar->add_child(step_box);

	nearest_fps_label = heap_new(Label);
	nearest_fps_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	nearest_fps_label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	step_box->add_child(nearest_fps_label);

	step = heap_new(EditorSpinSlider);
	step->set_min(0);
	step->set_max(1000000);
	step->set_step(SECOND_DECIMAL);
	step->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	step->set_custom_minimum_size(Size2(100, 0) * EDSCALE);
	step->set_tooltip_text(TTRC("Animation step value."));
	step->set_accessibility_name(TTRC("Animation step value."));
	step_box->add_child(step);
	step->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationTrackEditor::_update_step));
	step->set_read_only(true);

	snap_mode = heap_new(OptionButton);
	snap_mode->add_item(TTRC("Seconds"));
	snap_mode->add_item(TTRC("FPS"));
	snap_mode->set_accessibility_name(TTRC("Snap Mode"));
	snap_mode->set_disabled(true);
	step_box->add_child(snap_mode);
	snap_mode->connect(SCENE_NAME(item_selected), member_callable(this, &AnimationTrackEditor::_snap_mode_changed));
}

void AnimationTrackEditor::_build_zoom_tools(HFlowContainer *in_bar) {
	HBoxContainer *zoom_box = heap_new(HBoxContainer);
	in_bar->add_child(zoom_box);
	zoom_box->add_child(heap_new(VSeparator));

	zoom_icon = heap_new(TextureRect);
	zoom_icon->set_v_size_flags(SIZE_SHRINK_CENTER);
	zoom_box->add_child(zoom_icon);

	zoom = heap_new(HSlider);
	zoom->set_step(0.01);
	zoom->set_min(0.0);
	zoom->set_max(2.0);
	zoom->set_value(1.0);
	zoom->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	zoom->set_v_size_flags(SIZE_SHRINK_CENTER);
	zoom->set_accessibility_name(TTRC("Zoom"));
	zoom_box->add_child(zoom);
	timeline->set_zoom(zoom);

	// Both fit buttons answer to the same key. Only one of them shows at a time.
	const Ref<Shortcut> fit_shortcut = ED_SHORTCUT("animation_editor/auto_fit", TTRC("Fit to panel"), KeyModifierMask::ALT | Key::F);

	auto_fit = make_fit_button(TTRC("Auto Fit"), fit_shortcut, true);
	auto_fit->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_auto_fit));
	zoom_box->add_child(auto_fit);

	auto_fit_bezier = make_fit_button(TTRC("Auto Fit Bezier"), fit_shortcut, false);
	auto_fit_bezier->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_auto_fit_bezier));
	in_bar->add_child(auto_fit_bezier);
}

void AnimationTrackEditor::_add_track_menu_items(PopupMenu *in_menu) {
	in_menu->add_item(TTRC("Copy Tracks..."), EDIT_COPY_TRACKS);
	in_menu->add_item(TTRC("Paste Tracks"), EDIT_PASTE_TRACKS);
	in_menu->add_separator();
	in_menu->add_item(TTRC("Scale Selection..."), EDIT_SCALE_SELECTION);
	in_menu->add_item(TTRC("Scale From Cursor..."), EDIT_SCALE_FROM_CURSOR);
	in_menu->add_separator();
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/set_start_offset", TTRC("Set Start Offset (Audio)"), KeyModifierMask::CMD_OR_CTRL | Key::BRACKETLEFT), EDIT_SET_START_OFFSET);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/set_end_offset", TTRC("Set End Offset (Audio)"), KeyModifierMask::CMD_OR_CTRL | Key::BRACKETRIGHT), EDIT_SET_END_OFFSET);
	in_menu->add_separator();
	in_menu->add_item(TTRC("Make Easing Selection..."), EDIT_EASE_SELECTION);
	in_menu->add_separator();
}

void AnimationTrackEditor::_add_key_menu_items(PopupMenu *in_menu) {
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/duplicate_selected_keys", TTRC("Duplicate Selected Keys"), KeyModifierMask::CMD_OR_CTRL | Key::D), EDIT_DUPLICATE_SELECTED_KEYS);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/cut_selected_keys", TTRC("Cut Selected Keys"), KeyModifierMask::CMD_OR_CTRL | Key::X), EDIT_CUT_KEYS);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/copy_selected_keys", TTRC("Copy Selected Keys"), KeyModifierMask::CMD_OR_CTRL | Key::C), EDIT_COPY_KEYS);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/paste_keys", TTRC("Paste Keys"), KeyModifierMask::CMD_OR_CTRL | Key::V), EDIT_PASTE_KEYS);
	in_menu->add_separator();
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/move_first_selected_key_to_cursor", TTRC("Move First Selected Key to Cursor"), Key::BRACKETLEFT), EDIT_MOVE_FIRST_SELECTED_KEY_TO_CURSOR);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/move_last_selected_key_to_cursor", TTRC("Move Last Selected Key to Cursor"), Key::BRACKETRIGHT), EDIT_MOVE_LAST_SELECTED_KEY_TO_CURSOR);
	in_menu->add_separator();
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/delete_selection", TTRC("Delete Selection"), Key::KEY_DELETE), EDIT_DELETE_SELECTION);
	in_menu->add_separator();
}

void AnimationTrackEditor::_add_navigation_menu_items(PopupMenu *in_menu) {
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/goto_next_step", TTRC("Go to Next Step"), KeyModifierMask::CMD_OR_CTRL | Key::RIGHT), EDIT_GOTO_NEXT_STEP);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/goto_prev_step", TTRC("Go to Previous Step"), KeyModifierMask::CMD_OR_CTRL | Key::LEFT), EDIT_GOTO_PREV_STEP);
	in_menu->add_separator();
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/go_to_next_keyframe", TTRC("Go to Next Keyframe"), KeyModifierMask::SHIFT | KeyModifierMask::ALT | Key::D), EDIT_GOTO_NEXT_KEYFRAME);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/go_to_previous_keyframe", TTRC("Go to Previous Keyframe"), KeyModifierMask::SHIFT | KeyModifierMask::ALT | Key::A), EDIT_GOTO_PREV_KEYFRAME);
	in_menu->add_separator();
}

void AnimationTrackEditor::_add_animation_menu_items(PopupMenu *in_menu) {
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/add_reset_value", TTRC("Add tracks to RESET")), EDIT_ADD_RESET_KEY);
	in_menu->add_shortcut(ED_SHORTCUT("animation_editor/apply_reset", TTRC("Apply RESET")), EDIT_APPLY_RESET);
	in_menu->add_separator();
	in_menu->add_item(TTRC("Bake Animation..."), EDIT_BAKE_ANIMATION);
	in_menu->add_item(TTRC("Optimize Animation (no undo)..."), EDIT_OPTIMIZE_ANIMATION);
	in_menu->add_item(TTRC("Clean-Up Animation (no undo)..."), EDIT_CLEAN_UP_ANIMATION);
}

void AnimationTrackEditor::_build_edit_menu() {
	edit = heap_new(MenuButton);
	edit->set_shortcut_context(this);
	edit->set_text(TTRC("Edit"));
	edit->set_flat(false);
	edit->set_disabled(true);
	edit->set_tooltip_text(TTRC("Animation properties."));
	edit->set_accessibility_name(TTRC("Animation properties."));

	PopupMenu *menu = edit->get_popup();
	_add_track_menu_items(menu);
	_add_key_menu_items(menu);
	_add_navigation_menu_items(menu);
	_add_animation_menu_items(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationTrackEditor::_edit_menu_pressed));
	menu->connect("about_to_popup", member_callable(this, &AnimationTrackEditor::_edit_menu_about_to_popup));
}

void AnimationTrackEditor::_build_pickers() {
	pick_track = heap_new(StageDialog);
	add_child(pick_track);
	pick_track->connect("selected", member_callable(this, &AnimationTrackEditor::_new_track_node_selected));
	pick_track->get_filter_line_edit()->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationTrackEditor::_pick_track_filter_text_changed));

	prop_selector = heap_new(PropertySelector);
	add_child(prop_selector);
	prop_selector->connect("selected", member_callable(this, &AnimationTrackEditor::_new_track_property_selected));
	prop_selector->set_accessibility_name(TTRC("Track Property"));

	method_selector = heap_new(PropertySelector);
	add_child(method_selector);
	method_selector->connect("selected", member_callable(this, &AnimationTrackEditor::_add_method_key));
	method_selector->set_accessibility_name(TTRC("Method Key"));
}

void AnimationTrackEditor::_build_insert_dialog() {
	insert_confirm = heap_new(ConfirmationDialog);
	add_child(insert_confirm);
	insert_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationTrackEditor::_confirm_insert_list));

	VBoxContainer *content = heap_new(VBoxContainer);
	insert_confirm->add_child(content);
	insert_confirm_text = heap_new(Label);
	insert_confirm_text->set_focus_mode(FOCUS_ACCESSIBILITY);
	content->add_child(insert_confirm_text);

	HBoxContainer *options = heap_new(HBoxContainer);
	content->add_child(options);
	insert_confirm_bezier = make_check_box(TTRC("Use Bezier Curves"), GET_EDITOR_SETTING("editors/animation/default_create_bezier_tracks"));
	options->add_child(insert_confirm_bezier);
	insert_confirm_reset = make_check_box(TTRC("Create RESET Track(s)"), GET_EDITOR_SETTING("editors/animation/default_create_reset_tracks"));
	options->add_child(insert_confirm_reset);
}

void AnimationTrackEditor::_build_optimize_dialog() {
	optimize_dialog = heap_new(ConfirmationDialog);
	add_child(optimize_dialog);
	optimize_dialog->set_title(TTRC("Animation Optimizer"));
	VBoxContainer *content = heap_new(VBoxContainer);
	optimize_dialog->add_child(content);

	optimize_velocity_error = make_spin_box(0.001, 1.0, 0.001, TTRC("Max Velocity Error:"));
	optimize_velocity_error->set_value(0.01);
	content->add_margin_child(TTRC("Max Velocity Error:"), optimize_velocity_error);
	optimize_angular_error = make_spin_box(0.001, 1.0, 0.001, TTRC("Max Angular Error:"));
	optimize_angular_error->set_value(0.01);
	content->add_margin_child(TTRC("Max Angular Error:"), optimize_angular_error);
	optimize_precision_error = make_spin_box(1, 6, 1, TTRC("Max Precision Error:"));
	optimize_precision_error->set_value(3);
	content->add_margin_child(TTRC("Max Precision Error:"), optimize_precision_error);

	optimize_dialog->set_ok_button_text(TTRC("Optimize"));
	optimize_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_OPTIMIZE_ANIMATION_CONFIRM));
}

void AnimationTrackEditor::_build_cleanup_dialog() {
	cleanup_dialog = heap_new(ConfirmationDialog);
	add_child(cleanup_dialog);
	VBoxContainer *content = heap_new(VBoxContainer);
	cleanup_dialog->add_child(content);

	cleanup_keys_with_trimming_head = make_check_box(TTRC("Trim keys placed in negative time"), true);
	cleanup_keys_with_trimming_end = make_check_box(TTRC("Trim keys placed exceed the animation length"), true);
	cleanup_keys = make_check_box(TTRC("Remove invalid keys"), true);
	cleanup_tracks = make_check_box(TTRC("Remove unresolved and empty tracks"), true);
	cleanup_all = make_check_box(TTRC("Clean-up all animations"), false);
	for (CheckBox *option : { cleanup_keys_with_trimming_head, cleanup_keys_with_trimming_end, cleanup_keys, cleanup_tracks, cleanup_all }) {
		content->add_child(option);
	}

	cleanup_dialog->set_title(TTRC("Clean-Up Animation(s) (NO UNDO!)"));
	cleanup_dialog->set_ok_button_text(TTRC("Clean-Up"));
	cleanup_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_CLEAN_UP_ANIMATION_CONFIRM));
}

void AnimationTrackEditor::_build_scale_dialog() {
	scale_dialog = heap_new(ConfirmationDialog);
	VBoxContainer *content = heap_new(VBoxContainer);
	scale_dialog->add_child(content);

	scale = make_spin_box(-99999, 99999, 0.001, TTRC("Scale Ratio"));
	scale->set_select_all_on_focus(true);
	content->add_margin_child(TTRC("Scale Ratio:"), scale);
	scale_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_SCALE_CONFIRM), CONNECT_DEFERRED);
	add_child(scale_dialog);
	scale_dialog->register_text_enter(scale->get_line_edit());
}

void AnimationTrackEditor::_build_ease_dialog() {
	ease_dialog = heap_new(ConfirmationDialog);
	ease_dialog->set_title(TTRC("Select Transition and Easing"));
	ease_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_EASE_CONFIRM));
	add_child(ease_dialog);
	GridContainer *grid = make_two_column_grid(ease_dialog);

	transition_selection = make_option_button(TTRC("Transition Type:"));
	for (const int transition : { Tween::TRANS_LINEAR, Tween::TRANS_SINE, Tween::TRANS_QUINT, Tween::TRANS_QUART, Tween::TRANS_QUAD, Tween::TRANS_EXPO, Tween::TRANS_ELASTIC, Tween::TRANS_CUBIC, Tween::TRANS_CIRC, Tween::TRANS_BOUNCE, Tween::TRANS_BACK, Tween::TRANS_SPRING }) {
		transition_selection->add_item(String(), transition);
	}
	transition_selection->select(Tween::TRANS_LINEAR);

	ease_selection = make_option_button(TTRC("Ease Type:"));
	for (const int easing : { Tween::EASE_IN, Tween::EASE_OUT, Tween::EASE_IN_OUT, Tween::EASE_OUT_IN }) {
		ease_selection->add_item(String(), easing);
	}
	ease_selection->select(Tween::EASE_IN_OUT);

	ease_fps = make_spin_box(FPS_DECIMAL, 999, FPS_DECIMAL, TTRC("FPS:"));
	ease_fps->set_value(30);
	add_labelled(grid, TTRC("Transition Type:"), transition_selection);
	add_labelled(grid, TTRC("Ease Type:"), ease_selection);
	add_labelled(grid, TTRC("FPS:"), ease_fps);
}

void AnimationTrackEditor::_build_bake_dialog() {
	bake_dialog = heap_new(ConfirmationDialog);
	bake_dialog->set_title(TTRC("Animation Baker"));
	bake_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_BAKE_ANIMATION_CONFIRM));
	add_child(bake_dialog);
	GridContainer *grid = make_two_column_grid(bake_dialog);

	bake_trs = make_bake_option(TTRC("3D Pos/Rot/Scl Track:"));
	bake_blendshape = make_bake_option(TTRC("Blendshape Track:"));
	bake_value = make_bake_option(TTRC("Value Track:"));
	bake_fps = make_spin_box(FPS_DECIMAL, 999, FPS_DECIMAL, TTRC("FPS:"));
	bake_fps->set_value(30);

	add_labelled(grid, TTRC("3D Pos/Rot/Scl Track:"), bake_trs);
	add_labelled(grid, TTRC("Blendshape Track:"), bake_blendshape);
	add_labelled(grid, TTRC("Value Track:"), bake_value);
	add_labelled(grid, TTRC("FPS:"), bake_fps);
}

void AnimationTrackEditor::_build_track_copy_dialog() {
	track_copy_dialog = heap_new(ConfirmationDialog);
	add_child(track_copy_dialog);
	track_copy_dialog->set_title(TTRC("Select Tracks to Copy"));
	track_copy_dialog->set_ok_button_text(TTRC("Copy"));

	VBoxContainer *content = heap_new(VBoxContainer);
	track_copy_dialog->add_child(content);

	Button *select_all = heap_new(Button);
	select_all->set_text(TTRC("Select All/None"));
	select_all->connect(SCENE_NAME(pressed), member_callable(this, &AnimationTrackEditor::_select_all_tracks_for_copy));
	content->add_child(select_all);

	MarginContainer *list_margin = heap_new(MarginContainer);
	list_margin->set_theme_type_variation("NoBorderHorizontalWindow");
	list_margin->set_v_size_flags(SIZE_EXPAND_FILL);
	content->add_child(list_margin);

	track_copy_select = heap_new(Tree);
	track_copy_select->set_accessibility_name(TTRC("Copy Selection"));
	track_copy_select->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	track_copy_select->set_hide_root(true);
	track_copy_select->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	list_margin->add_child(track_copy_select);
	track_copy_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationTrackEditor::_edit_menu_pressed).bind(EDIT_COPY_TRACKS_CONFIRM));
}

AnimationTrackEditor::AnimationTrackEditor() {
	_build_main_panel();
	_build_timeline();
	_build_curve_and_marker_views();
	_build_track_scroll();

	HFlowContainer *bottom_bar = heap_new(HFlowContainer);
	bottom_bar->set_alignment(FlowContainer::ALIGNMENT_END);
	add_child(bottom_bar);
	_build_status_row(bottom_bar);
	_build_view_tools(bottom_bar);
	_build_snap_tools(bottom_bar);
	_build_zoom_tools(bottom_bar);

	_build_edit_menu();
	_build_pickers();
	_build_insert_dialog();

	box_selection = heap_new(Control);
	box_selection_container->add_child(box_selection);
	box_selection->set_mouse_filter(MOUSE_FILTER_IGNORE);
	box_selection->hide();
	box_selection->connect(SCENE_NAME(draw), member_callable(this, &AnimationTrackEditor::_box_selection_draw));

	Ref<AnimationTrackEditDefaultPlugin> default_plugin;
	default_plugin.instantiate();
	add_track_edit_plugin(default_plugin);

	_build_optimize_dialog();
	_build_cleanup_dialog();
	_build_scale_dialog();
	_build_ease_dialog();
	_build_bake_dialog();
	_build_track_copy_dialog();

	read_only_dialog = heap_new(AcceptDialog);
	read_only_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	read_only_dialog->set_title(TTRC("Key Insertion Error"));
	read_only_dialog->set_text(TTRC("Imported Animation cannot be edited!"));
	add_child(read_only_dialog);
}

AnimationTrackEditor::~AnimationTrackEditor() {
	heap_delete(key_edit);
	heap_delete(multi_key_edit);
}
