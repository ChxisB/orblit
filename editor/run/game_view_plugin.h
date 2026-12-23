/**************************************************************************/
/*  game_view_plugin.h                                                    */

#pragma once

#include "editor/editor_main_screen.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/run/game_view_debugger.h"
#include "editor/run/game_view_embed_rules.h"
#include "editor/run/game_view_floating_placement.h"
#include "scene/ui/box_container.h"

class EditorDock;
class EmbeddedProcessBase;
class GameViewCameraControls;
class GameViewCanvasTools;
class GameViewInputModes;
class GameViewOverlayToggles;
class GameViewPlaybackBar;
class GameViewSpatialTools;
class GameViewWindowBar;
class Label;
class ScriptEditorDebugger;
class WindowWrapper;

// The Game workspace: the toolbar over the embedded game, and its run lifecycle.
class GameView : public VBoxContainer {
	ORBLIT_CLASS(GameView, VBoxContainer);

#ifdef ANDROID_ENABLED
	friend class GameViewPluginBase;
#endif

	inline static GameView *singleton = nullptr;
	inline static EditorDock *dock_singleton = nullptr;

	Ref<GameViewDebugger> debugger;
	WindowWrapper *window_wrapper = nullptr;
	EditorDock *game_dock = nullptr;
	EmbeddedProcessBase *embedded_process = nullptr;
	ScriptEditorDebugger *embedded_script_debugger = nullptr;

	GameViewFeatureGate feature_gate;
	GameViewFloatingPlacement floating_placement;
	GameViewEmbed::Choice embed_choice;
	int active_sessions = 0;
	int screen_index_before_start = -1;
	bool paused = false;
	Size2 size_paused;

	GameViewPlaybackBar *playback_bar = nullptr;
	GameViewInputModes *input_modes = nullptr;
	GameViewCameraControls *camera_controls = nullptr;
	GameViewOverlayToggles *overlay_toggles = nullptr;
	GameViewCanvasTools *canvas_tools = nullptr;
	GameViewSpatialTools *spatial_tools = nullptr;
	GameViewWindowBar *window_bar = nullptr;
	Label *state_label = nullptr;

	void _build_toolbar();
	void _build_game_panel();
	void _connect_sources();
	void _start_listening();

	void _sessions_changed();
	void _setup_complete();
	void _update_debugger_buttons();
	void _node_type_pressed(int in_type);
	void _embed_choice_picked(bool in_embed, bool in_floating);
	void _update_ui();

	static void _instance_starting_static(int in_idx_arg, List<String> &out_arguments);
	static bool _instance_rq_screenshot_static(const Callable &in_callback);
	void _instance_starting(int in_idx_arg, List<String> &out_arguments);
	bool _instance_rq_screenshot(const Callable &in_callback);
	void _update_arguments_for_instance(int in_idx_arg, List<String> &out_arguments);
	Rect2i _launch_rect();
	Rect2i _docked_launch_rect();

	void _play_pressed();
	void _embed(int64_t in_process_id);
	void _stop_pressed();
	void _embedding_completed();
	void _embedding_failed();
	void _embedded_process_focused();
	void _focus_embedded_process();
	void _update_embed_window_size();

	void _editor_or_project_settings_changed();
	void _inspector_object_changed();
	void _feature_profile_changed();
	void _debugger_breaked(bool in_breaked, bool in_can_debug);
	void _window_close_request();
	void _update_floating_window_settings();
	void _show_update_window_wrapper();
	void _attach_script_debugger();
	void _attach_script_debugger_if_stale();
	void _detach_script_debugger();
	void _remote_window_title_changed(const String &in_title);

protected:
	void _notification(int in_what);

public:
	static EditorDock *get_dock() { return dock_singleton; }

	void set_window_layout(Ref<ConfigFile> in_layout);
	void get_window_layout(Ref<ConfigFile> in_layout);

	GameView(Ref<GameViewDebugger> in_debugger, EmbeddedProcessBase *in_embedded_process, WindowWrapper *in_wrapper);
};

class GameViewPluginBase : public EditorPlugin {
	ORBLIT_CLASS(GameViewPluginBase, EditorPlugin);

#ifndef ANDROID_ENABLED
	GameView *game_view = nullptr;
#endif // ANDROID_ENABLED
	WindowWrapper *window_wrapper = nullptr;

	Ref<GameViewDebugger> debugger;

	Label *empty_dock_info = nullptr;

	void _window_visibility_changed(bool in_visible);
	void _focus_another_editor();
	void _dock_visibility_changed(EditorDock *in_dock);

#ifdef ANDROID_ENABLED
	void _on_show_game_dock();
#endif

protected:
	void _notification(int in_what);

	static void register_members();

#ifndef ANDROID_ENABLED
	void setup(Ref<GameViewDebugger> in_debugger, EmbeddedProcessBase *in_embedded_process);
#else
	void setup_android();
#endif

public:
	virtual String get_plugin_name() const override { return "Game"; }
	virtual void edit(Object *in_object) override {}
	virtual bool handles(Object *in_object) const override { return false; }

	Ref<GameViewDebugger> get_debugger() const { return debugger; }

#ifndef ANDROID_ENABLED
	virtual void set_window_layout(Ref<ConfigFile> in_layout) override;
	virtual void get_window_layout(Ref<ConfigFile> in_layout) override;
#endif // ANDROID_ENABLED
	GameViewPluginBase();
};

class GameViewPlugin : public GameViewPluginBase {
	ORBLIT_CLASS(GameViewPlugin, GameViewPluginBase);

public:
	GameViewPlugin();
};
