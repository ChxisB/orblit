/**************************************************************************/
/*  entity_spatial_editor_panels.cpp                                      */

#include "core/object/callable_mp.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_tool_shelf.h"
#include "editor/widgets/floating_view.h"
#include "editor/widgets/tool_dock.h"
#include "scene/ui/box_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"

namespace {

// A control moves from one side panel to the other only when it sits in the source panel now.
// Controls that already sit in the target panel stay where they are, without a message.
bool take_from_source_panel(Control *in_control, const SplitContainer *in_target, SplitContainer *in_source) {
	RETURN_VALUE_IF_NULL(in_control, false);
	if (in_control->get_parent() == in_target) {
		return false;
	}
	RETURN_VALUE_IF(in_control->get_parent() != in_source, false);
	in_source->remove_child(in_control);
	return true;
}

} // namespace

void Entity3DEditor::add_control_to_menu_panel(Control *in_control) {
	RETURN_IF_NULL(in_control);
	RETURN_IF(in_control->get_parent());

	VSeparator *separator = heap_new(VSeparator);
	context_toolbar_hbox->add_child(separator);
	context_toolbar_hbox->add_child(in_control);
	context_toolbar_separators[in_control] = separator;

	in_control->connect(SCENE_NAME(visibility_changed), member_callable(this, &Entity3DEditor::_update_context_toolbar));
	_update_context_toolbar();
}

void Entity3DEditor::remove_control_from_menu_panel(Control *in_control) {
	RETURN_IF_NULL(in_control);
	RETURN_IF(in_control->get_parent() != context_toolbar_hbox);

	in_control->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &Entity3DEditor::_update_context_toolbar));

	VSeparator *separator = context_toolbar_separators[in_control];
	context_toolbar_hbox->remove_child(separator);
	context_toolbar_hbox->remove_child(in_control);
	context_toolbar_separators.erase(in_control);
	heap_delete(separator);

	_update_context_toolbar();
}

void Entity3DEditor::_update_context_toolbar() {
	// Each added control has a separator in front of it. The first visible control needs none.
	bool seen_visible = false;
	for (int i = 0; i < context_toolbar_hbox->get_child_count(); i++) {
		Control *child = Object::cast_to<Control>(context_toolbar_hbox->get_child(i));
		if (!child || !context_toolbar_separators.has(child)) {
			continue;
		}
		const bool shown = child->is_visible();
		context_toolbar_separators[child]->set_visible(shown && seen_visible);
		seen_visible = seen_visible || shown;
	}
	context_toolbar_panel->set_visible(seen_visible);
}

void Entity3DEditor::_toolbar_side_chosen(int in_side) {
	EditorSettings::get_singleton()->set_setting("editors/spatial/toolbar_position", in_side);
	_apply_toolbar_side();
}

void Entity3DEditor::_apply_toolbar_side() {
	const Side side = Side(int(GET_EDITOR_SETTING("editors/spatial/toolbar_position")));
	tool_dock->set_side(side);
	for (int i = 0; i < toolbar_side_menu->get_item_count(); i++) {
		toolbar_side_menu->set_item_checked(i, toolbar_side_menu->get_item_id(i) == side);
	}
}

