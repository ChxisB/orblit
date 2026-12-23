/**************************************************************************/
/*  editor_quick_open_dialog.h                                            */

#pragma once

#include "core/containers/a_hash_map.h"
#include "core/string/fuzzy_search.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/margin_container.h"

class Button;
class CheckButton;
class ConfigFile;
class EditorFileSystemDirectory;
class LineEdit;
class HFlowContainer;
class MarginContainer;
class PanelContainer;
class PopupMenu;
class ScrollContainer;
class StringName;
class Texture2D;
class TextureRect;
class VBoxContainer;

class QuickOpenResultItem;

enum class QuickOpenDisplayMode {
	GRID,
	LIST,
};

struct QuickOpenResultCandidate {
	ResourceUID::ID uid;
	Ref<Texture2D> thumbnail;
	Ref<FuzzySearchMatch> result;

	static QuickOpenResultCandidate from_uid(const ResourceUID::ID &in_uid, bool &out_success_arg);
	static QuickOpenResultCandidate from_result(const Ref<FuzzySearchMatch> in_result, bool &out_success_arg);
};

class HighlightedLabel : public Label {
	ORBLIT_CLASS(HighlightedLabel, Label)

	Vector<Vector2i> highlights;

	void draw_substr_rects(const Vector2i &in_substr, Vector2 in_offset_arg, int in_line_limit, int line_spacing);

public:
	void add_highlight(const Vector2i &in_interval);
	void reset_highlights();

protected:
	void _notification(int in_notification);
};

class QuickOpenResultContainer : public VBoxContainer {
	ORBLIT_CLASS(QuickOpenResultContainer, VBoxContainer)

	enum {
		FILE_SHOW_IN_FILESYSTEM,
		FILE_SHOW_IN_FILE_MANAGER
	};

public:
	void init(const Vector<StringName> &in_base_types);
	void handle_search_box_input(const Ref<InputEvent> &in_ie);
	void set_query_and_update(const String &in_query);
	void update_results();

	bool has_nothing_selected() const;
	ResourceUID::ID get_selected() const;
	String get_selected_path() const;
	const Vector<StringName> &get_base_types() const;

	bool is_instant_preview_enabled() const;
	void set_instant_preview_toggle_visible(bool in_visible);

	void save_selected_item();
	void cleanup();

	QuickOpenResultContainer();

protected:
	void _notification(int in_what);

private:
	static constexpr int MAX_HISTORY_SIZE = 20;

	Vector<StringName> base_types;
	LocalVector<ResourceUID::ID> uids;
	AHashMap<ResourceUID::ID, StringName> filetypes;
	Vector<QuickOpenResultCandidate> candidates;
	HashSet<ResourceUID::ID> candidates_uids;

	AHashMap<StringName, Vector<ResourceUID::ID>> selected_history;
	HashSet<ResourceUID::ID> history_set;

	String query;
	int selection_index = -1;
	int num_visible_results = 0;
	int max_total_results = 0;

	bool never_opened = true;
	Ref<ConfigFile> history_file;

	QuickOpenDisplayMode content_display_mode = QuickOpenDisplayMode::LIST;
	Vector<QuickOpenResultItem *> result_items;

	ScrollContainer *scroll_container = nullptr;
	VBoxContainer *list = nullptr;
	HFlowContainer *grid = nullptr;
	PopupMenu *file_context_menu = nullptr;

	PanelContainer *no_results_container = nullptr;
	Label *no_results_label = nullptr;

	Label *file_details_path = nullptr;
	Button *display_mode_toggle = nullptr;
	CheckButton *instant_preview_toggle = nullptr;
	CheckButton *include_addons_toggle = nullptr;
	CheckButton *fuzzy_search_toggle = nullptr;

	AHashMap<StringName, Ref<Texture2D>> file_type_icons;

	static QuickOpenDisplayMode get_adaptive_display_mode(const Vector<StringName> &in_base_types);

	void _ensure_result_vector_capacity();
	void _sort_uids(int in_max_results);
	void _create_initial_results();
	void _find_uids_in_folder(EditorFileSystemDirectory *in_directory, bool in_include_addons);

