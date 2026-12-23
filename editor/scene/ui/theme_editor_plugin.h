/**************************************************************************/
/*  theme_editor_plugin.h                                                 */

#pragma once

#include "core/containers/rb_map.h"
#include "core/object/undo_redo.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/ui/theme_editor_preview.h"
#include "editor/scene/ui/theme_item_rules.h"
#include "scene/resources/theme.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/tree.h"

// Controls that the dialogs and editors below keep by pointer.
class Button;
class CheckButton;
class LineEdit;
class OptionButton;
// Shown beside the tree rows in the import panels.
class TextureRect;
// Lists and tabs.
class ItemList;
class TabBar;
class TabContainer;
// Containers.
class HSplitContainer;
class PanelContainer;
// Editor classes that only appear in signatures.
class EditorFileDialog;
class FilterLineEdit;
class EditorResourcePicker;
class EditorUndoRedoManager;
class Timer;
class ThemeEditorPlugin;

// The tree that offers the items of one theme, so the user can pick some to copy into the edited theme.
class ThemeItemImportTree : public VBoxContainer {
	ORBLIT_CLASS(ThemeItemImportTree, VBoxContainer);

	// One item of the tree, ordered by type, then by kind, then by name.
	struct ThemeItem {
		Theme::DataType data_type;
		String item_name;
		String type_name;

		bool operator<(const ThemeItem &in_item) const {
			if (type_name != in_item.type_name) {
				return type_name < in_item.type_name;
			}
			if (data_type != in_item.data_type) {
				return data_type < in_item.data_type;
			}
			return item_name < in_item.item_name;
		}
	};

	// Whether an item is imported as a bare definition or with its data.
	enum ItemCheckedState {
		SELECT_IMPORT_DEFINITION, // Only the name and the kind.
		SELECT_IMPORT_FULL, // The value as well.
	};

	// Metadata flags of the tree rows.
	enum ItemActionFlag {
		IMPORT_ITEM = 1, // The checkbox column of the definition.
		IMPORT_ITEM_DATA = 2, // The checkbox column of the value.
	};

	// What the side panel keeps for one data type.
	struct DataTypePanel {
		TextureRect *icon = nullptr;
		Label *count_label = nullptr;
		Button *select_all_button = nullptr;
		Button *select_full_button = nullptr;
		Button *deselect_all_button = nullptr;
		Label *total_selected_label = nullptr;
		List<TreeItem *> tree_items;
	};

	// The theme that receives the items and the theme that offers them.
	Ref<Theme> base_theme;
	Ref<Theme> edited_theme;

	RBMap<ThemeItem, ItemCheckedState> selected_items;
	bool updating_tree = false;

	Tree *import_items_tree = nullptr;
	LineEdit *import_items_filter = nullptr;
	DataTypePanel panels[Theme::DATA_TYPE_MAX];

	// Shown when icons are selected, because they cannot be imported without their data.
	Label *select_icons_warning = nullptr;
	TextureRect *select_icons_warning_icon = nullptr;
	HBoxContainer *select_icons_warning_hb = nullptr;

	// Buttons that act on the whole tree.
	Button *import_deselect_all_button = nullptr;
	Button *import_select_all_button = nullptr;
	Button *import_select_full_button = nullptr;
	Button *import_collapse_types_button = nullptr;
	Button *import_expand_types_button = nullptr;

	static void _setup_check_cells(TreeItem *in_row);
	void _build_data_type_panel(VBoxContainer *in_parent, int in_slot);
	bool _find_theme_item(TreeItem *in_tree_item, ThemeItem *out_item) const;
	void _set_data_type_checked(int in_data_type, bool in_checked, bool in_with_data);

	void _update_items_tree();
	void _toggle_type_items(bool in_collapse);
	void _filter_text_changed(const String &in_value);

	void _store_selected_item(TreeItem *in_tree_item);
	void _restore_selected_item(TreeItem *in_tree_item);
	void _update_total_selected(Theme::DataType in_data_type);

	void _tree_item_edited();
	void _check_propagated_to_tree_item(Object *in_obj, int in_column);
	void _select_all_subitems(TreeItem *in_root_item, bool in_select_with_data);
	void _deselect_all_subitems(TreeItem *in_root_item, bool in_deselect_completely);

