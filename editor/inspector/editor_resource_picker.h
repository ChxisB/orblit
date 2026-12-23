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

class EditorResourcePicker : public HBoxContainer {
	ORBLIT_CLASS(EditorResourcePicker, HBoxContainer);

	String base_type;
	Ref<Resource> edited_resource;

	bool editable = true;
	bool dropping = false;
	bool force_allow_unique = false;

	Vector<String> inheritors_array;
	mutable HashSet<StringName> allowed_types_without_convert;
	mutable HashSet<StringName> allowed_types_with_convert;

	Button *assign_button = nullptr;
	Button *make_unique_button = nullptr;
	TextureRect *preview_rect = nullptr;
	Button *edit_button = nullptr;
	Button *quick_load_button = nullptr;
	EditorFileDialog *file_dialog = nullptr;

	ConfirmationDialog *duplicate_resources_dialog = nullptr;
	Tree *duplicate_resources_tree = nullptr;

	Size2i assign_button_min_size = Size2i(1, 1);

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

		TYPE_BASE_ID = 100,
		CONVERT_BASE_ID = 1000,
	};

	Object *resource_owner = nullptr;
	StringName property_path;

	PopupMenu *edit_menu = nullptr;

	void _update_resource_preview(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, ObjectID in_obj);

	void _resource_selected();
	void _resource_changed();
	void _file_selected(const String &in_path);

	void _resource_saved(Object *in_resource);

	void _update_menu();
	void _update_menu_items();
	void _edit_menu_cbk(int in_which);

	void _button_draw();
	void _button_input(const Ref<InputEvent> &in_event);
	void _on_unique_button_pressed();

	String _get_owner_path() const;
	String _get_resource_type(const Ref<Resource> &in_resource) const;
	void _ensure_allowed_types() const;
	bool _is_drop_valid(const Dictionary &in_drag_data) const;
	bool _is_type_valid(const String &in_type_name, const HashSet<StringName> &in_allowed_types) const;
	bool _is_custom_type_script() const;
	Ref<Resource> _get_dropped_resource(const Variant &in_data_arg) const;

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	void _ensure_resource_menu();
	void _gather_resources_to_duplicate(const Ref<Resource> in_resource, TreeItem *in_item, const String &in_property_name = "") const;
	void _duplicate_selected_resources();
	bool _is_uniqueness_enabled(bool in_check_recursive = false);
	Ref<Resource> _has_parent_resource();

protected:
	virtual void _update_resource();

	Button *get_assign_button() { return assign_button; }
	static void register_members();
	void _notification(int in_what);

	void set_assign_button_min_size(const Size2i &in_size_arg);

	ORBLIT_VIRTUAL1(_set_create_options, Object *)
	ORBLIT_VIRTUAL1R(bool, _handle_menu_selected, int)

public:
	void set_base_type(const String &in_base_type);
	String get_base_type() const;
	Vector<String> get_allowed_types() const;

	void make_passthrough(bool in_passthrough);

	bool is_resource_allowed(const Ref<Resource> &in_resource);
	void set_edited_resource(Ref<Resource> in_resource);
	void set_edited_resource_no_check(Ref<Resource> in_resource);
	Ref<Resource> get_edited_resource();
	void set_force_allow_unique(bool in_force) { force_allow_unique = in_force; }

	void set_toggle_mode(bool in_enable);
	bool is_toggle_mode() const;
	void set_toggle_pressed(bool in_pressed);
	bool is_toggle_pressed() const;

	void set_resource_owner(Object *in_object);
	void set_property_path(const StringName &in_path) { property_path = in_path; }

	void set_editable(bool in_editable);
	bool is_editable() const;

	virtual void set_create_options(Object *in_menu_node);
	virtual bool handle_menu_selected(int in_which);

	EditorResourcePicker(bool in_hide_assign_button_controls = false);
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
	virtual void set_create_options(Object *in_menu_node) override;
	virtual bool handle_menu_selected(int in_which) override;

	void set_script_owner(Entity *in_owner);
	Entity *get_script_owner() const;
};

class EditorShaderPicker : public EditorResourcePicker {
	ORBLIT_CLASS(EditorShaderPicker, EditorResourcePicker);

	enum ExtraMenuOption {
		OBJ_MENU_NEW_SHADER = 50,
	};

	ShaderMaterial *edited_material = nullptr;
	int preferred_mode = -1;

public:
	virtual void set_create_options(Object *in_menu_node) override;
	virtual bool handle_menu_selected(int in_which) override;

	void set_edited_material(ShaderMaterial *in_material);
	ShaderMaterial *get_edited_material() const;
	void set_preferred_mode(int in_preferred_mode);
};

class EditorAudioStreamPicker : public EditorResourcePicker {
	ORBLIT_CLASS(EditorAudioStreamPicker, EditorResourcePicker);

	uint64_t last_preview_version = 0;
	Control *stream_preview_rect = nullptr;

	enum {
		MAX_TAGGED_FRAMES = 8
	};
	float tagged_frame_offsets[MAX_TAGGED_FRAMES];
	uint32_t tagged_frame_offset_count = 0;

	void _preview_draw();
	virtual void _update_resource() override;

protected:
	void _notification(int in_what);

public:
	EditorAudioStreamPicker();
};
