/**************************************************************************/
/*  theme_editor_plugin.h                                                 */

#pragma once

#include "core/containers/rb_map.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/ui/theme_editor_preview.h"
#include "scene/resources/theme.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/tree.h"

class Button;
class CheckButton;
class EditorFileDialog;
class FilterLineEdit;
class HSplitContainer;
class ItemList;
class Label;
class LineEdit;
class OptionButton;
class PanelContainer;
class TabBar;
class TabContainer;
class ThemeEditorPlugin;
class TextureRect;

class ThemeItemImportTree : public VBoxContainer {
	ORBLIT_CLASS(ThemeItemImportTree, VBoxContainer);

	Ref<Theme> edited_theme;
	Ref<Theme> base_theme;

	struct ThemeItem {
		String type_name;
		Theme::DataType data_type;
		String item_name;

		bool operator<(const ThemeItem &in_item) const {
			if (type_name == in_item.type_name && data_type == in_item.data_type) {
				return item_name < in_item.item_name;
			}
			if (type_name == in_item.type_name) {
				return data_type < in_item.data_type;
			}
			return type_name < in_item.type_name;
		}
	};

	enum ItemCheckedState {
		SELECT_IMPORT_DEFINITION,
		SELECT_IMPORT_FULL,
	};

	RBMap<ThemeItem, ItemCheckedState> selected_items;

	LineEdit *import_items_filter = nullptr;

	Tree *import_items_tree = nullptr;
	List<TreeItem *> tree_color_items;
	List<TreeItem *> tree_constant_items;
	List<TreeItem *> tree_font_items;
	List<TreeItem *> tree_font_size_items;
	List<TreeItem *> tree_icon_items;
	List<TreeItem *> tree_stylebox_items;
	List<TreeItem *> tree_sound_items;

	bool updating_tree = false;

	enum ItemActionFlag {
		IMPORT_ITEM = 1,
		IMPORT_ITEM_DATA = 2,
	};

	TextureRect *select_colors_icon = nullptr;
	Label *select_colors_label = nullptr;
	Button *select_all_colors_button = nullptr;
	Button *select_full_colors_button = nullptr;
	Button *deselect_all_colors_button = nullptr;
	Label *total_selected_colors_label = nullptr;

	TextureRect *select_constants_icon = nullptr;
	Label *select_constants_label = nullptr;
	Button *select_all_constants_button = nullptr;
	Button *select_full_constants_button = nullptr;
	Button *deselect_all_constants_button = nullptr;
	Label *total_selected_constants_label = nullptr;

	TextureRect *select_fonts_icon = nullptr;
	Label *select_fonts_label = nullptr;
	Button *select_all_fonts_button = nullptr;
	Button *select_full_fonts_button = nullptr;
	Button *deselect_all_fonts_button = nullptr;
	Label *total_selected_fonts_label = nullptr;

	TextureRect *select_font_sizes_icon = nullptr;
	Label *select_font_sizes_label = nullptr;
	Button *select_all_font_sizes_button = nullptr;
	Button *select_full_font_sizes_button = nullptr;
	Button *deselect_all_font_sizes_button = nullptr;
	Label *total_selected_font_sizes_label = nullptr;

	TextureRect *select_icons_icon = nullptr;
	Label *select_icons_label = nullptr;
	Button *select_all_icons_button = nullptr;
	Button *select_full_icons_button = nullptr;
	Button *deselect_all_icons_button = nullptr;
	Label *total_selected_icons_label = nullptr;

	TextureRect *select_styleboxes_icon = nullptr;
	Label *select_styleboxes_label = nullptr;
	Button *select_all_styleboxes_button = nullptr;
	Button *select_full_styleboxes_button = nullptr;
	Button *deselect_all_styleboxes_button = nullptr;
	Label *total_selected_styleboxes_label = nullptr;

	TextureRect *select_sounds_icon = nullptr;
	Label *select_sounds_label = nullptr;
	Button *select_all_sounds_button = nullptr;
	Button *select_full_sounds_button = nullptr;
	Button *deselect_all_sounds_button = nullptr;
	Label *total_selected_sounds_label = nullptr;

	HBoxContainer *select_icons_warning_hb = nullptr;
	TextureRect *select_icons_warning_icon = nullptr;
	Label *select_icons_warning = nullptr;

	Button *import_collapse_types_button = nullptr;
	Button *import_expand_types_button = nullptr;
	Button *import_select_all_button = nullptr;
	Button *import_select_full_button = nullptr;
	Button *import_deselect_all_button = nullptr;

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

	void _select_all_items_pressed();
	void _select_full_items_pressed();
	void _deselect_all_items_pressed();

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

	bool has_selected_items() const;

	ThemeItemImportTree();
};

class ThemeTypeEditor;

