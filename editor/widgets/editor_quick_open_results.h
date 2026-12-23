/**************************************************************************/
/*  editor_quick_open_results.h                                           */

#pragma once

#include "core/containers/local_vector.h"
#include "editor/widgets/editor_quick_open_history.h"
#include "editor/widgets/editor_quick_open_items.h"

class Button;
class CheckButton;
class EditorFileSystemDirectory;
class HFlowContainer;
class PanelContainer;
class PopupMenu;
class ScrollContainer;

// The results of Quick Open with the options below them.
class QuickOpenResultContainer : public VBoxContainer {
	ORBLIT_CLASS(QuickOpenResultContainer, VBoxContainer)

public:
	QuickOpenResultContainer();

	// Shows the files of the base types, ready for a new search.
	void init(const Vector<StringName> &in_base_types);
	// Drops the results. The dialog calls it on closing.
	void cleanup();

	// Files and search, in editor_quick_open_search.cpp.
	void set_query_and_update(const String &in_query);
	void update_results();

	// Selection.
	void handle_search_box_input(const Ref<InputEvent> &in_event);
	void save_selected_item();
	[[nodiscard]] bool has_nothing_selected() const { return selection_index < 0; }
	[[nodiscard]] ResourceUID::ID get_selected() const;
	[[nodiscard]] String get_selected_path() const;
	[[nodiscard]] const Vector<StringName> &get_base_types() const { return base_types; }

	// Options.
	void set_instant_preview_toggle_visible(bool in_visible);
	[[nodiscard]] bool is_instant_preview_enabled() const;

protected:
	void _notification(int in_what);

private:
	enum {
		FILE_SHOW_IN_FILESYSTEM,
		FILE_SHOW_IN_FILE_MANAGER
	};

	// What is searched and what was found, in editor_quick_open_search.cpp.
	Vector<StringName> base_types;
	String query;
	LocalVector<ResourceUID::ID> uids;
	AHashMap<ResourceUID::ID, StringName> filetypes;
	AHashMap<StringName, Ref<Texture2D>> file_type_icons;
	Vector<QuickOpenResultCandidate> candidates;
	HashSet<ResourceUID::ID> candidates_uids;
	int max_total_results = 0;

	QuickOpenHistory history;
	HashSet<ResourceUID::ID> history_set;

	// What is on screen.
	QuickOpenDisplayMode content_display_mode = QuickOpenDisplayMode::LIST;
	Vector<QuickOpenResultItem *> result_items;
	int num_visible_results = 0;
	int selection_index = -1;
	bool never_opened = true;

	ScrollContainer *scroll_container = nullptr;
	VBoxContainer *list = nullptr;
	HFlowContainer *grid = nullptr;
	PanelContainer *no_results_container = nullptr;
	Label *no_results_label = nullptr;
	PopupMenu *file_context_menu = nullptr;
	Label *file_details_path = nullptr;

	CheckButton *instant_preview_toggle = nullptr;
	CheckButton *fuzzy_search_toggle = nullptr;
	CheckButton *include_addons_toggle = nullptr;
	Button *display_mode_toggle = nullptr;

	[[nodiscard]] static QuickOpenDisplayMode get_adaptive_display_mode(const Vector<StringName> &in_base_types);

	void _build_results_area();
	void _build_empty_message(Control *in_area);
	void _build_result_views(Control *in_area);
	void _build_path_line();
	void _build_options_bar();

	void _apply_display_mode_setting();
	void _apply_option_settings();
	void _ensure_result_vector_capacity();
	[[nodiscard]] String _get_cache_file_path() const;

	void _create_initial_results();
	void _find_uids_in_folder(EditorFileSystemDirectory *in_directory, bool in_include_addons);
	void _add_file_if_wanted(EditorFileSystemDirectory *in_directory, int in_file);
	[[nodiscard]] bool _matches_base_types(const StringName &in_engine_type, const StringName &in_script_type) const;
	void _sort_uids(int in_max_results);
	[[nodiscard]] const Vector<ResourceUID::ID> *_get_history() const;
	[[nodiscard]] Vector<Ref<FuzzySearchMatch>> _get_fuzzy_search_results() const;
	void _use_default_candidates();
	void _use_search_matches();
	void _add_candidate(ResourceUID::ID in_uid, const Ref<FuzzySearchMatch> &in_match);
	Ref<Texture2D> _get_thumbnail(const String &in_path, const StringName &in_type);

	void _update_result_items(int in_new_visible_results_count, int in_new_selection_index);
	[[nodiscard]] bool _is_navigation_key(const Ref<InputEventKey> &in_key) const;
	void _move_selection_index(Key in_key);
	void _select_item(int in_index);
	void _scroll_to(const Control &in_item);
	void _item_input(const Ref<InputEvent> &in_event, int in_index);
	void _menu_option(int in_option);

	[[nodiscard]] CanvasItem *_get_result_root() const;
	void _layout_result_item(QuickOpenResultItem *in_item);
	void _set_display_mode(QuickOpenDisplayMode in_display_mode);
	void _toggle_display_mode();
	void _update_display_mode_icon();
	void _toggle_instant_preview(bool in_pressed);
	void _toggle_include_addons(bool in_pressed);
	void _toggle_fuzzy_search(bool in_pressed);

	static void register_members();
};
