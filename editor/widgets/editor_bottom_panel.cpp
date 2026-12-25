/**************************************************************************/
/*  editor_bottom_panel.cpp                                               */

#include "editor_bottom_panel.h"

#include "core/object/callable_mp.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"

void EditorBottomPanel::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			set_accessibility_region(true);
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			pin_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Pin")));
			expand_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ExpandBottomDock")));
		} break;
	}
}

void EditorBottomPanel::_on_tab_changed(int in_idx_arg) {
	_update_center_split_offset();
	_repaint();
	if (in_idx_arg >= 0 && in_idx_arg < get_tab_count()) {
		set_accessibility_name(get_tab_title(in_idx_arg));
	}
}

void EditorBottomPanel::_theme_changed() {
	if (get_current_tab() == -1) {
		// Hide panel when not showing anything.
		remove_theme_style_override(SCENE_NAME(panel));
		remove_theme_style_override(CACHED_NAME("tabbar_background"));
	} else {
		add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("BottomPanel"), EditorStringName(EditorStyles)));
		add_theme_style_override(CACHED_NAME("tabbar_background"), get_theme_stylebox(CACHED_NAME("BottomPanelOpenBar"), EditorStringName(EditorStyles)));
	}
}

void EditorBottomPanel::set_bottom_panel_offset(int in_offset_arg) {
	EditorDock *current_tab = Object::cast_to<EditorDock>(get_current_tab_control());
	if (current_tab) {
		dock_offsets[current_tab->get_effective_layout_key()] = in_offset_arg;
	}
}

int EditorBottomPanel::get_bottom_panel_offset() {
	EditorDock *current_tab = Object::cast_to<EditorDock>(get_current_tab_control());
	if (current_tab) {
		return dock_offsets[current_tab->get_effective_layout_key()];
	}
	return 0;
}

void EditorBottomPanel::_repaint() {
	bool panel_collapsed = get_current_tab() == -1;

	if (panel_collapsed && get_popup()) {
		set_popup(nullptr);
	} else if (!panel_collapsed && !get_popup()) {
		set_popup(dock_context_popup);
	}
	if (!panel_collapsed && (previous_tab != -1)) {
		return;
	}
	previous_tab = get_current_tab();

	DockSplitContainer *center_split = EditorNode::get_center_split();
	RETURN_IF_NULL(center_split);

	center_split->set_dragger_visibility(panel_collapsed ? SplitContainer::DRAGGER_HIDDEN : SplitContainer::DRAGGER_VISIBLE);
	center_split->set_collapsed(panel_collapsed);

	expand_button->set_visible(!panel_collapsed);
	if (expand_button->is_pressed()) {
		_expand_button_toggled(!panel_collapsed);
	} else {
		_theme_changed();
	}
}

void EditorBottomPanel::dock_closed(EditorDock *in_dock) {
	if (in_dock == get_current_tab_control()) {
		hide_bottom_panel();
	}
}

void EditorBottomPanel::dock_focused(EditorDock *in_dock, bool in_was_visible) {
	if (in_was_visible && in_dock->is_visible()) {
		hide_bottom_panel();
	}
}

DockTabContainer::TabStyle EditorBottomPanel::get_tab_style() const {
	return (TabStyle)GET_EDITOR_SETTING("interface/editor/docks/bottom_dock_tab_style").operator int();
}

bool EditorBottomPanel::can_switch_dock() const {
	return !is_locked();
}

Rect2 EditorBottomPanel::get_floating_dock_rect(EditorDock *in_dock) {
	if (in_dock->is_visible_in_stage()) {
		return DockTabContainer::get_default_floating_dock_rect(in_dock);
	}
	// If dock is  not visible, its size may not be initialized.
	Rect2 ret;
	ret.size = get_size();

	int *stored_size = dock_offsets.getptr(in_dock->get_effective_layout_key());
	if (stored_size) {
		ret.size.y = -(*stored_size);
	}
	ret.size.y -= get_tab_bar()->get_size().y;
	ret.position = get_tab_bar()->get_screen_position() - Vector2(0, ret.size.y);
	return ret;
}

void EditorBottomPanel::load_selected_tab(int in_idx_arg) {
	EditorDock *selected_dock = get_dock(in_idx_arg);
	if (!selected_dock) {
		in_idx_arg = -1;
	}
	set_block_signals(true);
	set_current_tab(in_idx_arg);
	set_block_signals(false);
}

