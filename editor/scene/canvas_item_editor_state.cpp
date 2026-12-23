/**************************************************************************/
/*  canvas_item_editor_state.cpp                                          */

#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "scene/stage/timer.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"

const CanvasItemEditor::ViewFlag CanvasItemEditor::view_flags[6] = {
	{ "show_origin", SHOW_ORIGIN, &CanvasItemEditor::show_origin, false },
	{ "show_viewport", SHOW_VIEWPORT, &CanvasItemEditor::show_viewport, false },
	{ "show_helpers", SHOW_HELPERS, &CanvasItemEditor::show_helpers, false },
	{ "show_position_gizmos", SHOW_POSITION_GIZMOS, &CanvasItemEditor::show_position_gizmos, true },
	{ "show_lock_gizmos", SHOW_LOCK_GIZMOS, &CanvasItemEditor::show_lock_gizmos, true },
	{ "show_group_gizmos", SHOW_GROUP_GIZMOS, &CanvasItemEditor::show_group_gizmos, true },
};

// The six smart snapping bits come first. Pixel snapping lives in the other popup.
const CanvasItemEditor::SnapBit CanvasItemEditor::snap_bits[7] = {
	{ "snap_node_parent", SNAP_USE_NODE_PARENT, CanvasItemManipulator::SNAP_NODE_PARENT, true },
	{ "snap_node_anchors", SNAP_USE_NODE_ANCHORS, CanvasItemManipulator::SNAP_NODE_ANCHORS, true },
	{ "snap_node_sides", SNAP_USE_NODE_SIDES, CanvasItemManipulator::SNAP_NODE_SIDES, true },
	{ "snap_node_center", SNAP_USE_NODE_CENTER, CanvasItemManipulator::SNAP_NODE_CENTER, true },
	{ "snap_other_nodes", SNAP_USE_OTHER_NODES, CanvasItemManipulator::SNAP_OTHER_NODES, true },
	{ "snap_guides", SNAP_USE_GUIDES, CanvasItemManipulator::SNAP_GUIDES, true },
	{ "snap_pixel", SNAP_USE_PIXEL, CanvasItemManipulator::SNAP_PIXEL, false },
};

// The key order below is the order the state is saved in, so new keys go at the end.
Dictionary CanvasItemEditor::get_state() const {
	Dictionary state;
	const auto put = [&state](const char *in_key, const Variant &in_value) { state[in_key] = in_value; };
	const int snap_mode = ci_manipulator->get_snap_mode();

	// The zoom is saved without the editor scale, so a scale change keeps the same view.
	put("zoom", zoom / MAX(1, EDSCALE));
	put("ofs", view_offset);
	put("grid_offset", ci_manipulator->get_grid_offset());
	put("grid_step", ci_manipulator->get_grid_step());
	put("primary_grid_step", primary_grid_step);
	put("snap_rotation_offset", ci_manipulator->get_snap_rotation_offset());
	put("snap_rotation_step", ci_manipulator->get_snap_rotation_step());
	put("snap_scale_step", ci_manipulator->get_snap_scale_step());
	put("smart_snap_active", ci_manipulator->is_smart_snap_enabled());
	put("grid_snap_active", ci_manipulator->is_grid_snap_enabled());
	for (int i = 0; i < 6; i++) {
		put(snap_bits[i].key, (snap_mode & snap_bits[i].mask) != 0);
	}
	put("grid_visibility", grid_visibility);
	put("show_origin", show_origin);
	put("show_viewport", show_viewport);
	put("show_information", viewport->is_showing_information());
	put("show_frame_time", viewport->is_showing_frame_time());
	put("show_rulers", ci_manipulator->is_showing_rulers());
	put("show_guides", ci_manipulator->is_showing_guides());
	put("show_helpers", show_helpers);
	put("show_zoom_control", zoom_widget->is_visible());
	put("show_position_gizmos", show_position_gizmos);
	put("show_lock_gizmos", show_lock_gizmos);
	put("show_group_gizmos", show_group_gizmos);
	put("show_transformation_gizmos", ci_manipulator->is_showing_transformation_gizmos());
	put("snap_rotation", ci_manipulator->is_snap_rotation_enabled());
	put("snap_scale", ci_manipulator->is_snap_scale_enabled());
	put("snap_relative", ci_manipulator->is_snap_relative_enabled());
	put("snap_pixel", (snap_mode & snap_bits[6].mask) != 0);
	return state;
}

