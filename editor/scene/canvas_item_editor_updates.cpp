/**************************************************************************/
/*  canvas_item_editor_updates.cpp                                        */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/canvas_item_editor_rules.h"
#include "editor/scene/ui/control_editor_plugin.h" // IWYU pragma: keep. The editor connects to the ControlEditorToolbar.
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/planar/skeleton_planar.h"
#include "scene/resources/style_box_texture.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/stage/viewport.h"
#include "scene/ui/button.h"
#include "scene/ui/scroll_bar.h"
#include "systems/rendering/rendering_system.h"

namespace {

using namespace CanvasItemEditorRules;

void record_change(AnimationPlayerEditor *in_editor, CanvasItem *in_item, const Dictionary &in_before) {
	for (const StringName &property : keyable_changes(in_item, in_before)) {
		in_editor->note_change(in_item, property);
	}
}

[[nodiscard]] String key_name(KeyModifierMask in_modifier) {
	return keycode_get_string((Key)in_modifier);
}

[[nodiscard]] String join_lines(const Vector<String> &in_lines) {
	return String("\n").join(in_lines);
}

// A group anywhere between the node and the scene root locks its children too.
[[nodiscard]] String lock_suffix(Entity *in_node) {
	if (CanvasItemManipulator::is_node_locked(in_node)) {
		return " (" + TTR("Locked") + ")";
	}
	Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	for (Entity *step = in_node; step && step != scene->get_parent(); step = step->get_parent()) {
		if (step->has_meta("_edit_group_")) {
			return " (" + TTR("Grouped") + ")";
		}
	}
	return String();
}

void add_selection_entry(PopupMenu *io_menu, Entity *in_node, const String &in_node_path, int in_icon_width) {
	const int index = io_menu->get_item_count();
	const String node_name = in_node->get_name();
	io_menu->add_item(node_name + lock_suffix(in_node));
	io_menu->set_item_icon(index, EditorNode::get_singleton()->get_object_icon(in_node));
	io_menu->set_item_icon_max_width(index, in_icon_width);
	io_menu->set_item_metadata(index, in_node_path);
	io_menu->set_item_tooltip(index, node_name + "\nType: " + in_node->get_class() + "\nPath: " + in_node_path);
}

void apply_scroll_range(ScrollBar *io_bar, const ScrollRange &in_range) {
	if (!in_range.needed) {
		io_bar->hide();
		return;
	}
	io_bar->show();
	io_bar->set_min(in_range.min);
	io_bar->set_max(in_range.max);
	io_bar->set_page(in_range.page);
}

// Shows the button that can still act, and disables both when nothing can be acted on.
void show_toggle_pair(Button *io_set, Button *io_clear, bool in_state, bool in_enabled) {
	io_set->set_visible(!in_state);
	io_set->set_disabled(!in_enabled);
	io_clear->set_visible(in_state);
	io_clear->set_disabled(!in_enabled);
}

struct KeySet {
	bool position = false;
	bool rotation = false;
	bool scale = false;
	bool only_existing = false;
};

void key_properties(AnimationTrackEditor *io_tracks, Entity *in_node, const KeySet &in_set, const String &in_scale_property) {
	if (in_set.position) {
		io_tracks->insert_node_value_key(in_node, "position", in_set.only_existing);
	}
	if (in_set.rotation) {
		io_tracks->insert_node_value_key(in_node, "rotation", in_set.only_existing);
	}
	if (in_set.scale) {
		io_tracks->insert_node_value_key(in_node, in_scale_property, in_set.only_existing);
	}
}

// A bone with an IK ancestor moves the whole chain up to it, so all of those get keys.
[[nodiscard]] List<Entity2D *> ik_chain_above(Entity2D *in_bone) {
	List<Entity2D *> chain;
	for (Entity2D *link = Object::cast_to<Entity2D>(in_bone->get_parent_item()); link; link = Object::cast_to<Entity2D>(link->get_parent_item())) {
		chain.push_back(link);
		if (link->has_meta("_edit_ik_")) {
			return chain;
		}
	}
	return List<Entity2D *>();
}

} // namespace

