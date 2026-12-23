/**************************************************************************/
/*  stage_editor.cpp                                                      */

#include "editor/scene/stage_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/stage_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/planar/entity_planar.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/stage/window.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"

namespace {

// True when a parent hides the row, or the row itself is folded.
bool _stage_is_folded_away(TreeItem *in_item, const TreeItem *in_root) {
	for (TreeItem *up = in_item; up && up != in_root; up = up->get_parent()) {
		if (up->is_collapsed()) {
			return true;
		}
	}
	return false;
}

} // namespace

Entity *StageEditor::get_scene_node() const {
	RETURN_VALUE_IF(!is_inside_stage(), nullptr);

	return get_stage()->get_edited_scene_root();
}

EntityPath StageEditor::_get_node_path(Entity *in_node_arg) const {
	Entity *scene = get_scene_node();
	return likely(scene) ? scene->get_path_to(in_node_arg) : EntityPath();
}

Entity *StageEditor::_get_node(const EntityPath &in_path) const {
	Entity *scene = get_scene_node();
	return likely(scene) ? scene->get_entity(in_path) : nullptr;
}

PackedStringArray StageEditor::_get_node_warnings(Entity *in_node_arg) const {
	PackedStringArray warnings = in_node_arg->get_configuration_warnings();

	// Controls are left out, because anchors give a scene root a reason to sit off the origin.
	const Entity2D *node_2d = Object::cast_to<Entity2D>(in_node_arg);
	const Entity3D *node_3d = Object::cast_to<Entity3D>(in_node_arg);
	const bool moved = (node_2d && !node_2d->get_position().is_zero_approx()) || (node_3d && !node_3d->get_position().is_zero_approx());
	if (moved && in_node_arg == get_scene_node()) {
		warnings.append(TTR("The root node of a scene is recommended to not be transformed, since instances of the scene will usually override this. Reset the transform and reload the scene to remove this warning."));
	}

	if (accessibility_warnings) {
		warnings.append_array(in_node_arg->get_accessibility_configuration_warnings());
	}
	return warnings;
}

bool StageEditor::_is_allowed_type(Entity *in_node_arg) const {
	for (const StringName &type : valid_types) {
		if (in_node_arg->is_class(type) || EditorNode::get_singleton()->is_object_of_custom_type(in_node_arg, type) || stage_rules::has_script_path(in_node_arg, type)) {
			return true;
		}
	}
	return false;
}

void StageEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_connect_stage();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_disconnect_stage();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
			[[fallthrough]];
		}
		case NOTIFICATION_TRANSLATION_CHANGED: {
			// Icons, colors and texts are stored in the rows, so build them again.
			_reset();
			_update_tree();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_refresh_after_show();
		} break;

		case NOTIFICATION_APPLICATION_FOCUS_OUT:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			_reset_visibility_drag();
		} break;
	}
}

// Connecting and disconnecting read one list, so no signal can be left behind.
LocalVector<StageEditor::StageLink> StageEditor::_stage_links() {
	return {
		{ CACHED_NAME("stage_changed"), member_callable(this, &StageEditor::_stage_changed) },
		{ CACHED_NAME("stage_run_mode_changed"), member_callable(this, &StageEditor::_stage_run_mode_changed) },
		{ CACHED_NAME("entity_added"), member_callable(this, &StageEditor::_node_added) },
		{ CACHED_NAME("entity_removed"), member_callable(this, &StageEditor::_node_removed) },
		{ CACHED_NAME("entity_renamed"), member_callable(this, &StageEditor::_node_renamed) },
		{ SCENE_NAME(entity_configuration_warning_changed), member_callable(this, &StageEditor::_warning_changed) },
	};
}

void StageEditor::_connect_stage() {
	for (const StageLink &link : _stage_links()) {
		get_stage()->connect(link.signal, link.callable);
	}
	tree->connect("item_collapsed", member_callable(this, &StageEditor::_cell_collapsed));

	_update_tree();
}

void StageEditor::_disconnect_stage() {
	for (const StageLink &link : _stage_links()) {
		get_stage()->disconnect(link.signal, link.callable);
	}
	tree->disconnect("item_collapsed", member_callable(this, &StageEditor::_cell_collapsed));
}

