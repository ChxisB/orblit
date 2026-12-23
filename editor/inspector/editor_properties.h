/**************************************************************************/
/*  editor_properties.h                                                   */

#pragma once

#include "editor/inspector/editor_inspector.h"

class CheckBox;
class CheckButton;
class ColorPickerButton;
class ConfirmationDialog;
class CreateDialog;
class EditorFileDialog;
class EditorLocaleDialog;
class EditorResourcePicker;
class EditorSpinSlider;
class EditorVariantTypePopupMenu;
class HFlowContainer;
class Label;
class LineEdit;
class PopupMenu;
class PopupPanel;
class StageDialog;
class TextEdit;

struct EditorPropertyRangeHint {
	bool or_greater = true;
	bool or_less = true;
	double min = 0.0;
	double max = 0.0;
	double step = 1.0;
	String suffix;
	bool exp_range = false;
	bool prefer_slider = false;
	bool hide_control = true;
	bool radians_as_degrees = false;
};

class EditorPropertyNil : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyNil, EditorProperty);
	LineEdit *text = nullptr;

public:
	virtual void update_property() override;
	EditorPropertyNil();
};

class EditorPropertyVariant : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyVariant, EditorProperty);

	HBoxContainer *content = nullptr;
	EditorProperty *sub_property = nullptr;
	Button *edit_button = nullptr;
	EditorVariantTypePopupMenu *change_type = nullptr;

	Variant::Type current_type = Variant::VARIANT_MAX;
	Variant::Type new_type = Variant::VARIANT_MAX;

	void _change_type(int in_to_type);
	void _popup_edit_menu();
	void _object_id_selected(const StringName &in_property, ObjectID in_id_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	EditorPropertyVariant();
};

class EditorPropertyText : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyText, EditorProperty);
	LineEdit *text = nullptr;

	bool monospaced = false;
	bool updating = false;
	bool string_name = false;
	void _text_changed(const String &in_string_arg);
	void _text_submitted(const String &in_string_arg);
	void _update_theme();

protected:
	void _notification(int in_what);

	virtual void _set_read_only(bool in_read_only) override;

public:
	void set_string_name(bool in_enabled);
	virtual void update_property() override;
	void set_placeholder(const String &in_string_arg);
	void set_secret(bool in_enabled);
	void set_monospaced(bool in_monospaced);
	EditorPropertyText();
};

class EditorPropertyMultilineText : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyMultilineText, EditorProperty);

	TextEdit *text = nullptr;

	AcceptDialog *big_text_dialog = nullptr;
	TextEdit *big_text = nullptr;
	Button *open_big_text = nullptr;

	bool expression = false;
	bool monospaced = false;
	bool wrap_lines = true;

	void _big_text_changed();
	void _text_changed();
	void _open_big_text();
	void _update_theme();

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;

	void set_monospaced(bool in_monospaced);
	bool get_monospaced();

	void set_wrap_lines(bool in_wrap_lines);
	bool get_wrap_lines();

	EditorPropertyMultilineText(bool in_expression = false);
};

class EditorPropertyTextEnum : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyTextEnum, EditorProperty);

	HBoxContainer *default_layout = nullptr;
	HBoxContainer *edit_custom_layout = nullptr;

	OptionButton *option_button = nullptr;
	Button *edit_button = nullptr;

	LineEdit *custom_value_edit = nullptr;
	Button *accept_button = nullptr;
	Button *cancel_button = nullptr;

	Vector<String> options;
	Vector<String> option_names;
	bool string_name = false;
	bool loose_mode = false;

	void _emit_changed_value(const String &in_string_arg);
	void _option_selected(int in_which);

	void _edit_custom_value();
	void _custom_value_submitted(const String &in_value);
	void _custom_value_accepted();
	void _custom_value_canceled();

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	void setup(const Vector<String> &in_options, const Vector<String> &in_option_names = {}, bool in_string_name = false, bool in_loose_mode = false);
	virtual void update_property() override;
	EditorPropertyTextEnum();
};

