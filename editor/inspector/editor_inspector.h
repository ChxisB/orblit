/**************************************************************************/
/*  editor_inspector.h                                                    */

#pragma once

#include "editor/inspector/editor_property_name_processor.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"

class EditorUndoRedoManager;
class AddMetadataDialog;
class EditorInspector;
class MarginContainer;
class AcceptDialog;
class OptionButton;
class StyleBoxFlat;
class TextureRect;
class HSeparator;
class PopupMenu;
class LineEdit;
class SpinBox;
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
		Ref<StyleBox> hover;
		Ref<StyleBox> background;
		Ref<StyleBox> sub_inspector_background[17];
		Ref<StyleBox> child_background;
		Ref<StyleBox> background_selected;

		Ref<Texture2D> checked_icon;
		Ref<Texture2D> copy_icon;
		Ref<Texture2D> copy_node_path_icon;
		Ref<Texture2D> delete_icon;
		Ref<Texture2D> favorite_icon;
		Ref<Texture2D> help_icon;
		Ref<Texture2D> key_icon;
		Ref<Texture2D> key_next_icon;
		Ref<Texture2D> override_icon;
		Ref<Texture2D> paste_icon;
		Ref<Texture2D> pin_icon;
		Ref<Texture2D> remove_icon;
		Ref<Texture2D> revert_icon;
		Ref<Texture2D> unchecked_icon;
		Ref<Texture2D> unfavorite_icon;

		Ref<Font> font;

		int font_offset = 0;
		int font_size = 0;
		int horizontal_separation = 0;
		int inspector_property_height = 0;
		int padding = 0;
		int vertical_separation = 0;

		Color property_color;
		Color property_color_w;
		Color property_color_z;
		Color property_color_y;
		Color property_color_x;
		Color readonly_property_color;
		Color readonly_warning_color;
		Color sub_inspector_property_color;
		Color changed_color;
		Color warning_color;
	} theme_cache;

public:
	// Entries of the context menu. The values are stored in menu items, so the order stays.
	enum MenuItems {
		MENU_COPY_VALUE, // Puts the value on the property clipboard.
		MENU_PASTE_VALUE, // Applies the clipboard value.
		MENU_COPY_PROPERTY_PATH, // Copies the path of the property as text.
		MENU_OVERRIDE_FOR_PROJECT, // Creates a project setting override.
		MENU_FAVORITE_PROPERTY, // Toggles the favorite mark.
		MENU_PIN_VALUE, // Toggles pinning of the value.
		MENU_DELETE, // Removes the property, for example a metadata entry.
		MENU_REVERT_VALUE, // Restores the default value.
		MENU_OPEN_DOCUMENTATION, // Opens the help page of the property.
	};

	// Which resources get a colored background when they are nested in a sub inspector.
	enum ColorationMode {
		COLORATION_CONTAINER_RESOURCE, // The resource holds other resources.
		COLORATION_RESOURCE, // A plain resource.
		COLORATION_EXTERNAL, // The resource lives in its own file.
	};

	// The side of the property row that a control is added to.
	enum InlineControlSide {
		INLINE_CONTROL_LEFT, // Before the label.
		INLINE_CONTROL_RIGHT // After the value editor.
	};

