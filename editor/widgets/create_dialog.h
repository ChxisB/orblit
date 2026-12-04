/**************************************************************************/
/*  create_dialog.h                                                       */

#pragma once

#include "scene/ui/dialogs.h"

class Button;
class EditorHelpBit;
class FilterLineEdit;
class ItemList;
class Tree;
class TreeItem;

class HBoxContainer;
class MenuButton;

class CreateDialog : public ConfirmationDialog {
	ORBLIT_CLASS(CreateDialog, ConfirmationDialog);

	enum TypeCategory {
		CPP_TYPE,
		PATH_TYPE,
		OTHER_TYPE
	};

	enum TypeGroup {
		TYPE_BUILT_IN,
		TYPE_CUSTOM,
		TYPE_EDITOR,
		TYPE_MAX,
	};

	struct TypeInfo {
		StringName type_name;
		PackedStringArray search_keywords;
	};

	bool types_enabled[TYPE_MAX];

	FilterLineEdit *search_box = nullptr;
	Tree *search_options = nullptr;

	String base_type;
	bool is_base_type_node = false;
	bool allow_abstract_scripts = false;
	String icon_fallback;
	String preferred_search_result_type;

	Button *favorite = nullptr;
	Vector<String> favorite_list;
	Tree *favorites = nullptr;
	Button *reset_filters_button = nullptr;
	MenuButton *filters_button = nullptr;
	ItemList *recent = nullptr;
	EditorHelpBit *help_bit = nullptr;

	HashMap<String, TreeItem *> search_options_types;
	HashMap<String, String> custom_type_parents;
	HashMap<String, int> custom_type_indices;
	List<TypeInfo> type_info_list;
	HashSet<StringName> type_blacklist;
	HashSet<StringName> custom_type_blocklist;
	HashSet<StringName> selectable_types;

	void _reset_filters();
	void _update_filter_button_state();
	void _update_search();
	bool _should_hide_type(const StringName &in_type_arg) const;
	void _add_type(const StringName &in_type_arg, TypeCategory in_type_category, const String &in_match_keyword);
	void _configure_search_option_item(TreeItem *out_item, const StringName &in_type_arg, TypeCategory in_type_category, const String &in_match_keyword);
	float _score_type(const String &in_type_arg, const String &in_search) const;
	bool _is_type_preferred(const String &in_type_arg) const;
	void _script_button_clicked(TreeItem *in_item, int in_column, int in_button_id, MouseButton in_mouse_button_index);

	void _fill_type_list();
	void _cleanup();

	void _sbox_input(const Ref<InputEvent> &in_event);
	void _text_changed(const String &in_newtext);
	void select_type(const String &in_type_arg, bool in_center_on_item = true);
	void _item_selected();
	void _hide_requested();

	void _confirmed();
	virtual void cancel_pressed() override;

	void _type_filter_toggled(int in_type_arg, bool in_search);
	void _favorite_toggled();

	void _history_selected(int in_idx_arg);
	void _favorite_selected();

	void _history_activated(int in_idx_arg);
	void _favorite_activated();

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	bool _is_class_disabled_by_feature_profile(const StringName &in_class) const;
	void _load_favorites_and_history();

protected:
	void _notification(int in_what);
	static void register_members();

	void _save_and_update_favorite_list();

public:
	Variant instantiate_selected();
	template <typename T>
	T *instantiate_selected() { return Object::cast_to<T>(instantiate_selected().get_validated_object()); }
	String get_selected_type();
	String get_selected_type_name();

	void set_base_type(const String &in_base);
	String get_base_type() const { return base_type; }
	void select_base();

	void set_type_blocklist(const HashSet<StringName> &in_blocklist) { custom_type_blocklist = in_blocklist; }
	void set_preferred_search_result_type(const String &in_preferred_type) { preferred_search_result_type = in_preferred_type; }

	void popup_create(bool in_dont_clear, bool in_replace_mode = false, const String &in_current_type = "", const String &in_current_name = "");
	void for_inherit();

	CreateDialog();
};
