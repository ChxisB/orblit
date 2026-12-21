/**************************************************************************/
/*  editor_node_android.cpp                                               */

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_template_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

namespace {

const String TEMPLATE_INSTALLED_MESSAGE = TTRC("The Android build template is already installed.");
const String TEMPLATE_REMOVE_MESSAGE = TTRC("Remove the \"%s\" directory manually, or enable automatic deletion in the Editor Settings (Export > Android > Build > Automatically Delete Build Directory) before attempting this operation again.");
const String TEMPLATE_INSTALL_MESSAGE = TTRC("This will set up your project for gradle Android builds by installing the source template to \"%s\".\nNote that in order to make gradle builds instead of using pre-built APKs, the \"Use Gradle Build\" option should be enabled in the Android export preset.");

bool is_gradle_android_preset(const Ref<EditorExportPreset> &in_preset) {
	return in_preset->get_platform()->get_class_name() == "EditorExportPlatformAndroid" && bool(in_preset->get("gradle_build/use_gradle_build"));
}

// A preset that points at a source template or another build folder than the default one is set up by hand.
bool has_custom_gradle_setup(const Ref<EditorExportPreset> &in_preset) {
	const String source_template = in_preset->get("gradle_build/android_source_template");
	const String build_directory = in_preset->get("gradle_build/gradle_build_directory");
	return !source_template.is_empty() || (!build_directory.is_empty() && build_directory != "res://android");
}

} //namespace

void EditorNode::_android_build_source_selected(const String &in_file) {
	export_template_manager->install_android_template_from_file(in_file, android_export_preset);
}

void EditorNode::_android_export_preset_selected(int in_index) {
	if (in_index >= 0) {
		android_export_preset = EditorExport::get_singleton()->get_export_preset(choose_android_export_profile->get_item_id(in_index));
	} else {
		android_export_preset.unref();
	}
	const String target = export_template_manager->get_android_build_directory(android_export_preset);
	install_android_build_template_message->set_text(vformat(TTR(TEMPLATE_INSTALL_MESSAGE), target));
}

void EditorNode::_android_install_build_template() {
	gradle_build_manage_templates->hide();
	file_android_build_source->popup_centered_ratio();
}

void EditorNode::_android_explore_build_templates() {
	const String build_directory = export_template_manager->get_android_build_directory(android_export_preset);
	OS::get_singleton()->shell_show_in_file_manager(ProjectSettings::get_singleton()->globalize_path(build_directory.get_base_dir()), true);
}

void EditorNode::_android_remove_build_templates(bool in_prompt_for_removal) {
	String text = TEMPLATE_INSTALLED_MESSAGE;
	if (in_prompt_for_removal) {
		text += "\n" + vformat(TTR(TEMPLATE_REMOVE_MESSAGE), export_template_manager->get_android_build_directory(android_export_preset));
	}
	remove_android_build_template->set_text(text);
	remove_android_build_template->popup_centered_clamped(Size2(600, 200) * EDSCALE, 0.7);
}

void EditorNode::_setup_android_build(bool in_confirmed) {
	if (in_confirmed) {
		setup_android_build_template(android_export_preset, in_confirmed);
		return;
	}

	// The choice lists every gradle Android preset, so the user can pick which one gets the template.
	EditorExport *registry = EditorExport::get_singleton();
	bool any_custom = false;
	choose_android_export_profile->clear();
	for (int i = 0; i < registry->get_export_preset_count(); i++) {
		const Ref<EditorExportPreset> preset = registry->get_export_preset(i);
		if (is_gradle_android_preset(preset)) {
			choose_android_export_profile->add_item(preset->get_name(), i);
			any_custom = has_custom_gradle_setup(preset) || any_custom;
		}
	}
	const int choices = choose_android_export_profile->get_item_count();
	_android_export_preset_selected(choices >= 1 ? 0 : -1);

	// With several presets and at least one custom setup, the user has to say which one to use.
	choose_android_export_profile->set_visible(choices > 1 && any_custom);
	if (choices > 1 && any_custom) {
		install_android_build_template->popup_centered();
	} else {
		setup_android_build_template(android_export_preset, in_confirmed);
	}
}

Error EditorNode::setup_android_build_template(const Ref<EditorExportPreset> &in_preset, bool in_confirmed) {
	android_export_preset = in_preset;
	if (!export_template_manager->is_android_template_installed(in_preset)) {
		if (!export_template_manager->can_install_android_template(in_preset)) {
			gradle_build_manage_templates->popup_centered();
		} else if (in_confirmed) {
			return export_template_manager->install_android_template(in_preset);
		} else {
			install_android_build_template->popup_centered();
		}
		return ERR_UNCONFIGURED;
	}

	if (export_template_manager->is_android_build_version_valid(in_preset)) {
		// The setup is fine, so the user may want to remove it and start again.
		if (!in_confirmed) {
			_android_remove_build_templates(false);
		}
		return OK;
	}

	// The installed folder no longer fits, for example after an editor upgrade. The editor deletes it when the
	// setting allows. Otherwise, or when deleting fails, the user is asked to delete it.
	if (bool(GET_EDITOR_SETTING("export/android/build/automatically_delete_build_directory"))) {
		if (!in_confirmed) {
			install_android_build_template->popup_centered();
			return ERR_UNCONFIGURED;
		}
		if (export_template_manager->delete_android_build_directory(android_export_preset) == OK) {
			return setup_android_build_template(android_export_preset, in_confirmed);
		}
	}
	_android_remove_build_templates(true);
	return ERR_UNCONFIGURED;
}
