/**************************************************************************/
/*  editor_audio_buses.h                                                  */

#pragma once

#include "core/containers/hash_set.h"
#include "editor/audio/editor_audio_signal_map.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/button.h"
#include "scene/ui/control.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/slider.h"
#include "scene/ui/tree.h"

class EditorAudioBuses;
class EditorFileDialog;
class HBoxContainer;
class VBoxContainer;
class Timer;

class EditorAudioBus : public PanelContainer {
	ORBLIT_CLASS(EditorAudioBus, PanelContainer);

	LineEdit *track_name = nullptr;
	Label *volume_label = nullptr;
	MenuButton *bus_options = nullptr;
	HSlider *slider = nullptr;
	EditorAudioLevel *level = nullptr;
	Button *effects_button = nullptr;
	VBoxContainer *details = nullptr;
	float peak = -100;

	OptionButton *send = nullptr;

	PopupMenu *effect_options = nullptr;
	PopupMenu *bus_popup = nullptr;
	PopupMenu *delete_effect_popup = nullptr;

	Button *solo = nullptr;
	Button *mute = nullptr;
	Button *bypass = nullptr;

	Tree *effects = nullptr;

	bool updating_bus = false;
	bool is_master;
	mutable bool hovering_drop = false;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _effects_gui_input(Ref<InputEvent> in_event);
	void _bus_popup_pressed(int in_option);

	void _name_changed(const String &in_new_name);
	void _name_focus_exit() { _name_changed(track_name->get_text()); }
	void _volume_changed(float in_normalized);
	float _normalized_volume_to_scaled_db(float normalized);
	float _scaled_db_to_normalized_volume(float db);
	void _show_value(float slider_value);
	void _update_level();
	void open_details();
	void _details_toggled(bool in_open);
	void _update_details_icon();
	bool _is_on_send_dot(const Point2 &in_point) const;
	Variant _get_send_drag_data();
	void _solo_toggled();
	void _mute_toggled();
	void _bypass_toggled();
	void _send_selected(int in_which);
	void _effect_edited();
	void _effect_add(int in_which);
	void _effect_selected();
	void _delete_effect_pressed(int in_option);
	void _effect_rmb(const Vector2 &in_pos_arg, MouseButton in_button);

	void _build_header(VBoxContainer *in_box);
	void _build_volume(VBoxContainer *in_box);
	void _build_actions(VBoxContainer *in_box);
	Button *_add_switch(HBoxContainer *in_row, const String &in_tooltip, const Callable &in_on_pressed);
	void _build_details(VBoxContainer *in_box);
	void _build_effects_tree();
	void _build_menus();

	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	friend class EditorAudioBuses;

	EditorAudioBuses *buses = nullptr;

protected:
	static void register_members();
	void _notification(int in_what);

public:
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2()) const override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;

	void update_bus();
	void update_send();

	EditorAudioBus(EditorAudioBuses *in_buses = nullptr, bool in_is_master = false);
};

class EditorAudioBusDrop : public Control {
	ORBLIT_CLASS(EditorAudioBusDrop, Control);

	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	mutable bool hovering_drop = false;

protected:
	static void register_members();
	void _notification(int in_what);
};

class EditorAudioBuses : public EditorDock {
	ORBLIT_CLASS(EditorAudioBuses, EditorDock);

	enum class MenuOption {
		LOAD,
		SAVE_AS,
		LOAD_DEFAULT,
		CREATE,
	};

	HBoxContainer *top_hb = nullptr;
	Button *save = nullptr;
	Button *load = nullptr;

	MarginContainer *bus_mc = nullptr;
	ScrollContainer *bus_scroll = nullptr;
	EditorAudioSignalMap *signal_map = nullptr;

	EditorAudioBusDrop *drop_end = nullptr;

	Label *file = nullptr;

	Button *add = nullptr;
	MenuButton *menu = nullptr;

	Timer *save_timer = nullptr;
	String edited_path;

	void _update_file_label();
	void _update_file_label_size();

	// Buses whose effects are showing, so a rebuild can open them again.
	HashSet<StringName> open_buses;

	void _rebuild_buses();
	void _bus_renamed(int in_bus, const StringName &in_old_name, const StringName &in_new_name);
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

	void _select_layout();
	void _load_layout();
	void _save_as_layout();
	void _load_default_layout();
	void _new_layout();
	void _menu_option(int in_option);

	EditorFileDialog *file_dialog = nullptr;
	bool new_layout = false;

	void _file_dialog_callback(const String &in_string_arg);

	void _build_toolbar(VBoxContainer *in_box);
	void _build_map(VBoxContainer *in_box);

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

public:
	void set_send(int in_bus, const StringName &in_target);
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
