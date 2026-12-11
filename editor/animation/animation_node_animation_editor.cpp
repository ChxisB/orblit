/**************************************************************************/
/*  animation_node_animation_editor.cpp                                   */

#include "animation_node_animation_editor.h"

#include "core/object/callable_mp.h"
#include "editor/animation/animation_tree_editor_plugin.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

namespace {

// Index 0 stands for the whole animation and index 1 is a separator.
constexpr int BLEND_FIRST_MARKER_CHOICE = 2;

void _fill_marker_choices(OptionButton *in_choices, const Ref<Texture2D> &in_icon, const String &in_whole, const PackedStringArray &in_markers) {
	in_choices->clear();
	in_choices->add_icon_item(in_icon, in_whole);
	in_choices->add_separator();
	for (const String &marker : in_markers) {
		in_choices->add_item(marker);
	}
	in_choices->select(0);
}

OptionButton *_add_marker_row(GridContainer *in_grid, const String &in_label, const String &in_accessibility_name) {
	Label *label = heap_new(Label(in_label));
	in_grid->add_child(label);
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	label->set_stretch_ratio(1);

	OptionButton *choices = heap_new(OptionButton);
	choices->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	choices->set_accessibility_name(in_accessibility_name);
	in_grid->add_child(choices);
	choices->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	choices->set_stretch_ratio(2);
	return choices;
}

void _add_marker_spacer(Control *in_parent) {
	Control *spacer = heap_new(Control);
	in_parent->add_child(spacer);
	spacer->set_custom_minimum_size(Size2(0, 2) * EDSCALE);
}

} // namespace

AnimationNodeAnimationEditorDialog::AnimationNodeAnimationEditorDialog() {
	set_title(TTR("Select Markers"));

	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(2);
	grid->set_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(grid);

	select_start = _add_marker_row(grid, TTR("Start Marker"), TTRC("Start Marker"));
	select_end = _add_marker_row(grid, TTR("End Marker"), TTRC("End Marker"));
}

AnimationNodeAnimationEditor::AnimationNodeAnimationEditor(const Ref<AnimationNodeAnimation> &in_animation_node_animation) :
		animation_node_animation(in_animation_node_animation) {
	dialog = heap_new(AnimationNodeAnimationEditorDialog);
	add_child(dialog);
	dialog->set_hide_on_ok(false);
	dialog->select_start->connect(SCENE_NAME(item_selected), member_callable(this, &AnimationNodeAnimationEditor::_validate_markers));
	dialog->select_end->connect(SCENE_NAME(item_selected), member_callable(this, &AnimationNodeAnimationEditor::_validate_markers));
	dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationNodeAnimationEditor::_confirm_set_custom_timeline_from_marker_dialog));

	_add_marker_spacer(this);
	button = heap_new(Button);
	add_child(button);
	button->set_text(TTR("Set Custom Timeline from Marker"));
	button->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	button->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeAnimationEditor::_open_set_custom_timeline_from_marker_dialog));
	_add_marker_spacer(this);
}

void AnimationNodeAnimationEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		button->set_theme_type_variation(CACHED_NAME("InspectorActionButton"));
		button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Edit")));
	}
}

Ref<Animation> AnimationNodeAnimationEditor::_get_animation() const {
	return AnimationTreeEditor::get_singleton()->get_animation_tree()->get_animation(animation_node_animation->get_animation());
}

AnimationNodeAnimationEditor::TimelineRange AnimationNodeAnimationEditor::_get_selected_range(const Ref<Animation> &in_animation) const {
	const int start_id = dialog->select_start->get_selected_id();
	const int end_id = dialog->select_end->get_selected_id();

	TimelineRange range;
	range.start = start_id < BLEND_FIRST_MARKER_CHOICE ? 0 : in_animation->get_marker_time(dialog->select_start->get_item_text(start_id));
	range.end = end_id < BLEND_FIRST_MARKER_CHOICE ? in_animation->get_length() : in_animation->get_marker_time(dialog->select_end->get_item_text(end_id));
	return range;
}