void Entity3DEditor::_fill_tool_shelf() {
	const auto add = [this](const char *in_id, const String &in_name, Button *in_button) {
		tool_shelf->add_tool({ in_id, in_name, in_button, { in_button } });
	};

	tool_shelf->add_section(TTRC("Move and select"));
	add("transform", TTRC("Transform"), tool_button[TOOL_MODE_TRANSFORM]);
	add("move", TTRC("Move"), tool_button[TOOL_MODE_MOVE]);
	add("rotate", TTRC("Rotate"), tool_button[TOOL_MODE_ROTATE]);
	add("scale", TTRC("Scale"), tool_button[TOOL_MODE_SCALE]);
	add("select", TTRC("Select"), tool_button[TOOL_MODE_SELECT]);

	tool_shelf->add_section(TTRC("Pick and measure"));
	add("pick_list", TTRC("Pick from a list"), tool_button[TOOL_MODE_LIST_SELECT]);
	add("ruler", TTRC("Ruler"), tool_button[TOOL_RULER]);

	tool_shelf->add_section(TTRC("Selection"));
	tool_shelf->add_tool({ "lock", TTRC("Lock"), tool_button[TOOL_LOCK_SELECTED]->get_parent_control(), { tool_button[TOOL_LOCK_SELECTED], tool_button[TOOL_UNLOCK_SELECTED] } });
	tool_shelf->add_tool({ "group", TTRC("Group"), tool_button[TOOL_GROUP_SELECTED]->get_parent_control(), { tool_button[TOOL_GROUP_SELECTED], tool_button[TOOL_UNGROUP_SELECTED] } });

	tool_shelf->add_column();
	tool_shelf->add_section(TTRC("While you move things"));
	// The whole snap pill goes, with its menu.
	tool_shelf->add_tool({ "snap", TTRC("Snap"), tool_option_button[TOOL_OPT_USE_SNAP]->get_parent_control(), { tool_option_button[TOOL_OPT_USE_SNAP] } });
	add("local_space", TTRC("Local space"), tool_option_button[TOOL_OPT_LOCAL_COORDS]);
	add("trackball", TTRC("Trackball"), tool_option_button[TOOL_OPT_USE_TRACKBALL]);
	add("keep_children", TTRC("Keep children in place"), tool_option_button[TOOL_OPT_PRESERVE_CHILDREN_TRANSFORM]);

	tool_shelf->add_section(TTRC("Preview"));
	add("sunlight", TTRC("Sunlight"), sun_button);
	add("environment", TTRC("Environment"), environ_button);

	tool_shelf->add_section(TTRC("Menus"));
	tool_shelf->add_menu(transform_menu);
	tool_shelf->add_menu(view_layout_menu);
	tool_shelf->apply();
}

void Entity3DEditor::_update_dock_inset() {
	for (uint32_t i = 0; i < VIEWPORTS_COUNT; i++) {
		for (Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
			viewports[i]->set_overlay_margin(side, tool_dock->get_margin(side));
		}
	}
}

// Only a single view that shares the screen with no other fills the window.
void Entity3DEditor::update_view_fill() {
	const PopupMenu *layouts = view_layout_menu->get_popup();
	const bool single = layouts->is_item_checked(layouts->get_item_index(MENU_VIEW_USE_1_VIEWPORT));
	floating_view->set_fill(single && !viewports[0]->is_framing() && EditorNode::get_editor_main_screen()->get_side_tab() < 0);
}

void Entity3DEditor::add_control_to_left_panel(Control *in_control) {
	left_panel_split->add_child(in_control);
	left_panel_split->move_child(in_control, 0);
}

void Entity3DEditor::add_control_to_right_panel(Control *in_control) {
	right_panel_split->add_child(in_control);
	right_panel_split->move_child(in_control, 1);
}

void Entity3DEditor::remove_control_from_left_panel(Control *in_control) {
	left_panel_split->remove_child(in_control);
}

void Entity3DEditor::remove_control_from_right_panel(Control *in_control) {
	right_panel_split->remove_child(in_control);
}

void Entity3DEditor::move_control_to_left_panel(Control *in_control) {
	if (take_from_source_panel(in_control, left_panel_split, right_panel_split)) {
		add_control_to_left_panel(in_control);
	}
}

void Entity3DEditor::move_control_to_right_panel(Control *in_control) {
	if (take_from_source_panel(in_control, right_panel_split, left_panel_split)) {
		add_control_to_right_panel(in_control);
	}
}

VSplitContainer *Entity3DEditor::get_shader_split() {
	return shader_split;
}

void Entity3DEditor::set_can_preview(Camera3D *in_preview) {
	for (Entity3DEditorViewport *viewport : viewports) {
		viewport->set_can_preview(in_preview);
	}
	viewports[last_used_viewport]->switch_preview_camera(in_preview);
}

void Entity3DEditor::_viewport_clicked(int in_viewport_idx) {
	last_used_viewport = in_viewport_idx;
}

Entity3DEditorViewport *Entity3DEditor::get_last_used_viewport() {
	return viewports[last_used_viewport];
}

void Entity3DEditor::set_freelook_viewport(Entity3DEditorViewport *in_viewport) {
	freelook_viewport = in_viewport;
}

Entity3DEditorViewport *Entity3DEditor::get_freelook_viewport() const {
	return freelook_viewport;
}