private:
	friend class EditorInspector;
	int text_size;
	String label;
	Control *bottom_editor = nullptr;
	Vector<Control *> focusables;
	Control *label_reference = nullptr;
	HBoxContainer *left_container = nullptr;
	PopupMenu *menu = nullptr;
	HBoxContainer *right_container = nullptr;

	HashMap<StringName, Variant> cache;

	bool check_hover = false;
	Rect2 check_rect;
	bool delete_hover = false;
	Rect2 delete_rect;
	bool keying_hover = false;
	Rect2 keying_rect;
	bool revert_hover = false;
	Rect2 revert_rect;

	bool checkable = false;
	bool checked = false;
	bool deletable = false;
	bool draw_background = true;
	bool draw_label = true;
	bool draw_prop_warning = false;
	bool draw_warning = false;
	bool keying = false;
	bool label_overlayed = false;
	bool read_only = false;

	Dictionary _get_context_data();
	void _focusable_focused(int in_index);
	void _update_popup();
	int _get_v_separation() const { return bottom_editor && bottom_editor_separation ? theme_cache.vertical_separation : 0; }

	bool deferred_drag_mode = false;
	bool selected = false;
	int selected_focusable;
	bool selectable = true;

	String doc_path;
	bool has_doc_tooltip = false;
	bool internal = false;
	StringName property;
	String property_path;
	Object *object = nullptr;

	bool can_favorite = false;
	bool favorited = false;

	bool pinned = false;
	bool can_pin = false;
	bool pin_hidden = false;
	bool can_revert = false;

	int property_usage;

	Rect2 right_child_rect;
	Rect2 bottom_child_rect;

	float split_ratio = 0.5;
	float name_fixed_size = 0.0;

	int sub_inspector_color_level = -1;

	bool use_folding = false;
	bool draw_top_bg = true;

	ORBLIT_VIRTUAL0(_update_property)
	ORBLIT_VIRTUAL1(_set_read_only, bool)

	void _update_flags();
	void _draw_changed_dot(float in_from, float in_height);

	// How much room the children that sit between the two side containers ask for.
	struct ChildMeasure {
		int height = 0;
		real_t min_width = 0;
		bool none = true;
		int room = 0;
	};

	// Where the next piece of the row is drawn. The label gets what is left of the text limit.
	struct RowCursor {
		int offset = 0;
		int text_limit = 0;
	};

	String _get_accessibility_description() const;
	void _add_bottom_editor_height(Size2 &io_minimum, bool in_label_empty) const;
	void _add_favorite_item();
	void _add_pin_item();
	Size2 _get_children_minimum_size() const;
	void _clear_hover();
	int _count_colored_levels(ColorationMode in_mode);
	void _draw_check_box(const Size2 &in_size, RowCursor &io_cursor);
	void _draw_icon_button(const Ref<Texture2D> &in_icon, const Rect2 &in_rect, real_t in_mirror_width, bool in_hover, real_t in_height);
	void _draw_label_text(const Size2 &in_size, const Color &in_color, const RowCursor &in_cursor);
	void _draw_pin(const Size2 &in_size, const Color &in_color, RowCursor &io_cursor);
	void _draw_revert_button(const Size2 &in_size, RowCursor &io_cursor);
	void _draw_row();
	void _draw_row_backgrounds(const Size2 &in_size);
	void _fit_value_rect(Rect2 &io_rect, const Size2 &in_size, const Size2 &in_left, real_t in_min_width);
	void _join_inspector();
	void _key_current_value();
	Color _get_label_color() const;
	ChildMeasure _measure_row_children(const Size2 &in_size, const Size2 &in_left, const Size2 &in_right) const;
	void _on_left_click(const Vector2 &in_position);
	void _paste_value();
	Rect2 _place_value_rect(const Size2 &in_size, const ChildMeasure &in_measure);
	void _reserve_icon_room(Rect2 &io_rect, bool in_no_children);
	bool _is_resource_theme_override() const;
	bool _revert_value();
	Size2 _get_row_size() const;
	void _sort_row_children();
	void _toggle_checked();
	void _update_accessibility_element();
	void _update_hover(const Vector2 &in_position, bool in_button_down);
	bool _wants_accessibility_description() const;

protected:
	void _accessibility_action_menu(const Variant &in_data_arg);
	void _accessibility_action_click(const Variant &in_data_arg);

	bool has_borders = false;
	bool bottom_editor_separation = false;
	bool can_override = false;

	virtual Variant _get_cache_value(const StringName &in_prop, bool &out_valid) const;
	virtual StringName _get_revert_property() const;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	const Color *_get_property_colors();
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

	void _notification(int in_what);
	virtual void _set_read_only(bool in_read_only);
	static void register_members();

	void _update_property_bg();

public:
	void set_draw_background(bool in_draw_background);
	bool is_draw_background() const;

	void set_draw_label(bool in_draw_label);
	bool is_draw_label() const;

	Object *get_edited_object();
	StringName get_edited_property() const;

	void emit_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field = StringName(), bool in_changing = false);

	void set_label(const String &in_label);
	String get_label() const;

	virtual Size2 get_minimum_size() const override;

	static String get_property_warning(Object *in_object, const StringName &in_property);

	void set_read_only(bool in_read_only);
	bool is_read_only() const;

	String get_tooltip_string(const String &in_string_arg) const;
	inline Variant get_edited_property_value() const {
		RETURN_VALUE_IF_NULL(object, Variant());
		return object->get(property);
	}
	void add_focusable(Control *in_control);
	void set_deletable(bool in_enable);
	bool is_deletable() const;
	void deselect();
	void grab_focus(int in_focusable = -1);
	void select(int in_focusable = -1);
	bool is_selected() const;

	void add_inline_control(Control *in_control, InlineControlSide in_side);
	HBoxContainer *get_inline_container(InlineControlSide in_side);

	void set_bottom_editor(Control *in_control);
	Control *get_bottom_editor() const { return bottom_editor; }

	virtual bool is_cache_valid() const;
	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual void update_cache();

	void set_checkable(bool in_checkable);
	bool is_checkable() const;

	void set_checked(bool in_checked);
	bool is_checked() const;

	virtual void collapse_all_folding();
	virtual void expand_all_folding();
	virtual void expand_revertable();

	virtual bool is_colored(ColorationMode in_mode) { return false; }

	virtual void set_deferred_drag_mode_enabled(bool in_enabled = true);
	bool is_deferred_drag_mode_enabled() const;

	void set_doc_path(const String &in_doc_path);
	void set_internal(bool in_internal);

	void set_draw_top_bg(bool in_draw) { draw_top_bg = in_draw; }

	void set_draw_warning(bool in_draw_warning);
	bool is_draw_warning() const;

	Variant get_edited_property_display_value() const;
	EditorInspector *get_parent_inspector() const;

	EditorProperty();

	void set_favoritable(bool in_favoritable);
	bool is_favoritable() const;

	virtual void set_keying(bool in_keying);
	bool is_keying() const;

	void set_label_overlayed(bool in_overlay);
	void set_label_reference(Control *in_control);

	virtual void make_passthrough(bool in_passthrough);
	void update_editor_property_status();
	virtual void update_properties_recursive();
	virtual void update_property();

	void menu_option(int in_option);

	void set_name_fixed_size(float in_size_arg);
	void set_name_split_ratio(float in_ratio);
	float get_name_split_ratio() const;

	void set_object_and_property(Object *in_object, const StringName &in_property);
	virtual Control *make_custom_tooltip(const String &in_text) const override;

	bool can_revert_to_default() const { return can_revert; }

	void set_selectable(bool in_selectable);
	bool is_selectable() const;

	int get_sub_inspector_color_level() { return sub_inspector_color_level; }

	void set_use_folding(bool in_use_folding);
	bool is_using_folding() const;

	virtual bool use_keying_next() const;
};