	// Handlers of the buttons above the tree.
	void _deselect_all_items_pressed();
	void _select_all_items_pressed();
	void _select_full_items_pressed();

	// Handlers of the buttons of each side panel. The argument is a Theme::DataType.
	void _select_all_data_type_pressed(int in_data_type);
	void _select_full_data_type_pressed(int in_data_type);
	void _deselect_all_data_type_pressed(int in_data_type);

	void _import_selected();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_edited_theme(const Ref<Theme> &in_theme);
	void set_base_theme(const Ref<Theme> &in_theme);
	void reset_item_tree();

	// True when the user ticked at least one item.
	bool has_selected_items() const;

	// Builds the whole panel. The themes come later through the setters.
	ThemeItemImportTree();
};

// Queues the undo steps that rename a theme type, and that restore the type variations the rename would drop.
void add_theme_type_rename(EditorUndoRedoManager *in_undo_redo, Theme *in_theme, const String &in_old_type, const String &in_new_type);

// The icon of the class a theme type is named after. The empty type has no class, so it gets the given icon.
Ref<Texture2D> get_theme_type_icon(const StringName &in_type, const Ref<Texture2D> &in_empty_type_icon);

class ThemeTypeEditor;

// The window that lists the types of a theme and lets the user add, rename, remove and import their items.
class ThemeItemEditorDialog : public AcceptDialog {
	ORBLIT_CLASS(ThemeItemEditorDialog, AcceptDialog);

	// Ids of the buttons inside the types list.
	enum TypesTreeAction {
		TYPES_TREE_REMOVE_ITEM,
	};

	// Ids of the buttons inside the items list.
	enum ItemsTreeAction {
		ITEMS_TREE_REMOVE_DATA_TYPE,
		ITEMS_TREE_REMOVE_ITEM,
		ITEMS_TREE_RENAME_ITEM,
	};

	// Tells the name dialog what its OK button does.
	enum ItemPopupMode {
		RENAME_THEME_ITEM,
		CREATE_THEME_ITEM,
		ITEM_POPUP_MODE_MAX
	};

	Ref<Theme> edited_theme;
	ThemeTypeEditor *theme_type_editor = nullptr;

	// The Edit Items tab keeps the types on the left and the items of the picked type on the right.
	TabContainer *tc = nullptr;
	Tree *edit_type_list = nullptr;
	String edited_item_type;
	Button *edit_add_type_button = nullptr;
	LineEdit *edit_add_type_value = nullptr;

	Tree *edit_items_tree = nullptr;
	Label *edit_items_message = nullptr;
	Button *edit_items_add_buttons[Theme::DATA_TYPE_MAX] = {};
	Button *edit_items_remove_all = nullptr;
	Button *edit_items_remove_class = nullptr;
	Button *edit_items_remove_custom = nullptr;

	// The dialog that names a new item or renames an old one.
	ConfirmationDialog *edit_theme_item_dialog = nullptr;
	ItemPopupMode item_popup_mode = ITEM_POPUP_MODE_MAX;
	Theme::DataType edit_item_data_type = Theme::DATA_TYPE_MAX;
	String edit_item_old_name;
	LineEdit *theme_item_name = nullptr;
	// Rename mode shows the old name above the field.
	VBoxContainer *edit_theme_item_old_vb = nullptr;
	Label *theme_item_old_name = nullptr;

	// The Import Items tabs. The third one reads a theme from a file.
	ThemeItemImportTree *import_other_theme_items = nullptr;
	ThemeItemImportTree *import_default_theme_items = nullptr;
	ThemeItemImportTree *import_editor_theme_items = nullptr;
	EditorFileDialog *import_another_theme_dialog = nullptr;
	Button *import_another_theme_button = nullptr;
	LineEdit *import_another_theme_value = nullptr;

	// Asks before closing the window while imports are still selected.
	ConfirmationDialog *confirm_closing_dialog = nullptr;

	VBoxContainer *_build_type_column();
	VBoxContainer *_build_items_column();
	Button *_add_toolbar_button(HBoxContainer *in_toolbar, const char *in_tooltip);
	void _build_item_name_dialog();
	TabContainer *_build_import_tabs();
	void _build_another_theme_tab(TabContainer *in_tabs);

