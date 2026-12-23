/**************************************************************************/
/*  editor_inspector.h                                                    */

#pragma once

#include "editor/inspector/editor_property_name_processor.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"

class AddMetadataDialog;
class AcceptDialog;
class EditorInspector;
class HSeparator;
class LineEdit;
class MarginContainer;
class OptionButton;
class PopupMenu;
class SpinBox;
class StyleBoxFlat;
class TextureRect;
class Timer;

class EditorPropertyRevert {
public:
	static Variant get_property_revert_value(Object *in_object, const StringName &in_property, bool *out_is_valid);
	static bool can_property_revert(Object *in_object, const StringName &in_property, const Variant *in_custom_current_value = nullptr);
};

class EditorInspectorActionButton : public Button {
	ORBLIT_CLASS(EditorInspectorActionButton, Button);

	StringName icon_name;

protected:
	void _notification(int in_what);

public:
	EditorInspectorActionButton(const String &in_text, const StringName &in_icon_name);
};

class EditorProperty : public Container {
	ORBLIT_CLASS(EditorProperty, Container);

	friend class EditorInspector;

protected:
	struct ThemeCache {
		Ref<Font> font;

		Ref<StyleBox> background;
		Ref<StyleBox> background_selected;
		Ref<StyleBox> child_background;
		Ref<StyleBox> hover;
		Ref<StyleBox> sub_inspector_background[17];

		Ref<Texture2D> key_icon;
		Ref<Texture2D> key_next_icon;
		Ref<Texture2D> delete_icon;
		Ref<Texture2D> checked_icon;
		Ref<Texture2D> unchecked_icon;
		Ref<Texture2D> revert_icon;
		Ref<Texture2D> pin_icon;
		Ref<Texture2D> copy_icon;
		Ref<Texture2D> copy_node_path_icon;
		Ref<Texture2D> paste_icon;
		Ref<Texture2D> unfavorite_icon;
		Ref<Texture2D> favorite_icon;
		Ref<Texture2D> override_icon;
		Ref<Texture2D> remove_icon;
		Ref<Texture2D> help_icon;

		int font_size = 0;
		int font_offset = 0;
		int horizontal_separation = 0;
		int vertical_separation = 0;
		int padding = 0;
		int inspector_property_height = 0;

		Color property_color;
		Color readonly_property_color;
		Color warning_color;
		Color readonly_warning_color;
		Color property_color_x;
		Color property_color_y;
		Color property_color_z;
		Color property_color_w;
		Color sub_inspector_property_color;
		Color changed_color;
	} theme_cache;

public:
	enum MenuItems {
		MENU_COPY_VALUE,
		MENU_PASTE_VALUE,
		MENU_COPY_PROPERTY_PATH,
		MENU_OVERRIDE_FOR_PROJECT,
		MENU_FAVORITE_PROPERTY,
		MENU_PIN_VALUE,
		MENU_DELETE,
		MENU_REVERT_VALUE,
		MENU_OPEN_DOCUMENTATION,
	};

	enum ColorationMode {
		COLORATION_CONTAINER_RESOURCE,
		COLORATION_RESOURCE,
		COLORATION_EXTERNAL,
	};

	enum InlineControlSide {
		INLINE_CONTROL_LEFT,
		INLINE_CONTROL_RIGHT
	};

private:
	String label;
	int text_size;
	friend class EditorInspector;
	Object *object = nullptr;
	StringName property;
	String property_path;
	String doc_path;
	bool internal = false;
	bool has_doc_tooltip = false;

	int property_usage;

	bool draw_label = true;
	bool draw_background = true;
	bool read_only = false;
	bool checkable = false;
	bool checked = false;
	bool draw_warning = false;
	bool draw_prop_warning = false;
	bool keying = false;
	bool deletable = false;
	bool label_overlayed = false;

	Rect2 right_child_rect;
	Rect2 bottom_child_rect;

	Rect2 keying_rect;
	bool keying_hover = false;
	Rect2 revert_rect;
	bool revert_hover = false;
	Rect2 check_rect;
	bool check_hover = false;
	Rect2 delete_rect;
	bool delete_hover = false;