class EditorInspectorPlugin : public RefCounted {
	ORBLIT_CLASS(EditorInspectorPlugin, RefCounted);

public:
	friend class EditorInspector;
	struct AddedEditor {
		bool add_to_end = false;
		String label;
		Vector<String> properties;
		Control *property_editor = nullptr;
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
	virtual void parse_end(Object *in_object);
	virtual void parse_group(Object *in_object, const String &in_group_arg);
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false);
};

class EditorInspectorCategory : public Control {
	ORBLIT_CLASS(EditorInspectorCategory, Control);

	friend class EditorInspector;

	// Right-click context menu options.
	enum ClassMenuOption {
		MENU_COPY_VALUE, // Puts the category values on the clipboard.
		MENU_PASTE_VALUE, // Applies the clipboard values.
		MENU_OPEN_DOCS, // Opens the help page of the class.
		MENU_UNFAVORITE_ALL, // Clears the favorites of the edited object.
	};

	struct ThemeCache {
		Ref<StyleBox> background;
		Ref<StyleBox> sub_inspector_background;
		Ref<StyleBox> sub_inspector_color_background[17];

		Ref<Font> bold_font;
		int bold_font_size = 0;
		Ref<Font> class_font;
		int class_font_size = 0;

		int class_icon_size = 0;
		int horizontal_separation = 0;
		int vertical_separation = 0;

		Color font_color;
		Color class_color;
		Color changed_color;

		Ref<Texture2D> icon_copy;
		Ref<Texture2D> icon_favorites;
		Ref<Texture2D> icon_help;
		Ref<Texture2D> icon_open;
		Ref<Texture2D> icon_folded;

		Ref<StyleBox> icon_chip;
		Ref<StyleBox> changed_pill;
		Ref<Texture2D> icon_paste;
		Ref<Texture2D> icon_unfavorite;
	} theme_cache;

	// Set for the card of one class, so it can fold and count its changes.
	ObjectID card_object;
	Control *card_rows = nullptr;
	bool can_fold = false;
	String class_text;
	LocalVector<StringName> counted_properties;

	Ref<StyleBox> _get_background() const;
	void _copy_category_values();
	void _create_menu();
	Size2 _get_chip_size() const;
	String _get_fold_key() const;
	Rect2 _place_in_head(float in_from, const Size2 &in_size) const;
	float _draw_head_line(const Ref<TextLine> &in_line, const Color &in_color, float in_from, float in_width);
	float _draw_head_end(float in_right, float in_names_end);
	void _draw_head();
	void _paste_category_values();
	void _refresh_menu_icons();
	void _update_accessibility_element();

	LocalVector<EditorProperty *> category_properties;

	int color_level = -1;
	String doc_class_name;
	bool is_favorite = false;
	Ref<Texture2D> icon;
	String label;
	PopupMenu *menu = nullptr;
	bool menu_icon_dirty = true;

	void _handle_menu_option(int in_option);
	void _popup_context_menu(const Point2i &in_position);
	void _theme_changed();
	void _update_icon();

	PropertyInfo info;

protected:
	void _accessibility_action_menu(const Variant &in_data_arg);

	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	static void register_members();

public:
	void set_as_favorite();
	void set_color_level(int in_color_level);
	void set_doc_class_name(const String &in_name_arg);
	void set_property_info(const PropertyInfo &in_info);

	EditorInspectorCategory();

	virtual Size2 get_minimum_size() const override;
	virtual Control *make_custom_tooltip(const String &in_text) const override;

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
};

class EditorInspectorSection : public Container {
	ORBLIT_CLASS(EditorInspectorSection, Container);

	friend class EditorInspector;

	enum MenuItems {
		MENU_COPY_VALUE, // The section checkbox, as a property.
		MENU_PASTE_VALUE, // The section checkbox, as a property.
		MENU_COPY_PROPERTY_PATH, // The path of the checkbox property.
		MENU_COPY_SECTION, // All properties of the section.
		MENU_PASTE_SECTION, // All properties of the section.
		MENU_REVERT_VALUE, // Restores the default values.
		MENU_OPEN_DOCUMENTATION, // Opens the help page of the section.
	};

