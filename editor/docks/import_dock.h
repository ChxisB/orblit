/**************************************************************************/
/*  import_dock.h                                                         */

#pragma once

#include "core/io/config_file.h"
#include "editor/docks/editor_dock.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup_menu.h"

class ImportDockParameters;
class VBoxContainer;

class ImportDock : public EditorDock {
	ORBLIT_CLASS(ImportDock, EditorDock);

	Label *imported = nullptr;
	OptionButton *import_as = nullptr;
	MenuButton *preset = nullptr;
	EditorInspector *import_opts = nullptr;

	ConfirmationDialog *reimport_confirm = nullptr;
	Label *cleanup_warning = nullptr;
	Label *label_warning = nullptr;
	Button *import = nullptr;
	List<String> need_cleanup;
	bool dirty = false;

	Control *advanced_spacer = nullptr;
	Button *advanced = nullptr;

	ImportDockParameters *params = nullptr;

	VBoxContainer *content = nullptr;
	Label *select_a_resource = nullptr;

	void _preset_selected(int in_idx_arg);
	void _importer_selected(int i_idx);
	void _update_options(const String &in_path, const Ref<ConfigFile> &in_config = Ref<ConfigFile>());
	void _update_preset_menu();
	void _add_keep_import_option(const String &in_importer_name);

	void _property_edited(const StringName &in_prop);
	void _property_toggled(const StringName &in_prop, bool in_checked);
	void _set_dirty(bool in_dirty);
	void _reimport_pressed();
	void _reimport_attempt();
	void _reimport_and_cleanup();
	void _reimport();

	void _advanced_options();
	enum {
		ITEM_SET_AS_DEFAULT = 100,
		ITEM_LOAD_DEFAULT,
		ITEM_CLEAR_DEFAULT,
	};

private:
	static ImportDock *singleton;

public:
	static ImportDock *get_singleton() { return singleton; }

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void set_edit_path(const String &in_path);
	void set_edit_multiple_paths(const Vector<String> &in_paths);
	void reimport_resources(const Vector<String> &in_paths);
	void initialize_import_options() const;
	void clear();

	ImportDock();
	~ImportDock();
};
