/**************************************************************************/
/*  find_in_files.h                                                       */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/script/find_in_files_results_panel.h"
#include "editor/script/find_in_files_search_panel.h"

class Button;
class HSplitContainer;
class PopupMenu;
class TabContainer;

// The dock: one search panel beside a tab of results for each search kept.
class FindInFilesContainer : public EditorDock {
	ORBLIT_CLASS(FindInFilesContainer, EditorDock);

	enum PanelMenuOptions {
		PANEL_CLOSE,
		PANEL_CLOSE_OTHERS,
		PANEL_CLOSE_RIGHT,
		PANEL_CLOSE_ALL,
	};

	// Off while several tabs close, so the tab bar is laid out once.
	bool update_bar = true;
	HSplitContainer *hsplit = nullptr;
	FindInFilesSearchPanel *search_control = nullptr;
	TabContainer *tabs = nullptr;
	PopupMenu *tabs_context_menu = nullptr;
	Button *new_tab_button = nullptr;

	void _set_up_dock();
	void _build_search_panel();
	void _build_tabs();
	void _build_tab_menu();

	[[nodiscard]] FindInFilesResultsPanel *_get_current_panel() const;
	FindInFilesResultsPanel *_make_results_panel();
	void _add_panel(FindInFilesResultsPanel *p_panel, int p_index);
	void _close_panel(FindInFilesResultsPanel *p_panel);
	void _close_current_tab();
	void _close_tabs_from(int p_first, const Control *p_keep);
	void _update_bar_visibility();
	void _update_current_title();

	void _start_find_in_files();
	void _set_replace_text(const String &p_text);
	void _replace_all();
	void _result_selected(const String &p_path, int p_line_number, int p_begin, int p_end);
	void _files_modified();

	void _on_dock_closed();
	void _on_tab_changed();
	void _on_tab_close_pressed(int p_tab);
	void _bar_input(const Ref<InputEvent> &p_event);
	void _bar_menu_option(int p_option);
	void _on_theme_changed();

protected:
	static void register_members();
	void _notification(int p_what);

public:
	virtual void update_layout(EditorDock::DockLayout p_layout, int p_slot) override;

	// Focuses the dock and puts the text in the search box.
	void open_search(const String &p_text, bool p_replace);
	void create_rename_control(const String &p_symbol, const EditorLanguage::LookupResult &p_lookup);
	FindInFilesResultsPanel *create_new_panel();
	[[nodiscard]] FindInFilesSearchPanel *get_search_control() const { return search_control; }

	FindInFilesContainer();
};

class FindInFiles : public Object {
	ORBLIT_CLASS(FindInFiles, Object);

	FindInFilesContainer *container = nullptr;

	static inline FindInFiles *find_in_files = nullptr;

public:
	[[nodiscard]] static FindInFiles *get_singleton() { return find_in_files; }

	[[nodiscard]] FindInFilesContainer *get_container() const { return container; }

	void open_dock(const String &p_initial_text = "", bool p_replace = false);

	FindInFiles();
};
