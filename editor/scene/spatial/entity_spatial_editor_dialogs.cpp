/**************************************************************************/
/*  entity_spatial_editor_dialogs.cpp                                     */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "editor/widgets/floating_view.h"
#include "editor/widgets/tool_dock.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/split_container.h"

using namespace Entity3DEditorConstants;

namespace {

struct SnapSliderSpec {
	double step;
	double max;
	String suffix;
	const char *label;
};

EditorSpinSlider *make_snap_slider(const SnapSliderSpec &in_spec) {
	EditorSpinSlider *slider = heap_new(EditorSpinSlider);
	slider->set_min(0.0);
	slider->set_step(in_spec.step);
	slider->set_max(in_spec.max);
	slider->set_suffix(in_spec.suffix);
	slider->set_accessibility_name(in_spec.label);
	return slider;
}

struct ViewSpinSpec {
	double min;
	double max;
	double step;
	const char *setting;
	const char *label;
};

SpinBox *make_view_spin(const ViewSpinSpec &in_spec) {
	SpinBox *spin = heap_new(SpinBox);
	spin->set_min(in_spec.min);
	spin->set_max(in_spec.max);
	spin->set_step(in_spec.step);
	spin->set_value(GET_EDITOR_SETTING(in_spec.setting));
	spin->set_select_all_on_focus(true);
	spin->set_accessibility_name(in_spec.label);
	return spin;
}

LineEdit *make_transform_field() {
	LineEdit *field = heap_new(LineEdit);
	field->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	field->set_select_all_on_focus(true);
	return field;
}

} // namespace

void Entity3DEditor::_build_viewports(VBoxContainer *in_parent) {
	left_panel_split = heap_new(HSplitContainer);
	left_panel_split->set_v_size_flags(SIZE_EXPAND_FILL);
	in_parent->add_child(left_panel_split);

	right_panel_split = heap_new(HSplitContainer);
	right_panel_split->set_v_size_flags(SIZE_EXPAND_FILL);
	left_panel_split->add_child(right_panel_split);

	shader_split = heap_new(VSplitContainer);
	shader_split->set_h_size_flags(SIZE_EXPAND_FILL);
	right_panel_split->add_child(shader_split);

	viewport_base = heap_new(Entity3DEditorViewportContainer);
	shader_split->add_child(floating_view);
	tool_dock->set_content(viewport_base);
	for (uint32_t i = 0; i < VIEWPORTS_COUNT; i++) {
		viewports[i] = heap_new(Entity3DEditorViewport(this, i));
		viewports[i]->connect("toggle_maximize_view", member_callable(this, &Entity3DEditor::_toggle_maximize_view));
		viewports[i]->connect("clicked", member_callable(this, &Entity3DEditor::_viewport_clicked).bind(i));
		viewports[i]->set_custom_minimum_size(Size2(39, 39));
		viewports[i]->set_v_size_flags(SIZE_EXPAND_FILL);
		viewports[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		viewports[i]->assign_pending_data_pointers(preview_node, &preview_bounds, accept);
		viewport_base->add_viewport(viewports[i], i);
	}
	tool_dock->connect(SCENE_NAME(sort_children), member_callable(this, &Entity3DEditor::_update_dock_inset));
	_apply_toolbar_side();
}

void Entity3DEditor::_build_snap_dialog() {
	snap_dialog = heap_new(ConfirmationDialog);
	snap_dialog->set_title(TTRC("Snap Settings"));
	add_child(snap_dialog);
	snap_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &Entity3DEditor::_snap_changed));
	snap_dialog->get_cancel_button()->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_snap_update));

	VBoxContainer *rows = heap_new(VBoxContainer);
	snap_dialog->add_child(rows);

	snap_translate = make_snap_slider({ 0.001, 10.0, "m", TTRC("Translate Snap") });
	snap_translate->set_allow_greater(true);
	rows->add_margin_child(TTR("Translate Snap:"), snap_translate);

	snap_rotate = make_snap_slider({ 0.1, 360, U"°", TTRC("Rotate Snap") });
	rows->add_margin_child(TTR("Rotate Snap:"), snap_rotate);

	snap_scale = make_snap_slider({ 1.0, 100, "%", TTRC("Scale Snap") });
	rows->add_margin_child(TTR("Scale Snap:"), snap_scale);
}

void Entity3DEditor::_build_settings_dialog() {
	settings_dialog = heap_new(ConfirmationDialog);
	settings_dialog->set_title(TTRC("Viewport Settings"));
	add_child(settings_dialog);
	settings_vbc = heap_new(VBoxContainer);
	settings_vbc->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	settings_dialog->add_child(settings_vbc);

	settings_fov = make_view_spin({ MIN_FOV, MAX_FOV, 0.1, "editors/spatial/default_fov", TTRC("Perspective VFOV (deg.):") });
	settings_fov->set_tooltip_text(TTRC("FOV is defined as a vertical value, as the editor camera always uses the Keep Height aspect mode."));
	settings_vbc->add_margin_child(TTRC("Perspective VFOV (deg.):"), settings_fov);

	settings_znear = make_view_spin({ MIN_Z, MAX_Z, 0.01, "editors/spatial/default_z_near", TTRC("View Z-Near:") });
	settings_vbc->add_margin_child(TTRC("View Z-Near:"), settings_znear);

	settings_zfar = make_view_spin({ MIN_Z, MAX_Z, 0.1, "editors/spatial/default_z_far", TTRC("View Z-Far:") });
	settings_vbc->add_margin_child(TTRC("View Z-Far:"), settings_zfar);

	for (uint32_t i = 0; i < VIEWPORTS_COUNT; ++i) {
		settings_dialog->connect(SCENE_NAME(confirmed), member_callable(viewports[i], &Entity3DEditorViewport::_view_settings_confirmed).bind(0.0));
	}
}

void Entity3DEditor::_build_transform_dialog() {
	xform_dialog = heap_new(ConfirmationDialog);
	xform_dialog->set_title(TTRC("Transform Change"));
	add_child(xform_dialog);

	VBoxContainer *rows = heap_new(VBoxContainer);
	xform_dialog->add_child(rows);

	// One row of three fields for each of translation, rotation and scale.
	LineEdit **const field_rows[3] = { xform_translate, xform_rotate, xform_scale };
	const char *const row_labels[3] = { TTRC("Translate:"), TTRC("Rotate (deg.):"), TTRC("Scale (ratio):") };
	for (int row = 0; row < 3; row++) {
		HBoxContainer *row_box = heap_new(HBoxContainer);
		rows->add_margin_child(row_labels[row], row_box);
		for (int axis = 0; axis < 3; axis++) {
			field_rows[row][axis] = make_transform_field();
			row_box->add_child(field_rows[row][axis]);
		}
	}

	xform_type = heap_new(OptionButton);
	xform_type->set_accessibility_name(TTRC("Transform Type"));
	xform_type->set_h_size_flags(SIZE_EXPAND_FILL);
	xform_type->add_item(TTRC("Pre"));
	xform_type->add_item(TTRC("Post"));
	rows->add_margin_child(TTRC("Transform Type"), xform_type);

	xform_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &Entity3DEditor::_xform_dialog_action));
}
