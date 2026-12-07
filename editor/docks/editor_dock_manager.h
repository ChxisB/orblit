/**************************************************************************/
/*  editor_dock_manager.h                                                 */

#pragma once

#include "editor/docks/editor_dock.h"
#include "scene/ui/popup.h"
#include "scene/ui/split_container.h"

class Button;
class ConfigFile;
class Control;
class EditorDock;
class FloatingDocks;
class PopupMenu;
class TabBar;
class TabContainer;
class VBoxContainer;
class WindowWrapper;
class StyleBoxFlat;

class DockSplitContainer : public SplitContainer {
	ORBLIT_CLASS(DockSplitContainer, SplitContainer);

private:
	bool is_updating = false;

protected:
	void _notification(int in_what);
	void _update_visibility();

	virtual void add_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

public:
	Control *get_child_as_control(int in_index) const;

	DockSplitContainer();
};

class DockShortcutHandler : public Entity {
	ORBLIT_CLASS(DockShortcutHandler, Entity);

protected:
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	DockShortcutHandler() { set_shortcut_input_enabled(true); }
};

class DockContextPopup;
class EditorDockDragHint;
class DockTabContainer;

class EditorDockManager : public Object {
	ORBLIT_CLASS(EditorDockManager, Object);

private:
	friend class DockContextPopup;
	friend class EditorDockDragHint;
	friend class DockShortcutHandler;
	friend class DockSlotGrid;

	static inline EditorDockManager *singleton = nullptr;

	// To access splits easily by index.
	Vector<DockSplitContainer *> vsplits;
	DockSplitContainer *main_vsplit = nullptr;
	DockSplitContainer *main_hsplit = nullptr;
	DockSplitContainer *bottom_hsplit = nullptr;

	DockTabContainer *dock_slots[EditorDock::DOCK_SLOT_MAX];
	Vector<WindowWrapper *> dock_windows;
	LocalVector<EditorDock *> all_docks;
	HashSet<EditorDock *> dirty_docks;

	EditorDock *dock_tab_dragged = nullptr;
	bool docks_visible = true;
	bool forced_focus = false;

	DockContextPopup *dock_context_popup = nullptr;
	PopupMenu *docks_menu = nullptr;
	LocalVector<EditorDock *> docks_menu_docks;
	Control *closed_dock_parent = nullptr;
	FloatingDocks *floating_docks = nullptr;

	EditorDock *_get_dock_tab_dragged();
	void _dock_drag_stopped();
	void _dock_split_dragged(int in_offset_arg);
	void _update_layout();

	void _docks_menu_option(int in_id_arg);

	void _window_close_request(WindowWrapper *in_wrapper);
	EditorDock *_close_window(WindowWrapper *in_wrapper);
	void _open_dock_in_window(EditorDock *in_dock, bool in_show_window = true, bool in_reset_size = false);
	void _restore_dock_to_saved_window(EditorDock *in_dock, const Dictionary &in_window_dump);

	void _make_dock_visible(EditorDock *in_dock, bool in_grab_focus);
	void _move_dock(EditorDock *in_dock, Control *in_target, int in_tab_index = -1, bool in_set_current = true);

	void _queue_update_tab_style(EditorDock *in_dock);
	void _update_dirty_dock_tabs();

	void _register_split(DockSplitContainer **in_var_arg, DockSplitContainer *in_split);
	void _save_dock_slot(Ref<ConfigFile> in_layout, const String &in_section, const EditorDock *in_dock) const;

public:
	static EditorDockManager *get_singleton() { return singleton; }

	DockTabContainer *get_dock_container(int in_slot) const;
	EditorDock *get_dock_by_name(const String &in_name_arg) const;

	void update_docks_menu();
	void update_tab_styles();
	void set_tab_icon_max_width(int in_max_width);

	void add_vsplit(DockSplitContainer *in_split);
	void set_main_vsplit(DockSplitContainer *in_split) { _register_split(&main_vsplit, in_split); }
	void set_main_hsplit(DockSplitContainer *in_split) { _register_split(&main_hsplit, in_split); }
	void set_bottom_hsplit(DockSplitContainer *in_split) { _register_split(&bottom_hsplit, in_split); }
	void register_dock_slot(DockTabContainer *in_tab_container);
	int get_vsplit_count() const;
	PopupMenu *get_docks_menu();

	void save_docks_to_config(Ref<ConfigFile> in_layout, const String &in_section) const;
	void load_docks_from_config(Ref<ConfigFile> in_layout, const String &in_section, bool in_first_load = false);

	void set_dock_slot_highlighted(int in_slot, bool in_highlighted);

	void set_dock_enabled(EditorDock *in_dock, bool in_enabled);
	void close_dock(EditorDock *in_dock);
	void open_dock(EditorDock *in_dock, bool in_set_current = true);
	void focus_dock(EditorDock *in_dock);
	void force_focus_dock(EditorDock *in_dock); // Ignore can_switch_dock().
	void make_dock_floating(EditorDock *in_dock);

	void set_floating_docks(FloatingDocks *in_floating_docks) { floating_docks = in_floating_docks; }
	bool can_unpin_dock(const EditorDock *in_dock) const;
	bool is_dock_unpinned(const EditorDock *in_dock) const;
	void unpin_dock(EditorDock *in_dock);
	void pin_dock(EditorDock *in_dock);
	void unpin_side_docks();

	void set_docks_visible(bool in_show);
	bool are_docks_visible() const;

	void add_dock(EditorDock *in_dock);
	void remove_dock(EditorDock *in_dock);

	EditorDockManager();
};

class DockSlotGrid : public Control {
	ORBLIT_CLASS(DockSlotGrid, Control);

	static constexpr Vector2 GRID_SIZE = Vector2(8, 8);
	static constexpr Vector2 MARGINS = Vector2(4, 8);
	static constexpr Vector2 CELL_SIZE = Vector2(24, 12);
	static constexpr int TABS_PER_CELL = 3;
	static constexpr int TAB_MARGIN = 2;

	int hovered_slot = -1;

	Rect2 rect_cache[EditorDock::DOCK_SLOT_MAX];
	bool rect_cache_dirty = true;

	void _update_rect_cache();

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual Size2 get_minimum_size() const override;

public:
	EditorDock *context_dock = nullptr;
};

class DockContextPopup : public PopupPanel {
	ORBLIT_CLASS(DockContextPopup, PopupPanel);

private:
	VBoxContainer *dock_select_popup_vb = nullptr;

	Button *unpin_button = nullptr;
	Button *make_float_button = nullptr;
	Button *tab_move_left_button = nullptr;
	Button *tab_move_right_button = nullptr;
	Button *close_button = nullptr;

	DockSlotGrid *dock_select = nullptr;

	EditorDock *context_dock = nullptr;

	EditorDockManager *dock_manager = nullptr;

	void _slot_clicked(int in_slot);
	void _tab_move_left();
	void _tab_move_right();
	void _close_dock();
	void _float_dock();
	void _unpin_dock();

	void _update_buttons();

protected:
	void _notification(int in_what);

public:
	void set_dock(EditorDock *in_dock);
	void docks_updated();

	DockContextPopup();
};
