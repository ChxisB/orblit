/**************************************************************************/
/*  editor_build_profile_manager.cpp                                      */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_build_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/separator.h"

EditorBuildProfileManager *EditorBuildProfileManager::singleton = nullptr;

namespace {

EditorFileDialog *add_build_profile_dialog(Entity *in_owner, EditorFileDialog::FileMode in_mode, const String &in_title) {
	EditorFileDialog *dialog = heap_new(EditorFileDialog);
	in_owner->add_child(dialog);
	dialog->set_file_mode(in_mode);
	dialog->add_filter("*.gdbuild,*.build", TTRC("Engine Compilation Profile"));
	dialog->set_title(in_title);
	dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	return dialog;
}

} // namespace

void EditorBuildProfileManager::_notification(int in_what) {
	if (in_what == NOTIFICATION_START) {
		_restore_last_profile();
	} else if (in_what == NOTIFICATION_TRANSLATION_CHANGED) {
		// The help box may hold translated text of its own.
		_class_list_item_selected();
	}
}

void EditorBuildProfileManager::_restore_last_profile() {
	const String last_file = EditorSettings::get_singleton()->get_project_metadata("build_profile", "last_file_path", "");
	// Keep the path of a profile that does not load, so that the user can repair or recreate it.
	if (!last_file.is_empty() && !_import_profile(last_file)) {
		_set_profile_path(last_file);
	}
	if (edited.is_null()) {
		edited.instantiate();
		_update_edited_profile();
	}
}

void EditorBuildProfileManager::_profile_action(int in_action_arg) {
	last_action = Action(in_action_arg);

	switch (last_action) {
		case ACTION_NEW: {
			_ask_to_confirm(TTRC("Unset the current profile?"));
		} break;
		case ACTION_RESET: {
			_ask_to_confirm(TTRC("Reset the edited profile?"));
		} break;
		case ACTION_LOAD: {
			import_profile->popup_file_dialog();
		} break;
		case ACTION_SAVE: {
			_save_profile();
		} break;
		case ACTION_SAVE_AS: {
			_browse_export();
		} break;
		case ACTION_DETECT: {
			_ask_to_confirm(TTR("This will scan all files in the current project to detect used classes.\nNote that the first scan may take a while, specially in larger projects."));
		} break;
		case ACTION_CLEAR_CACHE: {
			_ask_to_confirm(TTRC("Clear cache of used classes per file? This will make it so that those files will need to be re-scanned, but it can also help fix problems related to outdated caching."));
		} break;
		case ACTION_MAX: {
		} break;
	}
}

void EditorBuildProfileManager::_ask_to_confirm(const String &in_question) {
	confirm_dialog->set_text(in_question);
	confirm_dialog->popup_centered();
}

void EditorBuildProfileManager::_action_confirm() {
	switch (last_action) {
		case ACTION_NEW: {
			_set_profile_path("");
			[[fallthrough]];
		}
		case ACTION_RESET: {
			edited.instantiate();
			_update_edited_profile();
		} break;
		case ACTION_DETECT: {
			_detect_from_project();
			_update_edited_profile();
		} break;
		case ACTION_CLEAR_CACHE: {
			_clear_class_cache();
		} break;
		default: {
		} break;
	}
}

void EditorBuildProfileManager::_save_profile() {
	// Without a file to write back to, saving means choosing one.
	if (profile_path.is_empty() || !FileAccess::exists(profile_path)) {
		_browse_export();
		return;
	}
	if (edited->save_to_file(profile_path) != OK) {
		EditorNode::get_singleton()->show_warning(TTRC("File saving failed."));
	}
}

void EditorBuildProfileManager::_browse_export() {
	export_profile->popup_file_dialog();
	export_profile->set_current_file(profile_path);
}

String EditorBuildProfileManager::_get_class_cache_path() {
	return EditorPaths::get_singleton()->get_project_settings_dir().path_join("used_class_cache");
}