	Vector<ResourceUID::ID> *_get_history();
	void _add_candidate(QuickOpenResultCandidate &in_candidate);
	Vector<Ref<FuzzySearchMatch>> _get_fuzzy_search_results();
	void _use_default_candidates();
	void _score_and_sort_candidates();
	void _update_result_items(int in_new_visible_results_count, int in_new_selection_index);

	void _move_selection_index(Key in_key);
	void _select_item(int in_index);

	void _item_input(const Ref<InputEvent> &in_ev, int in_index);

	CanvasItem *_get_result_root();
	void _layout_result_item(QuickOpenResultItem *in_item);
	void _set_display_mode(QuickOpenDisplayMode in_display_mode);
	void _toggle_display_mode();
	void _toggle_instant_preview(bool in_pressed);
	void _toggle_include_addons(bool in_pressed);
	void _toggle_fuzzy_search(bool in_pressed);
	void _menu_option(int in_option);

	String _get_cache_file_path() const;

	static void register_members();
};

class QuickOpenResultGridItem : public MarginContainer {
	ORBLIT_CLASS(QuickOpenResultGridItem, MarginContainer)

public:
	QuickOpenResultGridItem();

	void reset();
	void set_content(const QuickOpenResultCandidate &in_candidate, bool in_highlight);
	void highlight_item(const Color &in_color);
	void remove_highlight();

private:
	VBoxContainer *vbc = nullptr;
	TextureRect *thumbnail = nullptr;
	HighlightedLabel *name = nullptr;
};

class QuickOpenResultListItem : public MarginContainer {
	ORBLIT_CLASS(QuickOpenResultListItem, MarginContainer)

public:
	QuickOpenResultListItem();

	void reset();
	void set_content(const QuickOpenResultCandidate &in_candidate, bool in_highlight);
	void highlight_item(const Color &in_color);
	void remove_highlight();

protected:
	void _notification(int in_what);

private:
	HBoxContainer *hbc = nullptr;
	VBoxContainer *text_container = nullptr;

	TextureRect *thumbnail = nullptr;
	HighlightedLabel *name = nullptr;
	HighlightedLabel *path = nullptr;
};

class QuickOpenResultItem : public HBoxContainer {
	ORBLIT_CLASS(QuickOpenResultItem, HBoxContainer)

public:
	QuickOpenResultItem();

	bool enable_highlights = true;

	void reset();
	void set_content(const QuickOpenResultCandidate &in_candidate);
	void set_display_mode(QuickOpenDisplayMode in_display_mode);
	void highlight_item(bool in_enabled);

protected:
	void _notification(int in_what);

private:
	QuickOpenResultListItem *list_item = nullptr;
	QuickOpenResultGridItem *grid_item = nullptr;

	Ref<StyleBox> selected_stylebox;
	Ref<StyleBox> hovering_stylebox;
	Color highlighted_font_color;

	bool is_hovering = false;
	bool is_selected = false;

	void _set_enabled(bool in_enabled);
};

class EditorQuickOpenDialog : public AcceptDialog {
	ORBLIT_CLASS(EditorQuickOpenDialog, AcceptDialog);

public:
	void popup_dialog(const Vector<StringName> &in_base_types, const Callable &in_item_selected_callback, bool in_allow_type_switching = false);
	void popup_dialog_for_property(const Vector<StringName> &in_base_types, Object *in_obj, const StringName &in_path, const Callable &in_item_selected_callback);
	EditorQuickOpenDialog();

protected:
	virtual void cancel_pressed() override;
	virtual void ok_pressed() override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	void item_pressed(bool in_double_click);
	void selection_changed();

private:
	static String get_dialog_title(const Vector<StringName> &in_base_types);

	LineEdit *search_box = nullptr;
	QuickOpenResultContainer *container = nullptr;

	Callable item_selected_callback;

	Object *property_object = nullptr;
	StringName property_path;
	Variant initial_property_value;
	bool initial_selection_performed = false;
	bool allow_type_switching = false;
	bool is_cycling_items = false;
	bool _is_instant_preview_active() const;
	void _search_box_text_changed(const String &in_query);
	void _finish_dialog_setup(const Vector<StringName> &in_base_types);

	void preview_property();
	void update_property();
};