void CanvasItemEditor::set_state(const Dictionary &in_state_arg) {
	bool rescroll = false;
	_restore_view_state(in_state_arg, rescroll);
	_restore_snap_state(in_state_arg);
	_restore_visibility_state(in_state_arg, rescroll);
	if (rescroll) {
		_update_scrollbars();
	}
	viewport->queue_redraw();
}

void CanvasItemEditor::_restore_view_state(const Dictionary &in_state, bool &out_rescroll) {
	if (in_state.has("zoom")) {
		// Undoes the scale that get_state removed, so the zoom looks the same after a scale change.
		zoom = real_t(in_state["zoom"]) * MAX(1, EDSCALE);
		zoom_widget->set_zoom(zoom);
		ci_manipulator->set_zoom(zoom);
		if (auto_resampling_enabled) {
			resample_timer->start();
		}
	}
	if (in_state.has("ofs")) {
		view_offset = in_state["ofs"];
		previous_update_view_offset = view_offset;
		ci_manipulator->set_view_offset(view_offset);
		out_rescroll = true;
	}

	const auto apply = [&in_state](const char *in_key, const auto &in_setter) {
		if (in_state.has(in_key)) {
			in_setter(in_state[in_key]);
		}
	};
	apply("grid_offset", [this](const Variant &in_value) { ci_manipulator->set_grid_offset(in_value); });
	apply("grid_step", [this](const Variant &in_value) { ci_manipulator->set_grid_step(in_value); });
	apply("primary_grid_step", [this](const Variant &in_value) { primary_grid_step = in_value; });
	apply("snap_rotation_step", [this](const Variant &in_value) { ci_manipulator->set_snap_rotation_step(in_value); });
	apply("snap_rotation_offset", [this](const Variant &in_value) { ci_manipulator->set_snap_rotation_offset(in_value); });
	apply("snap_scale_step", [this](const Variant &in_value) { ci_manipulator->set_snap_scale_step(in_value); });
}

void CanvasItemEditor::_restore_snap_state(const Dictionary &in_state) {
	if (in_state.has("smart_snap_active")) {
		ci_manipulator->set_smart_snap_enabled(in_state["smart_snap_active"]);
		smart_snap_button->set_pressed(ci_manipulator->is_smart_snap_enabled());
	}
	if (in_state.has("grid_snap_active")) {
		ci_manipulator->set_grid_snap_enabled(in_state["grid_snap_active"]);
		grid_snap_button->set_pressed(ci_manipulator->is_grid_snap_enabled());
	}

	for (const SnapBit &row : snap_bits) {
		if (!in_state.has(row.key)) {
			continue;
		}
		const Variant saved = in_state[row.key];
		const int bit = static_cast<int>(saved) * row.mask;
		ci_manipulator->set_snap_mode((ci_manipulator->get_snap_mode() & ~row.mask) | bit);
		_set_item_checked(row.in_smart_popup ? smartsnap_config_popup : snap_config_menu->get_popup(), row.menu_id, saved);
	}

	// Switches that only the manipulator keeps. Each has a checkmark in the snapping menu.
	struct SnapSwitch {
		const char *key;
		int menu_id;
		void (CanvasItemManipulator::*setter)(bool);
	};
	const SnapSwitch switches[] = {
		{ "snap_rotation", SNAP_USE_ROTATION, &CanvasItemManipulator::set_snap_rotation_enabled },
		{ "snap_scale", SNAP_USE_SCALE, &CanvasItemManipulator::set_snap_scale_enabled },
		{ "snap_relative", SNAP_RELATIVE, &CanvasItemManipulator::set_snap_relative_enabled },
	};
	for (const SnapSwitch &row : switches) {
		if (!in_state.has(row.key)) {
			continue;
		}
		const bool enabled = in_state[row.key];
		(ci_manipulator.ptr()->*row.setter)(enabled);
		_set_item_checked(snap_config_menu->get_popup(), row.menu_id, enabled);
	}
}