	Color bg_color;
	String label;
	String section;
	bool vbox_added = false; // Optimization.
	bool check_hover = false;
	Rect2 check_rect;
	bool header_hover = false;
	bool keying_hover = false;
	Rect2 keying_rect;
	bool revert_hover = false;
	Rect2 revert_rect;

	bool checkable = false;
	bool checked = false;
	bool foldable = false;
	int indent_depth = 0;
	bool keying = false;
	int level = 1;
	String related_enable_property;

	bool checkbox_only = false;

	String doc_path;

	Timer *dropping_unfold_timer = nullptr;
	bool dropping_for_unfold = false;

	LocalVector<EditorProperty *> section_properties;
	bool can_revert = false;
	HashSet<StringName> revertable_properties;

	PopupMenu *menu = nullptr;

	// Measures shared by the pieces of the header. Start and end count the room already used on each side.
	struct HeaderLayout {
		int end = 0;
		int height = 0;
		int indent = 0;
		int outer = 0;
		bool rtl = false;
		int start = 0;
		bool can_unfold = false;
	};

	void _apply_timer_settings();
	void _apply_user_check(bool in_checked, const Variant &in_emitted);
	void _arrange_children();
	Ref<Texture2D> _get_arrow();
	Ref<Texture2D> _get_switch() const;
	void _clear_hover();
	bool _can_click_unfold() const;
	void _copy_section_values();
	void _create_unfold_timer();
	int _draw_change_count(HeaderLayout &io_layout, int in_available);
	void _draw_header_arrow(HeaderLayout &io_layout);
	void _draw_header_background(const HeaderLayout &in_layout);
	void _draw_header_switch(HeaderLayout &io_layout);
	void _draw_header_icon(const Ref<Texture2D> &in_icon, bool in_hover, Rect2 &out_rect, HeaderLayout &io_layout);
	void _draw_header_title(const HeaderLayout &in_layout, int in_available);
	void _draw_indent_guide(const HeaderLayout &in_layout);
	void _draw_section();
	int _get_header_height();
	int _get_indent_width() const;
	void _on_left_click(const Vector2 &in_position, bool in_can_unfold);
	EditorInspector *_get_parent_inspector() const;
	void _paste_section_values();
	void _pointer_entered();
	void _pointer_left();
	void _refresh_theme();
	void _test_unfold();
	void _track_hover(bool &io_flag, bool in_now);
	void _update_accessibility_element();

	struct ThemeCache {
		Ref<Texture2D> arrow_collapsed_mirrored;
		Ref<Texture2D> arrow_collapsed;
		Ref<Texture2D> arrow;
		Ref<Texture2D> help_icon;
		Ref<Texture2D> icon_copy;
		Ref<Texture2D> icon_copy_path;
		Ref<Texture2D> icon_gui_animation_key;
		Ref<Texture2D> switch_on;
		Ref<Texture2D> switch_off;
		Ref<Texture2D> switch_on_mirrored;
		Ref<Texture2D> switch_off_mirrored;
		Ref<Texture2D> icon_gui_revert;
		Ref<Texture2D> icon_paste;

		Ref<Font> bold_font;
		int bold_font_size = 0;
		Ref<Font> font;
		int font_size = 0;
		Ref<Font> light_font;
		int light_font_size = 0;

		Color font_disabled_color;
		Color font_color;
		Color font_hover_mono_color;
		Color prop_subsection;
		Color warning_color;

		int horizontal_separation = 0;
		int indent_size = 0;
		int inspector_margin = 0;
		int padding_size = 0;
		int vertical_separation = 0;

		Ref<StyleBoxFlat> icon_hover;
		Ref<StyleBoxFlat> indent_box;
	} theme_cache;

protected:
	void _accessibility_action_collapse(const Variant &in_data_arg);
	void _accessibility_action_expand(const Variant &in_data_arg);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _notification(int in_what);
	static void register_members();

	Object *object = nullptr;
	VBoxContainer *vbox = nullptr;

public:
	void set_bg_color(const Color &in_bg_color);
	void set_checkable(const String &in_related_check_property, bool in_checkbox_only, bool in_checked);
	inline bool is_checkable() const { return checkable; }
	void set_checked(bool in_checked);
	void set_doc_path(const String &in_doc_path);
	void fold();
	void set_keying(bool in_keying);
	String get_label() const { return label; }
	void reset_timer();
	String get_section() const;
	void setup(const String &in_section, const String &in_label, Object *in_object, const Color &in_bg_color, bool in_foldable, int in_indent_depth = 0, int in_level = 1);
	void unfold();
	VBoxContainer *get_vbox();

	EditorInspectorSection();
	~EditorInspectorSection();

	virtual Size2 get_minimum_size() const override;
	virtual Control *make_custom_tooltip(const String &in_text) const override;