	void ok_pressed() override;
	void _dialog_about_to_show();
	void _close_dialog();

	void _update_edit_types();
	// Both handlers below read the selected row of the types list.
	void _edited_type_edited();
	void _edited_type_selected();
	void _edited_type_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);

	void _update_edit_item_tree(String in_item_type);
	void _item_tree_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);

	void _add_theme_type();
	void _add_theme_item(Theme::DataType in_data_type, const String &in_item_name, const String &in_item_type);
	void _remove_theme_type(const String &in_theme_type);
	void _apply_item_removal(const String &in_action_name, const Vector<ThemeItemRules::ItemRef> &in_items);
	void _remove_data_type_items(Theme::DataType in_data_type, String in_item_type);
	void _remove_all_items();
	void _remove_custom_items();
	void _remove_class_items();

	void _open_add_theme_item_dialog(int in_data_type);
	void _open_rename_theme_item_dialog(Theme::DataType in_data_type, String in_item_name);
	void _confirm_edit_theme_item();
	void _edit_theme_item_gui_input(const Ref<InputEvent> &in_event);

	void _open_select_another_theme();
	void _select_another_theme_cbk(const String &in_path);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_edited_theme(const Ref<Theme> &in_theme);

	ThemeItemEditorDialog(ThemeTypeEditor *in_theme_editor);
};

// The small window that picks a type from the known ones or names a new one.
class ThemeTypeDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ThemeTypeDialog, ConfirmationDialog);

	Ref<Theme> edited_theme;
	// Lets the list offer the types of the edited theme too, not only those of the default theme.
	bool include_own_types = false;
	String pre_submitted_value;

	ItemList *add_type_options = nullptr;
	FilterLineEdit *add_type_filter = nullptr;
	// Asks before an empty type name goes through.
	ConfirmationDialog *add_type_confirmation = nullptr;

	Vector<StringName> _list_matching_types(const String &in_filter) const;
	void _update_add_type_options(const String &in_filter = "");

	void ok_pressed() override;
	void _dialog_about_to_show();

	// Reactions to the filter box and the list of types.
	void _add_type_filter_cbk(const String &in_value);
	void _add_type_dialog_entered(const String &in_value);
	void _add_type_options_cbk(int in_index);
	void _add_type_dialog_activated(int in_index);

	void _add_type_confirmed();
	void _add_type_selected(const String &in_type_name);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_edited_theme(const Ref<Theme> &in_theme);
	void set_include_own_types(bool in_enable);

	// Builds the dialog with an empty list. The list fills when the dialog opens.
	ThemeTypeDialog();
};

// A label whose tooltip shows the documentation of its theme item through `EditorHelpBit`.
class ThemeItemLabel : public Label {
	virtual Control *make_custom_tooltip(const String &in_text) const;
};

// The panel that edits the items of one theme type, one tab for each kind of item.
class ThemeTypeEditor : public MarginContainer {
	ORBLIT_CLASS(ThemeTypeEditor, MarginContainer);

	// What the type dialog is picking: a type to edit or the base of a type variation.
	enum TypeDialogMode {
		ADD_VARIATION_BASE,
		ADD_THEME_TYPE,
	};

	// The pinned stylebox is the model for the others. Changing its properties changes the same ones in its siblings.
	struct LeadingStylebox {
		Ref<StyleBox> stylebox;
		// A copy from the last spread. It shows which properties changed since.
		Ref<StyleBox> ref_stylebox;
		StringName item_name;
		bool pinned = false;
	};

	Ref<Theme> edited_theme;
	String edited_type;
	// Set while the editor changes the theme itself, so its own changes do not trigger a rebuild.
	bool updating = false;
	LeadingStylebox leading_stylebox;

	// The row that picks the type, with the buttons that add, rename and remove one.
	OptionButton *theme_type_list = nullptr;
	Button *add_type_button = nullptr;
	Button *remove_type_button = nullptr;
	Button *rename_type_button = nullptr;
	LineEdit *theme_type_rename_line_edit = nullptr;
	ConfirmationDialog *theme_type_rename_dialog = nullptr;
	CheckButton *show_default_items_button = nullptr;

