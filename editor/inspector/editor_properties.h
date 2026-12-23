/**************************************************************************/
/*  editor_properties.h                                                   */

#pragma once

#include "editor/inspector/editor_inspector.h"

class ConfirmationDialog;
class CreateDialog;
class EditorFileDialog;
class EditorLocaleDialog;
class StageDialog;

class CheckBox;
class CheckButton;
class ColorPickerButton;
class EditorResourcePicker;
class EditorSpinSlider;
class EditorVariantTypePopupMenu;
class HFlowContainer;
class Label;
class LineEdit;
class PopupMenu;
class PopupPanel;
class TextEdit;

// What a numeric property editor takes from the hint string of its property.
struct EditorPropertyRangeHint {
	double min = 0.0;
	double max = 0.0;
	String suffix;
	double step = 1.0;

	bool or_less = true;
	bool or_greater = true;
	bool hide_control = true;
	bool prefer_slider = false;
	bool exp_range = false;
	bool radians_as_degrees = false;
};

class EditorPropertyNil : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyNil, EditorProperty);

public:
	EditorPropertyNil();
	virtual void update_property() override;
};

class EditorPropertyVariant : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyVariant, EditorProperty);

public:
	EditorPropertyVariant();
	virtual void update_property() override;

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	Variant::Type new_type = Variant::VARIANT_MAX;
	Variant::Type current_type = Variant::VARIANT_MAX;

	Button *edit_button = nullptr;
	EditorVariantTypePopupMenu *change_type = nullptr;
	HBoxContainer *content = nullptr;
	EditorProperty *sub_property = nullptr;

	EditorProperty *_create_sub_property(const Variant &in_value);
	bool _rebuild_sub_property(const Variant &in_value);
	void _change_type(int in_to_type);
	void _popup_edit_menu();
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);
};

class EditorPropertyText : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyText, EditorProperty);

public:
	EditorPropertyText();
	virtual void update_property() override;
	void set_string_name(bool in_enabled);
	void set_placeholder(const String &in_string_arg);
	void set_secret(bool in_enabled);
	void set_monospaced(bool in_monospaced);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	bool string_name = false;
	bool updating = false;
	bool monospaced = false;
	LineEdit *text = nullptr;

	void _text_changed(const String &in_string_arg);
	void _text_submitted(const String &in_string_arg);
	void _update_theme();
	void _update_tooltip(const String &in_shown);
};

class EditorPropertyMultilineText : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyMultilineText, EditorProperty);

public:
	EditorPropertyMultilineText(bool in_expression = false);
	virtual void update_property() override;

	void set_monospaced(bool in_monospaced);
	bool get_monospaced();
	void set_wrap_lines(bool in_wrap_lines);
	bool get_wrap_lines();

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	bool wrap_lines = true;
	bool monospaced = false;
	bool expression = false;

	Button *open_big_text = nullptr;
	TextEdit *text = nullptr;
	TextEdit *big_text = nullptr;
	AcceptDialog *big_text_dialog = nullptr;

	void _text_changed();
	void _big_text_changed();
	void _create_big_text_dialog();
	void _open_big_text();
	void _update_theme();
};

class EditorPropertyTextEnum : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyTextEnum, EditorProperty);

public:
	EditorPropertyTextEnum();
	virtual void update_property() override;
	void setup(const Vector<String> &in_options, const Vector<String> &in_option_names = {}, bool in_string_name = false, bool in_loose_mode = false);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	bool loose_mode = false;
	bool string_name = false;
	Vector<String> option_names;
	Vector<String> options;

	Button *accept_button = nullptr;
	Button *cancel_button = nullptr;
	Button *edit_button = nullptr;
	LineEdit *custom_value_edit = nullptr;
	OptionButton *option_button = nullptr;
	HBoxContainer *default_layout = nullptr;
	HBoxContainer *edit_custom_layout = nullptr;

	void _build_choice_row();
	void _build_custom_row();
	void _add_option(const String &in_label, int in_id, const String &in_value);
	void _refill_loose_options(const String &in_current, bool in_is_listed);
	void _emit_changed_value(const String &in_string_arg);
	void _option_selected(int in_which);
	void _show_custom_row(bool in_show);
	void _edit_custom_value();
	void _custom_value_submitted(const String &in_value);
	void _custom_value_accepted();
	void _custom_value_canceled();
};