void EditorBuildProfileManager::_clear_class_cache() {
	const String cache_path = _get_class_cache_path();
	if (DirAccess::remove_absolute(cache_path) != OK) {
		RETURN_AFTER_ERROR_MSG(vformat("Cannot remove cache file: '%s'.", cache_path));
	}
	profile_actions[ACTION_CLEAR_CACHE]->set_disabled(true);
}

void EditorBuildProfileManager::_hide_requested() {
	_cancel_pressed(); // From AcceptDialog.
}

void EditorBuildProfileManager::_set_profile_path(const String &in_path) {
	profile_label->set_text(in_path.is_empty() ? TTR("[Unsaved Profile]") : ProjectSettings::get_singleton()->localize_path(in_path));
	profile_path = in_path;
	profile_actions[ACTION_NEW]->set_disabled(in_path.is_empty());
	EditorSettings::get_singleton()->set_project_metadata("build_profile", "last_file_path", in_path);
}

bool EditorBuildProfileManager::_import_profile(const String &in_path) {
	Ref<EditorBuildProfile> profile;
	profile.instantiate();
	if (profile->load_from_file(in_path) != OK) {
		_report_bad_profile(in_path.get_file());
		return false;
	}

	_set_profile_path(in_path);
	edited = profile;
	_update_edited_profile();
	return true;
}

void EditorBuildProfileManager::_report_bad_profile(const String &in_file_name) const {
	// The dialog is still hidden when the last profile is restored at startup. A popup would be out of place.
	if (is_visible()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("File '%s' format is invalid, import aborted."), in_file_name));
		return;
	}
	EditorToaster::get_singleton()->popup_str(vformat(TTR("Can't load build profile. File '%s' is invalid."), in_file_name), EditorToaster::SEVERITY_ERROR);
}

void EditorBuildProfileManager::_export_profile(const String &in_path) {
	RETURN_IF(edited.is_null());
	if (edited->save_to_file(in_path) != OK) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Error saving profile to path: '%s'."), in_path));
		return;
	}
	_set_profile_path(in_path);
}

void EditorBuildProfileManager::_update_edited_profile() {
	// Remember the selection across the rebuild.
	String selected_class;
	int selected_option = -1;
	if (class_list->get_selected()) {
		const Variant item_meta = class_list->get_selected()->get_metadata(0);
		if (item_meta.is_string()) {
			selected_class = item_meta;
		} else if (item_meta.get_type() == Variant::INT) {
			selected_option = item_meta;
		}
	}

	class_list->clear();
	updating_build_options = true;

	TreeItem *root = class_list->create_item();
	_add_build_options(root, selected_option);

	TreeItem *classes = class_list->create_item(root);
	classes->set_text(0, TTRC("Nodes and Classes:"));
	_fill_classes_from(classes, "Entity", selected_class);
	_fill_classes_from(classes, "Resource", selected_class);

	force_detect_classes->set_text(edited->get_force_detect_classes());

	updating_build_options = false;
	_class_list_item_selected();
}

void EditorBuildProfileManager::_add_build_options(TreeItem *in_root, int in_selected) {
	TreeItem *categories[EditorBuildProfile::BUILD_OPTION_CATEGORY_MAX];
	for (int category = 0; category < EditorBuildProfile::BUILD_OPTION_CATEGORY_MAX; category++) {
		categories[category] = class_list->create_item(in_root);
		categories[category]->set_text(0, EditorBuildProfile::get_build_option_category_name(EditorBuildProfile::BuildOptionCategory(category)));
	}

	for (int index = 0; index < EditorBuildProfile::BUILD_OPTION_MAX; index++) {
		const EditorBuildProfile::BuildOption option = EditorBuildProfile::BuildOption(index);
		TreeItem *item = class_list->create_item(categories[EditorBuildProfile::get_build_option_category(option)]);
		item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		item->set_text(0, EditorBuildProfile::get_build_option_name(option));
		item->set_selectable(0, true);
		item->set_editable(0, true);
		item->set_metadata(0, index);
		if (!edited->is_build_option_disabled(option)) {
			item->set_checked(0, true);
		}
		if (index == in_selected) {
			item->select(0);
		}
	}
}

