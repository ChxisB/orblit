/**************************************************************************/
/*  find_in_files_results_panel.h                                         */

#pragma once

#include "core/containers/hash_map.h"
#include "editor/docks/editor_dock.h"
#include "editor/script/find_in_files_search.h"
#include "scene/ui/margin_container.h"

class Button;
class HBoxContainer;
class Label;
class ProgressBar;
class TextParagraph;
class Tree;
class TreeItem;

// Where a match is, as both the panel and the dock announce it.
[[nodiscard]] MethodInfo find_in_files_result_signal();

// One result tab. A file row holds a row for each match in that file.
class FindInFilesResultsPanel : public MarginContainer {
	ORBLIT_CLASS(FindInFilesResultsPanel, MarginContainer);

	enum FindButtons {
		FIND_BUTTON_REPLACE,
		FIND_BUTTON_REMOVE,
	};

	struct Result {
		int line_number = 0;
		find_in_files_rules::Match match;
		find_in_files_rules::ResultRow row;
	};

	struct RowColors {
		Color match;
		Color removed;
		Color added;
		Color text;
	} colors;

	bool with_replace = false;
	String replace_text;
	EditorLanguage::LookupResult symbol_rename;
	FindInFilesSearch *finder = nullptr;

	HashMap<String, TreeItem *> file_rows;
	HashMap<TreeItem *, int> file_match_counts;
	HashMap<TreeItem *, Result> matches;

	Tree *results_display = nullptr;
	Button *new_tab_button = nullptr;
	Label *find_label = nullptr;
	Label *search_text_label = nullptr;
	Control *progress_bar_placeholder = nullptr;
	ProgressBar *progress_bar = nullptr;
	Label *status_label = nullptr;
	Button *refresh_button = nullptr;
	Button *cancel_button = nullptr;

	void _build_header(HBoxContainer *p_header);
	void _build_search_labels(HBoxContainer *p_header);
	void _build_tree(Control *p_parent);
	Button *_add_header_button(HBoxContainer *p_header, const String &p_text, const Callable &p_pressed);
	void _clear();
	void _set_search_buttons(bool p_searching);

	void _on_result_found(const String &p_path, int p_line_number, int p_begin, int p_end, const String &p_line);
	TreeItem *_count_in_file_row(const String &p_path);
	void _add_match_row(TreeItem *p_file_row, const Result &p_result);
	[[nodiscard]] bool _is_rename_target(const String &p_path, const Result &p_result) const;
	void _add_row_buttons(TreeItem *p_row, int p_column, const String &p_replace_tooltip);
	void _set_row_tooltips(TreeItem *p_row, int p_column, const String &p_replace_tooltip);
	void _set_row_icons(TreeItem *p_row, int p_column);
	void _remove_result(TreeItem *p_row);
	void _update_matches_text();
	void _update_replace_preview();
	void _update_replace_item(TreeItem *p_row, const Result &p_result);
	void _on_finished();

	void _apply_theme();
	void _retranslate();
	void _draw_result_text(Object *p_row, const Rect2 &p_cell);
	[[nodiscard]] Vector<Rect2> _column_rects(const Ref<TextParagraph> &p_text, const Rect2 &p_cell, Vector2i p_columns) const;
	void _draw_outlined_rect(RID p_canvas_item, const Rect2 &p_rect, const Color &p_color) const;

	void _on_result_selected();
	void _on_item_edited();
	void _on_button_clicked(TreeItem *p_row, int p_column, int p_id, int p_mouse_button);
	void _apply_replaces_in_file(const String &p_path, const Vector<Result> &p_results, const String &p_new_text);
	void _replace_in_lines(Vector<String> &r_lines, const Vector<Result> &p_results, const String &p_new_text, const String &p_path) const;

protected:
	void _notification(int p_what);
	static void register_members();

public:
	[[nodiscard]] FindInFilesSearch *get_finder() const { return finder; }
	[[nodiscard]] Button *get_new_tab_button() const { return new_tab_button; }
	[[nodiscard]] String get_replace_text() const { return replace_text; }

	void start_search();
	void stop_search();
	void replace_all();

	void set_replace_text(const String &p_text);
	void set_with_replace(bool p_with_replace);
	void set_symbol_rename(const EditorLanguage::LookupResult &p_symbol);
	void set_tabbed(bool p_tabbed);
	void update_layout(EditorDock::DockLayout p_layout, int p_slot);

	FindInFilesResultsPanel();
};