	bool can_revert = false;
	bool can_pin = false;
	bool pin_hidden = false;
	bool pinned = false;

	bool can_favorite = false;
	bool favorited = false;

	bool use_folding = false;
	bool draw_top_bg = true;

	int sub_inspector_color_level = -1;

	void _update_popup();
	void _focusable_focused(int in_index);
	int _get_v_separation() const { return bottom_editor && bottom_editor_separation ? theme_cache.vertical_separation : 0; }
	Dictionary _get_context_data();

	bool selectable = true;
	bool selected = false;
	int selected_focusable;
	bool deferred_drag_mode = false;

	float split_ratio = 0.5;
	float name_fixed_size = 0.0;

	Vector<Control *> focusables;
	Control *label_reference = nullptr;
	Control *bottom_editor = nullptr;
	PopupMenu *menu = nullptr;
	HBoxContainer *left_container = nullptr;
	HBoxContainer *right_container = nullptr;

	HashMap<StringName, Variant> cache;

	ORBLIT_VIRTUAL0(_update_property)
	ORBLIT_VIRTUAL1(_set_read_only, bool)

	void _update_flags();
	void _draw_changed_dot(float in_from, float in_height);

protected:
	bool has_borders = false;
	bool can_override = false;
	bool bottom_editor_separation = false;

	void _notification(int in_what);
	static void register_members();
	virtual void _set_read_only(bool in_read_only);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	const Color *_get_property_colors();

	virtual Variant _get_cache_value(const StringName &in_prop, bool &out_valid) const;
	virtual StringName _get_revert_property() const;

	void _update_property_bg();

	void _accessibility_action_menu(const Variant &in_data_arg);
	void _accessibility_action_click(const Variant &in_data_arg);

public:
	static String get_property_warning(Object *in_object, const StringName &in_property);

	void emit_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field = StringName(), bool in_changing = false);

	String get_tooltip_string(const String &in_string_arg) const;

	virtual Size2 get_minimum_size() const override;

	void set_label(const String &in_label);
	String get_label() const;

	void set_read_only(bool in_read_only);
	bool is_read_only() const;

	void set_draw_label(bool in_draw_label);
	bool is_draw_label() const;

	void set_draw_background(bool in_draw_background);
	bool is_draw_background() const;

	Object *get_edited_object();
	StringName get_edited_property() const;
	inline Variant get_edited_property_value() const {
		RETURN_VALUE_IF_NULL(object, Variant());
		return object->get(property);
	}
	Variant get_edited_property_display_value() const;
	EditorInspector *get_parent_inspector() const;

	void set_doc_path(const String &in_doc_path);
	void set_internal(bool in_internal);

	virtual void make_passthrough(bool in_passthrough);
	virtual void update_property();
	virtual void update_properties_recursive();
	void update_editor_property_status();

	virtual bool use_keying_next() const;

	void set_checkable(bool in_checkable);
	bool is_checkable() const;

	void set_checked(bool in_checked);
	bool is_checked() const;

	void set_draw_warning(bool in_draw_warning);
	bool is_draw_warning() const;

	virtual void set_keying(bool in_keying);
	bool is_keying() const;

	virtual bool is_colored(ColorationMode in_mode) { return false; }

	int get_sub_inspector_color_level() { return sub_inspector_color_level; }

	void set_deletable(bool in_enable);
	bool is_deletable() const;
	void add_focusable(Control *in_control);
	void grab_focus(int in_focusable = -1);
	void select(int in_focusable = -1);
	void deselect();
	bool is_selected() const;

	void add_inline_control(Control *in_control, InlineControlSide in_side);
	HBoxContainer *get_inline_container(InlineControlSide in_side);

	void set_label_overlayed(bool in_overlay);
	void set_label_reference(Control *in_control);

	void set_bottom_editor(Control *in_control);
	Control *get_bottom_editor() const { return bottom_editor; }

	void set_use_folding(bool in_use_folding);
	bool is_using_folding() const;

	virtual void expand_all_folding();
	virtual void collapse_all_folding();
	virtual void expand_revertable();

	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual void update_cache();
	virtual bool is_cache_valid() const;

	virtual void set_deferred_drag_mode_enabled(bool in_enabled = true);
	bool is_deferred_drag_mode_enabled() const;

	void set_selectable(bool in_selectable);
	bool is_selectable() const;

	void set_name_split_ratio(float in_ratio);
	float get_name_split_ratio() const;
	void set_name_fixed_size(float in_size_arg);

	void set_favoritable(bool in_favoritable);
	bool is_favoritable() const;

	void set_object_and_property(Object *in_object, const StringName &in_property);
	virtual Control *make_custom_tooltip(const String &in_text) const override;

	void set_draw_top_bg(bool in_draw) { draw_top_bg = in_draw; }

	bool can_revert_to_default() const { return can_revert; }

	void menu_option(int in_option);

	EditorProperty();
};