void EditorBuildProfileManager::_fill_classes_from(TreeItem *in_parent, const String &in_class, const String &in_selected) {
	TreeItem *item = class_list->create_item(in_parent);
	item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	item->set_icon(0, EditorNode::get_singleton()->get_class_icon(in_class));

	const bool disabled = edited->is_class_disabled(in_class);
	if (disabled) {
		item->set_custom_color(0, class_list->get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	}

	item->set_text(0, in_class);
	item->set_editable(0, true);
	item->set_selectable(0, true);
	item->set_metadata(0, in_class);
	item->set_collapsed(edited->is_item_collapsed(in_class));
	if (in_class == in_selected) {
		item->select(0);
	}

	// A class that is off takes its subclasses with it, so they are not listed.
	if (disabled) {
		return;
	}
	item->set_checked(0, true);

	List<StringName> subclasses;
	ClassRegistry::get_direct_inheriters_from_class(in_class, &subclasses);
	subclasses.sort_custom<StringName::AlphCompare>();
	for (const StringName &subclass : subclasses) {
		if (ClassRegistry::get_api_type(subclass) == ClassRegistry::API_CORE) {
			_fill_classes_from(item, subclass, in_selected);
		}
	}
}

void EditorBuildProfileManager::_class_list_item_selected() {
	TreeItem *item = updating_build_options ? nullptr : class_list->get_selected();
	if (!item) {
		return;
	}

	const Variant item_meta = item->get_metadata(0);
	if (item_meta.is_string()) {
		description_bit->parse_symbol("class|" + item_meta.operator String() + "|");
		return;
	}
	if (item_meta.get_type() != Variant::INT) {
		return;
	}
	const String description = EditorBuildProfile::get_build_option_description(EditorBuildProfile::BuildOption(int(item_meta)));
	description_bit->set_custom_text(TTR(item->get_text(0)), String(), TTR(description));
}

void EditorBuildProfileManager::_class_list_item_edited() {
	TreeItem *item = updating_build_options ? nullptr : class_list->get_edited();
	if (!item) {
		return;
	}

	const bool checked = item->is_checked(0);
	const Variant item_meta = item->get_metadata(0);
	if (item_meta.is_string()) {
		edited->set_disable_class(String(item_meta), !checked);
		// Turning a class off or on changes which rows exist.
		_update_edited_profile();
	} else if (item_meta.get_type() == Variant::INT) {
		edited->set_disable_build_option(EditorBuildProfile::BuildOption(int(item_meta)), !checked);
	}
}

void EditorBuildProfileManager::_class_list_item_collapsed(Object *in_item) {
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	if (updating_build_options || !item) {
		return;
	}

	const Variant item_meta = item->get_metadata(0);
	if (item_meta.is_string()) {
		edited->set_item_collapsed(String(item_meta), item->is_collapsed());
	}
}

void EditorBuildProfileManager::_force_detect_classes_changed(const String &in_text) {
	if (updating_build_options) {
		return;
	}
	edited->set_force_detect_classes(force_detect_classes->get_text());
}

void EditorBuildProfileManager::register_members() {
	ClassRegistry::bind_method("_update_selected_profile", &EditorBuildProfileManager::_update_edited_profile);
}

Button *EditorBuildProfileManager::_add_action_button(HBoxContainer *in_row, const String &in_label, Action in_action) {
	Button *button = heap_new(Button(in_label));
	in_row->add_child(button);
	button->connect(SCENE_NAME(pressed), member_callable(this, &EditorBuildProfileManager::_profile_action).bind(int(in_action)));
	profile_actions[in_action] = button;
	return button;
}

void EditorBuildProfileManager::_build_path_row(VBoxContainer *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);

	profile_label = heap_new(Label);
	row->add_child(profile_label);
	profile_label->set_text(TTR("[Unsaved Profile]"));
	profile_label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	profile_label->set_accessibility_name(TTRC("Profile Path"));
	profile_label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	profile_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	// There is nothing to unset until a profile has a path.
	_add_action_button(row, TTRC("New/Unset"), ACTION_NEW)->set_disabled(true);
	_add_action_button(row, TTRC("Load"), ACTION_LOAD);
	_add_action_button(row, TTRC("Save"), ACTION_SAVE);
	_add_action_button(row, TTRC("Save As"), ACTION_SAVE_AS);

	in_parent->add_margin_child(TTRC("Profile:"), row);
}

