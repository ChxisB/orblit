/**************************************************************************/
/*  editor_resource_picker.h                                              */

#pragma once

#include "scene/resources/material.h"
#include "scene/ui/box_container.h"

class Button;
class ConfirmationDialog;
class EditorFileDialog;
class PopupMenu;
class TextureRect;
class Tree;
class TreeItem;

// A property row that shows one resource and lets the user create, load, swap or copy it.
class EditorResourcePicker : public HBoxContainer {
	ORBLIT_CLASS(EditorResourcePicker, HBoxContainer);

	enum MenuOption {
		OBJ_MENU_LOAD,
		OBJ_MENU_QUICKLOAD,
		OBJ_MENU_INSPECT,
		OBJ_MENU_CLEAR,
		OBJ_MENU_MAKE_UNIQUE,
		OBJ_MENU_MAKE_UNIQUE_RECURSIVE,
		OBJ_MENU_SAVE,
		OBJ_MENU_SAVE_AS,
		OBJ_MENU_COPY,
		OBJ_MENU_PASTE,
		OBJ_MENU_PASTE_AS_UNIQUE,
		OBJ_MENU_SHOW_IN_FILE_SYSTEM,

		// Menu ids from here on create a listed type, or convert the resource.
		TYPE_BASE_ID = 100,
		CONVERT_BASE_ID = 1000,
	};

	// The value and where it lives.
	Ref<Resource> edited_resource;
	Object *resource_owner = nullptr;
	StringName property_path;

	// What may be assigned. The sets are filled on first use.
	String base_type;
	mutable HashSet<StringName> allowed_types_without_convert;
	mutable HashSet<StringName> allowed_types_with_convert;
	// The types behind the "new" menu entries, in id order.
	Vector<String> inheritors_array;

	bool editable = true;
	bool force_allow_unique = false;
	bool dropping = false;
	Size2i assign_button_min_size = Size2i(1, 1);

	// Left to right.
	Button *make_unique_button = nullptr;
	Button *assign_button = nullptr;
	TextureRect *preview_rect = nullptr;
	Button *quick_load_button = nullptr;
	Button *edit_button = nullptr;

	// Built when first opened.
	PopupMenu *edit_menu = nullptr;
	EditorFileDialog *file_dialog = nullptr;
	ConfirmationDialog *duplicate_resources_dialog = nullptr;
	Tree *duplicate_resources_tree = nullptr;

	void _build_unique_button();
	void _build_assign_button(bool p_with_preview);
	void _build_menu_buttons();

	// Display.
	void _show_on_assign_button();
	void _update_unique_button();
	void _update_button_states();
	String _get_tooltip_type_name() const;
	String _get_sharing_tooltip() const;
	String _get_unique_tooltip(bool p_can_unique, bool p_can_unique_deep) const;
	void _update_resource_preview(const String &p_path, const Ref<Texture2D> &p_preview, const Ref<Texture2D> &p_small_preview, ObjectID p_resource_id);
	void _show_thumbnail(const Ref<Texture2D> &p_preview);
	void _button_draw();

	// Input and changes.
	void _resource_selected();
	void _resource_changed();
	void _file_selected(const String &p_path);
	void _resource_saved(Object *p_resource);
	void _button_input(const Ref<InputEvent> &p_event);
	void _on_unique_button_pressed();

	// Menu.
	void _ensure_resource_menu();
	bool _is_menu_open() const;
	void _close_menu();
	void _update_menu();
	void _update_menu_items();
	void _add_menu_item(const StringName &p_icon, const String &p_label, int p_id);
	void _add_resource_items();
	void _add_edit_items();
	void _add_unique_item();
	void _add_recursive_unique_item();
	void _add_clipboard_items();
	bool _can_paste() const;
	void _add_conversion_items();

	// Menu actions.
	void _edit_menu_cbk(int p_id);
	void _show_load_dialog();
	void _show_quick_load();
	void _make_unique();
	void _show_duplicate_dialog();
	void _build_duplicate_dialog();
	void _save_as();
	void _paste();
	Variant _instantiate_listed_type(int p_index) const;
	void _adopt_new_resource(const Ref<Resource> &p_resource, const Variant &p_object);

	// Types.
	String _get_owner_path() const;
	String _get_resource_type(const Ref<Resource> &p_resource) const;
	StringName _get_custom_type_name(const Ref<Resource> &p_resource) const;
	String _describe_type(const Ref<Resource> &p_resource) const;
	void _ensure_allowed_types() const;
	bool _is_type_valid(const String &p_type_name, const HashSet<StringName> &p_allowed_types) const;
	bool _is_custom_type_script() const;

	// Drag and drop.
	Ref<Resource> _get_dropped_resource(const Variant &p_data) const;
	bool _is_drop_valid(const Dictionary &p_data) const;
	Variant get_drag_data_fw(const Point2 &p_point, Control *p_from);
	bool can_drop_data_fw(const Point2 &p_point, const Variant &p_data, Control *p_from) const;
	void drop_data_fw(const Point2 &p_point, const Variant &p_data, Control *p_from);

