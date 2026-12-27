/**************************************************************************/
/*  editor_audio_buses.cpp                                                */

#include "editor_audio_buses.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/audio/audio_bus_actions.h"
#include "editor/audio/audio_bus_drop.h"
#include "editor/audio/editor_audio_bus.h"
#include "editor/audio/editor_audio_signal_map.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/scene_string_names.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/separator.h"

static const char *AUDIO_BUS_DEFAULT_PATH = "res://default_bus_layout.ores";

EditorAudioBuses *EditorAudioBuses::register_editor() {
	EditorAudioBuses *dock = heap_new(EditorAudioBuses);
	EditorDockManager::get_singleton()->add_dock(dock);
	return dock;
}

EditorAudioBuses::EditorAudioBuses() {
	set_name(TTRC("Audio"));
	set_icon_name("AudioStreamPlayer");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_audio_bottom_panel", TTRC("Toggle Audio Dock"), KeyModifierMask::ALT | Key::A));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_ALL);
	set_custom_minimum_size(Vector2(150, 150) * EDSCALE);

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	edited_path = GET_PROJECT_SETTING("audio/buses/default_bus_layout");

	_build_toolbar(column);
	_build_bus_area(column);
	_build_save_timer(column);
	set_v_size_flags(SIZE_EXPAND_FILL);
	_build_file_dialog();
	_connect_sources();
}

void EditorAudioBuses::_build_toolbar(VBoxContainer *in_column) {
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	in_column->add_child(toolbar);

	add = _build_tool_button(toolbar, TTRC("Add Bus"), TTRC("Add a new Audio Bus to this layout."), member_callable(this, &EditorAudioBuses::_add_bus));
	add->set_theme_type_variation("DockPrimaryButton");
	const Callable menu_option = member_callable(this, &EditorAudioBuses::_menu_option);
	save = _build_tool_button(toolbar, TTRC("Save Layout"), TTRC("Save these buses to a layout file."), menu_option.bind((int)MenuOption::SAVE_AS));
	load = _build_tool_button(toolbar, TTRC("Load"), TTRC("Open a saved bus layout."), menu_option.bind((int)MenuOption::LOAD));

	toolbar->add_child(heap_new(VSeparator));
	_build_layout_row(toolbar);
}

Button *EditorAudioBuses::_build_tool_button(HBoxContainer *in_row, const String &in_text, const String &in_tooltip, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_text(in_text);
	button->set_tooltip_text(in_tooltip);
	button->connect(SCENE_NAME(pressed), in_pressed);
	in_row->add_child(button);
	return button;
}

void EditorAudioBuses::_build_layout_row(HBoxContainer *in_row) {
	in_row->add_child(heap_new(Label(TTRC("Layout:"))));

	file = heap_new(Label);
	file->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	file->set_mouse_filter(MOUSE_FILTER_PASS);
	file->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	file->set_h_size_flags(SIZE_EXPAND_FILL);
	in_row->add_child(file);

	menu = heap_new(MenuButton);
	PopupMenu *entries = menu->get_popup();
	entries->add_item(TTRC("New Layout..."), (int)MenuOption::CREATE);
	entries->add_item(TTRC("Load..."), (int)MenuOption::LOAD);
	entries->add_item(TTRC("Load Default Layout"), (int)MenuOption::LOAD_DEFAULT);
	entries->add_item(TTRC("Save As..."), (int)MenuOption::SAVE_AS);
	in_row->add_child(menu);
	entries->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorAudioBuses::_menu_option));
}

void EditorAudioBuses::_build_bus_area(VBoxContainer *in_column) {
	bus_mc = heap_new(MarginContainer);
	bus_mc->set_theme_type_variation("NoBorderPanel");
	bus_mc->set_v_size_flags(SIZE_EXPAND_FILL);
	in_column->add_child(bus_mc);

	bus_scroll = heap_new(ScrollContainer);
	bus_scroll->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	bus_scroll->set_custom_minimum_size(Size2(0, 40 * EDSCALE));
	bus_mc->add_child(bus_scroll);

	signal_map = heap_new(EditorAudioSignalMap);
	signal_map->set_h_size_flags(SIZE_EXPAND_FILL);
	signal_map->set_v_size_flags(SIZE_EXPAND_FILL);
	bus_scroll->add_child(signal_map);

	Label *hint = heap_new(Label(TTRC("Drag the dot on a bus onto another bus to change where it goes.")));
	hint->set_theme_type_variation("DockNote");
	hint->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	in_column->add_child(hint);
}

