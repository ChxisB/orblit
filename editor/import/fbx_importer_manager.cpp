/**************************************************************************/
/*  fbx_importer_manager.cpp                                              */

#include "fbx_importer_manager.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/link_button.h"

void FBXImporterManager::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			fbx_path_browse->set_button_icon(get_editor_theme_icon(CACHED_NAME("FileBrowse")));
		} break;

		case NOTIFICATION_START: {
			connect(SCENE_NAME(confirmed), member_callable(this, &FBXImporterManager::_path_confirmed));
		} break;
	}
}

void FBXImporterManager::show_dialog(bool in_exclusive) {
	String fbx2gltf_path = GET_EDITOR_SETTING("filesystem/import/fbx/fbx2gltf_path");
	fbx_path->set_text(fbx2gltf_path);
	_validate_path(fbx2gltf_path);

	// If exclusive, we're importing a FBX file, there's no exit.
	is_importing = in_exclusive;
	set_flag(Window::FLAG_BORDERLESS, in_exclusive); // Avoid closing accidentally.
	set_close_on_escape(!in_exclusive);

	if (is_importing) {
		get_cancel_button()->set_text(TTR("Disable FBX2glTF & Restart"));
		get_cancel_button()->set_tooltip_text(TTR("Canceling this dialog will disable the FBX2glTF importer and use the ufbx importer.\nYou can re-enable FBX2glTF in the Project Settings under Filesystem > Import > FBX > Enabled.\n\nThe editor will restart as importers are registered when the editor starts."));
	} else {
		get_cancel_button()->set_text(TTR("Cancel"));
		get_cancel_button()->set_tooltip_text("");
	}

	popup_centered();
}

void FBXImporterManager::_validate_path(const String &in_path) {
	String error;
	bool success = false;

	if (in_path == "") {
		error = TTR("Path to FBX2glTF executable is empty.");
	} else if (!FileAccess::exists(in_path)) {
		error = TTR("Path to FBX2glTF executable is invalid.");
	} else {
		List<String> args;
		args.push_back("--version");
		int exitcode;
		Error err = OS::get_singleton()->execute(in_path, args, nullptr, &exitcode);

		if (err == OK && exitcode == 0) {
			success = true;
		} else {
			error = TTR("Error executing this file (wrong version or architecture).");
		}
	}

	if (success) {
		path_status->set_text(TTR("FBX2glTF executable is valid."));
		path_status->add_theme_color_override(SCENE_NAME(font_color), path_status->get_theme_color(CACHED_NAME("success_color"), EditorStringName(Editor)));
		get_ok_button()->set_disabled(false);
	} else {
		path_status->set_text(error);
		path_status->add_theme_color_override(SCENE_NAME(font_color), path_status->get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
		get_ok_button()->set_disabled(true);
	}
}

void FBXImporterManager::_select_file(const String &in_path) {
	fbx_path->set_text(in_path);
	_validate_path(in_path);
}

void FBXImporterManager::_path_confirmed() {
	String path = fbx_path->get_text();
	EditorSettings::get_singleton()->set("filesystem/import/fbx/fbx2gltf_path", path);
	EditorSettings::get_singleton()->save();
}

void FBXImporterManager::_cancel_setup() {
	if (!is_importing) {
		return; // No worry.
	}
	// No escape.
	ProjectSettings::get_singleton()->set("filesystem/import/fbx2gltf/enabled", false);
	ProjectSettings::get_singleton()->save();
	EditorNode::get_singleton()->save_all_scenes();
	EditorNode::get_singleton()->restart_editor();
}

void FBXImporterManager::_browse_install() {
	if (fbx_path->get_text() != String()) {
		browse_dialog->set_current_file(fbx_path->get_text());
	}

	browse_dialog->popup_centered_ratio();
}

FBXImporterManager *FBXImporterManager::singleton = nullptr;

FBXImporterManager::FBXImporterManager() {
	singleton = this;

	set_title(TTR("Configure FBX Importer"));

	VBoxContainer *vb = heap_new(VBoxContainer);
	vb->add_child(heap_new(Label(TTR("FBX2glTF is required for importing FBX files if using FBX2glTF.\nAlternatively, you can use ufbx by disabling FBX2glTF.\nPlease download the necessary tool and provide a valid path to the binary:"))));
	LinkButton *lb = heap_new(LinkButton);
	lb->set_text(TTR("Click this link to download FBX2glTF"));
	lb->set_uri("https://github.com/facebookincubator/FBX2glTF/releases");
	vb->add_child(lb);

	HBoxContainer *hb = heap_new(HBoxContainer);

	fbx_path = heap_new(LineEdit);
	fbx_path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	fbx_path->set_accessibility_name(TTRC("Path"));
	hb->add_child(fbx_path);
	fbx_path_browse = heap_new(Button);
	fbx_path_browse->set_text(TTR("Browse"));
	fbx_path_browse->connect(SCENE_NAME(pressed), member_callable(this, &FBXImporterManager::_browse_install));
	hb->add_child(fbx_path_browse);
	hb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	hb->set_custom_minimum_size(Size2(400 * EDSCALE, 0));

	vb->add_child(hb);

	path_status = heap_new(Label);
	path_status->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	vb->add_child(path_status);

	add_child(vb);

	fbx_path->connect(SCENE_NAME(text_changed), member_callable(this, &FBXImporterManager::_validate_path));

	get_ok_button()->set_text(TTR("Confirm Path"));
	get_cancel_button()->connect(SCENE_NAME(pressed), member_callable(this, &FBXImporterManager::_cancel_setup));

	browse_dialog = heap_new(EditorFileDialog);
	browse_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	browse_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
#ifdef WINDOWS_ENABLED
	browse_dialog->add_filter("*.exe");
#endif

	browse_dialog->connect("file_selected", member_callable(this, &FBXImporterManager::_select_file));

	add_child(browse_dialog);
}
