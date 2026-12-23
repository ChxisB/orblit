/**************************************************************************/
/*  document_editor_container_modes.cpp                                   */

#include "core/object/callable_mp.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/center_container.h"
#include "scene/ui/tab_container.h"

// A tab that is no script, such as a help page, has no mode.
LogicModes::Mode DocumentEditorContainer::_get_tab_mode(const Control *in_tab) {
	if (Object::cast_to<GraphScriptEditor>(in_tab) != nullptr) {
		return MODE_VISUAL;
	}
	return Object::cast_to<ScriptEditorBase>(in_tab) != nullptr ? MODE_CODE : MODE_NONE;
}

Control *DocumentEditorContainer::_find_mode_tab(Mode in_mode) const {
	Control *last = Object::cast_to<Control>(ObjectRegistry::get_instance(last_mode_tab[in_mode]));
	if (last != nullptr && tab_container->get_tab_idx_from_control(last) >= 0) {
		return last;
	}
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (_get_tab_mode(tab_container->get_tab_control(i)) == in_mode) {
			return tab_container->get_tab_control(i);
		}
	}
	return nullptr;
}

bool DocumentEditorContainer::wants_mode_area(Mode in_selected, const Control *in_current) {
	if (in_current == nullptr) {
		return true;
	}
	const Mode shown = _get_tab_mode(in_current);
	return shown != MODE_NONE && shown != in_selected;
}

// The area offers to create or open a file. It never opens a dialog by itself, so the user chooses.
Control *DocumentEditorContainer::_make_mode_area() {
	CenterContainer *area = heap_new(CenterContainer);
	area->set_v_size_flags(SIZE_EXPAND_FILL);
	area->set_h_size_flags(SIZE_EXPAND_FILL);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", 12 * EDSCALE);
	area->add_child(column);

	mode_area_title = heap_new(Label);
	mode_area_title->set_theme_type_variation("HeaderSmall");
	mode_area_title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	column->add_child(mode_area_title);

	HBoxContainer *buttons = heap_new(HBoxContainer);
	buttons->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	column->add_child(buttons);

	mode_area_new = heap_new(Button);
	mode_area_new->set_text(TTRC("New Script..."));
	mode_area_new->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(FILE_MENU_NEW));
	buttons->add_child(mode_area_new);

	Button *open = heap_new(Button);
	open->set_text(TTRC("Open..."));
	open->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(FILE_MENU_OPEN));
	buttons->add_child(open);
	return area;
}

void DocumentEditorContainer::_update_mode_area() {
	if (mode_area == nullptr) {
		return;
	}
	const bool shown = wants_mode_area(mode_selected, tab_container->get_current_tab_control());
	mode_area->set_visible(shown);
	tab_container->set_visible(!shown);

	const bool code = mode_selected == MODE_CODE;
	mode_area_title->set_text(code ? TTR("No code file is open.") : TTR("No graph script is open."));
}

void DocumentEditorContainer::_register_text_file(const String &in_file) {
	if (EditorFileSystem::get_singleton() && textfile_extensions.has(in_file.get_extension())) {
		EditorFileSystem::get_singleton()->update_file(in_file);
	}
}

void DocumentEditorContainer::_code_files_created(const PackedStringArray &in_paths) {
	for (const String &path : in_paths) {
		_register_text_file(path);
		open_file(path);
	}
}

// One place changes the selected mode, so the area and the header never disagree with it.
void DocumentEditorContainer::_select_mode(Mode in_mode) {
	mode_selected = in_mode;
	_update_mode_area();
	if (mode_listener.is_valid()) {
		mode_listener.call();
	}
}

// The selection follows the tab the user goes to. A help page has no mode and leaves it as it was.
void DocumentEditorContainer::_follow_current_tab() {
	const Mode shown = _get_tab_mode(tab_container->get_current_tab_control());
	_select_mode(shown == MODE_NONE ? mode_selected : shown);
}

// A mode with no tab open shows its area, so the user can create a file or leave.
void DocumentEditorContainer::show_mode(Mode in_mode) {
	if (in_mode == MODE_NONE) {
		return;
	}
	Control *tab = _find_mode_tab(in_mode);
	if (tab != nullptr) {
		tab_container->set_current_tab(tab_container->get_tab_idx_from_control(tab));
	}
	_select_mode(in_mode);
}