class EditorPropertyPath : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyPath, EditorProperty);
	Vector<String> extensions;
	bool folder = false;
	bool global = false;
	bool save_mode = false;
	bool enable_uid = false;
	bool display_uid = false;

	EditorFileDialog *dialog = nullptr;
	LineEdit *path = nullptr;
	Button *toggle_uid = nullptr;
	Button *path_edit = nullptr;

	String _get_path_text(bool in_allow_uid = false);

	void _path_selected(const String &in_path);
	void _path_pressed();
	void _path_focus_exited();
	void _toggle_uid_display();
	void _update_uid_icon();
	void _drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	bool _can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	LineEdit *get_path_edit() const { return path; }

	void setup(const Vector<String> &in_extensions, bool in_folder, bool in_global, bool in_enable_uid);
	void set_save_mode();
	virtual void update_property() override;
	EditorPropertyPath();
};

class EditorPropertyLocale : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyLocale, EditorProperty);
	EditorLocaleDialog *dialog = nullptr;
	LineEdit *locale = nullptr;
	Button *locale_edit = nullptr;

	void _locale_selected(const String &in_locale);
	void _locale_pressed();
	void _locale_focus_exited();

protected:
	void _notification(int in_what);

public:
	void setup(const String &in_hit_string);
	virtual void update_property() override;
	EditorPropertyLocale();
};

class EditorPropertyClassName : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyClassName, EditorProperty);

private:
	CreateDialog *dialog = nullptr;
	Button *property = nullptr;
	String selected_type;
	String base_type;
	void _property_selected();
	void _dialog_created();

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	void setup(const String &in_base_type, const String &in_selected_type);
	virtual void update_property() override;
	EditorPropertyClassName();
};

class EditorPropertyCheck : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyCheck, EditorProperty);
	CheckButton *toggle = nullptr;

	void _toggle_pressed();

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	virtual void update_property() override;
	EditorPropertyCheck();
};

class EditorPropertyEnum : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyEnum, EditorProperty);
	OptionButton *options = nullptr;

	void _option_selected(int in_which);

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	void setup(const Vector<String> &in_options);
	virtual void update_property() override;
	void set_option_button_clip(bool in_enable);
	OptionButton *get_option_button(); // Hack to allow setting icons.
	EditorPropertyEnum();
};

class EditorPropertyFlags : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyFlags, EditorProperty);
	VBoxContainer *vbox = nullptr;
	Vector<CheckBox *> flags;
	Vector<uint32_t> flag_values;

	void _flag_toggled(int in_index);

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	void setup(const Vector<String> &in_options);
	virtual void update_property() override;
	EditorPropertyFlags();
};

///////////////////// LAYERS /////////////////////////

class EditorPropertyLayersGrid : public Control {
	ORBLIT_CLASS(EditorPropertyLayersGrid, Control);

private:
	const uint32_t HOVERED_INDEX_NONE = UINT32_MAX;
	uint32_t hovered_index = HOVERED_INDEX_NONE;
	// The disc the keys act on. It stays put when the mouse leaves.
	uint32_t cursor_index = 0;
	bool dragging = false;
	bool dragging_value_to_set = false;
	bool read_only = false;
	int renamed_layer_index = -1;
	PopupMenu *layer_rename = nullptr;

	int _get_dots_per_row() const;
	uint32_t _get_dot_at(const Point2 &in_position) const;
	void _rename_pressed(int in_menu);
	void _update_hovered(const Point2 &in_position);
	void _on_hover_exit();
	void _update_flag(bool in_replace_arg);
	int _get_key_step(const Ref<InputEvent> &in_event) const;
	bool _key_input(const Ref<InputEvent> &in_event);
	void _describe_cursor();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	uint32_t value = 0;
	int layer_group_size = 0;
	uint32_t layer_count = 0;
	Vector<String> tooltips;

	[[nodiscard]] Rect2 get_dot_rect(int in_layer) const;
	void set_read_only(bool in_read_only);
	virtual Size2 get_minimum_size() const override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;
	void gui_input(const Ref<InputEvent> &in_ev) override;
	void set_flag(uint32_t p_flag);
	EditorPropertyLayersGrid();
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

private:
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
	int renamed_layer_index = 0;
	Vector<String> names;
	String basename;
	LayerType layer_type;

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

protected:
	void _notification(int in_what);
	virtual void _set_read_only(bool in_read_only) override;

public:
	void setup(LayerType in_layer_type);
	void set_layer_name(int in_index, const String &in_name_arg);
	void set_note(const String &in_note);
	virtual void update_property() override;
	EditorPropertyLayers();
};