void EditorAudioBuses::_build_save_timer(VBoxContainer *in_column) {
	save_timer = heap_new(Timer);
	save_timer->set_wait_time(0.8);
	save_timer->set_one_shot(true);
	in_column->add_child(save_timer);
	save_timer->connect("timeout", member_callable(this, &EditorAudioBuses::_server_save));
}

void EditorAudioBuses::_build_file_dialog() {
	file_dialog = heap_new(EditorFileDialog);
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("AudioBusLayout", &extensions);
	for (const String &extension : extensions) {
		file_dialog->add_filter("*." + extension, TTR("Audio Bus Layout"));
	}
	add_child(file_dialog);
	file_dialog->connect("file_selected", member_callable(this, &EditorAudioBuses::_file_dialog_callback));
}

void EditorAudioBuses::_connect_sources() {
	AudioSystem *audio = AudioSystem::get_singleton();
	audio->connect("bus_layout_changed", member_callable(this, &EditorAudioBuses::_rebuild_buses));
	audio->connect("bus_renamed", member_callable(this, &EditorAudioBuses::_bus_renamed));
	FileSystemDock *files = FileSystemDock::get_singleton();
	files->connect("files_moved", member_callable(this, &EditorAudioBuses::_file_moved));
	files->connect("file_removed", member_callable(this, &EditorAudioBuses::_file_removed));
}

void EditorAudioBuses::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;

		case NOTIFICATION_START: {
			_rebuild_buses();
		} break;

		case NOTIFICATION_DRAG_END: {
			_remove_drop_end();
		} break;

		case NOTIFICATION_FRAME: {
			_save_if_edited();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage()) {
				_update_file_label();
			}
			set_frame_enabled(is_visible_in_stage());
		} break;
	}
}

void EditorAudioBuses::_apply_theme() {
	menu->set_button_icon(get_editor_theme_icon("GuiTabMenuHl"));
	PopupMenu *entries = menu->get_popup();
	entries->set_item_icon((int)MenuOption::CREATE, get_editor_theme_icon("New"));
	entries->set_item_icon((int)MenuOption::LOAD, get_editor_theme_icon("Load"));
	entries->set_item_icon((int)MenuOption::SAVE_AS, get_editor_theme_icon("Save"));

	bus_scroll->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")));
	if (is_visible_in_stage()) {
		_update_file_label_size();
	}
	add->set_button_icon(get_editor_theme_icon("Add"));
	save->set_button_icon(get_editor_theme_icon("Save"));
	load->set_button_icon(get_editor_theme_icon("Load"));
}

// Changes from the inspector reach the layout file through the edited flags.
void EditorAudioBuses::_save_if_edited() {
	AudioSystem *audio = AudioSystem::get_singleton();
	bool edited = audio->is_edited();
	for (int bus = 0; bus < audio->get_bus_count(); bus++) {
		for (int i = 0; i < audio->get_bus_effect_count(bus); i++) {
			Ref<AudioEffect> effect = audio->get_bus_effect(bus, i);
			if (effect->is_edited()) {
				edited = true;
				effect->set_edited(false);
			}
		}
	}

	if (edited) {
		audio->set_edited(false);
		save_timer->start();
	}
}

void EditorAudioBuses::_update_file_label() {
	const String filename = ResourceUID::ensure_path(edited_path).get_file();
	file->set_text(filename);
	file->set_tooltip_text(filename);

	if (is_visible_in_stage()) {
		_update_file_label_size();
	}
}

void EditorAudioBuses::_update_file_label_size() {
	const int width = file->get_minimum_size().x + file->get_character_bounds(0).size.x;
	file->set_custom_minimum_size(Size2(width, 0));
}

void EditorAudioBuses::_remove_drop_end() {
	if (drop_end) {
		signal_map->remove_child(drop_end);
		drop_end->queue_destroy();
		drop_end = nullptr;
	}
}