void CanvasItemEditor::_update_tool_tooltips() {
	const String show_list = vformat(TTR("%s+RMB: Show list of all nodes at position clicked, including locked."), key_name(KeyModifierMask::ALT));
	const String select_help = join_lines({ vformat(TTR("%s+Drag: Rotate selected node around pivot."), key_name(KeyModifierMask::CMD_OR_CTRL)),
			vformat(TTR("%s+Drag: Move selected node."), key_name(KeyModifierMask::ALT)),
			vformat(TTR("%s+%s+Drag: Scale selected node."), key_name(KeyModifierMask::CMD_OR_CTRL), key_name(KeyModifierMask::ALT)),
			TTR("V: Set selected node's pivot position."),
			show_list,
			TTR("RMB: Add node at position clicked.") });
	select_button->set_tooltip_text(select_help);
	move_button->set_tooltip_text(show_list);
	rotate_button->set_tooltip_text(show_list);
	scale_button->set_tooltip_text(join_lines({ TTR("Shift: Scale proportionally."), show_list }));
	list_select_button->set_tooltip_text(join_lines({ TTR("Show list of selectable nodes at position clicked."), show_list }));
	pivot_button->set_tooltip_text(join_lines({ TTR("Click to change object's pivot."),
			TTR("Shift: Set temporary pivot."),
			TTR("Click this button while holding Shift to put the temporary pivot in the center of the selected nodes."),
			show_list }));
	pan_button->set_tooltip_text(join_lines({ TTR("You can also use Pan View shortcut (Space by default) to pan in any mode."), show_list }));
	ruler_button->set_tooltip_text(join_lines({ TTR("LMB+Drag: Measure the distance between two points in 2D space."), show_list }));
}

void CanvasItemEditor::_on_start() {
	select_sb->set_texture(get_editor_theme_icon(CACHED_NAME("EditorRect2D")));
	select_sb->set_texture_margin_all(4);
	select_sb->set_content_margin_all(4);

	AnimationPlayerEditor *animation_editor = AnimationPlayerEditor::get_singleton();
	animation_editor->get_track_editor()->connect("keying_changed", member_callable(this, &CanvasItemEditor::_keying_changed));
	animation_editor->connect("animation_selected", member_callable(this, &CanvasItemEditor::_keying_changed).unbind(1));
	_update_editor_settings();

	EditorNode *editor_node = EditorNode::get_singleton();
	ci_manipulator->set_viewport(get_viewport());
	ci_manipulator->set_callbacks(
			member_callable(editor_node, &EditorNode::get_edited_scene),
			member_callable(this, &CanvasItemEditor::_select_click_on_item),
			member_callable(this, &CanvasItemEditor::_get_selection_callback),
			member_callable(viewport_scrollable, &Control::get_transform),
			member_callable((Viewport *)editor_node->get_scene_root(), &Viewport::get_global_canvas_transform),
			member_callable((CanvasItem *)viewport, &CanvasItem::get_local_mouse_position),
			member_callable(editor_node->get_editor_plugins_over(), &EditorPluginList::forward_gui_input));
	ControlEditorToolbar::get_singleton()->connect("anchors_mode_toggled", member_callable(*ci_manipulator, &CanvasItemManipulator::set_anchors_mode_enabled));

	for (const char *signal_name : { "item_lock_status_changed", "item_group_status_changed" }) {
		connect(signal_name, member_callable(this, &CanvasItemEditor::_update_lock_and_group_button));
	}
	_update_lock_and_group_button();

	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &CanvasItemEditor::_project_settings_changed));
}

void CanvasItemEditor::_redraw_if_control_changed(Control *in_control, CanvasItemEditorSelectedItem *io_data) {
	static constexpr Side SIDES[] = { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM };

	const Vector2 pivot = in_control->get_pivot_offset();
	const Vector2 pivot_ratio = in_control->get_pivot_offset_ratio();
	bool changed = pivot != io_data->prev_pivot || pivot_ratio != io_data->prev_pivot_ratio;
	real_t anchors[4];
	for (const Side side : SIDES) {
		anchors[side] = in_control->get_anchor(side);
		changed = changed || anchors[side] != io_data->prev_anchors[side];
	}
	if (!changed) {
		return;
	}

	io_data->prev_pivot = pivot;
	io_data->prev_pivot_ratio = pivot_ratio;
	for (const Side side : SIDES) {
		io_data->prev_anchors[side] = anchors[side];
	}
	viewport->queue_redraw();
}

