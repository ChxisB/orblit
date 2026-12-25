/**************************************************************************/
/*  stage_editor_rows.cpp                                                 */

// What one row shows: its name, color, buttons, tooltip and kind.

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/stage_editor.h"
#include "editor/scene/stage_kind_names.h"
#include "editor/scene/stage_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/prefab.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/entity.h"
#include "scene/stage/timer.h"
#include "scene/stage/window.h"

namespace {

// The kind is a little smaller than the name, so it reads as a note on it.
constexpr int KIND_NAME_SIZE_STEP = 2;
// Pixels at 100 percent scale.
constexpr int KIND_NAME_EDGE = 6;
constexpr int KIND_NAME_GAP = 6;
constexpr int KIND_NAME_NAME_ROOM = 12;

// A function, because a StringName built at load time runs before the name table exists.
const StringName &_stage_kind_meta() {
	return CACHED_NAME("_kind_name");
}

int _stage_row_depth(const TreeItem *in_item) {
	int depth = 0;
	for (const TreeItem *up = in_item->get_parent(); up != nullptr; up = up->get_parent()) {
		depth++;
	}
	return depth;
}

// The signals stay connected for the life of the entity, so each is connected once.
void _stage_watch(Entity *in_node, const StringName &in_signal, const Callable &in_handler) {
	if (!in_node->is_connected(in_signal, in_handler)) {
		in_node->connect(in_signal, in_handler.bind(in_node));
	}
}

bool _stage_is_custom_type_script(Entity *in_node, const Ref<Script> &in_script) {
	return EditorNode::get_singleton()->get_object_custom_type_base(in_node) == in_script;
}

StringName _stage_visibility_icon(bool in_shown) {
	return in_shown ? CACHED_NAME("GuiVisibilityVisible") : CACHED_NAME("GuiVisibilityHidden");
}

} // namespace

void StageEditor::_update_node(Entity *in_node_arg, TreeItem *in_item, bool in_part_of_subscene) {
	_reset_row(in_node_arg, in_item, in_part_of_subscene);
	_watch_node(in_node_arg);
	if (connecting_signal) {
		_add_signal_script_button(in_node_arg, in_item);
	}
	_tint_row(in_node_arg, in_item, in_part_of_subscene);

	// The order of these calls is the order of the buttons in the row.
	if (can_rename) {
		_add_warning_button(in_node_arg, in_item);
		_add_unique_name_button(in_node_arg, in_item);
		_add_link_button(in_node_arg, in_item);
	}
	_watch_description(in_node_arg, in_item);
	// Only the dock can have these. The other trees crash with them.
	if (can_open_instance && is_scene_tree_dock) {
		_add_script_button(in_node_arg, in_item);
		_add_toggle_buttons(in_node_arg, in_item);
		_add_visibility_button(in_node_arg, in_item);
		_add_pin_button(in_node_arg, in_item);
	}
	_select_row(in_node_arg, in_item);
}

// A row is drawn again over the old one, so whatever a later step may skip starts from zero.
void StageEditor::_reset_row(Entity *in_node_arg, TreeItem *in_item, bool in_part_of_subscene) {
	in_item->clear_buttons();
	in_item->remove_meta(CACHED_NAME("custom_color"));
	in_item->clear_custom_color(0);
	in_item->set_selectable(0, true);

	in_item->set_text(0, in_node_arg->get_name());
	in_item->set_text_overrun_behavior(0, TextSystem::OVERRUN_NO_TRIMMING);
	if (can_rename) {
		if (!in_part_of_subscene) {
			in_item->set_editable(0, true);
		}
		if (in_node_arg->is_displayed_folded()) {
			in_item->set_collapsed(true);
		}
	}

	in_item->set_icon(0, EditorNode::get_singleton()->get_object_icon(in_node_arg));
	in_item->set_metadata(0, _get_node_path(in_node_arg));
	in_item->set_meta(_stage_kind_meta(), is_scene_tree_dock ? StageKindNames::get_plain_name(in_node_arg->get_class_name()) : String());
}