void EditorAudioBuses::_rebuild_buses() {
	for (int i = signal_map->get_child_count() - 1; i >= 0; i--) {
		EditorAudioBus *strip = Object::cast_to<EditorAudioBus>(signal_map->get_child(i));
		if (strip) {
			signal_map->remove_child(strip);
			strip->queue_destroy();
		}
	}
	_remove_drop_end();

	// Deferred, because the requests free the strip that sends them.
	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
		EditorAudioBus *strip = heap_new(EditorAudioBus(this, i == 0));
		signal_map->add_child(strip);
		strip->connect("delete_request", member_callable(this, &EditorAudioBuses::_delete_bus).bind(strip), CONNECT_DEFERRED);
		strip->connect("duplicate_request", member_callable(this, &EditorAudioBuses::_duplicate_bus), CONNECT_DEFERRED);
		strip->connect("vol_reset_request", member_callable(this, &EditorAudioBuses::_reset_bus_volume).bind(strip), CONNECT_DEFERRED);
		strip->connect("drop_end_request", member_callable(this, &EditorAudioBuses::_request_drop_end));
		strip->connect("dropped", member_callable(this, &EditorAudioBuses::_drop_at_index), CONNECT_DEFERRED);
		if (open_buses.has(AudioSystem::get_singleton()->get_bus_name(i))) {
			strip->open_details();
		}
	}
}

void EditorAudioBuses::set_bus_open(const StringName &in_name, bool in_open) {
	if (in_open) {
		open_buses.insert(in_name);
	} else {
		open_buses.erase(in_name);
	}
}

void EditorAudioBuses::_bus_renamed(int in_bus, const StringName &in_old_name, const StringName &in_new_name) {
	if (open_buses.erase(in_old_name)) {
		open_buses.insert(in_new_name);
	}
	_rebuild_buses();
}

void EditorAudioBuses::_update_bus(int in_index) {
	if (in_index >= signal_map->get_child_count()) {
		return;
	}
	signal_map->get_child(in_index)->call("update_bus");
	signal_map->refresh();
}

void EditorAudioBuses::_update_sends() {
	for (int i = 0; i < signal_map->get_child_count(); i++) {
		signal_map->get_child(i)->call("update_send");
	}
	signal_map->refresh();
}

void EditorAudioBuses::_add_bus() {
	audio_bus_actions::add_bus();
}

void EditorAudioBuses::_delete_bus(Object *in_which) {
	const int index = Object::cast_to<EditorAudioBus>(in_which)->get_index();
	if (index == 0) {
		EditorNode::get_singleton()->show_warning(TTR("Master bus can't be deleted!"));
		return;
	}
	audio_bus_actions::delete_bus(index);
}

void EditorAudioBuses::_duplicate_bus(int in_which) {
	audio_bus_actions::duplicate_bus(this, in_which);
}

void EditorAudioBuses::_reset_bus_volume(Object *in_which) {
	audio_bus_actions::reset_volume(this, Object::cast_to<EditorAudioBus>(in_which)->get_index());
}

void EditorAudioBuses::_request_drop_end() {
	if (drop_end || !signal_map->get_child_count()) {
		return;
	}
	drop_end = heap_new(EditorAudioBusDrop);
	signal_map->add_child(drop_end);
	drop_end->set_custom_minimum_size(Object::cast_to<Control>(signal_map->get_child(0))->get_size());
	drop_end->connect("dropped", member_callable(this, &EditorAudioBuses::_drop_at_index), CONNECT_DEFERRED);
}

void EditorAudioBuses::_drop_at_index(int in_bus, int in_index) {
	audio_bus_actions::move_bus(in_bus, in_index);
}

void EditorAudioBuses::_server_save() {
	if (!EditorNode::get_singleton()->is_editor_ready()) {
		// UIDs are unknown before the first scan ends, so the save waits for it.
		save_timer->start();
		return;
	}

	const Ref<AudioBusLayout> state = AudioSystem::get_singleton()->generate_bus_layout();
	if (edited_path.begins_with("uid://")) {
		ResourceSaver::save(state, ResourceUID::ensure_path(edited_path));
		return;
	}

	// The project setting keeps a UID, which exists only once the file does.
	const bool unnamed = edited_path.is_empty();
	const String path = unnamed ? String(AUDIO_BUS_DEFAULT_PATH) : edited_path;
	ResourceSaver::save(state, path);
	edited_path = ResourceUID::path_to_uid(path);
	ProjectSettings::get_singleton()->set_setting("audio/buses/default_bus_layout", edited_path);
	if (unnamed) {
		_update_file_label();
	}
}

void EditorAudioBuses::_file_moved(const String &in_old_path, const String &in_new_path) {
	if (is_visible_in_stage() && !edited_path.is_empty()) {
		member_callable(this, &EditorAudioBuses::_update_file_label).call_deferred();
	}
}

void EditorAudioBuses::_file_removed(const String &in_file) {
	if (edited_path.is_empty()) {
		return;
	}
	// The removed file may have lost its UID already, so an unknown UID counts as removed.
	const String current = ResourceUID::ensure_path_nocheck(edited_path);
	if (!current.is_empty() && current != in_file) {
		return;
	}
	edited_path = String();
	_update_file_label();
}