	void property_can_revert_changed(const String &in_path, bool in_can_revert);
	void _property_edited(const String &in_property);
	bool has_revertable_properties() const;
	void update_property();

	void register_property(EditorProperty *in_property) { section_properties.push_back(in_property); }

	void _update_popup();
	void menu_option(int in_option);
};

class ArrayPanelContainer : public PanelContainer {
	ORBLIT_CLASS(ArrayPanelContainer, PanelContainer);

protected:
	void _accessibility_action_menu(const Variant &in_data_arg);

	void _notification(int in_what);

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
	Button *add_button = nullptr;

	StringName array_element_prefix;
	StringName count_property;
	String swap_method;

	Control *control_dropping = nullptr;
	bool dropping = false;

	int count = 0;
	int selected = -1;

	VBoxContainer *elements_vbox = nullptr;

	AcceptDialog *resize_dialog = nullptr;
	SpinBox *new_size_spin_box = nullptr;

	// Pagination.
	int begin_array_index = 0;
	int end_array_index = 0;
	int max_page = 0;
	int page = 0;
	int page_length = 5;

	bool is_const = false;
	bool movable = true;
	bool numbered = false;
	bool read_only = false;

	enum MenuOptions {
		// Order of the element.
		OPTION_MOVE_UP = 0,
		OPTION_MOVE_DOWN,
		// Adding and removing elements.
		OPTION_NEW_BEFORE,
		OPTION_NEW_AFTER,
		OPTION_REMOVE,
		// Whole array.
		OPTION_CLEAR_ARRAY,
		OPTION_RESIZE_ARRAY,
	};
	int popup_array_index_pressed = -1;
	PopupMenu *rmb_popup = nullptr;

	struct ArrayElement {
		Button *erase = nullptr;
		HBoxContainer *hbox = nullptr;
		MarginContainer *margin = nullptr;
		Button *move_down = nullptr;
		TextureRect *move_texture_rect = nullptr;
		Button *move_up = nullptr;
		Label *number = nullptr;
		PanelContainer *panel = nullptr;
		VBoxContainer *vbox = nullptr;
	};
	LocalVector<ArrayElement> array_elements;

	Ref<StyleBoxFlat> odd_style;
	Ref<StyleBoxFlat> even_style;

	// Construction.
	void _apply_margin_overrides(ArrayElement &io_element);
	void _create_content_box(ArrayElement &io_element);
	void _create_move_column(ArrayElement &io_element, int in_position);
	void _create_move_menu();
	void _create_number(ArrayElement &io_element, int in_position, const Ref<Font> &in_font, int in_min_width);
	void _create_panel(ArrayElement &io_element, int in_slot, int in_position);
	void _create_remove_button(ArrayElement &io_element, int in_position);
	void _create_resize_dialog();
	void _create_row(ArrayElement &io_element);
	void _refresh_element_icons(ArrayElement &io_element);
	void _refresh_page_bounds();
	void _setup();

	// Reading the array from the edited object.
	int _get_array_count();
	Array _extract_properties_as_array(const List<PropertyInfo> &in_list_arg);
	Array _read_property_rows();

	// Pointer and menu handling.
	void _control_dropping_draw();
	int _drop_position() const;
	bool _is_element_drag(const Dictionary &in_data) const;
	void _open_element_menu(int in_index, const Point2 &in_screen_position);
	void _panel_draw(int in_index);
	void _panel_gui_focus(int in_index);
	void _panel_gui_input(Ref<InputEvent> in_event, int in_index);
	void _panel_gui_unfocus(int in_index);
	void _rmb_popup_id_pressed(int in_id_arg);
	void _show_resize_dialog();
	void _vbox_visibility_changed();

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;

	// Edits. Each one records an undo action on the edited object.
	void _add_button_pressed();
	void _call_move_function(EditorUndoRedoManager *in_undo_redo, int in_element, int in_to);
	void _clear_array();
	String _describe_move(int in_element, int in_to) const;
	void _follow_page_after_move(int in_element, int in_to);
	void _move_element(int in_element_index, int in_to_pos);
	void _new_size_spin_box_text_submitted(const String &in_text);
	void _new_size_spin_box_value_changed(float in_value);
	void _paginator_page_changed(int in_page);
	void _queue_do_row(EditorUndoRedoManager *in_undo_redo, Dictionary in_row, int in_index);
	void _queue_do_swaps(EditorUndoRedoManager *in_undo_redo, int in_from, int in_to);
	void _queue_growth(EditorUndoRedoManager *in_undo_redo, int in_size);
	void _queue_shrink(EditorUndoRedoManager *in_undo_redo, int in_size);
	void _queue_undo_row(EditorUndoRedoManager *in_undo_redo, Dictionary in_row, int in_index);
	void _queue_undo_swaps(EditorUndoRedoManager *in_undo_redo, int in_from, int in_to);
	void _record_property_move(EditorUndoRedoManager *in_undo_redo, int in_element, int in_to);
	void _record_swap_add(EditorUndoRedoManager *in_undo_redo, int in_to);
	void _record_swap_remove(EditorUndoRedoManager *in_undo_redo, int in_element);
	void _record_swap_reorder(EditorUndoRedoManager *in_undo_redo, int in_element, int in_to);
	void _remove_item(int in_index);
	void _resize_array(int in_size_arg);
	void _resize_dialog_confirmed();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	EditorInspectorArray(bool in_read_only);