void StageEditor::_watch_node(Entity *in_node_arg) {
	_stage_watch(in_node_arg, "child_order_changed", member_callable(this, &StageEditor::_node_child_order_changed));
	_stage_watch(in_node_arg, "editor_state_changed", member_callable(this, &StageEditor::_node_editor_state_changed));
	if (connecting_signal || (can_open_instance && is_scene_tree_dock)) {
		_stage_watch(in_node_arg, CoreStringName(script_changed), member_callable(this, &StageEditor::_node_script_changed));
	}
}

// While a signal is being connected, every entity with a script says so.
void StageEditor::_add_signal_script_button(Entity *in_node_arg, TreeItem *in_item) {
	const Ref<Script> script = in_node_arg->get_script();
	if (script.is_null()) {
		return;
	}
	in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Script")), BUTTON_SCRIPT);
	if (_stage_is_custom_type_script(in_node_arg, script)) {
		// The script of a custom type is shown and cannot be opened.
		in_item->set_button_disabled(0, in_item->get_button_count(0) - 1, true);
	}
}

Color StageEditor::_editor_color(const StringName &in_name) const {
	return get_theme_color(in_name, EditorStringName(Editor));
}

// One rule wins, and the order here is their precedence.
void StageEditor::_tint_row(Entity *in_node_arg, TreeItem *in_item, bool in_part_of_subscene) {
	if (connect_to_script_mode) {
		_tint_for_connecting(in_node_arg, in_item);
	} else if (in_part_of_subscene) {
		if (valid_types.is_empty()) {
			_set_item_custom_color(in_item, _editor_color(CACHED_NAME("warning_color")));
		}
	} else if (marked.has(in_node_arg)) {
		_label_marked(in_node_arg, in_item);
		in_item->set_selectable(0, marked_selectable);
		_set_item_custom_color(in_item, _editor_color(CACHED_NAME("accent_color")));
	} else if (is_scene_tree_dock && !in_node_arg->can_run()) {
		_set_item_custom_color(in_item, _editor_color(CACHED_NAME("font_disabled_color")));
	} else if (!marked_selectable && !marked_children_selectable) {
		_tint_under_marked(in_node_arg, in_item);
	}
}

void StageEditor::_label_marked(Entity *in_node_arg, TreeItem *in_item) {
	String label = in_node_arg->get_name();
	if (connecting_signal) {
		label += " " + TTR("(Connecting From)");
	}
	in_item->set_text(0, label);
}

void StageEditor::_tint_for_connecting(Entity *in_node_arg, TreeItem *in_item) {
	Color accent = _editor_color(CACHED_NAME("accent_color"));

	// Only a script of the user's own can take a new function.
	const Ref<Script> script = in_node_arg->get_script();
	if (script.is_null() || _stage_is_custom_type_script(in_node_arg, script)) {
		_set_item_custom_color(in_item, _editor_color(CACHED_NAME("font_disabled_color")));
		in_item->set_selectable(0, false);
		accent.a *= 0.7;
	}

	if (marked.has(in_node_arg)) {
		_label_marked(in_node_arg, in_item);
		_set_item_custom_color(in_item, accent);
	}
}

// Rows below a marked entity are ruled out with it.
void StageEditor::_tint_under_marked(Entity *in_node_arg, TreeItem *in_item) {
	for (Entity *up = in_node_arg; up; up = up->get_parent()) {
		if (marked.has(up)) {
			in_item->set_selectable(0, false);
			_set_item_custom_color(in_item, _editor_color(CACHED_NAME("error_color")));
			return;
		}
	}
}

void StageEditor::_add_warning_button(Entity *in_node_arg, TreeItem *in_item) {
	const PackedStringArray warnings = _get_node_warnings(in_node_arg);
	if (warnings.is_empty()) {
		return;
	}
	const Ref<Texture2D> icon = get_editor_theme_icon(stage_rules::warning_icon_name(warnings.size()));
	in_item->add_button(0, icon, BUTTON_WARNING, false, TTR("Node configuration warning:") + stage_rules::warning_tooltip_list(warnings));
}