class EditorInspectorPlugin : public RefCounted {
	ORBLIT_CLASS(EditorInspectorPlugin, RefCounted);

public:
	friend class EditorInspector;
	struct AddedEditor {
		Control *property_editor = nullptr;
		Vector<String> properties;
		String label;
		bool add_to_end = false;
	};

	List<AddedEditor> added_editors;

protected:
	static void register_members();

	ORBLIT_VIRTUAL1RC(bool, _can_handle, Object *)
	ORBLIT_VIRTUAL1(_parse_begin, Object *)
	ORBLIT_VIRTUAL2(_parse_category, Object *, String)
	ORBLIT_VIRTUAL2(_parse_group, Object *, String)
	ORBLIT_VIRTUAL7R(bool, _parse_property, Object *, Variant::Type, String, PropertyHint, String, BitField<PropertyUsageFlags>, bool)
	ORBLIT_VIRTUAL1(_parse_end, Object *)

public:
	void add_custom_control(Control *control);
	void add_property_editor(const String &in_for_property, Control *in_prop, bool in_add_to_end = false, const String &in_label = String());
	void add_property_editor_for_multiple_properties(const String &in_label, const Vector<String> &in_properties, Control *in_prop);

	virtual bool can_handle(Object *in_object);
	virtual void parse_begin(Object *in_object);
	virtual void parse_category(Object *in_object, const String &in_category);
	virtual void parse_group(Object *in_object, const String &in_group_arg);
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false);
	virtual void parse_end(Object *in_object);
};

class EditorInspectorCategory : public Control {
	ORBLIT_CLASS(EditorInspectorCategory, Control);

	friend class EditorInspector;

	// Right-click context menu options.
	enum ClassMenuOption {
		MENU_COPY_VALUE,
		MENU_PASTE_VALUE,
		MENU_OPEN_DOCS,
		MENU_UNFAVORITE_ALL,
	};

	struct ThemeCache {
		int horizontal_separation = 0;
		int vertical_separation = 0;
		int class_icon_size = 0;

		Color font_color;
		Color class_color;
		Color changed_color;

		Ref<Font> bold_font;
		int bold_font_size = 0;
		Ref<Font> class_font;
		int class_font_size = 0;

		Ref<Texture2D> icon_copy;
		Ref<Texture2D> icon_paste;
		Ref<Texture2D> icon_favorites;
		Ref<Texture2D> icon_unfavorite;
		Ref<Texture2D> icon_help;
		Ref<Texture2D> icon_open;
		Ref<Texture2D> icon_folded;

		Ref<StyleBox> icon_chip;
		Ref<StyleBox> changed_pill;
		Ref<StyleBox> background;
		Ref<StyleBox> sub_inspector_background;
		Ref<StyleBox> sub_inspector_color_background[17];
	} theme_cache;

	PropertyInfo info;

	Ref<Texture2D> icon;
	String label;
	String doc_class_name;
	PopupMenu *menu = nullptr;
	bool is_favorite = false;
	bool menu_icon_dirty = true;
	int color_level = -1;

	LocalVector<EditorProperty *> category_properties;

	// Set for the card of one class, so it can fold and count its changes.
	ObjectID card_object;
	Control *card_rows = nullptr;
	bool can_fold = false;
	String class_text;
	LocalVector<StringName> counted_properties;