class EditorPropertyPath : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyPath, EditorProperty);

public:
	EditorPropertyPath();
	virtual void update_property() override;
	void setup(const Vector<String> &in_extensions, bool in_folder, bool in_global, bool in_enable_uid);
	void set_save_mode();
	LineEdit *get_path_edit() const { return path; }

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	bool display_uid = false;
	bool enable_uid = false;
	bool save_mode = false;
	bool global = false;
	bool folder = false;
	Vector<String> extensions;

	Button *path_edit = nullptr;
	Button *toggle_uid = nullptr;
	LineEdit *path = nullptr;
	EditorFileDialog *dialog = nullptr;

	String _get_path_text(bool in_allow_uid = false);
	void _prepare_dialog(const String &in_current_path);
	void _path_selected(const String &in_path);
	void _path_pressed();
	void _update_uid_icon();
	void _toggle_uid_display();
	void _path_focus_exited();
	void _drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	bool _can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
};

class EditorPropertyLocale : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyLocale, EditorProperty);

public:
	EditorPropertyLocale();
	virtual void update_property() override;
	void setup(const String &in_hint_text);

protected:
	void _notification(int in_what);

private:
	Button *locale_edit = nullptr;
	LineEdit *locale = nullptr;
	EditorLocaleDialog *dialog = nullptr;

	void _locale_selected(const String &in_locale);
	void _locale_pressed();
	void _locale_focus_exited();
};

class EditorPropertyClassName : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyClassName, EditorProperty);

public:
	EditorPropertyClassName();
	virtual void update_property() override;
	void setup(const String &in_base_type, const String &in_selected_type);

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	String base_type;
	String selected_type;
	Button *property = nullptr;
	CreateDialog *dialog = nullptr;

	void _dialog_created();
	void _property_selected();
};

class EditorPropertyCheck : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyCheck, EditorProperty);

public:
	EditorPropertyCheck();
	virtual void update_property() override;

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	CheckButton *toggle = nullptr;

	void _toggle_pressed();
};

class EditorPropertyEnum : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyEnum, EditorProperty);

public:
	EditorPropertyEnum();
	virtual void update_property() override;
	void setup(const Vector<String> &in_options);
	void set_option_button_clip(bool in_enable);
	OptionButton *get_option_button(); // Lets callers put icons on the entries.

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	OptionButton *options = nullptr;

	void _option_selected(int in_which);
};

class EditorPropertyFlags : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyFlags, EditorProperty);

public:
	EditorPropertyFlags();
	virtual void update_property() override;
	void setup(const Vector<String> &in_options);

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	Vector<uint32_t> flag_values;
	Vector<CheckBox *> flags;
	VBoxContainer *vbox = nullptr;

	void _flag_toggled(int in_index);
};

class EditorPropertyLayersGrid : public Control {
	ORBLIT_CLASS(EditorPropertyLayersGrid, Control);

public:
	EditorPropertyLayersGrid();
	virtual Size2 get_minimum_size() const override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;
	void gui_input(const Ref<InputEvent> &in_ev) override;
	void set_read_only(bool in_read_only);
	void set_flag(uint32_t p_flag);
	[[nodiscard]] Rect2 get_dot_rect(int in_layer) const;

	Vector<String> tooltips;
	uint32_t value = 0;
	uint32_t layer_count = 0;
	int layer_group_size = 0;

protected:
	void _notification(int in_what);
	static void register_members();

private:
	const uint32_t HOVERED_INDEX_NONE = UINT32_MAX;
	uint32_t hovered_index = HOVERED_INDEX_NONE;
	// The disc the keys act on. It stays put when the mouse leaves.
	uint32_t cursor_index = 0;
	int renamed_layer_index = -1;

	bool read_only = false;
	bool dragging = false;
	bool dragging_value_to_set = false;