void StageEditor::_add_unique_name_button(Entity *in_node_arg, TreeItem *in_item) {
	if (!in_node_arg->is_unique_name_in_owner()) {
		return;
	}
	// Only a unique name that belongs to the edited scene can be revoked here.
	const bool locked = in_node_arg->get_owner() != EditorNode::get_singleton()->get_edited_scene();
	String tip = vformat(TTR("This node can be accessed from anywhere within the scene it belongs to by using the '%s' prefix in the node path."), UNIQUE_NODE_PREFIX);
	if (!locked) {
		tip += "\n" + TTR("Click to disable this.");
	}
	in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("SceneUniqueName")), BUTTON_UNIQUE, locked, tip);
}

void StageEditor::_add_link_button(Entity *in_node_arg, TreeItem *in_item) {
	const stage_rules::LinkSummary links = stage_rules::summarize_links(in_node_arg);
	if (links.tooltip.is_empty()) {
		return;
	}
	const StageEditorButton target = links.opens_groups ? BUTTON_GROUPS : BUTTON_SIGNALS;
	in_item->add_button(0, get_editor_theme_icon(links.icon), target, false, links.tooltip);
}

void StageEditor::_watch_description(Entity *in_node_arg, TreeItem *in_item) {
	_update_node_tooltip(in_node_arg, in_item);

	// The item is bound into the connection, so a row that is built again connects again.
	const Callable delayed = member_callable(this, &StageEditor::_queue_update_node_tooltip);
	if (in_node_arg->is_connected("editor_description_changed", delayed)) {
		in_node_arg->disconnect("editor_description_changed", delayed);
	}
	in_node_arg->connect("editor_description_changed", delayed.bind(in_item));
}

// The description changes with every key press, so the tooltip waits for a pause.
void StageEditor::_queue_update_node_tooltip(Entity *in_node_arg, TreeItem *in_item) {
	const Callable refresh = member_callable(this, &StageEditor::_update_node_tooltip);
	if (update_node_tooltip_delay->is_connected("timeout", refresh)) {
		update_node_tooltip_delay->disconnect("timeout", refresh);
	}
	update_node_tooltip_delay->connect("timeout", refresh.bind(in_node_arg, in_item));
	update_node_tooltip_delay->start();
}

void StageEditor::_update_node_tooltip(Entity *in_node_arg, TreeItem *in_item) {
	// The name comes first, so one that is too long for its row can still be read.
	String tooltip = in_node_arg->get_name();

	const bool is_root = in_node_arg == get_scene_node();
	if (is_root && in_node_arg->get_scene_inherited_state().is_valid()) {
		_add_open_scene_button(in_item);
		tooltip += String("\n" + TTR("Inherits:") + " " + in_node_arg->get_scene_inherited_state()->get_path());
	} else if (!is_root && in_node_arg->is_instance() && can_open_instance) {
		_add_open_scene_button(in_item);
		tooltip += String("\n" + TTR("Instance:") + " " + in_node_arg->get_scene_file_path());
	}

	const StringName custom_type = EditorNode::get_singleton()->get_object_custom_type_name(in_node_arg);
	tooltip += "\n" + TTR("Type:") + " " + (custom_type != StringName() ? String(custom_type) : in_node_arg->get_class());

	const String description = in_node_arg->get_editor_description();
	if (!description.is_empty()) {
		tooltip += stage_rules::wrapped_description(description);
	}
	in_item->set_tooltip_text(0, tooltip);
}

// The tooltip is written often, so the button goes on only once.
void StageEditor::_add_open_scene_button(TreeItem *in_item) {
	if (in_item->get_button_by_id(0, BUTTON_SUBSCENE) == -1) {
		in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("InstanceOptions")), BUTTON_SUBSCENE, false, TTR("Open in Editor"));
	}
}