	Ref<StyleBox> _get_background() const;
	Size2 _get_chip_size() const;
	String _get_fold_key() const;
	Rect2 _place_in_head(float in_from, const Size2 &in_size) const;
	float _draw_head_line(const Ref<TextLine> &in_line, const Color &in_color, float in_from, float in_width);
	float _draw_head_end(float in_right, float in_names_end);
	void _draw_head();
	void _handle_menu_option(int in_option);
	void _popup_context_menu(const Point2i &in_position);
	void _update_icon();
	void _theme_changed();

protected:
	static void register_members();

	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	void _accessibility_action_menu(const Variant &in_data_arg);

public:
	void set_as_favorite();
	void set_property_info(const PropertyInfo &in_info);
	void set_doc_class_name(const String &in_name_arg);
	void set_color_level(int in_color_level);

	void register_property(EditorProperty *in_property) { category_properties.push_back(in_property); }

	// The class in the words a person new to the engine would use.
	static String get_plain_name(const String &in_class);
	String get_title() const { return label; }
	String get_class_text() const { return class_text; }

	void set_card(Object *in_object, Control *in_rows, bool in_can_fold);
	void count_property(EditorProperty *in_property);
	int get_changed_count() const;
	bool is_folded() const;
	void set_folded(bool in_folded);

	virtual Size2 get_minimum_size() const override;
	virtual Control *make_custom_tooltip(const String &in_text) const override;

	EditorInspectorCategory();
};

class EditorInspectorSection : public Container {
	ORBLIT_CLASS(EditorInspectorSection, Container);

	friend class EditorInspector;

	enum MenuItems {
		MENU_COPY_VALUE,
		MENU_PASTE_VALUE,
		MENU_COPY_PROPERTY_PATH,
		MENU_COPY_SECTION,
		MENU_PASTE_SECTION,
		MENU_REVERT_VALUE,
		MENU_OPEN_DOCUMENTATION,
	};

	String label;
	String section;
	Color bg_color;
	bool vbox_added = false; // Optimization.
	bool foldable = false;
	bool checkable = false;
	bool checked = false;
	bool keying = false;
	int indent_depth = 0;
	int level = 1;
	String related_enable_property;

	Timer *dropping_unfold_timer = nullptr;
	bool dropping_for_unfold = false;

	Rect2 revert_rect;
	bool revert_hover = false;
	Rect2 check_rect;
	bool check_hover = false;
	Rect2 keying_rect;
	bool keying_hover = false;
	bool header_hover = false;

	bool checkbox_only = false;

	String doc_path;

	PopupMenu *menu = nullptr;

	HashSet<StringName> revertable_properties;
	bool can_revert = false;

	LocalVector<EditorProperty *> section_properties;

	void _test_unfold();
	int _get_header_height();
	Ref<Texture2D> _get_arrow();
	Ref<Texture2D> _get_switch() const;

	EditorInspector *_get_parent_inspector() const;

	struct ThemeCache {
		int horizontal_separation = 0;
		int vertical_separation = 0;
		int inspector_margin = 0;
		int indent_size = 0;
		int padding_size = 0;

		Color warning_color;
		Color prop_subsection;
		Color font_color;
		Color font_disabled_color;
		Color font_hover_mono_color;

		Ref<Font> font;
		int font_size = 0;
		Ref<Font> bold_font;
		int bold_font_size = 0;
		Ref<Font> light_font;
		int light_font_size = 0;

		Ref<Texture2D> arrow;
		Ref<Texture2D> arrow_collapsed;
		Ref<Texture2D> arrow_collapsed_mirrored;
		Ref<Texture2D> icon_gui_revert;
		Ref<Texture2D> switch_on;
		Ref<Texture2D> switch_off;
		Ref<Texture2D> switch_on_mirrored;
		Ref<Texture2D> switch_off_mirrored;
		Ref<Texture2D> icon_gui_animation_key;
		Ref<Texture2D> icon_copy;
		Ref<Texture2D> icon_paste;
		Ref<Texture2D> icon_copy_path;
		Ref<Texture2D> help_icon;