void CanvasItemEditor::_redraw_if_item_changed(CanvasItem *in_item) {
	CanvasItemEditorSelectedItem *selected_item = editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(in_item);
	const Rect2 rect = in_item->_edit_use_rect() ? in_item->_edit_get_rect() : Rect2();
	const Transform2D xform = in_item->get_global_transform();
	if (rect != selected_item->prev_rect || xform != selected_item->prev_xform) {
		viewport->queue_redraw();
		selected_item->prev_rect = rect;
		selected_item->prev_xform = xform;
	}
	if (Control *control = Object::cast_to<Control>(in_item)) {
		_redraw_if_control_changed(control, selected_item);
	}
}

void CanvasItemEditor::_redraw_if_bones_changed() {
	// A bone that is gone, or moved, or resized leaves a stale outline behind.
	const auto refresh = [](BoneList &io_bone, const Entity2D *in_entity) {
		const Transform2D xform = in_entity->get_global_transform();
		bool changed = xform != io_bone.xform;
		io_bone.xform = xform;
		if (const Bone2D *bone = Object::cast_to<Bone2D>(in_entity)) {
			changed = bone->get_length() != io_bone.length || changed;
			io_bone.length = bone->get_length();
		}
		return changed;
	};

	for (KeyValue<BoneKey, BoneList> &entry : bone_list) {
		Object *object = ObjectRegistry::get_instance(entry.key.from);
		if (!object) {
			viewport->queue_redraw();
			return;
		}
		const Entity2D *entity = Object::cast_to<Entity2D>(object);
		if (!entity || !entity->is_inside_stage()) {
			continue;
		}
		if (refresh(entry.value, entity)) {
			viewport->queue_redraw();
		}
	}
}

void CanvasItemEditor::_on_frame() {
	const List<CanvasItem *> selection = _get_edited_canvas_items(true);
	for (CanvasItem *item : selection) {
		_redraw_if_item_changed(item);
	}
	pivot_button->set_disabled(selection.is_empty());
	_redraw_if_bones_changed();
}

void CanvasItemEditor::_apply_stage_visibility() {
	const bool shown = is_visible_in_stage();
	const RID scene_viewport = EditorNode::get_singleton()->get_scene_root()->get_viewport_rid();
	set_frame_enabled(shown);
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	rendering->viewport_set_disable_planar(scene_viewport, !shown);
	rendering->viewport_set_environment_mode(scene_viewport, shown ? RenderingSystemEnums::VIEWPORT_ENVIRONMENT_ENABLED : RenderingSystemEnums::VIEWPORT_ENVIRONMENT_DISABLED);
}

void CanvasItemEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_tool_tooltips();
		} break;

		case NOTIFICATION_START: {
			_on_start();
		} break;

		case NOTIFICATION_FRAME: {
			_on_frame();
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			EditorSettings *settings = EditorSettings::get_singleton();
			if (EditorThemeManager::is_generated_theme_outdated() || settings->check_changed_settings_in_group("editors/panning") || settings->check_changed_settings_in_group("editors/planar") || settings->check_changed_settings_in_group("editors/polygon_editor")) {
				_update_editor_settings();
				update_viewport();
			}
		} break;

		case NOTIFICATION_APPLICATION_FOCUS_OUT:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			if (ci_manipulator->get_drag_type() != CanvasItemManipulator::DRAG_NONE) {
				ci_manipulator->commit_drag();
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_apply_stage_visibility();
		} break;
	}
}

bool CanvasItemEditor::_has_visible_selection() {
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		CanvasItem *item = ObjectRegistry::get_instance<CanvasItem>(entry.key);
		if (!item || !item->is_visible_in_stage()) {
			continue;
		}
		const Viewport *item_viewport = item->get_viewport();
		if (item_viewport && !item_viewport->is_visible_subviewport()) {
			continue;
		}
		if (editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(item)) {
			return true;
		}
	}
	return false;
}

void CanvasItemEditor::_selection_changed() {
	_update_lock_and_group_button();
	if (!selected_from_canvas) {
		ci_manipulator->reset_drag();
	}
	selected_from_canvas = false;

	if (ci_manipulator->reset_temp_pivot()) {
		viewport->queue_redraw();
	}

	// When the last visible selection goes away, what it drew has to be cleared.
	const bool has_visible = _has_visible_selection();
	if (had_visible_selection == has_visible) {
		return;
	}
	if (!has_visible) {
		viewport->queue_redraw();
	}
	had_visible_selection = has_visible;
}