void StageEditor::_add_script_button(Entity *in_node_arg, TreeItem *in_item) {
	const Ref<Script> script = in_node_arg->get_script();
	if (script.is_null()) {
		return;
	}

	// A button takes its tooltip when it is added, so the notes are gathered first.
	String notes;
	Color tint = Color(1, 1, 1);
	if (script->is_tool()) {
		if (Engine::get_singleton()->is_recovery_mode_hint()) {
			notes += "\n" + TTR("This script can run in the editor.\nIt is currently disabled due to recovery mode.");
			tint = _editor_color(CACHED_NAME("warning_color"));
		} else {
			notes += "\n" + TTR("This script is currently running in the editor.");
			tint = _editor_color(CACHED_NAME("accent_color"));
		}
	}
	if (_stage_is_custom_type_script(in_node_arg, script)) {
		notes += "\n" + TTR("This script is a custom type.");
		tint.a = 0.5;
	}

	in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Script")), BUTTON_SCRIPT, false, TTR("Open Script:") + " " + script->get_path() + notes);
	in_item->set_button_color(0, in_item->get_button_count(0) - 1, tint);
}

// The lock and group marks that the 2D and 3D views also obey.
void StageEditor::_add_toggle_buttons(Entity *in_node_arg, TreeItem *in_item) {
	if (in_node_arg->has_meta("_edit_lock_")) {
		in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Lock")), BUTTON_LOCK, false, TTR("Node is locked.\nClick to unlock it."));
	}
	if (in_node_arg->has_meta("_edit_group_")) {
		in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Group")), BUTTON_GROUP, false, TTR("Children are not selectable.\nClick to make them selectable."));
	}
}

void StageEditor::_add_visibility_button(Entity *in_node_arg, TreeItem *in_item) {
	// Asked by name, because the classes that can be hidden share no base class for it.
	if (!in_node_arg->has_method(SCENE_NAME(is_visible)) || !in_node_arg->has_method(CACHED_NAME("set_visible")) || !in_node_arg->has_signal(SCENE_NAME(visibility_changed))) {
		return;
	}
	const bool shown = in_node_arg->call(SCENE_NAME(is_visible));
	in_item->add_button(0, get_editor_theme_icon(_stage_visibility_icon(shown)), BUTTON_VISIBILITY, false, TTR("Toggle Visibility"));
	_stage_watch(in_node_arg, SCENE_NAME(visibility_changed), member_callable(this, &StageEditor::_node_visibility_changed));
	_update_visibility_color(in_node_arg, in_item);
}

void StageEditor::_add_pin_button(Entity *in_node_arg, TreeItem *in_item) {
	if (!in_node_arg->is_class("AnimationMixer")) {
		return;
	}
	AnimationPlayerEditor *animation = AnimationPlayerEditor::get_singleton();
	if (animation->get_editing_node() == in_node_arg && animation->is_pinned()) {
		in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Pin")), BUTTON_PIN, false, TTR("AnimationPlayer is pinned.\nClick to unpin."));
	}
}

void StageEditor::_select_row(Entity *in_node_arg, TreeItem *in_item) {
	if (editor_selection && editor_selection->is_selected(in_node_arg)) {
		in_item->select(0);
	}
	if (selected != in_node_arg) {
		return;
	}
	// With several rows selected, `selected` only places the cursor.
	if (editor_selection) {
		in_item->set_as_cursor(0);
	} else {
		in_item->select(0);
	}
}