	// One list of rows for each kind of item, in the order of Theme::DataType.
	VBoxContainer *items_lists[Theme::DATA_TYPE_MAX] = {};
	TabContainer *data_type_tabs = nullptr;

	// The last tab holds the settings of the type itself.
	Label *type_variation_locked = nullptr;
	Button *type_variation_button = nullptr;
	LineEdit *type_variation_edit = nullptr;

	ThemeTypeDialog *add_type_dialog = nullptr;
	TypeDialogMode add_type_mode = ADD_THEME_TYPE;

	// Editors that hold the focus. A rebuild waits while one of them has it.
	Vector<Control *> focusables;
	Timer *update_debounce_timer = nullptr;

	void _build_type_row(VBoxContainer *in_parent);
	void _build_default_items_row(VBoxContainer *in_parent);
	void _build_item_tabs(VBoxContainer *in_parent);
	void _build_variation_tab();
	VBoxContainer *_create_item_list(Theme::DataType in_data_type);

	void _update_type_list();
	void _update_type_list_debounced();
	bool _is_focus_on_item_editor();
	void _populate_type_list(const List<StringName> &in_types);
	int _find_type_row(const String &in_type_name) const;
	Vector<ThemeItemRules::ItemRow> _get_type_items(const String &in_type_name, Theme::DataType in_data_type, bool in_include_default) const;
	HBoxContainer *_create_property_control(Theme::DataType in_data_type, String in_item_name, bool in_editable);
	void _add_editable_item_buttons(HBoxContainer *in_name_box, Theme::DataType in_data_type, const String &in_item_name);
	void _add_override_button(HBoxContainer *in_name_box, Theme::DataType in_data_type, const String &in_item_name);
	void _add_focusable(Control *in_control);

	void _update_type_items();
	void _fill_color_items(bool in_show_default);
	void _fill_integer_items(Theme::DataType in_data_type, const Callable &in_changed, bool in_show_default);
	void _fill_picker_items(Theme::DataType in_data_type, const char *in_base_type, const Callable &in_changed, bool in_show_default);
	void _fill_stylebox_items(bool in_show_default);
	void _fill_pinned_stylebox_row();
	void _fill_sound_items(bool in_show_default);
	void _update_variation_settings();
	EditorResourcePicker *_create_resource_picker(const char *in_base_type, bool in_owned_by_theme);
	void _load_picker_resource(EditorResourcePicker *in_picker, Theme::DataType in_data_type, const StringName &in_name, bool in_is_own);

	void _list_type_selected(int in_index);
	// Handlers of the type row and the Override All button.
	void _add_default_type_items();
	void _add_type_button_cbk();
	void _remove_type_button_cbk();
	void _rename_type_button_cbk();
	void _theme_type_rename_dialog_confirmed();

	void _update_add_button(const String &in_text, LineEdit *in_for_edit);
	void _item_add_cbk(int in_data_type, Control *in_control);
	void _item_add_lineedit_cbk(String in_value, int in_data_type, Control *in_control);
	void _item_override_cbk(int in_data_type, String in_item_name);
	void _item_remove_cbk(int in_data_type, String in_item_name);
	void _item_rename_cbk(String in_item_name, Control *in_control);
	void _item_rename_confirmed(int in_data_type, String in_item_name, Control *in_control);
	void _item_rename_entered(String in_value, int in_data_type, String in_item_name, Control *in_control);
	void _item_rename_canceled(Control *in_control);
	void _show_rename_row(Control *in_name_container, bool in_renaming);
	void _commit_new_item(const char *in_action_name, Theme::DataType in_data_type, const String &in_item_name, const Variant &in_value);
	void _record_item_change(const char *in_action_name, Theme::DataType in_data_type, const String &in_item_name, const Variant &in_value, UndoRedo::MergeMode in_merge_mode);

	void _color_item_changed(Color in_value, String in_item_name);
	void _constant_item_changed(float in_value, String in_item_name);
	void _font_size_item_changed(float in_value, String in_item_name);
	void _edit_resource_item(Ref<Resource> in_resource, bool in_edit);
	void _font_item_changed(Ref<Font> in_value, String in_item_name);
	void _icon_item_changed(Ref<Texture2D> in_value, String in_item_name);
	void _stylebox_item_changed(Ref<StyleBox> in_value, String in_item_name);
	void _sound_item_changed(Ref<AudioStream> in_value, String in_item_name);

