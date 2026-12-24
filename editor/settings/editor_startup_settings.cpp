/**************************************************************************/
/*  editor_startup_settings.cpp                                           */

#include "editor/settings/editor_startup_settings.h"

#include "core/input/input.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/file_dialog.h"

float get_editor_display_scale() {
	static const float FIXED_SCALES[] = { 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };
	const int choice = GET_EDITOR_SETTING("interface/editor/appearance/display_scale");
	if (choice == 0) {
		return EditorSettings::get_auto_display_scale();
	}
	if (choice >= 1 && choice <= 6) {
		return FIXED_SCALES[choice - 1];
	}
	return GET_EDITOR_SETTING("interface/editor/appearance/custom_display_scale");
}

void apply_editor_input_buffering() {
	Input *input = Input::get_singleton();
	input->set_agile_input_event_flushing(GET_EDITOR_SETTING("input/buffering/agile_event_flushing"));
	input->set_use_accumulated_input(GET_EDITOR_SETTING("input/buffering/use_accumulated_input"));
}

void apply_editor_dialog_defaults() {
	FileDialog::set_default_show_hidden_files(GET_EDITOR_SETTING("filesystem/file_dialog/show_hidden_files"));
	FileDialog::set_default_display_mode(GET_EDITOR_SETTING("filesystem/file_dialog/display_mode"));

	// Zero means automatic, which register_scene sets from the display system.
	const int swap_cancel_ok = GET_EDITOR_SETTING("interface/editor/appearance/accept_dialog_cancel_ok_buttons");
	if (swap_cancel_ok != 0) {
		AcceptDialog::set_swap_cancel_ok(swap_cancel_ok == 2);
	}

	const int layout_direction = GET_EDITOR_SETTING("interface/editor/localization/ui_layout_direction");
	Control::set_root_layout_direction(layout_direction);
	Window::set_root_layout_direction(layout_direction);
}