class ThemeItemEditorDialog : public AcceptDialog {
	ORBLIT_CLASS(ThemeItemEditorDialog, AcceptDialog);

	ThemeTypeEditor *theme_type_editor = nullptr;

	Ref<Theme> edited_theme;

	TabContainer *tc = nullptr;

	enum TypesTreeAction {
		TYPES_TREE_REMOVE_ITEM,
	};

	Tree *edit_type_list = nullptr;
	LineEdit *edit_add_type_value = nullptr;
	Button *edit_add_type_button = nullptr;
	String edited_item_type;

	Button *edit_items_add_color = nullptr;
	Button *edit_items_add_constant = nullptr;
	Button *edit_items_add_font = nullptr;
	Button *edit_items_add_font_size = nullptr;
	Button *edit_items_add_icon = nullptr;
	Button *edit_items_add_stylebox = nullptr;
	Button *edit_items_add_sound = nullptr;
	Button *edit_items_remove_class = nullptr;
	Button *edit_items_remove_custom = nullptr;
	Button *edit_items_remove_all = nullptr;
	Tree *edit_items_tree = nullptr;
	Label *edit_items_message = nullptr;

	enum ItemsTreeAction {
		ITEMS_TREE_RENAME_ITEM,
		ITEMS_TREE_REMOVE_ITEM,
		ITEMS_TREE_REMOVE_DATA_TYPE,
	};

	ConfirmationDialog *edit_theme_item_dialog = nullptr;
	VBoxContainer *edit_theme_item_old_vb = nullptr;
	Label *theme_item_old_name = nullptr;
	LineEdit *theme_item_name = nullptr;

	enum ItemPopupMode {
		CREATE_THEME_ITEM,
		RENAME_THEME_ITEM,
		ITEM_POPUP_MODE_MAX
	};

	ItemPopupMode item_popup_mode = ITEM_POPUP_MODE_MAX;
	String edit_item_old_name;
	Theme::DataType edit_item_data_type = Theme::DATA_TYPE_MAX;

	ThemeItemImportTree *import_default_theme_items = nullptr;
	ThemeItemImportTree *import_editor_theme_items = nullptr;
	ThemeItemImportTree *import_other_theme_items = nullptr;

	LineEdit *import_another_theme_value = nullptr;
	Button *import_another_theme_button = nullptr;
	EditorFileDialog *import_another_theme_dialog = nullptr;

	ConfirmationDialog *confirm_closing_dialog = nullptr;

	void ok_pressed() override;
	void _close_dialog();

	void _dialog_about_to_show();
	void _update_edit_types();
	void _edited_type_selected();
	void _edited_type_edited();
	void _edited_type_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);

	void _update_edit_item_tree(String in_item_type);
	void _item_tree_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);

	void _add_theme_type();
	void _add_theme_item(Theme::DataType in_data_type, const String &in_item_name, const String &in_item_type);
	void _remove_theme_type(const String &in_theme_type);
	void _remove_data_type_items(Theme::DataType in_data_type, String in_item_type);
	void _remove_class_items();
	void _remove_custom_items();
	void _remove_all_items();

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

class ThemeTypeDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ThemeTypeDialog, ConfirmationDialog);

	Ref<Theme> edited_theme;
	bool include_own_types = false;

	String pre_submitted_value;

	FilterLineEdit *add_type_filter = nullptr;
	ItemList *add_type_options = nullptr;
	ConfirmationDialog *add_type_confirmation = nullptr;

	void _dialog_about_to_show();
	void ok_pressed() override;

	void _update_add_type_options(const String &in_filter = "");

	void _add_type_filter_cbk(const String &in_value);
	void _add_type_options_cbk(int in_index);
	void _add_type_dialog_entered(const String &in_value);
	void _add_type_dialog_activated(int in_index);

	void _add_type_selected(const String &in_type_name);
	void _add_type_confirmed();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_edited_theme(const Ref<Theme> &in_theme);
	void set_include_own_types(bool in_enable);

	ThemeTypeDialog();
};

// Custom `Label` needed to use `EditorHelpBit` to display theme item documentation.
class ThemeItemLabel : public Label {
	virtual Control *make_custom_tooltip(const String &in_text) const;
};

class ThemeTypeEditor : public MarginContainer {
	ORBLIT_CLASS(ThemeTypeEditor, MarginContainer);

	Ref<Theme> edited_theme;
	String edited_type;
	bool updating = false;

	struct LeadingStylebox {
		bool pinned = false;
		StringName item_name;
		Ref<StyleBox> stylebox;
		Ref<StyleBox> ref_stylebox;
	};

	LeadingStylebox leading_stylebox;