	// Making copies.
	Ref<Resource> _find_parent_resource() const;
	bool _is_uniqueness_enabled(bool p_check_recursive = false) const;
	bool _has_shared_nested_resource() const;
	void _gather_resources_to_duplicate(const Ref<Resource> &p_resource, TreeItem *p_item, const String &p_property_name = "") const;
	TreeItem *_add_duplicate_child(TreeItem *p_parent, const Ref<Resource> &p_resource, const Array &p_path) const;
	void _add_array_rows(TreeItem *p_item, const String &p_property_name, const Array &p_array) const;
	void _add_dictionary_rows(TreeItem *p_item, const String &p_property_name, const Dictionary &p_dictionary) const;
	void _add_object_row(TreeItem *p_item, const PropertyInfo &p_property, const Ref<Resource> &p_value) const;
	void _duplicate_selected_resources();

protected:
	static void register_members();
	void _notification(int p_what);

	virtual void _update_resource();

	Button *get_assign_button() { return assign_button; }
	void set_assign_button_min_size(const Size2i &p_size);

	ORBLIT_VIRTUAL1(_set_create_options, Object *)
	ORBLIT_VIRTUAL1R(bool, _handle_menu_selected, int)

public:
	void set_base_type(const String &p_base_type);
	String get_base_type() const { return base_type; }
	Vector<String> get_allowed_types() const;
	bool is_resource_allowed(const Ref<Resource> &p_resource);

	void set_edited_resource(Ref<Resource> p_resource);
	void set_edited_resource_no_check(Ref<Resource> p_resource) {
		edited_resource = p_resource;
		_update_resource();
	}
	Ref<Resource> get_edited_resource() { return edited_resource; }

	void set_resource_owner(Object *p_owner);
	void set_property_path(const StringName &p_path) { property_path = p_path; }
	void set_force_allow_unique(bool p_force) { force_allow_unique = p_force; }

	void set_editable(bool p_editable);
	bool is_editable() const { return editable; }
	void make_passthrough(bool p_passthrough);

	void set_toggle_mode(bool p_enable);
	bool is_toggle_mode() const;
	void set_toggle_pressed(bool p_pressed);
	bool is_toggle_pressed() const;

	virtual void set_create_options(Object *p_menu);
	virtual bool handle_menu_selected(int p_id);

	EditorResourcePicker(bool p_hide_assign_button_controls = false);
};

class EditorScriptPicker : public EditorResourcePicker {
	ORBLIT_CLASS(EditorScriptPicker, EditorResourcePicker);

	enum ExtraMenuOption {
		OBJ_MENU_NEW_SCRIPT = 50,
		OBJ_MENU_EXTEND_SCRIPT = 51
	};

	Entity *script_owner = nullptr;

protected:
	static void register_members();

public:
	void set_script_owner(Entity *p_owner) { script_owner = p_owner; }
	Entity *get_script_owner() const { return script_owner; }

	virtual void set_create_options(Object *p_menu) override;
	virtual bool handle_menu_selected(int p_id) override;
};

class EditorShaderPicker : public EditorResourcePicker {
	ORBLIT_CLASS(EditorShaderPicker, EditorResourcePicker);

	enum ExtraMenuOption {
		OBJ_MENU_NEW_SHADER = 50,
	};

	ShaderMaterial *edited_material = nullptr;
	int preferred_mode = -1;

public:
	void set_edited_material(ShaderMaterial *p_material) { edited_material = p_material; }
	ShaderMaterial *get_edited_material() const { return edited_material; }
	void set_preferred_mode(int p_mode) { preferred_mode = p_mode; }

	virtual void set_create_options(Object *p_menu) override;
	virtual bool handle_menu_selected(int p_id) override;
};

// Shows an audio stream as a waveform, with a playhead while it sounds.
class EditorAudioStreamPicker : public EditorResourcePicker {
	ORBLIT_CLASS(EditorAudioStreamPicker, EditorResourcePicker);

	enum {
		MAX_TAGGED_FRAMES = 8
	};

	Control *stream_preview_rect = nullptr;
	uint64_t last_preview_version = 0;
	float tagged_frame_offsets[MAX_TAGGED_FRAMES] = {};
	uint32_t tagged_frame_offset_count = 0;

	void _poll_preview(const Ref<AudioStream> &p_stream);
	void _poll_playback(const Ref<AudioStream> &p_stream);
	void _preview_draw();
	void _draw_waveform(const Ref<AudioStream> &p_stream, const Rect2 &p_area);
	void _draw_playheads(float p_length, const Rect2 &p_area);
	void _draw_caption(const Ref<AudioStream> &p_stream, const Rect2 &p_area);
	virtual void _update_resource() override;

protected:
	void _notification(int p_what);

public:
	EditorAudioStreamPicker();
};
