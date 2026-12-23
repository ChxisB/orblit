/**************************************************************************/
/*  control_editor_toolbar.cpp                                            */

#include "control_editor_toolbar.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/ui/control_layout_rules.h"
#include "scene/stage/viewport.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/separator.h"

namespace {

// What kinds of parent the selected Controls have, and what those allow.
struct ControlSelectionSurvey {
	bool has_controls = false;
	bool has_control_parents = false;
	bool has_container_parents = false;
	Vector<Control::SizeFlags> allowed_h_flags;
	Vector<Control::SizeFlags> allowed_v_flags;
};

ControlSelectionSurvey _survey_selected_controls(EditorSelection *in_selection) {
	const Vector<Control::SizeFlags> every_flag = {
		Control::SIZE_SHRINK_BEGIN,
		Control::SIZE_SHRINK_CENTER,
		Control::SIZE_SHRINK_END,
		Control::SIZE_FILL,
		Control::SIZE_EXPAND,
		Control::SIZE_MAXIMIZE,
	};
	ControlSelectionSurvey survey;
	survey.allowed_h_flags = every_flag;
	survey.allowed_v_flags = every_flag;

	for (const KeyValue<ObjectID, Object *> &entry : in_selection->get_selection()) {
		Control *control = ObjectRegistry::get_instance<Control>(entry.key);
		if (!control) {
			continue;
		}
		survey.has_controls = true;
		if (Object::cast_to<Control>(control->get_parent())) {
			survey.has_control_parents = true;
		}
		const Container *parent = Object::cast_to<Container>(control->get_parent());
		if (!parent) {
			continue;
		}
		survey.has_container_parents = true;
		ControlLayoutRules::keep_allowed_flags(survey.allowed_h_flags, parent->get_allowed_size_flags_horizontal());
		ControlLayoutRules::keep_allowed_flags(survey.allowed_v_flags, parent->get_allowed_size_flags_vertical());
	}
	return survey;
}

void _record_size_flags(EditorUndoRedoManager *in_undo_redo, Control *in_control, bool in_vertical, int in_from, int in_to) {
	const char *setter = in_vertical ? "set_v_size_flags" : "set_h_size_flags";
	in_undo_redo->add_do_method(in_control, setter, in_to);
	in_undo_redo->add_undo_method(in_control, setter, in_from);
}

int _get_axis_size_flags(const Control *in_control, bool in_vertical) {
	return in_vertical ? in_control->get_v_size_flags() : in_control->get_h_size_flags();
}

void _add_popup_heading(VBoxContainer *in_popup, const String &in_text) {
	Label *heading = heap_new(Label);
	heading->set_text(in_text);
	in_popup->add_child(heading);
}

void _record_current_ratio(EditorUndoRedoManager *in_undo_redo, Control *in_control) {
	const Point2 top_left = CanvasItemManipulator::position_to_anchor(in_control, Point2());
	const Point2 bottom_right = CanvasItemManipulator::position_to_anchor(in_control, in_control->get_size());
	in_undo_redo->add_do_method(in_control, "set_anchor", SIDE_LEFT, top_left.x, false, true);
	in_undo_redo->add_do_method(in_control, "set_anchor", SIDE_RIGHT, bottom_right.x, false, true);
	in_undo_redo->add_do_method(in_control, "set_anchor", SIDE_TOP, top_left.y, false, true);
	in_undo_redo->add_do_method(in_control, "set_anchor", SIDE_BOTTOM, bottom_right.y, false, true);
	in_undo_redo->add_do_method(in_control, "set_meta", "_edit_use_anchors_", true);

	const bool used_anchors = in_control->get_meta("_edit_use_anchors_", false);
	in_undo_redo->add_undo_method(in_control, "_edit_set_state", in_control->_edit_get_state());
	if (used_anchors) {
		in_undo_redo->add_undo_method(in_control, "set_meta", "_edit_use_anchors_", true);
	} else {
		in_undo_redo->add_undo_method(in_control, "remove_meta", "_edit_use_anchors_");
	}
}

} // namespace

ControlEditorToolbar *ControlEditorToolbar::singleton = nullptr;