void CanvasItemEditor::_restore_visibility_state(const Dictionary &in_state, bool &out_rescroll) {
	if (in_state.has("grid_visibility")) {
		grid_visibility = (GridVisibility)(int)(in_state["grid_visibility"]);
	}

	for (const ViewFlag &row : view_flags) {
		if (!in_state.has(row.key)) {
			continue;
		}
		bool &flag = this->*row.flag;
		flag = in_state[row.key];
		_set_item_checked(row.in_gizmos_menu ? gizmos_menu : view_menu->get_popup(), row.menu_id, flag);
	}

	PopupMenu *view = view_menu->get_popup();
	if (in_state.has("show_information")) {
		viewport->set_show_information(in_state["show_information"]);
		_set_item_checked(view, SHOW_INFORMATION, viewport->is_showing_information());
	}
	if (in_state.has("show_frame_time")) {
		viewport->set_show_frame_time(in_state["show_frame_time"]);
		_set_item_checked(view, SHOW_FRAME_TIME, viewport->is_showing_frame_time());
	}
	if (in_state.has("show_rulers")) {
		ci_manipulator->set_show_rulers(in_state["show_rulers"]);
		_set_item_checked(view, SHOW_RULERS, ci_manipulator->is_showing_rulers());
		out_rescroll = true;
	}
	if (in_state.has("show_guides")) {
		ci_manipulator->set_show_guides(in_state["show_guides"]);
		_set_item_checked(view, SHOW_GUIDES, ci_manipulator->is_showing_guides());
	}
	if (in_state.has("show_transformation_gizmos")) {
		ci_manipulator->set_show_transformation_gizmos(in_state["show_transformation_gizmos"]);
		_set_item_checked(gizmos_menu, SHOW_TRANSFORMATION_GIZMOS, ci_manipulator->is_showing_transformation_gizmos());
	}
	if (in_state.has("show_zoom_control")) {
		// Users cannot change this one, but scripts can.
		zoom_widget->set_visible(in_state["show_zoom_control"]);
	}
}

void CanvasItemEditor::clear() {
	zoom = 1.0 / MAX(1, EDSCALE);
	zoom_widget->set_zoom(zoom);
	ci_manipulator->set_zoom(zoom);

	// The view starts a little left of and above the origin so that (0,0) is visible.
	// The values are relative to a 16/10 screen.
	view_offset = Point2(-150 - ci_manipulator->get_ruler_width(), -95 - ci_manipulator->get_ruler_width());
	previous_update_view_offset = view_offset;
	ci_manipulator->set_view_offset(view_offset);
	_update_scrollbars();

	EditorSettings *settings = EditorSettings::get_singleton();
	primary_grid_step = settings->get_project_metadata("2d_editor", "primary_grid_step", Vector2i(8, 8));
	ci_manipulator->set_grid_offset(settings->get_project_metadata("2d_editor", "grid_offset", Vector2()));
	ci_manipulator->set_grid_step(settings->get_project_metadata("2d_editor", "grid_step", Vector2(8, 8)));
	ci_manipulator->set_snap_rotation_step(settings->get_project_metadata("2d_editor", "snap_rotation_step", Math::deg_to_rad(15.0)));
	ci_manipulator->set_snap_rotation_offset(settings->get_project_metadata("2d_editor", "snap_rotation_offset", 0.0));
	ci_manipulator->set_snap_scale_step(settings->get_project_metadata("2d_editor", "snap_scale_step", 0.1));

	if (!auto_resampling_enabled) {
		return;
	}
	if (resample_timer->is_inside_stage()) {
		resample_timer->start();
	} else {
		_update_oversampling();
	}
}