	PopupMenu *layer_rename = nullptr;

	int _get_dots_per_row() const;
	uint32_t _get_dot_at(const Point2 &in_position) const;
	void _update_hovered(const Point2 &in_position);
	void _on_hover_exit();
	void _update_flag(bool in_replace_arg);
	void _on_mouse_motion(const Vector2 &in_position);
	void _on_mouse_button(const Ref<InputEventMouseButton> &in_event);
	int _get_key_step(const Ref<InputEvent> &in_event) const;
	bool _key_input(const Ref<InputEvent> &in_event);
	void _describe_cursor();
	void _draw_dots();
	void _rename_pressed(int in_menu);
};

// The row names the layers that are on. A picker of numbered discs sets the rest.
class EditorPropertyLayers : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyLayers, EditorProperty);

public:
	enum LayerType {
		LAYER_PHYSICS_PLANAR,
		LAYER_RENDER_PLANAR,
		LAYER_NAVIGATION_PLANAR,
		LAYER_PHYSICS_SPATIAL,
		LAYER_RENDER_SPATIAL,
		LAYER_NAVIGATION_SPATIAL,
		LAYER_AVOIDANCE,
	};

	EditorPropertyLayers();
	virtual void update_property() override;
	void setup(LayerType in_layer_type);
	void set_layer_name(int in_index, const String &in_name_arg);
	void set_note(const String &in_note);

protected:
	void _notification(int in_what);
	virtual void _set_read_only(bool in_read_only) override;

private:
	LayerType layer_type;
	String basename;
	Vector<String> names;
	int renamed_layer_index = 0;

	HFlowContainer *chips = nullptr;
	Label *note = nullptr;
	Button *add_button = nullptr;
	PopupPanel *picker = nullptr;
	Label *picker_title = nullptr;
	Label *picker_hint = nullptr;
	EditorPropertyLayersGrid *grid = nullptr;
	Label *summary = nullptr;
	ConfirmationDialog *rename_dialog = nullptr;
	LineEdit *rename_dialog_text = nullptr;

	void _build_picker();
	void _build_picker_actions(Control *in_column);
	void _build_rename_dialog();
	void _show_value(uint32_t in_value);
	void _show_chips(uint32_t in_value);
	void _add_chip(Button *in_chip, const String &in_tooltip);
	void _open_picker();
	void _set_listed_layers(bool in_on);
	void _edit_names();
	void _rename_requested(int in_layer);
	void _rename_confirmed();
	void _grid_changed(uint32_t in_grid);
	void _refresh_names();
};

class EditorPropertyInteger : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyInteger, EditorProperty);

public:
	EditorPropertyInteger();
	virtual void update_property() override;
	virtual void set_deferred_drag_mode_enabled(bool in_enabled = true) override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	EditorSpinSlider *spin = nullptr;

	void _value_changed(int64_t in_val);
};

class EditorPropertyObjectID : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyObjectID, EditorProperty);

public:
	EditorPropertyObjectID();
	virtual void update_property() override;
	void setup(const String &in_base_type);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	String base_type;
	Button *edit = nullptr;

	void _edit_pressed();
	ObjectID _get_object_id() const;
};

class EditorPropertySignal : public EditorProperty {
	ORBLIT_CLASS(EditorPropertySignal, EditorProperty);

public:
	EditorPropertySignal();
	virtual void update_property() override;

private:
	String base_type;
	Button *edit = nullptr;

	void _edit_pressed();
};

class EditorPropertyCallable : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyCallable, EditorProperty);

public:
	EditorPropertyCallable();
	virtual void update_property() override;

private:
	String base_type;
	Button *edit = nullptr;
};

class EditorPropertyFloat : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyFloat, EditorProperty);

public:
	EditorPropertyFloat();
	virtual void update_property() override;
	virtual void set_deferred_drag_mode_enabled(bool in_enabled = true) override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	EditorSpinSlider *spin = nullptr;
	bool radians_as_degrees = false;

	void _value_changed(double in_val);
};

class EditorPropertyEasing : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyEasing, EditorProperty);