void ControlEditorToolbar::register_members() {
	ADD_SIGNAL(MethodInfo("anchors_mode_toggled", PropertyInfo(Variant::BOOL, "enabled")));
}

ControlEditorToolbar::ControlEditorToolbar() {
	_build_anchor_tools();
	_build_anchor_mode_button();
	_build_container_tools();

	editor_selection = EditorNode::get_singleton()->get_editor_selection();
	editor_selection->add_editor_plugin(this);
	editor_selection->connect("selection_changed", member_callable(this, &ControlEditorToolbar::_selection_changed));

	singleton = this;
}

void ControlEditorToolbar::_build_anchor_tools() {
	anchors_button = heap_new(ControlEditorPopupButton);
	anchors_button->set_tooltip_text(TTRC("Presets for the anchor and offset values of a Control node."));
	anchors_button->connect(SCENE_NAME(toggled), member_callable(this, &ControlEditorToolbar::_update_anchor_selection_ui));
	add_child(anchors_button);
	VBoxContainer *popup = anchors_button->get_popup_hbox();

	_add_popup_heading(popup, TTRC("Anchor preset"));
	anchors_picker = heap_new(AnchorPresetPicker);
	anchors_picker->set_h_size_flags(SIZE_SHRINK_CENTER);
	popup->add_child(anchors_picker);
	anchors_picker->connect("anchors_preset_selected", member_callable(this, &ControlEditorToolbar::_anchors_preset_selected));

	reposition_button = heap_new(CheckBox);
	reposition_button->set_text(TTRC("Reposition"));
	reposition_button->set_tooltip_text(TTRC("If disabled, picking a preset will only adjust the anchors, without moving the Control."));
	reposition_button->set_h_size_flags(SIZE_SHRINK_CENTER);
	reposition_button->set_pressed(true);
	popup->add_child(reposition_button);

	popup->add_child(heap_new(HSeparator));

	Button *keep_ratio = heap_new(Button);
	keep_ratio->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	keep_ratio->set_text(TTRC("Set to Current Ratio"));
	keep_ratio->set_tooltip_text(TTRC("Adjust anchors and offsets to match the current rect size."));
	popup->add_child(keep_ratio);
	keep_ratio->connect(SCENE_NAME(pressed), member_callable(this, &ControlEditorToolbar::_anchors_to_current_ratio));
}

void ControlEditorToolbar::_build_anchor_mode_button() {
	anchor_mode_button = heap_new(Button);
	anchor_mode_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	anchor_mode_button->set_toggle_mode(true);
	anchor_mode_button->set_tooltip_text(TTRC("When active, moving Control nodes changes their anchors instead of their offsets."));
	anchor_mode_button->set_accessibility_name(TTRC("Change Anchors"));
	add_child(anchor_mode_button);
	anchor_mode_button->connect(SCENE_NAME(toggled), member_callable(this, &ControlEditorToolbar::_anchor_mode_toggled));
}

void ControlEditorToolbar::_build_container_tools() {
	containers_button = heap_new(ControlEditorPopupButton);
	containers_button->set_tooltip_text(TTRC("Sizing settings for children of a Container node."));
	containers_button->connect(SCENE_NAME(toggled), member_callable(this, &ControlEditorToolbar::_update_container_sizing_selection_ui));
	add_child(containers_button);
	VBoxContainer *popup = containers_button->get_popup_hbox();

	container_h_picker = _add_size_flag_picker(popup, TTRC("Horizontal alignment"), false);
	popup->add_child(heap_new(HSeparator));
	container_v_picker = _add_size_flag_picker(popup, TTRC("Vertical alignment"), true);
}

SizeFlagPresetPicker *ControlEditorToolbar::_add_size_flag_picker(VBoxContainer *in_popup, const String &in_heading, bool in_vertical) {
	_add_popup_heading(in_popup, in_heading);
	SizeFlagPresetPicker *picker = heap_new(SizeFlagPresetPicker(in_vertical));
	in_popup->add_child(picker);
	picker->connect("size_flags_selected", member_callable(this, &ControlEditorToolbar::_container_flags_selected).bind(in_vertical));
	picker->connect("expand_flag_toggled", member_callable(this, &ControlEditorToolbar::_expand_flag_toggled).bind(in_vertical));
	picker->connect("maximize_flag_toggled", member_callable(this, &ControlEditorToolbar::_maximize_flag_toggled).bind(in_vertical));
	return picker;
}

