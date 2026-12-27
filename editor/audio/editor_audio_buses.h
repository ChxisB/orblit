/**************************************************************************/
/*  editor_audio_buses.h                                                  */

#pragma once

#include "core/containers/hash_set.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"

class Button;
class EditorAudioBusDrop;
class EditorAudioSignalMap;
class EditorFileDialog;
class HBoxContainer;
class Label;
class MarginContainer;
class MenuButton;
class ScrollContainer;
class Timer;
class VBoxContainer;

// The bottom dock that edits the bus layout of the project.
class EditorAudioBuses : public EditorDock {
	ORBLIT_CLASS(EditorAudioBuses, EditorDock);

	enum class MenuOption {
		LOAD,
		SAVE_AS,
		LOAD_DEFAULT,
		CREATE,
	};

	Label *file = nullptr;
	MenuButton *menu = nullptr;
	MarginContainer *bus_mc = nullptr;
	ScrollContainer *bus_scroll = nullptr;
	EditorAudioSignalMap *signal_map = nullptr;
	EditorAudioBusDrop *drop_end = nullptr;
	Button *add = nullptr;
	Button *save = nullptr;
	Button *load = nullptr;
	Timer *save_timer = nullptr;
	EditorFileDialog *file_dialog = nullptr;

	String edited_path;
	bool new_layout = false; // The open save dialog creates an empty layout.

	// Buses whose effects are showing, so a rebuild can open them again.
	HashSet<StringName> open_buses;

	void _build_toolbar(VBoxContainer *in_column);
	[[nodiscard]] Button *_build_tool_button(HBoxContainer *in_row, const String &in_text, const String &in_tooltip, const Callable &in_pressed);
	void _build_layout_row(HBoxContainer *in_row);
	void _build_bus_area(VBoxContainer *in_column);
	void _build_save_timer(VBoxContainer *in_column);
	void _build_file_dialog();
	void _connect_sources();

	void _apply_theme();
	void _save_if_edited();

	void _update_file_label();
	void _update_file_label_size();

	void _rebuild_buses();
	void _bus_renamed(int in_bus, const StringName &in_old_name, const StringName &in_new_name);
	void _remove_drop_end();
	void _update_bus(int in_index);
	void _update_sends();

	void _add_bus();
	void _delete_bus(Object *in_which);
	void _duplicate_bus(int in_which);
	void _reset_bus_volume(Object *in_which);

	void _request_drop_end();
	void _drop_at_index(int in_bus, int in_index);

	void _server_save();
	void _file_moved(const String &in_old_path, const String &in_new_path);
	void _file_removed(const String &in_file);

	void _menu_option(int in_option);
	void _select_layout();
	void _ask_for_layout(const String &in_title, const String &in_path, bool in_create);
	void _load_default_layout();
	void _file_dialog_callback(const String &in_string_arg);

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

public:
	void set_bus_open(const StringName &in_name, bool in_open);
	void open_layout(const String &in_path);

	static EditorAudioBuses *register_editor();

	EditorAudioBuses();
};

class AudioBusesEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AudioBusesEditorPlugin, EditorPlugin);

	EditorAudioBuses *audio_bus_editor = nullptr;

public:
	virtual String get_plugin_name() const override { return "SampleLibrary"; }
	virtual void edit(Object *in_node_arg) override;
	virtual bool handles(Object *in_node_arg) const override;
	virtual void make_visible(bool in_visible) override;

	AudioBusesEditorPlugin(EditorAudioBuses *in_node_arg);
};
