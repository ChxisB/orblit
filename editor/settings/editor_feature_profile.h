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

	bool features_disabled[FEATURE_MAX];
	static const char *feature_names[FEATURE_MAX];
	static const char *feature_descriptions[FEATURE_MAX];
	static const char *feature_identifiers[FEATURE_MAX];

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

	EditorFeatureProfile();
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

	ConfirmationDialog *erase_profile_dialog = nullptr;
	ConfirmationDialog *new_profile_dialog = nullptr;
	LineEdit *new_profile_name = nullptr;

	LineEdit *current_profile_name = nullptr;
	OptionButton *profile_list = nullptr;
	Button *profile_actions[PROFILE_MAX];

	HSplitContainer *h_split = nullptr;

	VBoxContainer *class_list_vbc = nullptr;
	Tree *class_list = nullptr;
	VBoxContainer *property_list_vbc = nullptr;
	Tree *property_list = nullptr;
	EditorHelpBit *description_bit = nullptr;
	Label *no_profile_selected_help = nullptr;

	EditorFileDialog *import_profiles = nullptr;
	EditorFileDialog *export_profile = nullptr;

	void _profile_action(int in_action_arg);
	void _profile_selected(int in_what);
	void _hide_requested();

	String current_profile;
	void _update_profile_list(const String &in_select_profile = String());
	void _update_selected_profile();
	void _update_profile_tree_from(TreeItem *in_edited);
	void _fill_classes_from(TreeItem *in_parent, const String &in_class, const String &in_selected, int in_class_insert_index = -1);

	Ref<EditorFeatureProfile> current;
	Ref<EditorFeatureProfile> edited;

	void _erase_selected_profile();
	void _create_new_profile();
	String _get_selected_profile();

	void _import_profiles(const Vector<String> &in_paths);
	void _export_profile(const String &in_path);

	bool updating_features = false;

	void _class_list_item_selected();
	void _class_list_item_edited();
	void _class_list_item_collapsed(Object *in_item);
	void _property_item_edited();
	void _save_and_update();

	Timer *update_timer = nullptr;
	void _emit_current_profile_changed();

	static EditorFeatureProfileManager *singleton;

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