void ControlEditorToolbar::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		anchors_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ControlLayout")));
		anchor_mode_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Anchor")));
		containers_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ContainerLayout")));
	}
}

LocalVector<Control *> ControlEditorToolbar::_get_top_selected_controls() const {
	LocalVector<Control *> controls;
	for (Entity *node : editor_selection->get_top_selected_node_list()) {
		if (Control *control = Object::cast_to<Control>(node)) {
			controls.push_back(control);
		}
	}
	return controls;
}

// Controls that a parent container does not place, so anchors apply to them.
LocalVector<Control *> ControlEditorToolbar::_get_free_controls() const {
	LocalVector<Control *> controls;
	for (Control *control : _get_top_selected_controls()) {
		if (!Object::cast_to<Container>(control->get_parent())) {
			controls.push_back(control);
		}
	}
	return controls;
}

LocalVector<Control *> ControlEditorToolbar::_get_edited_controls() const {
	const Viewport *scene_root = EditorNode::get_singleton()->get_scene_root();
	LocalVector<Control *> controls;
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		Control *control = ObjectRegistry::get_instance<Control>(entry.key);
		if (control && control->is_visible_in_stage() && control->get_viewport() == scene_root && !CanvasItemManipulator::is_node_locked(control)) {
			controls.push_back(control);
		}
	}
	return controls;
}

void ControlEditorToolbar::_anchors_preset_selected(int in_preset) {
	const bool reposition = reposition_button->is_pressed();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(reposition ? TTR("Change Anchors, Offsets, Grow Direction") : TTR("Change Anchors, Grow Direction"));

	for (Control *control : _get_top_selected_controls()) {
		undo_redo->add_do_property(control, "layout_mode", LayoutMode::LAYOUT_MODE_ANCHORS);
		undo_redo->add_do_property(control, "anchors_preset", (LayoutPreset)in_preset);
		if (!reposition) {
			undo_redo->add_do_property(control, "position", control->get_position());
			undo_redo->add_do_property(control, "size", control->get_size());
		}
		undo_redo->add_undo_method(control, "_edit_set_state", control->_edit_get_state());
	}
	undo_redo->commit_action();

	anchors_mode = false;
	anchor_mode_button->set_pressed(anchors_mode);
}

void ControlEditorToolbar::_anchors_to_current_ratio() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Change Anchors, Offsets (Keep Ratio)"));

	for (Control *control : _get_top_selected_controls()) {
		_record_current_ratio(undo_redo, control);
		// Pressing the button marks every edited Control at once, so undo keeps
		// that mark on all but the first one recorded.
		anchors_mode = true;
		anchor_mode_button->set_pressed(anchors_mode);
	}

	undo_redo->commit_action();
}

void ControlEditorToolbar::_anchor_mode_toggled(bool in_status) {
	for (Control *control : _get_edited_controls()) {
		if (Object::cast_to<Container>(control->get_parent())) {
			continue;
		}
		if (in_status) {
			control->set_meta("_edit_use_anchors_", true);
		} else {
			control->remove_meta("_edit_use_anchors_");
		}
	}

	anchors_mode = in_status;
	CanvasItemEditor::get_singleton()->update_viewport();
	emit_signal("anchors_mode_toggled", anchors_mode);
}

void ControlEditorToolbar::_container_flags_selected(int in_flags_arg, bool in_vertical) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_vertical ? TTR("Change Vertical Size Flags") : TTR("Change Horizontal Size Flags"));
	for (Control *control : _get_top_selected_controls()) {
		_record_size_flags(undo_redo, control, in_vertical, _get_axis_size_flags(control, in_vertical), in_flags_arg);
	}
	undo_redo->commit_action();
}

void ControlEditorToolbar::_expand_flag_toggled(bool in_expand, bool in_vertical) {
	_set_modifier_flag(in_vertical ? TTR("Change Vertical Expand Flag") : TTR("Change Horizontal Expand Flag"), SIZE_EXPAND, in_expand, in_vertical);
}