	void _stop_following_leader();
	void _follow_leader(const Ref<StyleBox> &in_stylebox);
	List<Ref<StyleBox>> _collect_leader_siblings() const;
	void _spread_leader_changes(const List<Ref<StyleBox>> &in_siblings);
	void _change_pinned_stylebox();
	void _on_pin_leader_button_pressed(Control *in_editor_arg, String in_item_name);
	void _pin_leading_stylebox(String in_item_name, Ref<StyleBox> in_stylebox);
	void _unpin_leading_stylebox();
	void _on_unpin_leader_button_pressed();
	// Called whenever the pinned stylebox changes. It copies the change to the siblings.
	void _update_stylebox_from_leading();

	void _type_variation_changed(const String in_value);
	void _add_type_variation_cbk();
	void _add_type_dialog_selected(const String in_type_name);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_edited_theme(const Ref<Theme> &in_theme);
	void select_type(String in_type_name);
	bool is_stylebox_pinned(Ref<StyleBox> in_stylebox);

	ThemeTypeEditor();
};

// The dock that shows the preview tabs next to the editor of the theme type.
class ThemeEditor : public EditorDock {
	ORBLIT_CLASS(ThemeEditor, EditorDock);

	friend class ThemeEditorPlugin;

	Ref<Theme> theme;
	ThemeEditorPlugin *plugin = nullptr;

	Label *theme_name = nullptr;
	Button *theme_edit_button = nullptr;
	Button *theme_close_button = nullptr;
	ThemeItemEditorDialog *theme_edit_dialog = nullptr;
	HSplitContainer *main_hs = nullptr;
	ThemeTypeEditor *theme_type_editor = nullptr;

	// The preview area. The tab bar and the pages share an index.
	TabBar *preview_tabs = nullptr;
	PanelContainer *preview_tabs_content = nullptr;
	// The add button leaves the tab bar for this holder while the bar scrolls.
	Button *add_preview_button = nullptr;
	Control *add_preview_button_ph = nullptr;
	EditorFileDialog *preview_scene_dialog = nullptr;

	HBoxContainer *_build_top_menu();
	void _build_preview_area(HSplitContainer *in_split);
	void _build_scene_dialog(HSplitContainer *in_split);

	void _theme_save_button_cbk(bool in_save_as);
	void _dock_closed_cbk();
	void _theme_close_button_cbk();
	void _theme_edit_button_cbk();
	void _scene_closed(const String &in_path);
	void _resource_saved(const Ref<Resource> &in_resource);
	void _files_moved(const String &in_old_path, const String &in_new_path);
	void _update_theme_name(const String &in_name_arg);
	void _fit_theme_name_width();

	void _add_preview_button_cbk();
	void _preview_scene_dialog_cbk(const String &in_path);
	void _add_scene_preview(const String &in_path);
	void _add_preview_tab(ThemeEditorPreview *in_preview_tab, const String &in_preview_name, const Ref<Texture2D> &in_icon);
	void _change_preview_tab(int in_tab);
	void _remove_preview_tab(int in_tab);
	void _remove_preview_tab_invalid(Entity *in_tab_control);
	void _update_preview_tab(Entity *in_tab_control);
	void _preview_control_picked(String in_class_name);
	void _preview_tabs_resized();

protected:
	void _notification(int in_what);

	virtual void save_layout_to_config(Ref<ConfigFile> &in_layout, const String &in_section) const override;
	virtual void load_layout_from_config(const Ref<ConfigFile> &in_layout, const String &in_section) override;

public:
	void edit(const Ref<Theme> &in_theme);
	Ref<Theme> get_edited_theme();

	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	ThemeEditor();
};

class ThemeEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(ThemeEditorPlugin, EditorPlugin);

	ThemeEditor *theme_editor = nullptr;

public:
	virtual String get_plugin_name() const override { return "Theme"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;
	virtual bool can_auto_hide() const override;

	ThemeEditorPlugin();
};