		Ref<StyleBoxFlat> indent_box;
		Ref<StyleBoxFlat> icon_hover;
	} theme_cache;

protected:
	Object *object = nullptr;
	VBoxContainer *vbox = nullptr;

	void _notification(int in_what);
	static void register_members();
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	void _accessibility_action_collapse(const Variant &in_data_arg);
	void _accessibility_action_expand(const Variant &in_data_arg);

public:
	virtual Size2 get_minimum_size() const override;
	virtual Control *make_custom_tooltip(const String &in_text) const override;

	void setup(const String &in_section, const String &in_label, Object *in_object, const Color &in_bg_color, bool in_foldable, int in_indent_depth = 0, int in_level = 1);
	String get_section() const;
	String get_label() const { return label; }
	VBoxContainer *get_vbox();
	void unfold();
	void fold();
	void set_bg_color(const Color &in_bg_color);
	void reset_timer();
	void set_checkable(const String &in_related_check_property, bool in_checkbox_only, bool in_checked);
	inline bool is_checkable() const { return checkable; }
	void set_checked(bool in_checked);
	void set_doc_path(const String &in_doc_path);
	void set_keying(bool in_keying);

	bool has_revertable_properties() const;
	void property_can_revert_changed(const String &in_path, bool in_can_revert);
	void _property_edited(const String &in_property);
	void update_property();

	void _update_popup();
	void menu_option(int in_option);

	void register_property(EditorProperty *in_property) { section_properties.push_back(in_property); }

	EditorInspectorSection();
	~EditorInspectorSection();
};

class ArrayPanelContainer : public PanelContainer {
	ORBLIT_CLASS(ArrayPanelContainer, PanelContainer);

protected:
	void _notification(int in_what);

	void _accessibility_action_menu(const Variant &in_data_arg);

public:
	ArrayPanelContainer();
};

class EditorInspectorArray : public EditorInspectorSection {
	ORBLIT_CLASS(EditorInspectorArray, EditorInspectorSection);

	enum Mode {
		MODE_NONE,
		MODE_USE_COUNT_PROPERTY,
		MODE_USE_MOVE_ARRAY_ELEMENT_FUNCTION,
	} mode = MODE_NONE;
	StringName count_property;
	StringName array_element_prefix;
	String swap_method;

	int count = 0;
	int selected = -1;

	VBoxContainer *elements_vbox = nullptr;

	Control *control_dropping = nullptr;
	bool dropping = false;

	Button *add_button = nullptr;

	AcceptDialog *resize_dialog = nullptr;
	SpinBox *new_size_spin_box = nullptr;

	// Pagination.
	int page_length = 5;
	int page = 0;
	int max_page = 0;
	int begin_array_index = 0;
	int end_array_index = 0;

	bool read_only = false;
	bool movable = true;
	bool is_const = false;
	bool numbered = false;

	enum MenuOptions {
		OPTION_MOVE_UP = 0,
		OPTION_MOVE_DOWN,
		OPTION_NEW_BEFORE,
		OPTION_NEW_AFTER,
		OPTION_REMOVE,
		OPTION_CLEAR_ARRAY,
		OPTION_RESIZE_ARRAY,
	};
	int popup_array_index_pressed = -1;
	PopupMenu *rmb_popup = nullptr;

	struct ArrayElement {
		PanelContainer *panel = nullptr;
		MarginContainer *margin = nullptr;
		HBoxContainer *hbox = nullptr;
		Button *move_up = nullptr;
		TextureRect *move_texture_rect = nullptr;
		Button *move_down = nullptr;
		Label *number = nullptr;
		VBoxContainer *vbox = nullptr;
		Button *erase = nullptr;
	};
	LocalVector<ArrayElement> array_elements;

	Ref<StyleBoxFlat> odd_style;
	Ref<StyleBoxFlat> even_style;

	int _get_array_count();
	void _add_button_pressed();
	void _paginator_page_changed(int in_page);

	void _rmb_popup_id_pressed(int in_id_arg);

	void _control_dropping_draw();

	void _vbox_visibility_changed();