void CanvasItemEditor::_place_overlay_panels() {
	const bool rulers = ci_manipulator->is_showing_rulers();
	const real_t ruler_width = ci_manipulator->get_ruler_width();

	// Zoom buttons sit in the top left corner, below the rulers.
	Point2 controls_begin = Point2(5, 5) * EDSCALE;
	if (rulers) {
		controls_begin += Point2(ruler_width, ruler_width);
	}
	controls_vb->set_begin(controls_begin);

	// The information panel sits in the bottom right. Rulers only run along the top and left.
	info_panel_container->set_end(Point2(-10, -10) * EDSCALE);

	// The frame time panel sits in the top right, so it clears a ruler along the top.
	float frame_time_top = 10 * EDSCALE;
	if (rulers) {
		frame_time_top += ruler_width;
	}
	frame_time_panel_container->set_begin(Point2(frame_time_panel_container->get_begin().x, frame_time_top));
	frame_time_panel_container->set_end(Point2(-10 * EDSCALE, frame_time_panel_container->get_end().y));
}

// The canvas covers the project window and whatever the edited scene reaches, plus one
// window of room on every side to scroll into.
Rect2 CanvasItemEditor::_get_scrollable_area() {
	const Size2 window_size(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
	Rect2 area = Rect2(Point2(), window_size);
	if (EditorNode::get_singleton()->is_inside_stage() && EditorNode::get_singleton()->get_edited_scene()) {
		const Rect2 content = _get_encompassing_rect(EditorNode::get_singleton()->get_edited_scene());
		area.expand_to(content.position);
		area.expand_to(content.position + content.size);
	}
	area.size += window_size * 2;
	area.position -= window_size;
	return area;
}

void CanvasItemEditor::_update_scroll_ranges() {
	const Size2 window_size(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
	const Size2 bar_space = viewport->get_size() - Size2(v_scroll->get_minimum_size().width, h_scroll->get_minimum_size().height);
	const Rect2 area = _get_scrollable_area();

	ScrollAxis vertical;
	vertical.area_start = area.position.y;
	vertical.area_size = area.size.height;
	vertical.view_size = bar_space.y;
	vertical.view_offset = view_offset.y;
	vertical.page = window_size.y;
	apply_scroll_range(v_scroll, scroll_range(vertical, zoom));

	ScrollAxis horizontal;
	horizontal.area_start = area.position.x;
	horizontal.area_size = area.size.width;
	horizontal.view_size = bar_space.x;
	horizontal.view_offset = view_offset.x;
	horizontal.page = window_size.x;
	apply_scroll_range(h_scroll, scroll_range(horizontal, zoom));
}

// Bars avoid each other in the corner, and the vertical one starts below a top ruler.
void CanvasItemEditor::_place_scrollbars() {
	const Size2 size = viewport->get_size();
	const Size2 horizontal_min = h_scroll->get_minimum_size();
	const Size2 vertical_min = v_scroll->get_minimum_size();
	const real_t ruler_inset = ci_manipulator->is_showing_rulers() ? ci_manipulator->get_ruler_width() : 0;
	const real_t corner_height = h_scroll->is_visible() ? horizontal_min.height : 0;
	const real_t corner_width = v_scroll->is_visible() ? vertical_min.width : 0;

	const bool rtl = is_layout_rtl();
	v_scroll->set_begin(Point2(rtl ? 0 : size.width - vertical_min.width, ruler_inset));
	v_scroll->set_end(Point2(rtl ? vertical_min.width : size.width, size.height - corner_height));
	h_scroll->set_begin(Point2(ruler_inset, size.height - horizontal_min.height));
	h_scroll->set_end(Point2(size.width - corner_width, size.height));
}

void CanvasItemEditor::_update_scrollbars() {
	updating_scroll = true;
	_place_overlay_panels();
	_update_scroll_ranges();
	_place_scrollbars();
	v_scroll->set_value(view_offset.y);
	h_scroll->set_value(view_offset.x);
	previous_update_view_offset = view_offset;
	updating_scroll = false;
}

void CanvasItemEditor::_zoom_on_position(real_t in_zoom, Point2 in_position) {
	in_zoom = CLAMP(in_zoom, zoom_widget->get_min_zoom(), zoom_widget->get_max_zoom());
	if (in_zoom == zoom) {
		return;
	}

	const real_t previous_zoom = zoom;
	zoom = in_zoom;
	ci_manipulator->set_zoom(zoom);

	// Keep the point under the cursor where it was.
	view_offset += in_position / previous_zoom - in_position / zoom;
	view_offset = pixel_aligned_offset(view_offset, zoom);

	ci_manipulator->set_view_offset(view_offset);
	zoom_widget->set_zoom(zoom);
	update_viewport();
	if (auto_resampling_enabled) {
		resample_timer->start();
	}
}

Rect2 CanvasItemEditor::_get_selection_screen_rect() {
	Rect2 bounds;
	bool first = true;
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		CanvasItem *item = ObjectRegistry::get_instance<CanvasItem>(entry.key);
		if (!item) {
			continue;
		}
		const Transform2D item_transform = item->get_global_transform();
		if (!item_transform.is_finite()) {
			continue;
		}
		// The rectangle is rotated about the item's own origin, and scale and place come after.
		const Rect2 local_rect = item->_edit_use_rect() ? item->_edit_get_rect() : Rect2();
		const Rect2 turned = Transform2D(item_transform.get_rotation(), Vector2(0.f, 0.f)).xform(local_rect);
		const Vector2 scale = item_transform.get_scale();
		const Vector2 origin = item->get_viewport()->get_popup_base_transform().xform(item_transform.get_origin());
		const Rect2 on_screen(origin + scale * turned.position, scale * turned.size);
		bounds = first ? on_screen : bounds.merge(on_screen);
		first = false;
	}
	return bounds;
}

void CanvasItemEditor::_focus_selection(int in_op) {
	const Rect2 rect = _get_selection_screen_rect();
	const bool frames = in_op == VIEW_FRAME_TO_SELECTION && rect.size.x > CMP_EPSILON && rect.size.y > CMP_EPSILON;
	if (!frames) {
		center_at(rect.get_center());
		return;
	}

	zoom = zoom_to_frame(viewport->get_size(), rect.size);
	zoom_widget->set_zoom(zoom);
	ci_manipulator->set_zoom(zoom);
	viewport->queue_redraw(); // Redraw to update the global canvas transform after zoom changes.
	member_callable(this, &CanvasItemEditor::center_at).call_deferred(rect.get_center()); // Defer because the updated transform is needed.
	if (auto_resampling_enabled) {
		resample_timer->start();
	}
}

void CanvasItemEditor::_selection_menu_requested(const Array &in_selection, const Point2 &in_pos_arg, bool in_append) {
	const EntityPath root_path = get_stage()->get_edited_scene_root()->get_path();
	const StringName root_name = root_path.get_name(root_path.get_name_count() - 1);
	const int icon_width = EditorNode::get_singleton()->get_editor_theme()->get_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));

	for (const Variant &var : in_selection) {
		Entity *node = Object::cast_to<Entity>(var);
		const String node_path = "/" + root_name + "/" + String(root_path.rel_path_to(node->get_path()));
		add_selection_entry(selection_menu, node, node_path, icon_width);
	}

	selection_results_menu = in_selection;
	selection_menu_additive_selection = in_append;
	selection_menu->set_position(viewport->get_screen_transform().xform(in_pos_arg));
	selection_menu->reset_size();
	selection_menu->popup();
}