void StageEditor::_apply_theme() {
	// Hovering a drag waits twice the usual time before it unfolds, so the node can be inspected first.
	tree->add_theme_constant_override("dragging_unfold_wait_msec", (float)GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds") * 1000 * 2);
	tree->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
}

// Brings the selected entity, or the only marked one, into view.
void StageEditor::_refresh_after_show() {
	if (!is_visible()) {
		return;
	}

	Entity *wanted = selected;
	if (!wanted && marked.size() == 1) {
		wanted = *marked.begin();
	}
	TreeItem *item = wanted ? _find(tree->get_root(), _get_node_path(wanted)) : nullptr;

	if (!update_when_invisible) {
		member_callable(this, &StageEditor::_update_tree).call_deferred(item != nullptr);
	} else if (item) {
		member_callable(this, &StageEditor::_tree_scroll_to_item).call_deferred(item->get_instance_id(), true);
	}
}

TreeItem *StageEditor::_find(TreeItem *in_node_arg, const EntityPath &in_path) {
	if (!in_node_arg || EntityPath(in_node_arg->get_metadata(0)) == in_path) {
		return in_node_arg;
	}

	for (TreeItem *child = in_node_arg->get_first_child(); child; child = child->get_next()) {
		if (TreeItem *found = _find(child, in_path)) {
			return found;
		}
	}
	return nullptr;
}

void StageEditor::set_selected(Entity *in_node_arg, bool in_emit_selected) {
	RETURN_IF(blocked > 0);

	if (pending_test_update) {
		_test_update_tree();
	}
	if (tree_dirty) {
		_update_tree();
	}
	if (selected == in_node_arg) {
		return;
	}
	selected = in_node_arg;

	TreeItem *item = in_node_arg ? _find(tree->get_root(), _get_node_path(in_node_arg)) : nullptr;
	// Without auto expand, a row under a folded one stays unselected.
	if (item && (auto_expand_selected || !_stage_is_folded_away(item, tree->get_root()))) {
		if (auto_expand_selected) {
			for (TreeItem *up = item->get_parent(); up; up = up->get_parent()) {
				up->set_collapsed(false);
			}
		}
		item->select(0);
		tree->ensure_cursor_is_visible();
	}

	if (in_emit_selected) {
		emit_signal(CACHED_NAME("node_selected"));
	}
}

Entity *StageEditor::get_selected() {
	return selected;
}

void StageEditor::_selected_changed() {
	TreeItem *s = tree->get_selected();
	RETURN_IF_NULL(s);

	Entity *node = _get_node(s->get_metadata(0));
	if (node == selected) {
		return;
	}
	selected = node;

	blocked++;
	emit_signal(CACHED_NAME("node_selected"));
	blocked--;
}

void StageEditor::_deselect_items() {
	if (editor_selection) {
		editor_selection->clear();
		emit_signal(CACHED_NAME("node_changed"));
	}
}

void StageEditor::_cell_multi_selected(Object *in_object, int in_cell, bool in_selected) {
	TreeItem *item = Object::cast_to<TreeItem>(in_object);
	RETURN_IF_NULL(item);

	Entity *node = item->is_visible() ? _get_node(item->get_metadata(0)) : nullptr;
	if (!node || !editor_selection) {
		return;
	}

	if (in_selected) {
		editor_selection->add_entity(node);
	} else {
		editor_selection->remove_entity(node);
	}

	// One node is announced by _selected_changed(). Several are announced once, after the last one.
	if (editor_selection->get_selection().size() > 1 && !pending_selection_update) {
		pending_selection_update = true;
		member_callable(this, &StageEditor::_process_selection_update).call_deferred();
	}
}

void StageEditor::_process_selection_update() {
	pending_selection_update = false;
	emit_signal(CACHED_NAME("node_changed"));
}

void StageEditor::_selection_changed() {
	if (editor_selection && tree->get_root()) {
		_update_selection(tree->get_root());
	}
}

// Copies the editor selection onto the rows.
void StageEditor::_update_selection(TreeItem *item) {
	RETURN_IF_NULL(item);

	const EntityPath path = item->get_metadata(0);
	if (!is_inside_stage() || !get_scene_node() || !get_scene_node()->has_entity(path)) {
		return;
	}
	Entity *node = _get_node(path);
	if (!node) {
		return;
	}

	const bool wanted = editor_selection->is_selected(node);
	if (wanted && !item->is_selected(0)) {
		item->select(0);
	} else if (!wanted && item->is_selected(0)) {
		TreeItem *cursor = tree->get_selected();
		item->deselect(0);
		// Deselecting moves the cursor, so put it back.
		if (cursor) {
			cursor->set_as_cursor(0);
		}
	}

	for (TreeItem *child = item->get_first_child(); child; child = child->get_next()) {
		_update_selection(child);
	}
}

void StageEditor::_cell_collapsed(Object *in_obj) {
	TreeItem *item = Object::cast_to<TreeItem>(in_obj);
	if (updating_tree || !can_rename || !item) {
		return;
	}

	Entity *n = _get_node(item->get_metadata(0));
	RETURN_IF_NULL(n);

	n->set_display_folded(item->is_collapsed());
}

void StageEditor::_tree_scroll_to_item(ObjectID in_item_id, bool in_center_on_item) {
	RETURN_IF_NULL(tree);
	if (TreeItem *item = ObjectRegistry::get_instance<TreeItem>(in_item_id)) {
		tree->scroll_to_item(item, in_center_on_item);
	}
}

void StageEditor::_update_marking_list(const HashSet<Entity *> &in_marked) {
	for (Entity *node : in_marked) {
		if (cache.revive(node)) {
			cache.mark_dirty(node);
			cache.mark_children_dirty(node);
		}
	}
}

void StageEditor::set_marked(const HashSet<Entity *> &in_marked, bool in_selectable, bool in_children_selectable) {
	_update_if_clean();

	// Both the rows that lose the mark and those that gain it are drawn again.
	_update_marking_list(marked);
	_update_marking_list(in_marked);
	marked = in_marked;
	marked_selectable = in_selectable;
	marked_children_selectable = in_children_selectable;

	_update_tree();
}

void StageEditor::set_marked(Entity *in_marked, bool in_selectable, bool in_children_selectable) {
	HashSet<Entity *> one;
	if (in_marked) {
		one.insert(in_marked);
	}
	set_marked(one, in_selectable, in_children_selectable);
}

TreeItem *StageEditor::get_node_item(Entity *in_node_arg) const {
	return cache.item_of(in_node_arg);
}

void StageEditor::set_filter(const String &in_filter) {
	filter = in_filter;
	_update_filter(true);
}

String StageEditor::get_filter() const {
	return filter;
}

String StageEditor::get_filter_term_warning() {
	return filter_term_warning;
}

void StageEditor::set_show_all_nodes(bool in_show_all_nodes) {
	show_all_nodes = in_show_all_nodes;
	_update_filter(true);
}

void StageEditor::set_as_scene_tree_dock() {
	is_scene_tree_dock = true;
	cache.counts_resources = true;
	tree->set_theme_type_variation("StageTree");
}

void StageEditor::set_display_foreign_nodes(bool in_display) {
	display_foreign = in_display;
	_update_tree();
}

void StageEditor::clear_cache() {
	cache.force_update = true;
	member_callable(this, &StageEditor::_update_tree).call_deferred(false);
	tree_dirty = true;
}

void StageEditor::set_valid_types(const Vector<StringName> &in_valid) {
	valid_types = in_valid;
	clear_cache();
}

void StageEditor::set_editor_selection(EditorSelection *in_selection) {
	editor_selection = in_selection;
	tree->set_select_mode(Tree::SELECT_MULTI);
	tree->set_cursor_can_exit_tree(false);
	editor_selection->connect("selection_changed", member_callable(this, &StageEditor::_selection_changed));
}

void StageEditor::_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button == MouseButton::RIGHT) {
		_rmb_select(in_pos_arg);
	}
}