void EditorBuildProfileManager::_build_action_row(VBoxContainer *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	_add_action_button(row, TTRC("Reset to Defaults"), ACTION_RESET);
	_add_action_button(row, TTRC("Detect from Project"), ACTION_DETECT);
	row->add_spacer();
	_add_action_button(row, TTRC("Clear Cache"), ACTION_CLEAR_CACHE)->set_disabled(!FileAccess::exists(_get_class_cache_path()));
	in_parent->add_margin_child(TTRC("Actions:"), row);
}

void EditorBuildProfileManager::_build_class_tree(VBoxContainer *in_parent) {
	class_list = heap_new(Tree);
	class_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	class_list->set_hide_root(true);
	class_list->set_edit_checkbox_cell_only_when_checkbox_is_pressed(true);
	class_list->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	class_list->connect("cell_selected", member_callable(this, &EditorBuildProfileManager::_class_list_item_selected));
	// Deferred, because the handler rebuilds the tree that sent the signal.
	class_list->connect("item_edited", member_callable(this, &EditorBuildProfileManager::_class_list_item_edited), CONNECT_DEFERRED);
	class_list->connect("item_collapsed", member_callable(this, &EditorBuildProfileManager::_class_list_item_collapsed));

	MarginContainer *margin = in_parent->add_margin_child(TTRC("Configure Engine Compilation Profile:"), class_list, true);
	margin->set_theme_type_variation("NoBorderHorizontalWindow");
	margin->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}

void EditorBuildProfileManager::_build_description(VBoxContainer *in_parent) {
	description_bit = heap_new(EditorHelpBit);
	description_bit->set_content_height_limits(80 * EDSCALE, 80 * EDSCALE);
	description_bit->connect("request_hide", member_callable(this, &EditorBuildProfileManager::_hide_requested));
	in_parent->add_margin_child(TTRC("Description:"), description_bit, false);
}

void EditorBuildProfileManager::_build_dialogs() {
	confirm_dialog = heap_new(ConfirmationDialog);
	confirm_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(confirm_dialog);
	confirm_dialog->set_title(TTRC("Please Confirm:"));
	confirm_dialog->set_autowrap(true);
	confirm_dialog->set_min_size(Size2i(420 * EDSCALE, 0));
	confirm_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorBuildProfileManager::_action_confirm));

	import_profile = add_build_profile_dialog(this, EditorFileDialog::FILE_MODE_OPEN_FILE, TTRC("Load Profile"));
	import_profile->connect("file_selected", member_callable(this, &EditorBuildProfileManager::_import_profile));
	export_profile = add_build_profile_dialog(this, EditorFileDialog::FILE_MODE_SAVE_FILE, TTRC("Export Profile"));
	export_profile->connect("file_selected", member_callable(this, &EditorBuildProfileManager::_export_profile));
}

void EditorBuildProfileManager::_build_forced_classes(VBoxContainer *in_parent) {
	force_detect_classes = heap_new(LineEdit);
	force_detect_classes->set_accessibility_name(TTRC("Forced Classes on Detect:"));
	in_parent->add_margin_child(TTRC("Forced Classes on Detect:"), force_detect_classes);
	force_detect_classes->connect(SCENE_NAME(text_changed), member_callable(this, &EditorBuildProfileManager::_force_detect_classes_changed));
}

EditorBuildProfileManager::EditorBuildProfileManager() {
	VBoxContainer *main_box = heap_new(VBoxContainer);
	add_child(main_box);

	_build_path_row(main_box);
	main_box->add_child(heap_new(HSeparator));
	_build_action_row(main_box);
	_build_class_tree(main_box);
	_build_description(main_box);
	_build_dialogs();
	_build_forced_classes(main_box);

	set_title(TTRC("Edit Compilation Configuration Profile"));
	singleton = this;
}