void EditorBottomPanel::save_layout_to_config(Ref<ConfigFile> in_config_file, const String &in_section) const {
	Dictionary offsets;
	for (const KeyValue<String, int> &E : dock_offsets) {
		offsets[E.key] = E.value / EDSCALE;
	}
	in_config_file->set_value(in_section, "bottom_panel_offsets", offsets);
}

void EditorBottomPanel::load_layout_from_config(Ref<ConfigFile> in_config_file, const String &in_section) {
	const Dictionary offsets = in_config_file->get_value(in_section, "bottom_panel_offsets", Dictionary());
	const LocalVector<Variant> offset_list = offsets.get_key_list();

	for (const Variant &v : offset_list) {
		dock_offsets[v] = (int)offsets[v] * EDSCALE;
	}
	_update_center_split_offset();
}

void EditorBottomPanel::make_item_visible(Control *in_item, bool in_visible, bool in_ignore_lock) {
	// Don't allow changing tabs involuntarily when tabs are locked.
	if (!in_ignore_lock && lock_panel_switching) {
		return;
	}

	EditorDock *dock = _get_dock_from_control(in_item);
	RETURN_IF_NULL(dock);
	dock->set_visible(in_visible);
}

void EditorBottomPanel::hide_bottom_panel() {
	set_current_tab(-1);
}

void EditorBottomPanel::toggle_last_opened_bottom_panel() {
	set_current_tab(get_current_tab() == -1 ? get_previous_tab() : -1);
}

void EditorBottomPanel::_pin_button_toggled(bool in_pressed) {
	lock_panel_switching = in_pressed;
}

void EditorBottomPanel::set_expanded(bool in_expanded) {
	expand_button->set_pressed(in_expanded);
}

void EditorBottomPanel::_expand_button_toggled(bool in_pressed) {
	EditorNode::get_top_split()->set_visible(!in_pressed);

	Button *distraction_free = EditorNode::get_singleton()->get_distraction_free_button();
	distraction_free->set_meta("_scene_tabs_owned", !in_pressed);
	EditorNode::get_singleton()->update_distraction_free_button_theme();
	if (in_pressed) {
		distraction_free->reparent(bottom_hbox);
		bottom_hbox->move_child(distraction_free, -3);
	} else {
		distraction_free->get_parent()->remove_child(distraction_free);
		EditorSceneTabs::get_singleton()->add_extra_button(distraction_free);
	}
	_theme_changed();
}

void EditorBottomPanel::_update_center_split_offset() {
	DockSplitContainer *center_split = EditorNode::get_center_split();
	RETURN_IF_NULL(center_split);

	center_split->set_split_offset(get_bottom_panel_offset());
}

EditorDock *EditorBottomPanel::_get_dock_from_control(Control *in_control) const {
	return Object::cast_to<EditorDock>(in_control->get_parent());
}

Button *EditorBottomPanel::add_item(String in_text, Control *in_item, const Ref<Shortcut> &in_shortcut, bool in_at_front) {
	EditorDock *dock = heap_new(EditorDock);
	dock->add_child(in_item);
	dock->set_title(in_text);
	dock->set_dock_shortcut(in_shortcut);
	dock->set_global(false);
	dock->set_transient(true);
	dock->set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	dock->set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL);
	EditorDockManager::get_singleton()->add_dock(dock);
	bottom_docks.push_back(dock);

	in_item->show(); // Compatibility in case it was hidden.

	// Still return a dummy button for compatibility reasons.
	Button *tb = heap_new(Button);
	tb->set_toggle_mode(true);
	tb->connect(SCENE_NAME(visibility_changed), member_callable(this, &EditorBottomPanel::_on_button_visibility_changed).bind(tb, dock));
	legacy_buttons.push_back(tb);
	return tb;
}

void EditorBottomPanel::remove_item(Control *in_item) {
	EditorDock *dock = _get_dock_from_control(in_item);
	RETURN_IF_NULL_MSG(dock, vformat("Cannot remove unknown dock \"%s\" from the bottom panel.", in_item->get_name()));

	int item_idx = bottom_docks.find(dock);
	RETURN_IF(item_idx == -1);

	bottom_docks.remove_at(item_idx);

	legacy_buttons[item_idx]->queue_destroy();
	legacy_buttons.remove_at(item_idx);

	EditorDockManager::get_singleton()->remove_dock(dock);
	dock->remove_child(in_item);
	dock->queue_destroy();
}