	void setup_with_count_property(Object *in_object, const String &in_category, const String &in_label, const StringName &in_count_property, const StringName &in_array_element_prefix, int in_page, const Color &in_bg_color, bool in_foldable, bool in_movable = true, bool in_is_const = false, bool in_numbered = false, int in_page_length = 5, const String &in_add_item_text = "", const String &in_swap_method = "");
	void setup_with_move_element_function(Object *in_object, const String &in_category, const String &in_label, const StringName &in_array_element_prefix, int in_page, const Color &in_bg_color, bool in_foldable, bool in_movable = true, bool in_is_const = false, bool in_numbered = false, int in_page_length = 5, const String &in_add_item_text = "");
	VBoxContainer *get_vbox(int in_index);

	void show_menu(int in_index, const Vector2 &in_offset_arg);
};

class EditorPaginator : public HBoxContainer {
	ORBLIT_CLASS(EditorPaginator, HBoxContainer);

	Button *_add_flat_button(const String &in_name, const Callable &in_on_pressed);

	Button *first_page_button = nullptr;
	Button *last_page_button = nullptr;
	int max_page = 0;
	Button *next_page_button = nullptr;
	int page = 0;
	Label *page_count_label = nullptr;
	LineEdit *page_line_edit = nullptr;
	Button *prev_page_button = nullptr;

	void _first_page_button_pressed();
	void _last_page_button_pressed();
	void _next_page_button_pressed();
	void _page_line_edit_text_submitted(const String &in_text);
	void _prev_page_button_pressed();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	EditorPaginator();

	void update(int in_page, int in_max_page);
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
		PropertyClipboard() {}

		Type type = Type::EMPTY;
		Variant value;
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

	VBoxContainer *base_vbox = nullptr;
	VBoxContainer *begin_vbox = nullptr;
	VBoxContainer *main_vbox = nullptr;

	EditorInspectorCategory::ThemeCache category_theme_cache;
	EditorProperty::ThemeCache property_theme_cache;
	EditorInspectorSection::ThemeCache section_theme_cache;

	PackedStringArray current_favorites;
	bool can_favorite = false;
	EditorInspectorCategory *favorites_category = nullptr;
	VBoxContainer *favorites_groups_vbox = nullptr;
	VBoxContainer *favorites_section = nullptr;
	HSeparator *favorites_separator = nullptr;
	VBoxContainer *favorites_vbox = nullptr;

	EditorInspector *root_inspector = nullptr;

	// Map used to cache the instantiated editors.
	void _clear(bool in_hide_plugins = true);
	ObjectID edited_object_id;
	Object *next_object = nullptr;

	HashMap<StringName, List<EditorProperty *>> editor_property_map;
	HashSet<StringName> pending;
	List<EditorInspectorSection *> sections;
	LocalVector<EditorInspectorCategory *> cards;

	//

	bool autoclear = false;
	int category_color_level = -1;
	int changing;
	bool deletable_properties = false;
	bool hide_metadata = true;
	bool hide_script = true;
	bool keying = false;
	bool mark_unsaved = true;
	EditorPropertyNameProcessor::Style property_name_style = EditorPropertyNameProcessor::STYLE_CAPITALIZED;
	bool read_only = false;
	LineEdit *search_box = nullptr;
	bool show_custom_categories = false;
	bool show_standard_categories = false;
	bool update_all_pending = false;
	bool use_doc_hints = false;
	bool use_filter = false;
	bool show_only_changed = false;
	bool use_folding = false;
	bool use_settings_name_style = true;
	bool wide_editors = false;

	StringName _prop_edited;
	int property_focusable;
	StringName property_selected;
	float refresh_countdown;
	int update_scroll_request;
	bool update_tree_pending = false;

	bool updating_theme = false;

	struct DocCacheInfo {
		String doc_path;
		String theme_item_name;
	};

	HashMap<String, String> custom_property_descriptions;
	HashMap<StringName, HashMap<StringName, DocCacheInfo>> doc_cache;
	HashMap<String, String> doc_property_class_remaps;
	HashSet<StringName> restart_request_props;

	HashMap<ObjectID, int> scroll_cache;

	String property_prefix; // Used for sectioned inspector.
	void _changed_callback();
	void _edit_request_change(Object *in_object, const String &in_prop);

	void _clear_current_favorites();
	void _set_property_favorited(const String &in_path, bool in_favorited);
	void _update_current_favorites();

	void _edit_set(const String &in_name_arg, const Variant &in_value, bool in_refresh_all, const String &in_changed_field);

	void _keying_changed();