	void _panel_draw(int in_index);
	void _panel_gui_input(Ref<InputEvent> in_event, int in_index);
	void _panel_gui_focus(int in_index);
	void _panel_gui_unfocus(int in_index);
	void _move_element(int in_element_index, int in_to_pos);
	void _clear_array();
	void _resize_array(int in_size_arg);
	Array _extract_properties_as_array(const List<PropertyInfo> &in_list_arg);
	int _drop_position() const;

	void _new_size_spin_box_value_changed(float in_value);
	void _new_size_spin_box_text_submitted(const String &in_text);
	void _resize_dialog_confirmed();

	void _update_elements_visibility();
	void _setup();

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;

	void _remove_item(int in_index);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void setup_with_move_element_function(Object *in_object, const String &in_category, const String &in_label, const StringName &in_array_element_prefix, int in_page, const Color &in_bg_color, bool in_foldable, bool in_movable = true, bool in_is_const = false, bool in_numbered = false, int in_page_length = 5, const String &in_add_item_text = "");
	void setup_with_count_property(Object *in_object, const String &in_category, const String &in_label, const StringName &in_count_property, const StringName &in_array_element_prefix, int in_page, const Color &in_bg_color, bool in_foldable, bool in_movable = true, bool in_is_const = false, bool in_numbered = false, int in_page_length = 5, const String &in_add_item_text = "", const String &in_swap_method = "");
	VBoxContainer *get_vbox(int in_index);

	void show_menu(int in_index, const Vector2 &in_offset_arg);

	EditorInspectorArray(bool in_read_only);
};

class EditorPaginator : public HBoxContainer {
	ORBLIT_CLASS(EditorPaginator, HBoxContainer);

	int page = 0;
	int max_page = 0;
	Button *first_page_button = nullptr;
	Button *prev_page_button = nullptr;
	LineEdit *page_line_edit = nullptr;
	Label *page_count_label = nullptr;
	Button *next_page_button = nullptr;
	Button *last_page_button = nullptr;

	void _first_page_button_pressed();
	void _prev_page_button_pressed();
	void _page_line_edit_text_submitted(const String &in_text);
	void _next_page_button_pressed();
	void _last_page_button_pressed();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void update(int in_page, int in_max_page);

	EditorPaginator();
};

class EditorInspector : public ScrollContainer {
	ORBLIT_CLASS(EditorInspector, ScrollContainer);

	friend class EditorPropertyResource;

public:
	struct PropertyClipboard {
		enum class Type {
			EMPTY,
			PROPERTY,
			SECTION,
			CATEGORY,
		};
		Type type = Type::EMPTY;
		Variant value;

		PropertyClipboard() {}
	};

private:
	enum {
		MAX_PLUGINS = 1024
	};
	static Ref<EditorInspectorPlugin> inspector_plugins[MAX_PLUGINS];
	static int inspector_plugin_count;

	struct ThemeCache {
		Color prop_subsection;
	} theme_cache;

	EditorInspectorSection::ThemeCache section_theme_cache;
	EditorInspectorCategory::ThemeCache category_theme_cache;
	EditorProperty::ThemeCache property_theme_cache;

	bool can_favorite = false;
	PackedStringArray current_favorites;
	VBoxContainer *favorites_section = nullptr;
	EditorInspectorCategory *favorites_category = nullptr;
	VBoxContainer *favorites_vbox = nullptr;
	VBoxContainer *favorites_groups_vbox = nullptr;
	HSeparator *favorites_separator = nullptr;

	EditorInspector *root_inspector = nullptr;

	VBoxContainer *base_vbox = nullptr;
	VBoxContainer *begin_vbox = nullptr;
	VBoxContainer *main_vbox = nullptr;

	// Map used to cache the instantiated editors.
	HashMap<StringName, List<EditorProperty *>> editor_property_map;
	List<EditorInspectorSection *> sections;
	LocalVector<EditorInspectorCategory *> cards;
	HashSet<StringName> pending;

	void _clear(bool in_hide_plugins = true);
	ObjectID edited_object_id;
	Object *next_object = nullptr;

	//

