/**************************************************************************/
/*  dock_tab_container.h                                                  */

#pragma once

#include "editor/docks/editor_dock.h"
#include "scene/ui/tab_container.h"

class ConfigFile;
class DockContextPopup;
class DockTabContainer;
class EditorDockManager;
class StyleBoxFlat;

class EditorDockDragHint : public Control {
	ORBLIT_CLASS(EditorDockDragHint, Control);

	static constexpr float SIDE_DROP_MARGIN = 0.2;

	DockTabContainer *dock_container = nullptr;
	Control *drop_tabbar_parent = nullptr;
	TabBar *drop_tabbar = nullptr;

	Ref<StyleBoxFlat> dock_drop_highlight;
	bool can_drop_dock = false;
	bool mouse_inside = false;
	bool mouse_inside_tabbar = false;
	int mouse_margin_index = -1;
	int mouse_margin_target_slot = -1;
	bool highlighted = false;

	int _get_drop_radius() const;
	void _drag_move_tab(int in_from_index, int in_to_index);
	void _drag_move_tab_from(TabBar *in_from_tabbar, int in_from_index, int in_to_index);

protected:
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	void _notification(int in_what);
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

public:
	void set_slot(DockTabContainer *in_slot);
	void set_highlighted(bool in_highlighted);

	EditorDockDragHint();
};

class DockTabContainer : public TabContainer {
	ORBLIT_CLASS(DockTabContainer, TabContainer);

	EditorDockDragHint *drag_hint = nullptr;
	// Rounds the current dock's corners to follow the island round it. It is a bare canvas item because a
	// TabContainer makes a tab of every child control.
	RID ring;

	HashMap<int, int> valid_drop_margins;

	void _pre_popup(const Size2i &in_size_arg);
	void _tab_rmb_clicked(int in_tab_idx);
	void _tab_clicked();

protected:
	DockContextPopup *dock_context_popup = nullptr;

	void _notification(int in_what);

public:
	enum class TabStyle {
		TEXT_ONLY,
		ICON_ONLY,
		TEXT_AND_ICON,
	};

	int dock_slot = EditorDock::DOCK_SLOT_NONE;
	EditorDock::DockLayout layout = EditorDock::DOCK_LAYOUT_VERTICAL;
	Rect2i grid_rect;

	static String get_config_key(int in_idx_arg) { return "dock_" + itos(in_idx_arg + 1); }

	virtual void dock_closed(EditorDock *in_dock) {}
	virtual void dock_focused(EditorDock *in_dock, bool in_was_visible) {}
	virtual void update_visibility();
	virtual TabStyle get_tab_style() const;
	virtual bool can_switch_dock() const;
	virtual Rect2 get_floating_dock_rect(EditorDock *in_dock) { return DockTabContainer::get_default_floating_dock_rect(in_dock); }
	virtual Rect2 get_drag_hint_rect() const { return get_global_rect(); }

	void add_margin_valid_drop(int in_margin, int in_target_dock_slot);
	int get_margin_drop_slot(int in_margin) const;

	// There is no equivalent load method, because loading needs to handle floating and closing.
	void save_docks_to_config(Ref<ConfigFile> in_layout, const String &in_section);
	virtual void load_selected_tab(int in_idx_arg);

	// This method should only be called by EditorDock.
	void move_dock_index(EditorDock *in_dock, int in_to_index, bool in_set_current);

	void set_dock_context_popup(DockContextPopup *in_popup);
	EditorDock *get_dock(int in_idx_arg) const;
	EditorDock *get_dock_by_name(const String &in_name_arg) const;
	void show_drag_hint();
	EditorDockDragHint *get_drag_hint() const { return drag_hint; }

	static Rect2 get_default_floating_dock_rect(EditorDock *in_dock);

	DockTabContainer(int in_slot);
	~DockTabContainer();
};

class SideDockTabContainer : public DockTabContainer {
	ORBLIT_CLASS(SideDockTabContainer, DockTabContainer);

public:
	virtual Rect2 get_floating_dock_rect(EditorDock *in_dock) override;

	SideDockTabContainer(int in_slot, const Rect2i &in_slot_rect);
};

class BottomSideDockTabContainer : public DockTabContainer {
	ORBLIT_CLASS(BottomSideDockTabContainer, DockTabContainer);

public:
	virtual Rect2 get_floating_dock_rect(EditorDock *in_dock) override;

	BottomSideDockTabContainer(int in_slot, const Rect2i &in_slot_rect);
};