	void _multiple_properties_changed(const Vector<String> &in_paths, const Array &in_values_arg, bool in_changing = false);
	void _property_changed(const String &in_path, const Variant &in_value, const String &in_name_arg = "", bool in_changing = false, bool in_update_all = false);
	void _property_checked(const String &in_path, bool in_checked);
	void _property_deleted(const String &in_path);
	void _property_keyed(const String &in_path, bool in_advance);
	void _property_keyed_with_value(const String &in_path, const Variant &in_value, bool in_advance);
	bool _property_path_matches(const String &in_property_path, const String &in_filter, EditorPropertyNameProcessor::Style in_style);
	void _property_pinned(const String &in_path, bool in_pinned);
	bool _resource_properties_matches(const Ref<Resource> &in_resource, const String &in_filter);

	void _node_removed(Entity *in_node_arg);

	String object_class;
	static inline PropertyClipboard property_clipboard;

	void _object_id_selected(const String &in_path, ObjectID in_id_arg);
	void _property_selected(const String &in_path, int in_focusable);
	void _resource_selected(const String &in_path, Ref<Resource> in_resource);

	HashMap<StringName, int> per_array_page;
	void _page_change_request(int in_new_page, const StringName &in_array_prefix);

	bool restrict_to_basic = false;

	// Building the tree. These share the state of one update_tree() call.
	struct TreeState;
	struct TreeProperty;
	void _add_meta_confirm();
	void _show_add_meta_dialog();

	AddMetadataDialog *add_meta_dialog = nullptr;

	void _add_section_in_tree(EditorInspectorSection *in_section, VBoxContainer *in_current_vbox);
	static EditorInspector *_get_control_parent_inspector(Control *in_control);
	void _handle_menu_option(int in_option);

	void _apply_property_editor_doc(EditorProperty *in_ep, const PropertyInfo &in_property_info, const String &in_doc_tooltip_text, const String &in_doc_path);
	void _apply_property_editor_flags(EditorProperty *in_ep, bool in_sub_inspector_use_filter, bool in_disable_favorite, bool in_property_read_only, bool in_all_read_only, bool in_checkable, bool in_checked, bool in_draw_warning, bool in_deletable);
	void _connect_property_editor_signals(EditorProperty *in_ep, bool in_update_all);
	void _populate_property_map(EditorProperty *in_ep, const PropertyInfo &in_property_info, const EditorInspectorPlugin::AddedEditor &in_editor_arg, const Vector<String> &in_properties, const String &in_property_label_string);
	void _search_and_connect_sections(EditorProperty *in_ep, Entity *in_section_search);
	void _update_property_editor(EditorProperty *in_ep);

	int _get_array_page(const StringName &in_prefix);
	bool _is_category_empty(Object *in_object, const List<PropertyInfo>::Element *in_category, const String &in_filter) const;
	String _describe_class_category(TreeState &io_state, const PropertyInfo &in_info);
	StringName _get_doc_class_name(const TreeState &in_state);
	int _get_focusable_to_restore();
	String _make_doc_tooltip(const TreeProperty &in_prop) const;
	static bool _is_metadata_deletable(const Object *in_object, const PropertyInfo &in_info);
	bool _is_property_hidden(const TreeState &in_state, const PropertyInfo &in_info);
	bool _is_property_skipped(const PropertyInfo &in_info, const String &in_filter);
	bool _read_doc_cache(const StringName &in_class, const StringName &in_property, TreeProperty &io_prop);
	void _search_doc_data(const StringName &in_class, const StringName &in_property, TreeProperty &io_prop);
	void _tree_add_array(TreeState &io_state, const TreeProperty &in_prop);
	void _tree_add_editors(TreeState &io_state, const TreeProperty &in_prop);
	void _tree_add_favorite(TreeState &io_state, const TreeProperty &in_prop, const EditorInspectorPlugin::AddedEditor &in_added, EditorProperty *in_editor);
	void _tree_add_favorites(TreeState &io_state);
	void _tree_add_property(TreeState &io_state, const PropertyInfo &in_info);
	bool _tree_apply_group_enable(TreeState &io_state, const TreeProperty &in_prop);
	Vector<EditorInspectorPlugin::AddedEditor> _tree_collect_editors(TreeState &io_state, const PropertyInfo &in_info);
	void _tree_collect_plugins(TreeState &io_state);
	void _tree_describe(const TreeState &in_state, TreeProperty &io_prop);
	void _tree_enter_category(TreeState &io_state, const List<PropertyInfo>::Element *in_element);
	void _tree_finish(TreeState &io_state);
	EditorInspectorSection *_tree_make_favorite_section(const TreeState &in_state, VBoxContainer *in_parent, const String &in_name, const String &in_toggle_key);
	EditorInspectorSection *_tree_make_section(TreeState &io_state, const TreeProperty &in_prop, VBoxContainer *in_parent);
	void _tree_parse_begin(TreeState &io_state);
	bool _tree_passes_filter(const TreeState &in_state, TreeProperty &io_prop);
	void _tree_read_object_flags(TreeState &io_state);
	void _tree_resolve_names(TreeState &io_state, TreeProperty &io_prop);
	bool _tree_resolve_vbox(TreeState &io_state, TreeProperty &io_prop);
	void _tree_visit(TreeState &io_state, List<PropertyInfo>::Element *in_element);