	LineEdit *search_box = nullptr;
	bool show_standard_categories = false;
	bool show_custom_categories = false;
	int category_color_level = -1;
	bool hide_script = true;
	bool hide_metadata = true;
	bool use_doc_hints = false;
	EditorPropertyNameProcessor::Style property_name_style = EditorPropertyNameProcessor::STYLE_CAPITALIZED;
	bool use_settings_name_style = true;
	bool use_filter = false;
	bool show_only_changed = false;
	bool autoclear = false;
	bool use_folding = false;
	int changing;
	bool update_all_pending = false;
	bool read_only = false;
	bool keying = false;
	bool wide_editors = false;
	bool deletable_properties = false;
	bool mark_unsaved = true;

	float refresh_countdown;
	bool update_tree_pending = false;
	StringName _prop_edited;
	StringName property_selected;
	int property_focusable;
	int update_scroll_request;

	bool updating_theme = false;

	struct DocCacheInfo {
		String doc_path;
		String theme_item_name;
	};

	HashMap<StringName, HashMap<StringName, DocCacheInfo>> doc_cache;
	HashSet<StringName> restart_request_props;
	HashMap<String, String> custom_property_descriptions;
	HashMap<String, String> doc_property_class_remaps;

	HashMap<ObjectID, int> scroll_cache;

	String property_prefix; // Used for sectioned inspector.
	String object_class;
	static inline PropertyClipboard property_clipboard;

	bool restrict_to_basic = false;

	void _edit_set(const String &in_name_arg, const Variant &in_value, bool in_refresh_all, const String &in_changed_field);

	void _property_changed(const String &in_path, const Variant &in_value, const String &in_name_arg = "", bool in_changing = false, bool in_update_all = false);
	void _multiple_properties_changed(const Vector<String> &in_paths, const Array &in_values_arg, bool in_changing = false);
	void _property_keyed(const String &in_path, bool in_advance);
	void _property_keyed_with_value(const String &in_path, const Variant &in_value, bool in_advance);
	void _property_deleted(const String &in_path);
	void _property_checked(const String &in_path, bool in_checked);
	void _property_pinned(const String &in_path, bool in_pinned);
	bool _property_path_matches(const String &in_property_path, const String &in_filter, EditorPropertyNameProcessor::Style in_style);
	bool _resource_properties_matches(const Ref<Resource> &in_resource, const String &in_filter);

	void _resource_selected(const String &in_path, Ref<Resource> in_resource);
	void _property_selected(const String &in_path, int in_focusable);
	void _object_id_selected(const String &in_path, ObjectID in_id_arg);

	void _update_current_favorites();
	void _set_property_favorited(const String &in_path, bool in_favorited);
	void _clear_current_favorites();

	void _node_removed(Entity *in_node_arg);

	HashMap<StringName, int> per_array_page;
	void _page_change_request(int in_new_page, const StringName &in_array_prefix);

	void _changed_callback();
	void _edit_request_change(Object *in_object, const String &in_prop);

	void _keying_changed();

	void _populate_property_map(EditorProperty *in_ep, const PropertyInfo &in_property_info, const EditorInspectorPlugin::AddedEditor &in_editor_arg, const Vector<String> &in_properties, const String &in_property_label_string);
	void _apply_property_editor_flags(EditorProperty *in_ep, bool in_sub_inspector_use_filter, bool in_disable_favorite, bool in_property_read_only, bool in_all_read_only, bool in_checkable, bool in_checked, bool in_draw_warning, bool in_deletable);
	void _connect_property_editor_signals(EditorProperty *in_ep, bool in_update_all);
	void _apply_property_editor_doc(EditorProperty *in_ep, const PropertyInfo &in_property_info, const String &in_doc_tooltip_text, const String &in_doc_path);
	void _search_and_connect_sections(EditorProperty *in_ep, Entity *in_section_search);
	void _update_property_editor(EditorProperty *in_ep);

	void _parse_added_editors(VBoxContainer *in_current_vbox, EditorInspectorSection *in_section, Ref<EditorInspectorPlugin> in_plugin);

	void _vscroll_changed(double);