void ControlEditorToolbar::_maximize_flag_toggled(bool in_maximize, bool in_vertical) {
	_set_modifier_flag(in_vertical ? TTR("Change Vertical Maximize Flag") : TTR("Change Horizontal Maximize Flag"), SIZE_MAXIMIZE, in_maximize, in_vertical);
}

void ControlEditorToolbar::_set_modifier_flag(const String &in_action, int in_flag, bool in_enabled, bool in_vertical) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action);
	for (Control *control : _get_top_selected_controls()) {
		const int old_flags = _get_axis_size_flags(control, in_vertical);
		const int new_flags = in_enabled ? old_flags | in_flag : old_flags & ~in_flag;
		_record_size_flags(undo_redo, control, in_vertical, old_flags, new_flags);
	}
	undo_redo->commit_action();
}

int ControlEditorToolbar::_get_common_anchor_preset() const {
	LocalVector<int> presets;
	for (const Control *control : _get_free_controls()) {
		const Dictionary state = control->_edit_get_state();
		const int layout_mode = state["layout_mode"];
		if (layout_mode != LayoutMode::LAYOUT_MODE_ANCHORS && layout_mode != LayoutMode::LAYOUT_MODE_UNCONTROLLED) {
			return -1;
		}
		presets.push_back(state["anchors_layout_preset"]);
	}
	return ControlLayoutRules::get_common_value(presets);
}

void ControlEditorToolbar::_update_anchor_selection_ui(bool in_pressed) {
	if (in_pressed) {
		anchors_picker->set_selected_preset(_get_common_anchor_preset());
	}
}

void ControlEditorToolbar::_update_container_sizing_selection_ui(bool in_pressed) {
	if (in_pressed) {
		_show_size_flags(container_h_picker, false);
		_show_size_flags(container_v_picker, true);
	}
}

// A switch shows as on only when every selected Control has its flag.
void ControlEditorToolbar::_show_size_flags(SizeFlagPresetPicker *in_picker, bool in_vertical) {
	LocalVector<int> shrink_fill;
	bool all_expand = true;
	bool all_maximize = true;
	for (const Control *control : _get_top_selected_controls()) {
		const int flags = _get_axis_size_flags(control, in_vertical);
		shrink_fill.push_back(ControlLayoutRules::get_shrink_fill_flags(flags));
		all_expand = all_expand && (flags & Control::SIZE_EXPAND);
		all_maximize = all_maximize && (flags & Control::SIZE_MAXIMIZE);
	}
	in_picker->set_selected_preset(ControlLayoutRules::get_common_value(shrink_fill));
	in_picker->set_expand_flag(all_expand);
	in_picker->set_maximize_flag(all_maximize);
}

void ControlEditorToolbar::_selection_changed() {
	const ControlSelectionSurvey survey = _survey_selected_controls(editor_selection);
	set_visible(survey.has_controls);

	// Anchors are of no use when every parent is a container.
	const bool anchor_tools = survey.has_controls && (!survey.has_control_parents || !survey.has_container_parents);
	anchors_button->set_visible(anchor_tools);
	anchor_mode_button->set_visible(anchor_tools);
	if (anchor_tools) {
		_update_anchor_mode();
	} else {
		anchor_mode_button->set_pressed(false);
	}

	// Size flags are of no use under a plain Control.
	const bool container_tools = survey.has_controls && (!survey.has_control_parents || survey.has_container_parents);
	containers_button->set_visible(container_tools);
	if (container_tools) {
		container_h_picker->set_allowed_flags(survey.allowed_h_flags);
		container_v_picker->set_allowed_flags(survey.allowed_v_flags);
	}
}

void ControlEditorToolbar::_update_anchor_mode() {
	bool all_use_anchors = true;
	for (const Control *control : _get_free_controls()) {
		all_use_anchors = all_use_anchors && bool(control->get_meta("_edit_use_anchors_", false));
	}
	anchors_mode = all_use_anchors;
	anchor_mode_button->set_pressed(anchors_mode);
}