public:
	EditorPropertyEasing();
	virtual void update_property() override;
	void setup(bool in_positive_only, bool in_flip);

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	// The ids are the entries of the preset menu. EASING_MAX is the size of the preset table.
	enum {
		EASING_ZERO,
		EASING_LINEAR,
		EASING_IN,
		EASING_OUT,
		EASING_IN_OUT,
		EASING_OUT_IN,
		EASING_MAX
	};

	bool positive_only = false;
	bool flip = false;
	bool full = false;
	bool dragging = false;

	EditorSpinSlider *spin = nullptr;
	PopupMenu *preset = nullptr;
	Control *easing_draw = nullptr;

	void _notification(int in_what);
	void _drag_easing(const Ref<InputEvent> &in_ev);
	void _on_easing_button(const Ref<InputEventMouseButton> &in_event);
	void _on_easing_drag(float in_delta_x);
	void _setup_spin();
	void _set_preset(int);
	void _draw_easing();
	void _spin_value_changed(double in_value);
	void _spin_focus_exited();
};

class EditorPropertyRect2 : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyRect2, EditorProperty);

public:
	EditorPropertyRect2(bool in_force_wide = false);
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[4];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyRect2i : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyRect2i, EditorProperty);

public:
	EditorPropertyRect2i(bool in_force_wide = false);
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[4];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyPlane : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyPlane, EditorProperty);

public:
	EditorPropertyPlane(bool in_force_wide = false);
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[4];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyQuaternion : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyQuaternion, EditorProperty);

public:
	EditorPropertyQuaternion();
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint, bool in_hide_editor = false);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	Vector3 edit_euler;

	EditorSpinSlider *spin[4];
	EditorSpinSlider *euler[3];
	Button *edit_button = nullptr;
	Button *warning = nullptr;
	Label *euler_label = nullptr;
	AcceptDialog *warning_dialog = nullptr;
	BoxContainer *default_layout = nullptr;
	VBoxContainer *edit_custom_bc = nullptr;

	BoxContainer *_build_layouts(bool in_horizontal);
	void _build_euler_row(BoxContainer *in_row, bool in_horizontal);
	void _value_changed(double in_val, const String &in_name_arg);
	void _edit_custom_value();
	void _custom_value_changed(double in_val);
	void _warning_pressed();
	bool is_grabbing_euler();
};

class EditorPropertyAABB : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyAABB, EditorProperty);

public:
	EditorPropertyAABB();
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[6];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyTransform2D : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyTransform2D, EditorProperty);

public:
	EditorPropertyTransform2D(bool in_include_origin = true);
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[6];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyBasis : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyBasis, EditorProperty);

public:
	EditorPropertyBasis();
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[9];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyTransform3D : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyTransform3D, EditorProperty);

public:
	EditorPropertyTransform3D();
	virtual void update_property() override;
	virtual void update_using_transform(Transform3D in_transform);
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[12];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyProjection : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyProjection, EditorProperty);

public:
	EditorPropertyProjection();
	virtual void update_property() override;
	virtual void update_using_transform(Projection in_transform);
	void setup(const EditorPropertyRangeHint &in_range_hint);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	EditorSpinSlider *spin[16];

	void _value_changed(double in_val, const String &in_name_arg);
};

class EditorPropertyColor : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyColor, EditorProperty);

public:
	EditorPropertyColor();
	virtual void update_property() override;
	void setup(bool in_show_alpha);
	void set_live_changes_enabled(bool in_enabled);

protected:
	virtual void _set_read_only(bool in_read_only) override;

private:
	bool was_checked = false;
	bool live_changes_enabled = true;
	Color last_color;
	ColorPickerButton *picker = nullptr;

	void _picker_created();
	void _color_changed(const Color &in_color);
	void _popup_closed();
	void _popup_opening();
};

class EditorPropertyEntityPath : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyEntityPath, EditorProperty);

public:
	EditorPropertyEntityPath();
	virtual void update_property() override;
	void setup(const Vector<StringName> &in_valid_types, bool in_use_path_from_scene_root = true, bool in_editing_node = false);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