class EditorPropertyInteger : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyInteger, EditorProperty);
	EditorSpinSlider *spin = nullptr;
	void _value_changed(int64_t in_val);

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	virtual void set_deferred_drag_mode_enabled(bool in_enabled = true) override;
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyInteger();
};

class EditorPropertyObjectID : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyObjectID, EditorProperty);
	Button *edit = nullptr;
	String base_type;

	ObjectID _get_object_id() const;
	void _edit_pressed();

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const String &in_base_type);
	EditorPropertyObjectID();
};

class EditorPropertySignal : public EditorProperty {
	ORBLIT_CLASS(EditorPropertySignal, EditorProperty);
	Button *edit = nullptr;
	String base_type;
	void _edit_pressed();

public:
	virtual void update_property() override;
	EditorPropertySignal();
};

class EditorPropertyCallable : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyCallable, EditorProperty);
	Button *edit = nullptr;
	String base_type;

public:
	virtual void update_property() override;
	EditorPropertyCallable();
};

class EditorPropertyFloat : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyFloat, EditorProperty);
	EditorSpinSlider *spin = nullptr;
	bool radians_as_degrees = false;
	void _value_changed(double in_val);

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	virtual void set_deferred_drag_mode_enabled(bool in_enabled = true) override;
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyFloat();
};

class EditorPropertyEasing : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyEasing, EditorProperty);
	Control *easing_draw = nullptr;
	PopupMenu *preset = nullptr;
	EditorSpinSlider *spin = nullptr;

	bool dragging = false;
	bool full = false;
	bool flip = false;
	bool positive_only = false;

	enum {
		EASING_ZERO,
		EASING_LINEAR,
		EASING_IN,
		EASING_OUT,
		EASING_IN_OUT,
		EASING_OUT_IN,
		EASING_MAX

	};

	void _drag_easing(const Ref<InputEvent> &in_ev);
	void _draw_easing();
	void _set_preset(int);

	void _setup_spin();
	void _spin_value_changed(double in_value);
	void _spin_focus_exited();

	void _notification(int in_what);

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	virtual void update_property() override;
	void setup(bool in_positive_only, bool in_flip);
	EditorPropertyEasing();
};

class EditorPropertyRect2 : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyRect2, EditorProperty);
	EditorSpinSlider *spin[4];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyRect2(bool in_force_wide = false);
};

class EditorPropertyRect2i : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyRect2i, EditorProperty);
	EditorSpinSlider *spin[4];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyRect2i(bool in_force_wide = false);
};

class EditorPropertyPlane : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyPlane, EditorProperty);
	EditorSpinSlider *spin[4];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyPlane(bool in_force_wide = false);
};

class EditorPropertyQuaternion : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyQuaternion, EditorProperty);
	BoxContainer *default_layout = nullptr;
	EditorSpinSlider *spin[4];

	Button *warning = nullptr;
	AcceptDialog *warning_dialog = nullptr;

	Label *euler_label = nullptr;
	VBoxContainer *edit_custom_bc = nullptr;
	EditorSpinSlider *euler[3];
	Button *edit_button = nullptr;

	Vector3 edit_euler;

	void _value_changed(double in_val, const String &in_name_arg);
	void _edit_custom_value();
	void _custom_value_changed(double in_val);
	void _warning_pressed();

	bool is_grabbing_euler();

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint, bool in_hide_editor = false);
	EditorPropertyQuaternion();
};

class EditorPropertyAABB : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyAABB, EditorProperty);
	EditorSpinSlider *spin[6];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyAABB();
};

class EditorPropertyTransform2D : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyTransform2D, EditorProperty);
	EditorSpinSlider *spin[6];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyTransform2D(bool in_include_origin = true);
};