void EditorAudioBuses::_select_layout() {
	FileSystemDock::get_singleton()->navigate_to_path(ResourceUID::ensure_path(edited_path));
}

void EditorAudioBuses::_menu_option(int in_option) {
	switch ((MenuOption)in_option) {
		case MenuOption::LOAD: {
			file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
			_ask_for_layout(TTR("Open Audio Bus Layout"), ResourceUID::ensure_path(edited_path), false);
		} break;
		case MenuOption::SAVE_AS: {
			file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
			_ask_for_layout(TTR("Save Audio Bus Layout As..."), ResourceUID::ensure_path(edited_path), false);
		} break;
		case MenuOption::LOAD_DEFAULT: {
			_load_default_layout();
		} break;
		case MenuOption::CREATE: {
			file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
			_ask_for_layout(TTR("Location for New Layout..."), "new_bus_layout.ores", true);
		} break;
	}
}

void EditorAudioBuses::_ask_for_layout(const String &in_title, const String &in_path, bool in_create) {
	file_dialog->set_title(in_title);
	file_dialog->set_current_path(in_path);
	file_dialog->popup_file_dialog();
	new_layout = in_create;
}

void EditorAudioBuses::_load_default_layout() {
	open_layout(GET_PROJECT_SETTING("audio/buses/default_bus_layout"));
}

void EditorAudioBuses::_file_dialog_callback(const String &in_string_arg) {
	if (file_dialog->get_file_mode() == EditorFileDialog::FILE_MODE_SAVE_FILE) {
		if (new_layout) {
			Ref<AudioBusLayout> empty_state;
			empty_state.instantiate();
			AudioSystem::get_singleton()->set_bus_layout(empty_state);
		}

		const Error err = ResourceSaver::save(AudioSystem::get_singleton()->generate_bus_layout(), in_string_arg);
		if (err != OK) {
			EditorNode::get_singleton()->show_warning(vformat(TTR("Error saving file: %s"), in_string_arg));
			return;
		}
	}
	open_layout(ResourceUID::path_to_uid(in_string_arg));
}

void EditorAudioBuses::open_layout(const String &in_path) {
	make_visible();

	const String path = ResourceUID::ensure_path(in_path);
	if (!ResourceLoader::exists(path)) {
		EditorNode::get_singleton()->show_warning(vformat(TTR(R"(Can't open audio bus layout: "%s" doesn't exist.)"), path));
		return;
	}

	const Ref<AudioBusLayout> state = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	if (state.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR(R"(Can't open audio bus layout: "%s" is not a valid audio bus layout.)"), path));
		return;
	}

	edited_path = ResourceUID::path_to_uid(in_path);
	_update_file_label();

	AudioSystem::get_singleton()->set_bus_layout(state);
	_rebuild_buses();
	EditorUndoRedoManager::get_singleton()->clear_history(EditorUndoRedoManager::GLOBAL_HISTORY);
	member_callable(this, &EditorAudioBuses::_select_layout).call_deferred();
}

void EditorAudioBuses::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	const bool bottom = in_slot == EditorDock::DOCK_SLOT_BOTTOM;
	bus_mc->set_theme_type_variation(bottom ? "NoBorderPanel" : "NoBorderBottomPanel");
	bus_scroll->set_scroll_hint_mode(bottom ? ScrollContainer::SCROLL_HINT_MODE_ALL : ScrollContainer::SCROLL_HINT_MODE_TOP_AND_LEFT);
}

void EditorAudioBuses::register_members() {
	ClassRegistry::bind_method("_update_bus", &EditorAudioBuses::_update_bus);
	ClassRegistry::bind_method("_update_sends", &EditorAudioBuses::_update_sends);
}

void AudioBusesEditorPlugin::edit(Object *in_node_arg) {
	Ref<AudioBusLayout> bus_layout(in_node_arg);
	if (bus_layout.is_null()) {
		return;
	}
	const String path = bus_layout->get_path();
	if (path.is_resource_file()) {
		audio_bus_editor->open_layout(ResourceUID::path_to_uid(path));
	}
}

bool AudioBusesEditorPlugin::handles(Object *in_node_arg) const {
	return (Object::cast_to<AudioBusLayout>(in_node_arg) != nullptr);
}

void AudioBusesEditorPlugin::make_visible(bool in_visible) {
}

AudioBusesEditorPlugin::AudioBusesEditorPlugin(EditorAudioBuses *in_node_arg) {
	audio_bus_editor = in_node_arg;
}