void StageEditor::_rmb_select(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button == MouseButton::RIGHT) {
		emit_signal(CACHED_NAME("rmb_pressed"), tree->get_screen_position() + in_pos_arg);
	}
}

void StageEditor::set_auto_expand_selected(bool in_auto, bool in_update_settings) {
	if (in_update_settings) {
		EditorSettings::get_singleton()->set("docks/scene_tree/auto_expand_to_selected", in_auto);
	}
	auto_expand_selected = in_auto;
}

void StageEditor::set_hide_filtered_out_parents(bool in_hide, bool in_update_settings) {
	if (in_hide == hide_filtered_out_parents) {
		return;
	}
	if (in_update_settings) {
		EditorSettings::get_singleton()->set("docks/scene_tree/hide_filtered_out_parents", in_hide);
	}
	hide_filtered_out_parents = in_hide;

	if (in_hide) {
		_update_filter();
	} else {
		// Rows that were moved up go back only when they are built again.
		cache.force_update = true;
		_update_tree();
	}
}

void StageEditor::set_accessibility_warnings(bool in_enable, bool in_update_settings) {
	if (in_update_settings) {
		EditorSettings::get_singleton()->set("docks/scene_tree/accessibility_warnings", in_enable);
	}
	accessibility_warnings = in_enable;
}

void StageEditor::set_connect_to_script_mode(bool in_enable) {
	connect_to_script_mode = in_enable;
	_update_tree();
}

void StageEditor::set_connecting_signal(bool in_enable) {
	connecting_signal = in_enable;
	_update_tree();
}

void StageEditor::set_update_when_invisible(bool in_enable) {
	update_when_invisible = in_enable;
	_update_tree();
}

void StageEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_tree"), &StageEditor::_update_tree, DEFVAL(false)); // Still used by UndoRedo.

	ClassRegistry::bind_method(D_METHOD("update_tree"), &StageEditor::update_tree);

	ADD_SIGNAL(MethodInfo("rows_changed"));
	ADD_SIGNAL(MethodInfo("node_selected"));
	ADD_SIGNAL(MethodInfo("entity_renamed"));
	ADD_SIGNAL(MethodInfo("node_prerename"));
	ADD_SIGNAL(MethodInfo("node_changed"));
	ADD_SIGNAL(MethodInfo("nodes_dragged"));
	ADD_SIGNAL(MethodInfo("nodes_rearranged", PropertyInfo(Variant::ARRAY, "paths"), PropertyInfo(Variant::OBJECT, "to_parent"), PropertyInfo(Variant::INT, "type")));
	ADD_SIGNAL(MethodInfo("files_dropped", PropertyInfo(Variant::PACKED_STRING_ARRAY, "files"), PropertyInfo(Variant::OBJECT, "to_parent"), PropertyInfo(Variant::INT, "type")));
	ADD_SIGNAL(MethodInfo("script_dropped", PropertyInfo(Variant::STRING, "file"), PropertyInfo(Variant::OBJECT, "to_parent")));
	ADD_SIGNAL(MethodInfo("rmb_pressed", PropertyInfo(Variant::VECTOR2, "position")));

	ADD_SIGNAL(MethodInfo("open"));
	ADD_SIGNAL(MethodInfo("open_script"));
}

void StageEditor::_build_tree_widget(bool in_label) {
	if (in_label) {
		Label *title = heap_new(Label);
		title->set_theme_type_variation("HeaderSmall");
		title->set_position(Point2(10, 0));
		title->set_text(TTRC("Scene Tree (Nodes):"));
		add_child(title);
	}

	tree = heap_new(Tree);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_anchor(SIDE_RIGHT, ANCHOR_END);
	tree->set_anchor(SIDE_BOTTOM, ANCHOR_END);
	// Leaves room for the title above the tree.
	tree->set_begin(Point2(0, in_label ? 18 : 0));
	tree->set_end(Point2(0, 0));
	tree->set_allow_reselect(true);
	tree->add_theme_constant_override("button_margin", 0);
	add_child(tree);

	SET_DRAG_FORWARDING_GCD(tree, StageEditor);
	if (can_rename) {
		tree->set_allow_rmb_select(true);
		tree->connect("item_mouse_selected", member_callable(this, &StageEditor::_rmb_select));
		tree->connect("empty_clicked", member_callable(this, &StageEditor::_empty_clicked));
	}

	tree->connect("cell_selected", member_callable(this, &StageEditor::_selected_changed));
	tree->connect("item_edited", member_callable(this, &StageEditor::_edited));
	tree->connect("multi_selected", member_callable(this, &StageEditor::_cell_multi_selected));
	tree->connect("button_clicked", member_callable(this, &StageEditor::_cell_button_pressed));
	tree->connect("nothing_selected", member_callable(this, &StageEditor::_deselect_items));
	tree->connect(SCENE_NAME(gui_input), member_callable(this, &StageEditor::_gui_input));
	tree->connect(SCENE_NAME(draw), member_callable(this, &StageEditor::_draw_kind_names));
}

void StageEditor::_build_dialogs() {
	error = heap_new(AcceptDialog);
	add_child(error);

	warning = heap_new(AcceptDialog);
	add_child(warning);
	warning->set_title(TTRC("Node Configuration Warning!"));
	warning->set_flag(Window::FLAG_POPUP, true);

	update_timer = heap_new(Timer);
	update_timer->connect("timeout", member_callable(this, &StageEditor::_update_tree).bind(false));
	update_timer->set_one_shot(true);
	update_timer->set_wait_time(0.5);
	add_child(update_timer);

	update_node_tooltip_delay = heap_new(Timer);
	update_node_tooltip_delay->set_wait_time(0.5);
	update_node_tooltip_delay->set_one_shot(true);
	add_child(update_node_tooltip_delay);
}

void StageEditor::_build_revoke_prompt() {
	revoke.dialog = heap_new(ConfirmationDialog);
	revoke.dialog->set_ok_button_text(TTRC("Revoke"));
	add_child(revoke.dialog);
	revoke.dialog->connect(SCENE_NAME(confirmed), member_callable(this, &StageEditor::_update_ask_before_revoking_unique_name));

	VBoxContainer *column = heap_new(VBoxContainer);
	revoke.dialog->add_child(column);
	revoke.question = heap_new(Label);
	revoke.question->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	column->add_child(revoke.question);
	revoke.never_again = heap_new(CheckBox(TTRC("Don't Ask Again")));
	revoke.never_again->set_tooltip_text(TTRC("This dialog can also be enabled/disabled in the Editor Settings: Docks > Scene Tree > Ask Before Revoking Unique Name."));
	column->add_child(revoke.never_again);
}

StageEditor::StageEditor(bool in_label, bool in_can_rename, bool in_can_open_instance) :
		can_rename(in_can_rename), can_open_instance(in_can_open_instance) {
	_build_tree_widget(in_label);
	_build_dialogs();
	_build_revoke_prompt();
	ClassRegistry::get_inheriters_from_class("Script", script_types);
}