private:
	// Entries of the context menu. The values double as the item ids.
	enum {
		ACTION_CLEAR,
		ACTION_COPY,
		ACTION_EDIT,
		ACTION_SELECT,
	};

	bool dropping = false;
	bool editing_node = false;
	bool use_path_from_scene_root = false;
	Vector<StringName> valid_types;

	LineEdit *edit = nullptr;
	PopupMenu *menu = nullptr;
	Button *menu_button = nullptr;
	Button *assign = nullptr;
	StageDialog *scene_tree = nullptr;

	virtual Variant _get_cache_value(const StringName &in_prop, bool &out_valid) const override;
	Entity *get_base_node();
	const EntityPath _get_node_path() const;
	bool _resolve_selection(const EntityPath &in_path, bool in_absolute, Entity *in_base, EntityPath &r_path);
	void _node_selected(const EntityPath &in_path, bool in_absolute = true);
	void _node_assign();
	void _assign_draw();
	void _create_menu();
	void _popup_menu(const Vector2i &in_pos_arg);
	void _menu_option(int in_idx_arg);
	void _show_target_in_tree();
	void _accept_text();
	void _text_submitted(const String &in_text);
	void _button_input(const Ref<InputEvent> &in_event);

	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	bool is_drop_valid(const Dictionary &in_drag_data) const;
	bool _matches_valid_types(Entity *in_dropped) const;
};

class EditorPropertyRID : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyRID, EditorProperty);

public:
	EditorPropertyRID();
	virtual void update_property() override;

private:
	Label *label = nullptr;
};

class EditorPropertyResource : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyResource, EditorProperty);

public:
	EditorPropertyResource();
	virtual void update_property() override;
	virtual void make_passthrough(bool in_passthrough) override;
	void setup(Object *in_object, const String &in_path, const String &in_base_type);
	EditorResourcePicker *get_resource_picker() const { return resource_picker; }

	void collapse_all_folding() override;
	void expand_all_folding() override;
	void expand_revertable() override;

	void set_use_sub_inspector(bool in_enable);
	void set_use_filter(bool in_use_arg);
	void update_properties_recursive() override;
	void fold_resource();

	virtual void set_keying(bool in_keying) override;
	virtual bool is_colored(ColorationMode in_mode) override;

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);
	static void register_members();

private:
	EditorResourcePicker *resource_picker = nullptr;
	StageDialog *scene_tree = nullptr;

	bool use_sub_inspector = false;
	EditorInspector *sub_inspector = nullptr;
	bool opened_editor = false;
	bool use_filter = false;
	bool user_opened_editor = false;

	EditorResourcePicker *_create_picker(Object *in_object, const String &in_path, const String &in_base_type);
	void _resource_selected(const Ref<Resource> &in_resource, bool in_inspect);
	void _resource_expand_requested(const Ref<Resource> &in_resource, bool in_inspect);
	void _select_resource(const Ref<Resource> &in_resource, bool in_inspect, bool in_force_open);
	bool _edit_in_owning_scene(const Ref<Resource> &in_resource);
	void _resource_changed(const Ref<Resource> &in_resource);
	bool _would_recurse(const Ref<Resource> &in_resource);
	void _reject_resource();
	String _get_viewport_texture_problem();
	void _ask_for_viewport();

	Entity *_get_base_node();
	void _viewport_selected(const EntityPath &in_path);

	void _create_sub_inspector(const Ref<Resource> &in_resource);
	void _remove_sub_inspector();
	void _sync_sub_inspector(const Ref<Resource> &in_resource);
	void _sub_inspector_property_keyed(const String &in_property, const Variant &in_value, bool in_advance);
	void _sub_inspector_resource_selected(const Ref<Resource> &in_resource, const String &in_property);
	void _sub_inspector_object_id_selected(int in_id_arg);

	void _open_editor_pressed();
	void _update_preferred_shader();
	bool _should_stop_editing() const;
};

// Fallback plugin: it builds the editor that matches the type and hint of a property.
class EditorInspectorDefaultPlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorDefaultPlugin, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;

	static EditorProperty *get_editor_for_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false);
};