void EditorBottomPanel::_on_button_visibility_changed(Button *in_button, EditorDock *in_dock) {
	if (in_button->is_visible()) {
		in_dock->open();
	} else {
		in_dock->close();
	}
}

void EditorBottomPanel::add_status_control(Control *in_control) {
	bottom_hbox->add_child(in_control);
	// The first child is the separator before the toaster, so the control sits left of it.
	bottom_hbox->move_child(in_control, 0);
}

EditorBottomPanel::EditorBottomPanel() :
		DockTabContainer(EditorDock::DOCK_SLOT_BOTTOM) {
	layout = EditorDock::DOCK_LAYOUT_HORIZONTAL;
	grid_rect = Rect2i(2, 4, 4, 2);

	get_tab_bar()->connect("tab_changed", member_callable(this, &EditorBottomPanel::_on_tab_changed));
	set_tabs_position(TabPosition::POSITION_BOTTOM);
	set_deselect_enabled(true);
	set_theme_type_variation("BottomPanel");
	// Its docks are pinned, so its tabs neither reorder nor drag away.
	set_drag_to_rearrange_enabled(false);

	add_margin_valid_drop(SIDE_BOTTOM, EditorDock::DOCK_SLOT_BOTTOM_L);

	bottom_hbox = heap_new(HBoxContainer);
	bottom_hbox->set_mouse_filter(MOUSE_FILTER_IGNORE);
	get_internal_container()->add_child(bottom_hbox);

	bottom_hbox->add_child(heap_new(VSeparator));

	editor_toaster = heap_new(EditorToaster);
	bottom_hbox->add_child(editor_toaster);

	// NOTE: This is currently used only for ExportTemplateManager and hard-coded for that task.
	progress_indicator = heap_new(ProgressIndicator);
	progress_indicator->set_v_size_flags(SIZE_SHRINK_CENTER);
	progress_indicator->hide();
	bottom_hbox->add_child(progress_indicator);

	// Add a dummy control node for horizontal spacing.
	Control *h_spacer = heap_new(Control);
	bottom_hbox->add_child(h_spacer);

	expand_button = heap_new(Button);
	bottom_hbox->add_child(expand_button);
	expand_button->hide();
	expand_button->set_theme_type_variation("BottomPanelButton");
	expand_button->set_toggle_mode(true);
	expand_button->set_accessibility_name(TTRC("Expand Bottom Panel"));
	expand_button->set_shortcut(ED_SHORTCUT_AND_COMMAND("editor/bottom_panel_expand", TTRC("Expand Bottom Panel"), KeyModifierMask::SHIFT | Key::F12));
	expand_button->connect(SCENE_NAME(toggled), member_callable(this, &EditorBottomPanel::_expand_button_toggled));

	pin_button = heap_new(Button);
	bottom_hbox->add_child(pin_button);
	pin_button->set_theme_type_variation("BottomPanelButton");
	pin_button->set_toggle_mode(true);
	pin_button->set_tooltip_text(TTRC("Pin Bottom Panel Switching"));
	pin_button->connect(SCENE_NAME(toggled), member_callable(this, &EditorBottomPanel::_pin_button_toggled));

	member_callable(this, &EditorBottomPanel::_repaint).call_deferred();
}

EditorBottomPanel::~EditorBottomPanel() {
	for (Button *b : legacy_buttons) {
		heap_delete(b);
	}
}

void ProgressIndicator::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		const Ref<Texture2D> ring_texture = get_editor_theme_icon(CACHED_NAME("ProgressRing"));
		set_progress_texture(ring_texture);
		set_tint_progress(get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
		set_under_texture(ring_texture);
	}
}

void ProgressIndicator::register_members() {
	ADD_SIGNAL(MethodInfo("clicked"));
}

void ProgressIndicator::gui_input(const Ref<InputEvent> &in_event) {
	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->is_pressed() && mb->get_button_index() == MouseButton::LEFT) {
		emit_signal("clicked");
	}
}

ProgressIndicator::ProgressIndicator() {
	set_fill_mode(FILL_CLOCKWISE);
	set_tint_under(Color());
	set_step(0.0);
	set_max(1.0);
}