class EditorPropertyBasis : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyBasis, EditorProperty);
	EditorSpinSlider *spin[9];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyBasis();
};

class EditorPropertyTransform3D : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyTransform3D, EditorProperty);
	EditorSpinSlider *spin[12];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	virtual void update_using_transform(Transform3D in_transform);
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyTransform3D();
};

class EditorPropertyProjection : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyProjection, EditorProperty);
	EditorSpinSlider *spin[16];
	void _value_changed(double in_val, const String &in_name_arg);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	virtual void update_using_transform(Projection in_transform);
	void setup(const EditorPropertyRangeHint &in_range_hint);
	EditorPropertyProjection();
};

class EditorPropertyColor : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyColor, EditorProperty);
	ColorPickerButton *picker = nullptr;
	void _color_changed(const Color &in_color);
	void _picker_created();
	void _popup_opening();
	void _popup_closed();

	Color last_color;
	bool live_changes_enabled = true;
	bool was_checked = false;

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	virtual void update_property() override;
	void setup(bool in_show_alpha);
	void set_live_changes_enabled(bool in_enabled);
	EditorPropertyColor();
};

class EditorPropertyEntityPath : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyEntityPath, EditorProperty);

	enum {
		ACTION_CLEAR,
		ACTION_COPY,
		ACTION_EDIT,
		ACTION_SELECT,
	};

	Button *assign = nullptr;
	Button *menu_button = nullptr;
	PopupMenu *menu = nullptr;
	LineEdit *edit = nullptr;

	StageDialog *scene_tree = nullptr;
	bool use_path_from_scene_root = false;
	bool editing_node = false;
	bool dropping = false;

	Vector<StringName> valid_types;
	void _node_selected(const EntityPath &in_path, bool in_absolute = true);
	void _node_assign();
	void _assign_draw();
	Entity *get_base_node();
	void _popup_menu(const Vector2i &in_pos_arg);
	void _menu_option(int in_idx_arg);
	void _accept_text();
	void _text_submitted(const String &in_text);
	const EntityPath _get_node_path() const;
	void _button_input(const Ref<InputEvent> &in_event);

	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	bool is_drop_valid(const Dictionary &in_drag_data) const;

	virtual Variant _get_cache_value(const StringName &in_prop, bool &out_valid) const override;

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const Vector<StringName> &in_valid_types, bool in_use_path_from_scene_root = true, bool in_editing_node = false);
	EditorPropertyEntityPath();
};

class EditorPropertyRID : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyRID, EditorProperty);
	Label *label = nullptr;

public:
	virtual void update_property() override;
	EditorPropertyRID();
};

class EditorPropertyResource : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyResource, EditorProperty);

	EditorResourcePicker *resource_picker = nullptr;
	StageDialog *scene_tree = nullptr;

	bool use_sub_inspector = false;
	EditorInspector *sub_inspector = nullptr;
	bool opened_editor = false;
	bool use_filter = false;
	bool user_opened_editor = false;

	void _resource_selected(const Ref<Resource> &in_resource, bool in_inspect);
	void _resource_expand_requested(const Ref<Resource> &in_resource, bool in_inspect);
	void _select_resource(const Ref<Resource> &in_resource, bool in_inspect, bool in_force_open);
	void _resource_changed(const Ref<Resource> &in_resource);

	Entity *_get_base_node();
	void _viewport_selected(const EntityPath &in_path);

	void _sub_inspector_property_keyed(const String &in_property, const Variant &in_value, bool in_advance);
	void _sub_inspector_resource_selected(const Ref<Resource> &in_resource, const String &in_property);
	void _sub_inspector_object_id_selected(int in_id_arg);

	void _open_editor_pressed();
	void _update_preferred_shader();
	bool _should_stop_editing() const;

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);
	static void register_members();

public:
	virtual void make_passthrough(bool in_passthrough) override;
	virtual void update_property() override;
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

	EditorPropertyResource();
};

///////////////////////////////////////////////////
/// \brief The EditorInspectorDefaultPlugin class
///
class EditorInspectorDefaultPlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorDefaultPlugin, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;

	static EditorProperty *get_editor_for_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false);
};