	OptionButton *theme_type_list = nullptr;
	Button *add_type_button = nullptr;
	Button *rename_type_button = nullptr;
	ConfirmationDialog *theme_type_rename_dialog = nullptr;
	LineEdit *theme_type_rename_line_edit = nullptr;
	Button *remove_type_button = nullptr;

	CheckButton *show_default_items_button = nullptr;

	TabContainer *data_type_tabs = nullptr;
	VBoxContainer *color_items_list = nullptr;
	VBoxContainer *constant_items_list = nullptr;
	VBoxContainer *font_items_list = nullptr;
	VBoxContainer *font_size_items_list = nullptr;
	VBoxContainer *icon_items_list = nullptr;
	VBoxContainer *stylebox_items_list = nullptr;
	VBoxContainer *sound_items_list = nullptr;

	LineEdit *type_variation_edit = nullptr;
	Button *type_variation_button = nullptr;
	Label *type_variation_locked = nullptr;

	enum TypeDialogMode {
		ADD_THEME_TYPE,
		ADD_VARIATION_BASE,
	};

	TypeDialogMode add_type_mode = ADD_THEME_TYPE;
	ThemeTypeDialog *add_type_dialog = nullptr;

	Vector<Control *> focusables;
	Timer *update_debounce_timer = nullptr;

	VBoxContainer *_create_item_list(Theme::DataType in_data_type);
	void _update_type_list();
	void _update_type_list_debounced();
	HashMap<StringName, bool> _get_type_items(String in_type_name, Theme::DataType in_type_arg, bool in_include_default);
	HBoxContainer *_create_property_control(Theme::DataType in_data_type, String in_item_name, bool in_editable);
	void _add_focusable(Control *in_control);
	void _update_type_items();

	void _list_type_selected(int in_index);
	void _add_type_button_cbk();
	void _rename_type_button_cbk();
	void _theme_type_rename_dialog_confirmed();
	void _remove_type_button_cbk();
	void _add_default_type_items();

	void _update_add_button(const String &in_text, LineEdit *in_for_edit);
	void _item_add_cbk(int in_data_type, Control *in_control);
	void _item_add_lineedit_cbk(String in_value, int in_data_type, Control *in_control);
	void _item_override_cbk(int in_data_type, String in_item_name);
	void _item_remove_cbk(int in_data_type, String in_item_name);
	void _item_rename_cbk(int in_data_type, String in_item_name, Control *in_control);
	void _item_rename_confirmed(int in_data_type, String in_item_name, Control *in_control);
	void _item_rename_entered(String in_value, int in_data_type, String in_item_name, Control *in_control);
	void _item_rename_canceled(int in_data_type, String in_item_name, Control *in_control);

	void _color_item_changed(Color in_value, String in_item_name);
	void _constant_item_changed(float in_value, String in_item_name);
	void _font_size_item_changed(float in_value, String in_item_name);
	void _edit_resource_item(Ref<Resource> in_resource, bool in_edit);
	void _font_item_changed(Ref<Font> in_value, String in_item_name);
	void _icon_item_changed(Ref<Texture2D> in_value, String in_item_name);
	void _stylebox_item_changed(Ref<StyleBox> in_value, String in_item_name);
	void _sound_item_changed(Ref<AudioStream> in_value, String in_item_name);
	void _change_pinned_stylebox();
	void _on_pin_leader_button_pressed(Control *in_editor_arg, String in_item_name);
	void _pin_leading_stylebox(String in_item_name, Ref<StyleBox> in_stylebox);
	void _on_unpin_leader_button_pressed();
	void _unpin_leading_stylebox();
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

class ThemeEditor : public EditorDock {
	ORBLIT_CLASS(ThemeEditor, EditorDock);

	friend class ThemeEditorPlugin;
	ThemeEditorPlugin *plugin = nullptr;

	Ref<Theme> theme;

	Button *theme_edit_button = nullptr;
	Button *theme_close_button = nullptr;

	TabBar *preview_tabs = nullptr;
	PanelContainer *preview_tabs_content = nullptr;
	Control *add_preview_button_ph = nullptr;
	Button *add_preview_button = nullptr;
	EditorFileDialog *preview_scene_dialog = nullptr;

	ThemeTypeEditor *theme_type_editor = nullptr;

	Label *theme_name = nullptr;
	ThemeItemEditorDialog *theme_edit_dialog = nullptr;
	HSplitContainer *main_hs = nullptr;

	void _theme_save_button_cbk(bool in_save_as);
	void _theme_edit_button_cbk();
	void _theme_close_button_cbk();
	void _dock_closed_cbk();
	void _scene_closed(const String &in_path);
	void _resource_saved(const Ref<Resource> &in_resource);
	void _files_moved(const String &in_old_path, const String &in_new_path);
	void _update_theme_name(const String &in_name_arg);

	void _add_preview_button_cbk();
	void _preview_scene_dialog_cbk(const String &in_path);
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