List<CanvasItem *> CanvasItemEditor::_modified_canvas_items(const Array &in_selection) {
	List<CanvasItem *> modified;
	for (const Variant &var : in_selection) {
		CanvasItem *item = Object::cast_to<CanvasItem>(var);
		const Dictionary before = editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(item)->undo_state;
		if (before.hash() != item->_edit_get_state().hash()) {
			modified.push_back(item);
		}
	}
	return modified;
}

void CanvasItemEditor::_add_commit_steps(const List<CanvasItem *> &in_items, bool in_commit_bones) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	for (CanvasItem *item : in_items) {
		CanvasItemEditorSelectedItem *selected_item = editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(item);
		if (!selected_item) {
			continue;
		}
		undo_redo->add_do_method(item, "_edit_set_state", item->_edit_get_state());
		undo_redo->add_undo_method(item, "_edit_set_state", selected_item->undo_state);
		if (!in_commit_bones) {
			continue;
		}
		// Moving a bone moves its parents' state too, one entry per saved ancestor.
		CanvasItem *ancestor = item;
		for (const Dictionary &saved : selected_item->pre_drag_bones_undo_state) {
			ancestor = Object::cast_to<CanvasItem>(ancestor->get_parent());
			undo_redo->add_do_method(ancestor, "_edit_set_state", ancestor->_edit_get_state());
			undo_redo->add_undo_method(ancestor, "_edit_set_state", saved);
		}
	}
}

