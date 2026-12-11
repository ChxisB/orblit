/**************************************************************************/
/*  editor_build_profile.h                                                */

#pragma once

#include "core/object/ref_counted.h"
#include "editor/doc/editor_help.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/tree.h"

// The parts of the engine a project can do without: build options and classes.
class EditorBuildProfile : public RefCounted {
	ORBLIT_CLASS(EditorBuildProfile, RefCounted);

public:
	// Grouped by category, in the order of BuildOptionCategory.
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
	// Which classes the dialog shows folded. Not saved.
	HashSet<StringName> collapsed_classes;
	String force_detect_classes;
	bool build_options_disabled[BUILD_OPTION_MAX] = {};

	// BUILD_OPTION_MAX when no option has the identifier.
	[[nodiscard]] static BuildOption _find_build_option(const String &in_identifier);
	// The fallback text system is only built when the advanced one is not.
	[[nodiscard]] static bool _is_disabled_by_default(int in_option) { return in_option == BUILD_OPTION_TEXT_SYSTEM_FALLBACK; }
	// The options that differ from a plain build, as they are written to a file.
	[[nodiscard]] Dictionary _get_changed_build_options() const;

	String _get_build_option_name(BuildOption in_build_option) { return get_build_option_name(in_build_option); }

protected:
	static void register_members();

public:
	void set_disable_class(const StringName &in_class, bool in_disabled);
	// True when the class or anything it inherits is off.
	[[nodiscard]] bool is_class_disabled(const StringName &in_class) const;
	void clear_disabled_classes();

	void set_item_collapsed(const StringName &in_class, bool in_collapsed);
	[[nodiscard]] bool is_item_collapsed(const StringName &in_class) const { return collapsed_classes.has(in_class); }

	void set_disable_build_option(BuildOption in_build_option, bool in_disable);
	[[nodiscard]] bool is_build_option_disabled(BuildOption in_build_option) const;
	void reset_build_options();

	void set_force_detect_classes(const String &in_classes) { force_detect_classes = in_classes; }
	[[nodiscard]] String get_force_detect_classes() const { return force_detect_classes; }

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
class HBoxContainer;
class VBoxContainer;

// The dialog that edits a build profile, and fills one in from what the project uses.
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

	// What one project file uses, as cached between scans.
	struct DetectedFile {
		uint32_t timestamp = 0;
		String md5;
		Vector<String> classes;
		Vector<String> build_deps;
	};
	using DetectedFiles = HashMap<String, DetectedFile>;

	// What the project as a whole uses.
	struct ProjectUsage {
		HashSet<StringName> classes;
		HashSet<String> build_deps;
	};

	static EditorBuildProfileManager *singleton;

	Action last_action = ACTION_NEW;
	ConfirmationDialog *confirm_dialog = nullptr;
	Button *profile_actions[ACTION_MAX];
	Tree *class_list = nullptr;
	EditorHelpBit *description_bit = nullptr;
	EditorFileDialog *import_profile = nullptr;
	EditorFileDialog *export_profile = nullptr;
	Label *profile_label = nullptr;
	LineEdit *force_detect_classes = nullptr;

	Ref<EditorBuildProfile> edited;
	String profile_path;
	// True while the tree is rebuilt, so that its signals are ignored.
	bool updating_build_options = false;
	bool project_scan_canceled = false;

	Button *_add_action_button(HBoxContainer *in_row, const String &in_label, Action in_action);
	void _build_path_row(VBoxContainer *in_parent);
	void _build_action_row(VBoxContainer *in_parent);
	void _build_class_tree(VBoxContainer *in_parent);
	void _build_description(VBoxContainer *in_parent);
	void _build_dialogs();
	void _build_forced_classes(VBoxContainer *in_parent);

	void _profile_action(int in_action_arg);
	void _ask_to_confirm(const String &in_question);
	void _action_confirm();
	void _save_profile();
	void _browse_export();
	void _clear_class_cache();
	void _hide_requested();

	void _restore_last_profile();
	void _set_profile_path(const String &in_path);
	bool _import_profile(const String &in_path);
	void _report_bad_profile(const String &in_file_name) const;
	void _export_profile(const String &in_path);

	void _update_edited_profile();
	void _add_build_options(TreeItem *in_root, int in_selected);
	void _fill_classes_from(TreeItem *in_parent, const String &in_class, const String &in_selected);
	void _class_list_item_selected();
	void _class_list_item_edited();
	void _class_list_item_collapsed(Object *in_item);
	void _force_detect_classes_changed(const String &in_text);

	[[nodiscard]] static String _get_class_cache_path();
	static DetectedFiles _load_class_cache(const String &in_path);
	[[nodiscard]] static bool _save_class_cache(const String &in_path, const DetectedFiles &in_files);
	// The cached entry if the file has not changed, and a fresh reading otherwise.
	static DetectedFile _inspect_file(const String &in_path, const DetectedFile *in_cached);
	void _find_files(EditorFileSystemDirectory *in_dir_arg, const DetectedFiles &in_cache, DetectedFiles &out_detected);
	static ProjectUsage _collect_usage(const DetectedFiles &in_files);
	static void _add_required_classes(HashSet<StringName> &io_classes);
	void _add_forced_classes(HashSet<StringName> &io_classes) const;
	// Adds everything the used classes depend on and inherit.
	static HashSet<StringName> _expand_used_classes(const HashSet<StringName> &in_classes);
	void _disable_unused_classes(const HashSet<StringName> &in_used);
	void _disable_unused_options(const ProjectUsage &in_usage);
	[[nodiscard]] bool _are_dependencies_disabled(EditorBuildProfile::BuildOption in_option) const;
	[[nodiscard]] bool _is_option_used(EditorBuildProfile::BuildOption in_option, const ProjectUsage &in_usage) const;
	void _detect_from_project();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	Ref<EditorBuildProfile> get_current_profile() { return edited; }

	static EditorBuildProfileManager *get_singleton() { return singleton; }
	EditorBuildProfileManager();
};