void AnimationNodeAnimationEditor::_open_set_custom_timeline_from_marker_dialog() {
	const AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	const StringName anim_name = animation_node_animation->get_animation();
	const PackedStringArray markers = tree->has_animation(anim_name) ? tree->get_animation(anim_name)->get_marker_names() : PackedStringArray();

	// Both start on the whole animation, which is always a valid range.
	// _validate_markers keeps every later pick valid.
	_fill_marker_choices(dialog->select_start, get_editor_theme_icon(CACHED_NAME("PlayStart")), TTR("Start of Animation"), markers);
	_fill_marker_choices(dialog->select_end, get_editor_theme_icon(CACHED_NAME("PlayStartBackwards")), TTR("End of Animation"), markers);

	dialog->popup_centered(Size2(200, 0) * EDSCALE);
}

// Both signals pass the picked id, which the two selections already hold.
void AnimationNodeAnimationEditor::_validate_markers(int in_id_arg) {
	const Ref<Animation> animation = _get_animation();
	RETURN_IF(animation.is_null());

	const int start_id = dialog->select_start->get_selected_id();
	const int end_id = dialog->select_end->get_selected_id();
	const TimelineRange range = _get_selected_range(animation);

	// Both lists hold the same markers in the same order.
	for (int i = BLEND_FIRST_MARKER_CHOICE; i < dialog->select_start->get_item_count(); i++) {
		const bool past_end = end_id >= BLEND_FIRST_MARKER_CHOICE && (i == end_id || animation->get_marker_time(dialog->select_start->get_item_text(i)) > range.end);
		const bool before_start = start_id >= BLEND_FIRST_MARKER_CHOICE && (i == start_id || range.start > animation->get_marker_time(dialog->select_end->get_item_text(i)));
		dialog->select_start->set_item_disabled(i, past_end);
		dialog->select_end->set_item_disabled(i, before_start);
	}
}

void AnimationNodeAnimationEditor::_confirm_set_custom_timeline_from_marker_dialog() {
	const Ref<Animation> animation = _get_animation();
	RETURN_IF(animation.is_null());
	const TimelineRange range = _get_selected_range(animation);

	AnimationNodeAnimation *node = *animation_node_animation;
	const bool forward = node->get_play_mode() == AnimationNodeAnimation::PLAY_MODE_FORWARD;
	const double offset = forward ? range.start : animation->get_length() - range.end;

	struct Change {
		const char *setter;
		Variant value;
		Variant previous;
	};
	const Change changes[] = {
		{ "set_stretch_time_scale", false, node->is_stretching_time_scale() },
		{ "set_start_offset", offset, node->get_start_offset() },
		{ "set_timeline_length", range.end - range.start, node->get_timeline_length() },
	};

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Custom Timeline from Marker"));
	for (const Change &change : changes) {
		undo_redo->add_do_method(node, change.setter, change.value);
		undo_redo->add_undo_method(node, change.setter, change.previous);
	}
	undo_redo->add_do_method(node, "notify_property_list_changed");
	undo_redo->add_undo_method(node, "notify_property_list_changed");
	undo_redo->commit_action();
}

bool EditorInspectorPluginAnimationNodeAnimation::can_handle(Object *in_object) {
	const Ref<AnimationNodeAnimation> ana(Object::cast_to<AnimationNodeAnimation>(in_object));
	return ana.is_valid() && ana->is_using_custom_timeline();
}

bool EditorInspectorPluginAnimationNodeAnimation::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	const Ref<AnimationNodeAnimation> ana(Object::cast_to<AnimationNodeAnimation>(in_object));
	RETURN_VALUE_IF(ana.is_null(), false);

	// The button goes above the timeline length, which it fills in.
	if (in_path == "timeline_length") {
		add_custom_control(heap_new(AnimationNodeAnimationEditor(ana)));
	}
	return false;
}
