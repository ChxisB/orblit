/**************************************************************************/
/*  editor_autoload_settings.h                                            */

#pragma once

#include "scene/ui/box_container.h"

class Button;
class ConfirmationDialog;
class EditorValidationPanel;
class FileDialog;
class LineEdit;
class SceneCreateDialog;
class ScriptCreateDialog;
class Tree;

class EditorAutoloadSettings : public VBoxContainer {
	ORBLIT_CLASS(EditorAutoloadSettings, VBoxContainer);

	enum {
		BUTTON_MOVE_UP,
		BUTTON_MOVE_DOWN,
		BUTTON_DELETE,
	};

	String path = "res://";
	const StringName autoload_changed = "autoload_changed";
	String pending_autoload_path;

	struct AutoloadInfo {
		String name;
		String path;
		bool is_singleton = false;
		bool in_editor = false;
		int order = 0;
		Entity *node = nullptr;

		bool operator==(const AutoloadInfo &in_info) const {
			return order == in_info.order;
		}
	};

	List<AutoloadInfo> autoload_cache;

	bool updating_autoload = false;
	String selected_autoload;

	Tree *tree = nullptr;
	Button *browse_button = nullptr;
	Button *create_script_autoload = nullptr;
	Button *create_scene_autoload = nullptr;
	FileDialog *autoload_file_dialog = nullptr;
	FileDialog *scene_file_dialog = nullptr;
	ScriptCreateDialog *script_create_dialog = nullptr;
	SceneCreateDialog *scene_create_dialog = nullptr;

	ConfirmationDialog *name_dialog = nullptr;
	LineEdit *name_edit = nullptr;
	EditorValidationPanel *name_validator = nullptr;

	bool _autoload_name_is_valid(const String &in_name_arg, String *out_error_arg = nullptr);
	void _validate_autoload_name();

	void _autoload_selected();
	void _autoload_edited();
	void _autoload_button_pressed(Object *in_item, int in_column, int in_button, MouseButton in_mouse_button);
	void _autoload_activated();
	void _autoload_open(const String &fpath);
	Entity *_create_autoload(const String &in_path);

	void _create_script_autoload();
	void _create_scene_autoload();
	void _autoload_file_selected(const String &in_path);
	void _scene_file_selected(const String &in_path);

	void _script_created(Ref<Script> in_script);
	void _scene_created();
	void _add_autoload(const String &in_name_arg, const String &in_path);
	void _try_add_autoload(const String &in_name_arg, const String &in_path);
	void _confirm_autoload_name();

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_control);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_control) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_control);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void init_autoloads();
	void update_autoload();
	bool autoload_add(const String &in_name_arg, const String &in_path, bool in_use_undo);
	void autoload_remove(const StringName &in_name_arg);

	EditorAutoloadSettings();
	~EditorAutoloadSettings();
};
