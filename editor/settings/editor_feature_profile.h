/**************************************************************************/
/*  editor_feature_profile.h                                              */

#pragma once

#include "core/object/ref_counted.h"
#include "editor/doc/editor_help.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/option_button.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"

class EditorFileDialog;
class HBoxContainer;
class LineEdit;
class Timer;

class EditorFeatureProfile : public RefCounted {
	ORBLIT_CLASS(EditorFeatureProfile, RefCounted);

public:
	enum Feature {
		FEATURE_3D,
		FEATURE_SCRIPT,
		FEATURE_ASSET_LIB, // Does nothing. It keeps its place so the features after it keep their numbers.
		FEATURE_SCENE_TREE,
		FEATURE_FILESYSTEM_DOCK,
		FEATURE_IMPORT_DOCK,
		FEATURE_HISTORY_DOCK,
		FEATURE_GAME,
		FEATURE_SIGNALS_DOCK,
		FEATURE_GROUPS_DOCK,
		FEATURE_MAX
	};

private:
	HashSet<StringName> disabled_classes;
	HashSet<StringName> disabled_editors;
	HashMap<StringName, HashSet<StringName>> disabled_properties;

	HashSet<StringName> collapsed_classes;

	bool features_disabled[FEATURE_MAX] = {};

	String _get_feature_name(Feature in_feature) { return get_feature_name(in_feature); }

protected:
	static void register_members();

public:
	void set_disable_class(const StringName &in_class, bool in_disabled);
	bool is_class_disabled(const StringName &in_class) const;

	void set_disable_class_editor(const StringName &in_class, bool in_disabled);
	bool is_class_editor_disabled(const StringName &in_class) const;

	void set_disable_class_property(const StringName &in_class, const StringName &in_property, bool in_disabled);
	bool is_class_property_disabled(const StringName &in_class, const StringName &in_property) const;
	bool has_class_properties_disabled(const StringName &in_class) const;

	void set_item_collapsed(const StringName &in_class, bool in_collapsed);
	bool is_item_collapsed(const StringName &in_class) const;

	void set_disable_feature(Feature in_feature, bool in_disable);
	bool is_feature_disabled(Feature in_feature) const;

	Error save_to_file(const String &in_path);
	Error load_from_file(const String &in_path);

	static String get_feature_name(Feature in_feature);
	static String get_feature_description(Feature in_feature);
};

DECLARE_VARIANT_ENUM(EditorFeatureProfile::Feature)

class EditorFeatureProfileManager : public AcceptDialog {
	ORBLIT_CLASS(EditorFeatureProfileManager, AcceptDialog);

	enum Action {
		PROFILE_CLEAR,
		PROFILE_SET,
		PROFILE_IMPORT,
		PROFILE_EXPORT,
		PROFILE_NEW,
		PROFILE_ERASE,
		PROFILE_MAX
	};

	enum ClassOptions {
		CLASS_OPTION_DISABLE_EDITOR
	};

	// The widgets, grouped by the part of the dialog that owns them.
	struct ProfilePicker {
		LineEdit *current_name = nullptr;
		OptionButton *list = nullptr;
		Button *actions[PROFILE_MAX] = {};
	} picker;

	struct ClassPane {
		VBoxContainer *box = nullptr;
		Tree *tree = nullptr;
	} class_pane;

	struct OptionPane {
		VBoxContainer *box = nullptr;
		Tree *tree = nullptr;
		EditorHelpBit *help = nullptr;
	} option_pane;

	struct Dialogs {
		ConfirmationDialog *erase = nullptr;
		ConfirmationDialog *create = nullptr;
		LineEdit *create_name = nullptr;
		EditorFileDialog *import_files = nullptr;
		EditorFileDialog *export_file = nullptr;
	} dialogs;

	Label *no_profile_selected_help = nullptr;
	Timer *update_timer = nullptr;

	String current_profile;
	Ref<EditorFeatureProfile> current; // The profile the editor runs with.
	Ref<EditorFeatureProfile> edited; // The profile picked in the list.
	bool updating_features = false; // Set while the trees are filled, so their signals are ignored.

	static inline EditorFeatureProfileManager *singleton = nullptr;

	// Building the dialog.
	Button *_add_action_button(HBoxContainer *in_row, Action in_action, const String &in_text);
	void _build_current_row(VBoxContainer *in_main);
	void _build_picker_row(VBoxContainer *in_main);
	void _build_action_row(VBoxContainer *in_main);
	void _build_panes(VBoxContainer *in_main);
	void _build_class_pane(HSplitContainer *in_split);
	void _build_option_pane(HSplitContainer *in_split);
	void _build_empty_help(HSplitContainer *in_split);
	void _build_create_dialog();
	void _build_erase_dialog();

	// The profile list and what can be done with a profile.
	[[nodiscard]] String _get_profile_path(const String &in_profile_name) const;
	[[nodiscard]] String _get_selected_profile() const;
	[[nodiscard]] String _resolve_selection(const String &in_wanted) const;
	[[nodiscard]] String _get_import_problem(const Vector<String> &in_paths) const;
	void _load_default_profile();
	void _update_profile_list(const String &in_select_profile = String());
	void _show_picker_state(const String &in_selected);
	void _select_in_list(const String &in_profile_name);
	void _adopt_only_profile();
	void _profile_action(int in_action_arg);
	void _profile_selected(int in_what);
	void _make_selected_current();
	void _confirm_erase();
	void _erase_selected_profile();
	void _create_new_profile();
	void _import_profiles(const Vector<String> &in_paths);
	void _export_profile(const String &in_path);
	void _save_and_update();
	void _emit_current_profile_changed();
	void _hide_requested();

	// The class and option trees of the edited profile.
	void _fill_classes_from(TreeItem *in_parent, const String &in_class, const String &in_selected, int in_class_insert_index = -1);
	void _fill_child_classes(TreeItem *in_parent, const String &in_class, const String &in_selected);
	void _fill_feature_items(TreeItem *in_root, int in_selected_feature);
	void _fill_profile_tree(const String &in_class_selected, int in_feature_selected);
	void _fill_class_options(TreeItem *in_root, const String &in_class);
	void _fill_class_properties(TreeItem *in_root, const String &in_class);
	void _describe_feature(const TreeItem *in_item, int in_feature);
	void _update_selected_profile();
	void _update_profile_tree_from(TreeItem *in_edited);
	void _class_list_item_selected();
	void _class_list_item_edited();
	void _class_list_item_collapsed(Object *in_item);
	void _property_item_edited();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	Ref<EditorFeatureProfile> get_current_profile();
	String get_current_profile_name() const;
	void set_current_profile(const String &in_profile_name, bool in_validate_profile);
	void notify_changed();

	static EditorFeatureProfileManager *get_singleton() { return singleton; }
	EditorFeatureProfileManager();
};