	// Frame, start and settings handling, split out of _notification.
	void _advance_refresh_countdown();
	void _on_frame();
	void _on_settings_changed();
	void _on_start();
	void _refresh_pending_editors();
	void _refresh_theme_caches();

	// Steps of edit() and of one property edit.
	void _attach_added_editor(EditorProperty *in_ep, const EditorInspectorPlugin::AddedEditor &in_added, Object *in_object, EditorInspectorSection *in_section);
	void _begin_editing(Object *in_object);
	void _edit_set_undoable(Object *in_object, const String &in_name, const Variant &in_new, bool in_refresh_all);
	void _finish_edit(Object *in_object, const String &in_name, bool in_refresh_all);
	void _notify_if_restart_required(const String &in_path);

	void _feature_profile_changed();

	void _parse_added_editors(VBoxContainer *in_current_vbox, EditorInspectorSection *in_section, Ref<EditorInspectorPlugin> in_plugin);

	bool _is_property_disabled_by_feature_profile(const StringName &in_property);

	void _section_toggled_by_user(const String &in_path, bool in_value);

	void _vscroll_changed(double);

	bool _is_filtered_unchanged(Object *in_object, const StringName &in_property) const;
	bool _is_needed_switch(Object *in_object, const List<PropertyInfo>::Element *in_switch, const String &in_prefix, uint32_t in_ends) const;
	VBoxContainer *_add_card(VBoxContainer *in_parent, EditorInspectorCategory *in_head);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	static void add_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin);
	static void cleanup_plugins();
	static void remove_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin);

	void cleanup_object();
	void edit(Object *in_object);
	Object *get_edited_object();
	Object *get_next_edited_object();
	void update_properties_recursive();
	void update_property(const String &in_prop);
	void update_tree();

	static EditorInspector *create_default_inspector(LineEdit *in_filter_line_edit = nullptr);

	static void initialize_category_theme(EditorInspectorCategory::ThemeCache &in_cache, Control *in_control);
	static void initialize_property_theme(EditorProperty::ThemeCache &in_cache, Control *in_control);
	static void initialize_section_theme(EditorInspectorSection::ThemeCache &in_cache, Control *in_control);

	static EditorProperty *instantiate_property_editor(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const uint32_t in_usage, const bool in_wide = false);

	void set_keying(bool in_active);
	void set_mark_unsaved(bool in_mark) { mark_unsaved = in_mark; }
	void set_read_only(bool in_read_only);

	bool is_main_editor_inspector() const;
	String get_selected_path() const;

	static void set_property_clipboard(PropertyClipboard::Type in_type_arg, const Variant &in_value);
	static PropertyClipboard::Type get_property_clipboard_type() { return property_clipboard.type; }
	static Variant get_property_clipboard_value() { return property_clipboard.value; }

	static void set_property_clipboard_property_value(const Variant &in_value);
	static Variant get_property_clipboard_property_value();

	EditorPropertyNameProcessor::Style get_property_name_style() const;
	void set_property_name_style(EditorPropertyNameProcessor::Style in_style);

	// If true, the inspector will update its property name style according to the current editor settings.
	void add_custom_property_description(const String &in_class, const String &in_property, const String &in_description);
	String get_custom_property_description(const String &in_property) const;

	void set_autoclear(bool in_enable);

	void set_category_color_level(int in_color_level);
	void set_hide_metadata(bool in_hide);
	void set_hide_script(bool in_hide);
	void set_show_categories(bool in_show_standard, bool in_show_custom);
	void set_use_doc_hints(bool in_enable);

	void collapse_all_folding();
	void expand_all_folding();
	void expand_revertable();

	EditorInspector();

	void set_object_class(const String &in_class);
	String get_object_class() const;

	void set_property_prefix(const String &in_prefix);
	String get_property_prefix() const;

	void remap_doc_property_class(const String &in_property_prefix, const String &in_class);

	void set_restrict_to_basic_settings(bool in_restrict);

	void set_root_inspector(EditorInspector *in_root_inspector);
	EditorInspector *get_root_inspector() { return is_sub_inspector() ? root_inspector : this; }
	bool is_sub_inspector() const { return root_inspector != nullptr; }
	void set_use_wide_editors(bool in_enable);

	void set_scroll_offset(int in_offset_arg);
	int get_scroll_offset() const;

	void set_use_deletable_properties(bool in_enabled);

	void set_use_filter(bool in_use_arg);
	void register_text_enter(Entity *in_line_edit);
	void set_show_only_changed(bool in_only_changed);

	void set_use_folding(bool in_use_folding, bool in_update_tree = true);
	bool is_using_folding();

	void set_use_settings_name_style(bool in_enable);
};