void StageEditor::_node_visibility_changed(Entity *in_node_arg) {
	// The signal stays connected across tab switches. An entity without a row is from another tab.
	const StageNodeCache::Row *row = cache.find_live(in_node_arg);
	if (!row || (in_node_arg != get_scene_node() && !in_node_arg->get_owner())) {
		return;
	}

	// A row that the filter moved up is looked up by its path instead.
	const EntityPath path = _get_node_path(in_node_arg);
	TreeItem *item = row->item && row->item->get_metadata(0) == path ? row->item : _find(tree->get_root(), path);
	if (!item) {
		return;
	}

	int idx = item->get_button_by_id(0, BUTTON_VISIBILITY);
	RETURN_IF(idx == -1);

	bool shown = false;
	if (in_node_arg->has_method(SCENE_NAME(is_visible))) {
		shown = in_node_arg->call(SCENE_NAME(is_visible));
		if (Object::cast_to<CanvasItem>(in_node_arg) || Object::cast_to<CanvasLayer>(in_node_arg) || Object::cast_to<Window>(in_node_arg)) {
			CanvasItemEditor::get_singleton()->get_viewport_control()->queue_redraw();
		}
	}

	item->set_button(0, idx, get_editor_theme_icon(_stage_visibility_icon(shown)));
	_update_visibility_color(in_node_arg, item);
}

// Dimmed while a hidden parent keeps the entity off the screen.
void StageEditor::_update_visibility_color(Entity *in_node_arg, TreeItem *in_item) {
	if (!in_node_arg->has_method(CACHED_NAME("is_visible_in_stage"))) {
		return;
	}
	const bool on_screen = in_node_arg->call("is_visible_in_stage");
	const Color tint(1, 1, 1, on_screen ? 1.0f : 0.6f);
	in_item->set_button_color(0, in_item->get_button_by_id(0, BUTTON_VISIBILITY), tint);
}

// The meta keeps the color, so the filter can take it off and put it back.
void StageEditor::_set_item_custom_color(TreeItem *in_item, Color in_color) {
	in_item->set_custom_color(0, in_color);
	in_item->set_meta(CACHED_NAME("custom_color"), in_color);
}

// The kind sits at the right of the row, before its buttons, because the tree
// draws a cell as one run of text in one color and offers no spot after the name.
String StageEditor::describe_rows(const Tree *in_tree) {
	int count = 0;
	TreeItem *item = in_tree->get_root();
	// A hidden root is still a visible item, but it has no row.
	if (item && in_tree->is_root_hidden()) {
		item = item->get_next_in_tree();
	}
	for (; item; item = item->get_next_in_tree()) {
		count += item->is_visible_in_tree();
	}
	return vformat(TTRN("%d thing", "%d things", count), count);
}

void StageEditor::_draw_kind_names() {
	TreeItem *item = tree->get_item_at_position(Point2(1, 1));
	if (item == nullptr) {
		return;
	}
	const Ref<Font> font = tree->get_theme_font(SCENE_NAME(font), CACHED_NAME("Tree"));
	const int font_size = MAX(tree->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Tree")) - KIND_NAME_SIZE_STEP, 1);
	const Color color = get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor));
	const float scroll_width = tree->get_vscroll_bar()->is_visible() ? tree->get_vscroll_bar()->get_size().x : 0;
	const float edge = tree->get_size().x - scroll_width - EDSCALE_RND(KIND_NAME_EDGE);
	const float name_room = EDSCALE_RND(KIND_NAME_NAME_ROOM);
	const float row_step = tree->get_item_rect(item, 0).size.y;
	float row_top = tree->get_item_rect(item, 0).position.y;
	for (; item != nullptr && row_top < tree->get_size().y; item = item->get_next_visible(), row_top += row_step) {
		const String kind = item->get_meta(_stage_kind_meta(), String());
		if (kind.is_empty()) {
			continue;
		}
		const int buttons = item->get_button_count(0);
		const float right = buttons > 0 ? tree->get_item_rect(item, 0, 0).position.x - EDSCALE_RND(KIND_NAME_GAP) : edge;
		const float width = font->get_string_size(kind, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;
		// The tree measures the icon, name and buttons. The indent is one margin for each level.
		const float used = (_stage_row_depth(item) + 1) * tree->get_theme_constant(CACHED_NAME("item_margin")) + item->get_minimum_size(0).x;
		if (used + width + name_room > edge) {
			continue;
		}
		const float baseline = row_top + (row_step - font->get_height(font_size)) * 0.5 + font->get_ascent(font_size);
		tree->draw_string(font, Point2(right - width, baseline), kind, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, color);
	}
}