	void _feature_profile_changed();

	bool _is_property_disabled_by_feature_profile(const StringName &in_property);

	void _section_toggled_by_user(const String &in_path, bool in_value);
	bool _is_filtered_unchanged(Object *in_object, const StringName &in_property) const;
	bool _is_needed_switch(Object *in_object, const List<PropertyInfo>::Element *in_switch, const String &in_prefix, uint32_t in_ends) const;
	VBoxContainer *_add_card(VBoxContainer *in_parent, EditorInspectorCategory *in_head);

	AddMetadataDialog *add_meta_dialog = nullptr;

	void _add_meta_confirm();
	void _show_add_meta_dialog();

	void _handle_menu_option(int in_option);
	void _add_section_in_tree(EditorInspectorSection *in_section, VBoxContainer *in_current_vbox);
	static EditorInspector *_get_control_parent_inspector(Control *in_control);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	static void add_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin);
	static void remove_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin);
	static void cleanup_plugins();

	static EditorProperty *instantiate_property_editor(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const uint32_t in_usage, const bool in_wide = false);

	static void initialize_section_theme(EditorInspectorSection::ThemeCache &in_cache, Control *in_control);
	static void initialize_category_theme(EditorInspectorCategory::ThemeCache &in_cache, Control *in_control);
	static void initialize_property_theme(EditorProperty::ThemeCache &in_cache, Control *in_control);

	static void set_property_clipboard(PropertyClipboard::Type in_type_arg, const Variant &in_value);
	static PropertyClipboard::Type get_property_clipboard_type() { return property_clipboard.type; }
	static Variant get_property_clipboard_value() { return property_clipboard.value; }

	static void set_property_clipboard_property_value(const Variant &in_value);
	static Variant get_property_clipboard_property_value();

	static EditorInspector *create_default_inspector(LineEdit *in_filter_line_edit = nullptr);

	bool is_main_editor_inspector() const;
	String get_selected_path() const;

	void update_tree();
	void update_property(const String &in_prop);
	void update_properties_recursive();
	void edit(Object *in_object);
	void cleanup_object();
	Object *get_edited_object();
	Object *get_next_edited_object();

	void set_keying(bool in_active);
	void set_read_only(bool in_read_only);
	void set_mark_unsaved(bool in_mark) { mark_unsaved = in_mark; }

	EditorPropertyNameProcessor::Style get_property_name_style() const;
	void set_property_name_style(EditorPropertyNameProcessor::Style in_style);

	// If true, the inspector will update its property name style according to the current editor settings.
	void set_use_settings_name_style(bool in_enable);

	void set_autoclear(bool in_enable);

	void set_show_categories(bool in_show_standard, bool in_show_custom);
	void set_category_color_level(int in_color_level);
	void set_use_doc_hints(bool in_enable);
	void set_hide_script(bool in_hide);
	void set_hide_metadata(bool in_hide);

	void set_use_filter(bool in_use_arg);
	void register_text_enter(Entity *in_line_edit);
	void set_show_only_changed(bool in_only_changed);

	void set_use_folding(bool in_use_folding, bool in_update_tree = true);
	bool is_using_folding();

	void collapse_all_folding();
	void expand_all_folding();
	void expand_revertable();

	void set_scroll_offset(int in_offset_arg);
	int get_scroll_offset() const;

	void set_property_prefix(const String &in_prefix);
	String get_property_prefix() const;

	void add_custom_property_description(const String &in_class, const String &in_property, const String &in_description);
	String get_custom_property_description(const String &in_property) const;

	void remap_doc_property_class(const String &in_property_prefix, const String &in_class);

	void set_object_class(const String &in_class);
	String get_object_class() const;

	void set_use_wide_editors(bool in_enable);
	void set_root_inspector(EditorInspector *in_root_inspector);
	EditorInspector *get_root_inspector() { return is_sub_inspector() ? root_inspector : this; }
	bool is_sub_inspector() const { return root_inspector != nullptr; }

	void set_use_deletable_properties(bool in_enabled);

	void set_restrict_to_basic_settings(bool in_restrict);

	EditorInspector();
};
