/**************************************************************************/
/*  inspector_dock.h                                                      */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/editor_data.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/widgets/create_dialog.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tree.h"

class EditorFileDialog;
class EditorObjectSelector;
class VBoxContainer;

class InspectorDock : public EditorDock {
	ORBLIT_CLASS(InspectorDock, EditorDock);

	enum MenuOptions {
		RESOURCE_NEW,
		RESOURCE_LOAD,
		RESOURCE_SAVE,
		RESOURCE_SAVE_AS,
		RESOURCE_SHOW_IN_FILESYSTEM,
		RESOURCE_MAKE_BUILT_IN,
		RESOURCE_COPY,
		RESOURCE_EDIT_CLIPBOARD,
		OBJECT_COPY_PARAMS,
		OBJECT_PASTE_PARAMS,
		OBJECT_UNIQUE_RESOURCES,
		OBJECT_REQUEST_HELP,

		COLLAPSE_ALL,
		EXPAND_ALL,
		EXPAND_REVERTABLE,

		// Matches `EditorPropertyNameProcessor::Style`.
		PROPERTY_NAME_STYLE_RAW,
		PROPERTY_NAME_STYLE_CAPITALIZED,
		PROPERTY_NAME_STYLE_LOCALIZED,

		OBJECT_METHOD_BASE = 500
	};

	EditorData *editor_data = nullptr;

	EditorInspector *inspector = nullptr;
	VBoxContainer *empty_state = nullptr;

	Object *current = nullptr;

	Button *backward_button = nullptr;
	PopupMenu *backward_popup = nullptr;
	Button *forward_button = nullptr;

	EditorFileDialog *load_resource_dialog = nullptr;
	CreateDialog *new_resource_dialog = nullptr;
	Button *resource_save_button = nullptr;
	MenuButton *resource_extra_button = nullptr;
	LineEdit *search = nullptr;
	Button *changed_toggle = nullptr;

	MenuButton *object_menu = nullptr;
	EditorObjectSelector *object_selector = nullptr;

	bool info_is_warning = false; // Display in yellow and use warning icon if true.
	Button *info = nullptr;
	AcceptDialog *info_dialog = nullptr;

	int current_option = -1;
	ConfirmationDialog *unique_resources_confirmation = nullptr;
	Tree *unique_resources_list_tree = nullptr;
	LocalVector<StringName> properties_to_unique;

	EditorPropertyNameProcessor::Style property_name_style;
	List<Pair<StringName, Variant>> stored_properties;

	void _prepare_menu();
	void _menu_option(int in_option);
	void _menu_confirm_current();
	void _menu_option_confirm(int in_option, bool in_confirmed);

	void _new_resource();
	void _load_resource(const String &in_type_arg = "");
	void _resource_file_selected(const String &in_file);
	void _save_resource(bool save_as);
	void _unref_resource();
	void _copy_resource();
	void _paste_resource();
	void _prepare_resource_extra_popup();
	Ref<Resource> _get_current_resource() const;

	void _info_pressed();
	void _resource_created();
	void _resource_selected(const Ref<Resource> &in_res, const String &in_property);
	void _files_moved(const String &in_old_file, const String &in_new_file);
	void _edit_forward();
	void _edit_back_pressed();
	void _edit_back_input(const Ref<InputEvent> &in_event);
	void _menu_collapseall();
	void _menu_expandall();
	void _menu_expand_revertable();
	void _select_history(int in_idx_arg);
	void _prepare_history();

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

private:
	static inline InspectorDock *singleton = nullptr;

public:
	static InspectorDock *get_singleton() { return singleton; }
	static EditorInspector *get_inspector_singleton() { return singleton->inspector; }

protected:
	static void register_members();
	void _notification(int in_what);

public:
	static String get_object_display_name(Object *in_object);

	void edit_resource(const Ref<Resource> &in_resource);
	void open_resource(const String &in_type_arg);
	void clear();
	void set_info(const String &in_button_text, const String &in_message, bool in_is_warning);
	void update(Object *in_object);
	Container *get_addon_area();
	EditorInspector *get_inspector() { return inspector; }

	EditorPropertyNameProcessor::Style get_property_name_style() const;

	void store_script_properties(Object *in_object);
	void apply_script_properties(Object *in_object);

	InspectorDock(EditorData &in_editor_data);
	~InspectorDock();
};