void CanvasItemEditor::_record_drags(const List<CanvasItem *> &in_items, bool in_commit_bones) {
	AnimationPlayerEditor *animation_editor = AnimationPlayerEditor::get_singleton();
	for (CanvasItem *item : in_items) {
		CanvasItemEditorSelectedItem *selected_item = editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(item);
		CONTINUE_IF(!selected_item);
		record_change(animation_editor, item, selected_item->undo_state);
		if (!in_commit_bones) {
			continue;
		}
		CanvasItem *ancestor = item;
		for (const Dictionary &saved : selected_item->pre_drag_bones_undo_state) {
			ancestor = Object::cast_to<CanvasItem>(ancestor->get_parent());
			record_change(animation_editor, ancestor, saved);
		}
	}
}

void CanvasItemEditor::_commit_canvas_state_requested(const Array &in_selection, const String &in_message, bool in_commit_bones) {
	message = "";

	const List<CanvasItem *> modified = _modified_canvas_items(in_selection);
	if (modified.is_empty()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_message);
	_add_commit_steps(modified, in_commit_bones);
	undo_redo->add_do_method(viewport, "queue_redraw");
	undo_redo->add_undo_method(viewport, "queue_redraw");
	undo_redo->commit_action();

	if (AnimationPlayerEditor::get_singleton()->is_recording()) {
		_record_drags(modified, in_commit_bones);
		return;
	}
	if (!key_auto_insert_button->is_pressed() || !key_auto_insert_button->is_visible_in_stage()) {
		return;
	}
	const KeyChannels channels = key_channels_for_drag(ci_manipulator->get_drag_type());
	if (channels.any()) {
		_insert_animation_keys(channels.location, channels.rotation, channels.scale, true);
	}
}

void CanvasItemEditor::_insert_animation_keys(bool in_location, bool in_rotation, bool in_scale, bool in_on_existing) {
	AnimationTrackEditor *tracks = AnimationPlayerEditor::get_singleton()->get_track_editor();
	RETURN_IF_MSG(tracks->get_current_animation().is_null(), "Cannot insert animation key. No animation selected.");
	if (tracks->is_read_only()) {
		tracks->popup_read_only_dialog();
		return;
	}

	const KeySet requested = { key_pos && in_location, key_rot && in_rotation, key_scale && in_scale, in_on_existing };
	const KeySet all_enabled = { key_pos, key_rot, key_scale, in_on_existing };
	tracks->make_insert_queue();
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		CanvasItem *item = ObjectRegistry::get_instance<CanvasItem>(entry.key);
		if (!item || !item->is_visible_in_stage()) {
			continue;
		}
		if (Entity2D *planar = Object::cast_to<Entity2D>(item)) {
			key_properties(tracks, planar, requested, "scale");
			if (!planar->has_meta("_edit_bone_") || !planar->get_parent_item()) {
				continue;
			}
			for (Entity2D *link : ik_chain_above(planar)) {
				key_properties(tracks, link, all_enabled, "scale");
			}
		} else if (Control *control = Object::cast_to<Control>(item)) {
			// A control is resized rather than scaled.
			key_properties(tracks, control, all_enabled, "size");
		}
	}
	tracks->commit_insert_queue();
}

Vector<CanvasItemEditor::_HoverResult> CanvasItemEditor::_collect_hover_results(const Point2 &in_click) {
	Vector<DebuggerHelpers::SelectResult> candidates;
	ci_manipulator->get_canvas_items_at_pos(in_click, candidates);
	candidates.sort();

	// Items with a rectangle are outlined already, so only the bare ones get a label.
	Vector<_HoverResult> found;
	for (const DebuggerHelpers::SelectResult &candidate : candidates) {
		CanvasItem *item = Object::cast_to<CanvasItem>(candidate.item);
		if (item->_edit_use_rect()) {
			continue;
		}
		_HoverResult result;
		result.position = item->get_screen_transform().get_origin();
		result.icon = EditorNode::get_singleton()->get_object_icon(item);
		result.name = item->get_name();
		found.push_back(result);
	}
	return found;
}

