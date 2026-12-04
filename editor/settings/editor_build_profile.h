/**************************************************************************/
/*  editor_build_profile.h                                                */

#pragma once

#include "core/object/ref_counted.h"
#include "editor/doc/editor_help.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/tree.h"

class EditorBuildProfile : public RefCounted {
	ORBLIT_CLASS(EditorBuildProfile, RefCounted);

public:
	enum BuildOption {
		BUILD_OPTION_PLANAR,
		BUILD_OPTION_SPATIAL,
		BUILD_OPTION_NAVIGATION_PLANAR,
		BUILD_OPTION_NAVIGATION_SPATIAL,
		BUILD_OPTION_ACCESSKIT,
		BUILD_OPTION_SDL,
		BUILD_OPTION_XR,
		BUILD_OPTION_OPENXR,
		BUILD_OPTION_WAYLAND,
		BUILD_OPTION_X11,
		BUILD_OPTION_PULSEAUDIO,
		BUILD_OPTION_ALSA,
		BUILD_OPTION_RENDERING_DEVICE,
		BUILD_OPTION_FORWARD_RENDERER,
		BUILD_OPTION_MOBILE_RENDERER,
		BUILD_OPTION_VULKAN,
		BUILD_OPTION_D3D12,
		BUILD_OPTION_METAL,
		BUILD_OPTION_OPENGL,
		BUILD_OPTION_PHYSICS_PLANAR,
		BUILD_OPTION_PHYSICS_ORBLIT_PLANAR,
		BUILD_OPTION_PHYSICS_SPATIAL,
		BUILD_OPTION_PHYSICS_ORBLIT_SPATIAL,
		BUILD_OPTION_PHYSICS_JOLT,
		BUILD_OPTION_TEXT_SYSTEM_FALLBACK,
		BUILD_OPTION_TEXT_SYSTEM_ADVANCED,
		BUILD_OPTION_DYNAMIC_FONTS,
		BUILD_OPTION_WOFF2_FONTS,
		BUILD_OPTION_GRAPHITE_FONTS,
		BUILD_OPTION_MSDFGEN,
		BUILD_OPTION_MAX,
	};

	enum BuildOptionCategory {
		BUILD_OPTION_CATEGORY_GENERAL,
		BUILD_OPTION_CATEGORY_GRAPHICS,
		BUILD_OPTION_CATEGORY_PHYSICS,
		BUILD_OPTION_CATEGORY_TEXT_SYSTEM,
		BUILD_OPTION_CATEGORY_MAX,
	};

private:
	HashSet<StringName> disabled_classes;

	HashSet<StringName> collapsed_classes;

	String force_detect_classes;

	bool build_options_disabled[BUILD_OPTION_MAX] = {};
	static const char *build_option_identifiers[BUILD_OPTION_MAX];
	static const bool build_option_disabled_by_default[BUILD_OPTION_MAX];
	static const bool build_option_disable_values[BUILD_OPTION_MAX];
	static const bool build_option_explicit_use[BUILD_OPTION_MAX];
	static const BuildOptionCategory build_option_category[BUILD_OPTION_MAX];
	static const HashMap<BuildOption, LocalVector<BuildOption>> build_option_dependencies;
	static HashMap<BuildOption, HashMap<String, LocalVector<Variant>>> build_option_settings;
	static const HashMap<BuildOption, LocalVector<String>> build_option_classes;

	String _get_build_option_name(BuildOption in_build_option) { return get_build_option_name(in_build_option); }

protected:
	static void register_members();

public:
	void set_disable_class(const StringName &in_class, bool in_disabled);
	bool is_class_disabled(const StringName &in_class) const;

	void set_item_collapsed(const StringName &in_class, bool in_collapsed);
	bool is_item_collapsed(const StringName &in_class) const;

	void set_disable_build_option(BuildOption in_build_option, bool in_disable);
	bool is_build_option_disabled(BuildOption in_build_option) const;

	void reset_build_options();

	void set_force_detect_classes(const String &in_classes);
	String get_force_detect_classes() const;

	void clear_disabled_classes();

	Error save_to_file(const String &in_path);
	Error load_from_file(const String &in_path);

	static String get_build_option_name(BuildOption in_build_option);
	static String get_build_option_description(BuildOption in_build_option);
	static String get_build_option_identifier(BuildOption in_build_option);
	static bool get_build_option_disable_value(BuildOption in_build_option);
	static bool get_build_option_explicit_use(BuildOption in_build_option);
	static BuildOptionCategory get_build_option_category(BuildOption in_build_option);
	static LocalVector<BuildOption> get_build_option_dependencies(BuildOption in_build_option);
	static HashMap<String, LocalVector<Variant>> get_build_option_settings(BuildOption in_build_option);
	static LocalVector<String> get_build_option_classes(BuildOption in_build_option);

	static String get_build_option_category_name(BuildOptionCategory in_build_option_category);

	EditorBuildProfile();
};

DECLARE_VARIANT_ENUM(EditorBuildProfile::BuildOption)
DECLARE_VARIANT_ENUM(EditorBuildProfile::BuildOptionCategory)

class EditorFileDialog;
class EditorFileSystemDirectory;

class EditorBuildProfileManager : public AcceptDialog {
	ORBLIT_CLASS(EditorBuildProfileManager, AcceptDialog);

	enum Action {
		ACTION_NEW,
		ACTION_RESET,
		ACTION_LOAD,
		ACTION_SAVE,
		ACTION_SAVE_AS,
		ACTION_DETECT,
		ACTION_CLEAR_CACHE,
		ACTION_MAX
	};

	Action last_action = ACTION_NEW;

	ConfirmationDialog *confirm_dialog = nullptr;
	Button *profile_actions[ACTION_MAX];

	Tree *class_list = nullptr;
	EditorHelpBit *description_bit = nullptr;

	EditorFileDialog *import_profile = nullptr;
	EditorFileDialog *export_profile = nullptr;

	Label *profile_label = nullptr;
	String profile_path;

	LineEdit *force_detect_classes = nullptr;

	void _profile_action(int in_action_arg);
	void _action_confirm();
	void _hide_requested();

	void _update_edited_profile();
	void _fill_classes_from(TreeItem *in_parent, const String &in_class, const String &in_selected);

	Ref<EditorBuildProfile> edited;

	void _set_profile_path(const String &in_path);

	bool _import_profile(const String &in_path);
	void _export_profile(const String &in_path);

	bool updating_build_options = false;

	void _class_list_item_selected();
	void _class_list_item_edited();
	void _class_list_item_collapsed(Object *in_item);

	bool project_scan_canceled = false;

	void _detect_from_project();

	void _force_detect_classes_changed(const String &in_text);

	struct DetectedFile {
		uint32_t timestamp = 0;
		String md5;
		Vector<String> classes;
		Vector<String> build_deps;
	};

	void _find_files(EditorFileSystemDirectory *in_dir_arg, const HashMap<String, DetectedFile> &in_cache, HashMap<String, DetectedFile> &out_detected);

	static EditorBuildProfileManager *singleton;

protected:
	static void register_members();
	void _notification(int in_what);

public:
	Ref<EditorBuildProfile> get_current_profile();

	static EditorBuildProfileManager *get_singleton() { return singleton; }
	EditorBuildProfileManager();
};
