/**************************************************************************/
/*  editor_run_bar.h                                                      */

#pragma once

#include "core/os/process_id.h"
#include "editor/run/editor_run.h"
#include "scene/ui/margin_container.h"

class AcceptDialog;
class Button;
class EditorExportPreset;
class EditorRunNative;
class HBoxContainer;
class MenuButton;
class PanelContainer;
class PopupMenu;

class EditorRunBar : public MarginContainer {
	ORBLIT_CLASS(EditorRunBar, MarginContainer);

	static EditorRunBar *singleton;

	enum RunMode {
		STOPPED = 0,
		RUN_MAIN,
		RUN_CURRENT,
		RUN_CUSTOM,
	};

	enum RunXRModeMenuItem {
		INVALID = -1,
		OFF = 0,
		ON = 1,
	};

	enum PlayMenuItem {
		PLAY_MENU_MAIN,
		PLAY_MENU_CURRENT,
		PLAY_MENU_CUSTOM,
		PLAY_MENU_CURRENT_XR,
		PLAY_MENU_CUSTOM_XR,
	};

	PanelContainer *main_panel = nullptr;
	HBoxContainer *main_hbox = nullptr;
	HBoxContainer *outer_hbox = nullptr;

	Button *profiler_autostart_indicator = nullptr;

	PanelContainer *recovery_mode_panel = nullptr;
	Button *recovery_mode_button = nullptr;
	Button *recovery_mode_reload_button = nullptr;
	AcceptDialog *recovery_mode_popup = nullptr;

	Button *play_button = nullptr;
	MenuButton *play_menu_button = nullptr;
	Button *pause_button = nullptr;
	Button *stop_button = nullptr;

	EditorRun editor_run;
	EditorRunNative *run_native = nullptr;
	bool is_native = false;

	enum MovieMakerMenuItem {
		MOVIE_MAKER_TOGGLE,
		MOVIE_MAKER_OPEN_SETTINGS,
	};
	PanelContainer *write_movie_panel = nullptr;
	MenuButton *write_movie_button = nullptr;
	bool movie_maker_enabled = false;

	RunMode current_mode = RunMode::STOPPED;
	String run_custom_filename;
	String run_current_filename;

	void _reset_play_buttons();
	void _update_play_buttons();

	void _fill_movie_maker_menu(PopupMenu *in_menu);
	void _tick_movie_maker_item(PopupMenu *in_menu);
	void _movie_maker_item_pressed(int in_id_arg);
	void _update_movie_maker_look();
	void _quick_run_selected(const String &in_file_path, int in_menu_item = RunXRModeMenuItem::INVALID);

	void _add_play_menu_items();
	void _play_pressed();
	void _play_menu_selected(int in_id_arg);
	void _play_current_pressed(int in_menu_item = RunXRModeMenuItem::INVALID);
	void _play_custom_pressed(int in_menu_item = RunXRModeMenuItem::INVALID);

	void _run_scene(const String &in_scene_path = "", const Vector<String> &in_run_args = Vector<String>());
	void _run_native(const Ref<EditorExportPreset> &in_preset);

	void _profiler_autostart_indicator_pressed();

private:
	static Vector<String> _get_xr_mode_play_args(RunXRModeMenuItem in_menu_item);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static EditorRunBar *get_singleton() { return singleton; }

	void recovery_mode_show_dialog();
	void recovery_mode_reload_project();

	void play_main_scene(bool in_from_native = false, const Vector<String> &in_play_args = Vector<String>());
	void play_current_scene(bool in_reload = false, const Vector<String> &in_play_args = Vector<String>());
	void play_custom_scene(const String &in_custom, const Vector<String> &in_play_args = Vector<String>());

	void stop_playing();
	bool is_playing() const;
	String get_playing_scene() const;

	Error start_native_device(int in_device_id) const;
	bool is_running_natively() const;

	ProcessID has_child_process(ProcessID in_pid) const;
	void stop_child_process(ProcessID in_pid);
	ProcessID get_current_process() const;

	void set_movie_maker_enabled(bool in_enabled);
	bool is_movie_maker_enabled() const;
	// The button here shows only while the mode is on, so other menus offer these items too.
	PopupMenu *create_movie_maker_menu();

	void update_profiler_autostart_indicator();

	Button *get_pause_button() { return pause_button; }

	HBoxContainer *get_buttons_container();

	EditorRunBar();
};