bool CanvasItemEditor::_hover_results_changed(const Vector<_HoverResult> &in_found) const {
	if (in_found.size() != hovering_results.size()) {
		return true;
	}
	for (int i = 0; i < in_found.size(); i++) {
		const _HoverResult &fresh = in_found[i];
		const _HoverResult &known = hovering_results[i];
		if (fresh.icon != known.icon || fresh.name != known.name || fresh.position != known.position) {
			return true;
		}
	}
	return false;
}

bool CanvasItemEditor::_gui_input_hover(const Ref<InputEvent> &in_event) {
	Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_null()) {
		return false;
	}
	const Vector<_HoverResult> found = _collect_hover_results(transform.affine_inverse().xform(motion->get_position()));
	if (_hover_results_changed(found)) {
		hovering_results = found;
		viewport->queue_redraw();
	}
	return true;
}

void CanvasItemEditor::_update_lock_and_group_button() {
	Vector<ItemMarks> marks;
	for (Entity *node : editor_selection->get_top_selected_node_list()) {
		if (const CanvasItem *item = Object::cast_to<CanvasItem>(node)) {
			marks.push_back({ item->has_meta("_edit_lock_"), item->has_meta("_edit_group_") });
		}
	}
	const LockSummary summary = summarize_lock_state(marks);
	show_toggle_pair(lock_button, unlock_button, summary.all_locked, summary.has_item);
	show_toggle_pair(group_button, ungroup_button, summary.all_grouped, summary.has_item);
}

void CanvasItemEditor::_reset_transform(TransformType in_type_arg) {
	const List<Entity *> selection = editor_selection->get_full_selected_node_list();
	if (selection.is_empty()) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Reset Transform"));

	// Planar nodes and controls expose the same setters, so one routine serves both.
	const auto add_reset_steps = [&](auto *in_item) {
		switch (in_type_arg) {
			case TransformType::POSITION:
				undo_redo->add_undo_method(in_item, "set_position", in_item->get_position());
				undo_redo->add_do_method(in_item, "set_position", Vector2());
				break;
			case TransformType::ROTATION:
				undo_redo->add_undo_method(in_item, "set_rotation", in_item->get_rotation());
				undo_redo->add_do_method(in_item, "set_rotation", 0);
				break;
			case TransformType::SCALE:
				undo_redo->add_undo_method(in_item, "set_scale", in_item->get_scale());
				undo_redo->add_do_method(in_item, "set_scale", Size2(1, 1));
				break;
		}
	};
	for (Entity *node : selection) {
		if (Entity2D *planar = Object::cast_to<Entity2D>(node)) {
			add_reset_steps(planar);
		} else if (Control *control = Object::cast_to<Control>(node)) {
			add_reset_steps(control);
		}
	}
	undo_redo->commit_action();
}

CanvasItemEditor::GridVisibility CanvasItemEditor::_toggled_grid_visibility() const {
	// Toggling goes to the least restrictive setting that still changes something.
	if (ci_manipulator->is_grid_snap_enabled()) {
		return grid_visibility == GRID_VISIBILITY_HIDE ? GRID_VISIBILITY_SHOW_WHEN_SNAPPING : GRID_VISIBILITY_HIDE;
	}
	return grid_visibility == GRID_VISIBILITY_SHOW ? GRID_VISIBILITY_SHOW_WHEN_SNAPPING : GRID_VISIBILITY_SHOW;
}

void CanvasItemEditor::_on_grid_menu_id_pressed(int in_id_arg) {
	const bool picked = in_id_arg == GRID_VISIBILITY_SHOW || in_id_arg == GRID_VISIBILITY_SHOW_WHEN_SNAPPING || in_id_arg == GRID_VISIBILITY_HIDE;
	grid_visibility = picked ? (GridVisibility)in_id_arg : _toggled_grid_visibility();
	viewport->queue_redraw();
	if (picked) {
		view_menu->get_popup()->hide();
	}
	emit_signal("grid_visibility_changed", is_grid_visible());
}
