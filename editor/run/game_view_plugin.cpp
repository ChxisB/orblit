/**************************************************************************/
/*  game_view_plugin.cpp                                                  */

#include "game_view_plugin.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/process_id.h"
#include "core/string/translation_system.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/run/editor_run_bar.h"
#include "editor/run/embedded_process.h"
#include "editor/run/game_view_camera_controls.h"
#include "editor/run/game_view_canvas_tools.h"
#include "editor/run/game_view_input_modes.h"
#include "editor/run/game_view_launch_arguments.h"
#include "editor/run/game_view_overlay_toggles.h"
#include "editor/run/game_view_playback_bar.h"
#include "editor/run/game_view_spatial_tools.h"
#include "editor/run/game_view_window_bar.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "editor/widgets/window_wrapper.h"
#include "scene/stage/stage.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/panel.h"
#include "scene/ui/separator.h"
#include "systems/display/display_system.h"

static EditorDock *game_view_create_dock() {
	EditorDock *dock = heap_new(EditorDock);
	dock->set_name(TTRC("Game"));
	dock->set_icon_name("Game");
	dock->set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN);
	dock->set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);
	dock->set_dock_shortcut(ED_GET_SHORTCUT("editor/editor_game"));
	return dock;
}

void GameView::_sessions_changed() {
	// The session signals can be unreliable, so count the active sessions here.
	active_sessions = 0;
	const Array sessions = debugger->get_sessions();
	for (int i = 0; i < sessions.size(); i++) {
		if (Object::cast_to<EditorDebuggerSession>(sessions[i])->is_active()) {
			active_sessions++;
		}
	}

	_update_ui();
	_update_debugger_buttons();

#ifdef MACOS_ENABLED
	_attach_script_debugger_if_stale();
#else
	if (embedded_process->is_embedding_completed()) {
		_attach_script_debugger_if_stale();
	}
#endif
}

void GameView::_setup_complete() {
	debugger->window_request_size();
	debugger->hdr_output_request_state();
}

void GameView::_update_debugger_buttons() {
	const bool empty = active_sessions == 0;
	// Releasing a button below calls back into here, which is harmless.
	playback_bar->show_sessions(empty, feature_gate.is_enabled());
	camera_controls->show_sessions(empty);
	window_bar->show_sessions(empty);
	canvas_tools->set_native(!empty && EditorRunBar::get_singleton()->is_running_natively());
}

void GameView::_node_type_pressed(int in_type) {
	canvas_tools->set_visible(in_type == RuntimeEntitySelect::NODE_TYPE_2D);
	spatial_tools->set_visible(in_type == RuntimeEntitySelect::NODE_TYPE_3D);

	_update_debugger_buttons();

	debugger->set_node_type(in_type);
}

void GameView::_embed_choice_picked(bool in_embed, bool in_floating) {
	embed_choice = { in_embed, in_floating };
	EditorSettings::get_singleton()->set_project_metadata("game_view", "embed_on_play", in_embed);
	EditorSettings::get_singleton()->set_project_metadata("game_view", "make_floating_on_play", in_floating);
	_update_ui();
}

void GameView::_update_ui() {
	const GameViewEmbed::Availability availability = GameViewEmbed::query_availability(this);

	GameViewEmbed::Progress progress;
	progress.completed = embedded_process->is_embedding_completed();
	progress.in_progress = embedded_process->is_embedding_in_progress();
	progress.playing = EditorRunBar::get_singleton()->is_playing();
	state_label->set_text(GameViewEmbed::status_text(availability, embed_choice, progress));

	if (availability != GameViewEmbed::Availability::AVAILABLE) {
		state_label->add_theme_color_override(SCENE_NAME(font_color), state_label->get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
	} else if (state_label->has_theme_color_override(SCENE_NAME(font_color))) {
		state_label->remove_theme_color_override(SCENE_NAME(font_color));
	}
}

void GameView::_instance_starting_static(int in_idx_arg, List<String> &out_arguments) {
	RETURN_IF_NULL(singleton);
	singleton->_instance_starting(in_idx_arg, out_arguments);
}

bool GameView::_instance_rq_screenshot_static(const Callable &in_callback) {
	RETURN_VALUE_IF_NULL(singleton, false);
	return singleton->_instance_rq_screenshot(in_callback);
}

void GameView::_instance_starting(int in_idx_arg, List<String> &out_arguments) {
	if (!feature_gate.is_enabled()) {
		return;
	}

	const bool wants_window = in_idx_arg == 0 && embed_choice.embed && embed_choice.floating;
	if (wants_window && window_wrapper->is_window_available() && !window_wrapper->get_window_enabled() && GameViewEmbed::query_availability(this) == GameViewEmbed::Availability::AVAILABLE) {
		// The same default title a game window gets in a debug build.
		const String app_name = GET_PROJECT_SETTING("application/config/name");
		window_wrapper->set_window_title(vformat("%s (DEBUG)", TranslationSystem::get_singleton()->translate(app_name)));

		_show_update_window_wrapper();
		_focus_embedded_process();
	}

	_update_arguments_for_instance(in_idx_arg, out_arguments);
}

bool GameView::_instance_rq_screenshot(const Callable &in_callback) {
	if (debugger.is_null() || window_wrapper->get_window_enabled() || !embedded_process || !embedded_process->is_embedding_completed()) {
		return false;
	}
	Rect2 rect = embedded_process->get_adjusted_embedded_window_rect(embedded_process->get_rect());
	rect.position += embedded_process->get_global_position();
#ifndef MACOS_ENABLED
	rect.position -= embedded_process->get_window()->get_position();
#endif
	return debugger->add_screenshot_callback(in_callback, rect);
}

void GameView::_update_arguments_for_instance(int in_idx_arg, List<String> &out_arguments) {
	if (in_idx_arg != 0 || !embed_choice.embed || GameViewEmbed::query_availability(this) != GameViewEmbed::Availability::AVAILABLE) {
		return;
	}

	GameViewLaunch::strip_window_arguments(out_arguments);

	// The game parents itself to the editor window through its native handle.
	const int64_t handle = DisplaySystem::get_singleton()->window_get_native_handle(DisplaySystemEnums::WINDOW_HANDLE, get_window()->get_window_id());
	_update_embed_window_size();
	GameViewLaunch::insert_embed_arguments(out_arguments, handle, _launch_rect());
}

Rect2i GameView::_launch_rect() {
	if (!window_wrapper->get_window_enabled()) {
		return _docked_launch_rect();
	}

	// The floating window moves the game only on the next frame, so the run
	// settings win over where the control is now.
	Rect2i rect = embedded_process->get_screen_embedded_window_rect();
	const EditorRun::WindowPlacement placement = EditorRun::get_window_placement();
	if (placement.position != Point2i(INT_MAX, INT_MAX)) {
		rect.position = placement.position;
	}
	if (placement.size != Size2i()) {
		rect.size = placement.size;
	}
	return rect;
}

// The embedded control may be hidden and unsized, so start from the dock.
Rect2i GameView::_docked_launch_rect() {
	const Size2 kept_min_size = embedded_process->get_custom_minimum_size();
	embedded_process->set_custom_minimum_size(Size2i());

	Rect2i rect = game_dock->get_global_rect();
	const Size2 toolbar_size = window_wrapper->get_minimum_size();
	rect.position.y += toolbar_size.y;
	rect.size.y -= toolbar_size.y;
	rect = embedded_process->get_adjusted_embedded_window_rect(rect);

	embedded_process->set_custom_minimum_size(kept_min_size);
	return rect;
}

void GameView::_focus_embedded_process() {
	if (embedded_process->get_focus_mode_with_override() != FOCUS_NONE) {
		embedded_process->grab_focus();
	}
}

void GameView::_play_pressed() {
	if (!feature_gate.is_enabled()) {
		return;
	}

	const ProcessID process_id = EditorRunBar::get_singleton()->get_current_process();
	if (process_id == 0) {
		return;
	}

	if (!window_wrapper->get_window_enabled()) {
		screen_index_before_start = EditorNode::get_singleton()->get_editor_main_screen()->get_current_tab();
	}

	if (embed_choice.embed && GameViewEmbed::query_availability(this) == GameViewEmbed::Availability::AVAILABLE) {
		_embed(process_id);
	}

	InspectorDock::get_inspector_singleton()->connect(CACHED_NAME("edited_object_changed"), member_callable(this, &GameView::_inspector_object_changed));
}

void GameView::_embed(int64_t in_process_id) {
	// In low power mode an unfocused editor misses quick clicks on its buttons
	// while the game has focus.
	EditorNode::get_singleton()->set_unfocused_low_processor_usage_mode_enabled(false);
	_update_embed_window_size();
	if (!window_wrapper->get_window_enabled()) {
		EditorDockManager::get_singleton()->force_focus_dock(game_dock);
		// A fully expanded bottom panel would cover the game.
		EditorNode::get_singleton()->get_bottom_panel()->set_expanded(false);
		_focus_embedded_process();
	}
	embedded_process->embed_process(in_process_id);
	_update_ui();
}

void GameView::_stop_pressed() {
	if (!feature_gate.hears_stop()) {
		return;
	}

	_detach_script_debugger();
	paused = false;

	EditorNode::get_singleton()->set_unfocused_low_processor_usage_mode_enabled(true);
	embedded_process->reset();
	_update_ui();

	if (window_wrapper->get_window_enabled()) {
		window_wrapper->set_window_enabled(false);
	}

	// Go back to the screen the user started the game from.
	if (screen_index_before_start >= 0 && EditorNode::get_singleton()->get_editor_main_screen()->get_current_tab_control() == game_dock) {
		EditorNode::get_singleton()->get_editor_main_screen()->set_current_tab(screen_index_before_start);
	}
	screen_index_before_start = -1;
	feature_gate.settle();

	const Callable inspector_listener = member_callable(this, &GameView::_inspector_object_changed);
	if (InspectorDock::get_inspector_singleton()->is_connected(CACHED_NAME("edited_object_changed"), inspector_listener)) {
		InspectorDock::get_inspector_singleton()->disconnect(CACHED_NAME("edited_object_changed"), inspector_listener);
	}
}

void GameView::_embedding_completed() {
#ifndef MACOS_ENABLED
	_attach_script_debugger();
#endif
	_update_ui();
	if (embed_choice.floating) {
		get_window()->set_flag(Window::FLAG_ALWAYS_ON_TOP, bool(GET_PROJECT_SETTING("display/window/size/always_on_top")));
	}
}

void GameView::_embedding_failed() {
	state_label->set_text(TTRC("Connection impossible to the game process."));
}

void GameView::_embedded_process_focused() {
	if (embed_choice.embed && !window_wrapper->get_window_enabled()) {
		EditorDockManager::get_singleton()->force_focus_dock(game_dock);
	}
}

void GameView::_update_embed_window_size() {
	// A paused game does not redraw, and growing its window then flickers. Hold
	// the size it had, the way a fixed size does.
	if (paused) {
		embedded_process->set_window_size(size_paused);
		embedded_process->set_keep_aspect(false);
		return;
	}

	const GameViewWindowBar::SizeMode mode = window_bar->get_size_mode();
	const bool uses_project_size = mode == GameViewWindowBar::SIZE_MODE_FIXED || mode == GameViewWindowBar::SIZE_MODE_KEEP_ASPECT;
	embedded_process->set_window_size(uses_project_size ? EditorRun::get_window_placement().size : Size2i());
	embedded_process->set_keep_aspect(mode == GameViewWindowBar::SIZE_MODE_KEEP_ASPECT);
}

void GameView::_editor_or_project_settings_changed() {
	if (!is_inside_stage()) {
		return;
	}

	_update_embed_window_size();

	if (window_wrapper->get_window_enabled()) {
		_show_update_window_wrapper();
		if (embedded_process->is_embedding_completed()) {
			embedded_process->queue_update_embedded_process();
		}
	}

	_update_ui();
}

void GameView::_inspector_object_changed() {
	Object *edited = InspectorDock::get_inspector_singleton()->get_edited_object();
	const EditorDebuggerRemoteObjects *remote = Object::cast_to<EditorDebuggerRemoteObjects>(edited);
	const bool native = active_sessions && EditorRunBar::get_singleton()->is_running_natively();
	canvas_tools->set_pivot_available(remote && remote->has_canvas_items && !native);
}

void GameView::_feature_profile_changed() {
	feature_gate.refresh();

	if (!feature_gate.is_enabled()) {
		if (!input_modes->is_input_only()) {
			input_modes->release_selection();
		}
		playback_bar->release_suspend();
		camera_controls->release_override();
		playback_bar->reset_speed();
		overlay_toggles->unmute();
		// An embedded game would be stuck in a view that can no longer be opened.
		_window_close_request();
	}

	playback_bar->set_suspend_disabled(active_sessions == 0 || !feature_gate.is_enabled());

	const Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
	input_modes->set_spatial_available(profile.is_null() || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_3D));
}

void GameView::_debugger_breaked(bool in_breaked, bool in_can_debug) {
	if (in_breaked == paused) {
		return;
	}
	paused = in_breaked;
	if (paused) {
		size_paused = embedded_process->get_screen_embedded_window_rect().size;
	}
	_update_embed_window_size();
}

// Closes the embedded game before its parent window goes, so it never shows
// without one.
void GameView::_window_close_request() {
	const bool embedding = embedded_process->is_embedding_in_progress();
	if (!EditorRunBar::get_singleton()->is_playing() || !(embedding || embedded_process->is_embedding_completed())) {
		return;
	}

	if (!paused && !embedding) {
		// Ask politely, so the game gets its close notification. The window stays,
		// because a game that does not accept quitting keeps running.
		embedded_process->request_close();
		return;
	}

	// A paused or half embedded game cannot answer, so kill it.
	if (window_wrapper->get_window_enabled()) {
		embedded_process->reset_timers();
		window_wrapper->set_window_enabled(false);
	}
	embedded_process->reset();
	// Deferred, so the stop handler runs after the floating window has closed.
	member_callable(EditorRunBar::get_singleton(), &EditorRunBar::stop_playing).call_deferred();
}

void GameView::_update_floating_window_settings() {
	floating_placement.capture(window_wrapper);
}

void GameView::_show_update_window_wrapper() {
	floating_placement.restore(this, embedded_process, window_wrapper);
}

void GameView::_attach_script_debugger() {
	_detach_script_debugger();

	int i = 0;
	while (ScriptEditorDebugger *candidate = EditorDebuggerNode::get_singleton()->get_debugger(i++)) {
		if (candidate->is_session_active() && candidate->get_remote_pid() == embedded_process->get_embedded_pid()) {
			embedded_script_debugger = candidate;
			break;
		}
	}

#ifdef MACOS_ENABLED
	embedded_process->set_script_debugger(embedded_script_debugger);
#endif

	if (embedded_script_debugger) {
		embedded_script_debugger->connect("remote_window_title_changed", member_callable(this, &GameView::_remote_window_title_changed));
	}
}

void GameView::_attach_script_debugger_if_stale() {
	if (!embedded_script_debugger || !embedded_script_debugger->is_session_active() || embedded_script_debugger->get_remote_pid() != embedded_process->get_embedded_pid()) {
		_attach_script_debugger();
	}
}

void GameView::_detach_script_debugger() {
	if (embedded_script_debugger) {
		embedded_script_debugger->disconnect("remote_window_title_changed", member_callable(this, &GameView::_remote_window_title_changed));
		embedded_script_debugger = nullptr;
	}
	embedded_process->set_script_debugger(nullptr);
}

void GameView::_remote_window_title_changed(const String &in_title) {
	window_wrapper->set_window_title(in_title);
}

void GameView::_start_listening() {
	const GameViewEmbed::Choice stored = {
		EditorSettings::get_singleton()->get_project_metadata("game_view", "embed_on_play", true),
		EditorSettings::get_singleton()->get_project_metadata("game_view", "make_floating_on_play", false),
	};
	embed_choice = GameViewEmbed::choice_for_setting(GET_EDITOR_SETTING("run/window_placement/game_embed_mode"), stored);
	window_bar->load_size_mode();
	window_bar->show_choice(embed_choice, window_wrapper->is_window_available());

	EditorRunBar::get_singleton()->connect("play_pressed", member_callable(this, &GameView::_play_pressed));
	EditorRunBar::get_singleton()->connect("stop_pressed", member_callable(this, &GameView::_stop_pressed));
	EditorRun::instance_starting_callback = _instance_starting_static;
	EditorRun::instance_rq_screenshot_callback = _instance_rq_screenshot_static;

	// The run settings decide the window size and aspect ratio.
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &GameView::_editor_or_project_settings_changed));
	EditorSettings::get_singleton()->connect("settings_changed", member_callable(this, &GameView::_editor_or_project_settings_changed));
}

void GameView::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_ui();
		} break;

		case NOTIFICATION_START: {
			if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_WINDOW_EMBEDDING)) {
				_start_listening();
			} else {
				window_bar->hide();
			}
			_update_ui();
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_IN:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			if (embed_choice.embed) {
				debugger->report_window_focused(in_what == NOTIFICATION_WM_WINDOW_FOCUS_IN);
			}
		} break;

		case NOTIFICATION_WM_POSITION_CHANGED: {
			_update_floating_window_settings();
		} break;
	}
}

void GameView::set_window_layout(Ref<ConfigFile> in_layout) {
	floating_placement.load(in_layout);
}

void GameView::get_window_layout(Ref<ConfigFile> in_layout) {
	_update_floating_window_settings();
	floating_placement.save(in_layout);
}

void GameView::_build_toolbar() {
	MarginContainer *margin = heap_new(MarginContainer);
	margin->set_theme_type_variation("MainToolBarMargin");
	add_child(margin);
	FlowContainer *toolbar = heap_new(FlowContainer);
	margin->add_child(toolbar);

	const Callable refresh = member_callable(this, &GameView::_update_debugger_buttons);
	playback_bar = heap_new(GameViewPlaybackBar(debugger, refresh));
	toolbar->add_child(playback_bar);
	input_modes = heap_new(GameViewInputModes(member_callable(this, &GameView::_node_type_pressed)));
	toolbar->add_child(input_modes);
	toolbar->add_child(heap_new(VSeparator));
	camera_controls = heap_new(GameViewCameraControls(debugger, refresh));
	toolbar->add_child(camera_controls);
	toolbar->add_child(heap_new(VSeparator));
	overlay_toggles = heap_new(GameViewOverlayToggles(debugger));
	toolbar->add_child(overlay_toggles);
	toolbar->add_child(heap_new(VSeparator));

	canvas_tools = heap_new(GameViewCanvasTools(debugger, this));
	canvas_tools->hide();
	toolbar->add_child(canvas_tools);
	spatial_tools = heap_new(GameViewSpatialTools(debugger, this));
	spatial_tools->hide();
	toolbar->add_child(spatial_tools);

	GameViewWindowBar::Callbacks callbacks;
	callbacks.choice_picked = member_callable(this, &GameView::_embed_choice_picked);
	callbacks.size_mode_changed = member_callable(this, &GameView::_update_embed_window_size);
	window_bar = heap_new(GameViewWindowBar(debugger, callbacks));
	toolbar->add_child(window_bar);
}

void GameView::_build_game_panel() {
	Panel *panel = heap_new(Panel);
	add_child(panel);
	panel->set_theme_type_variation("GamePanel");
	panel->set_v_size_flags(SIZE_EXPAND_FILL);

	panel->add_child(embedded_process);
	embedded_process->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	embedded_process->connect("embedding_failed", member_callable(this, &GameView::_embedding_failed));
	embedded_process->connect("embedding_completed", member_callable(this, &GameView::_embedding_completed));
	embedded_process->connect("embedded_process_focused", member_callable(this, &GameView::_embedded_process_focused));
	embedded_process->set_custom_minimum_size(Size2i(100, 100));

	MarginContainer *state_container = heap_new(MarginContainer);
	state_container->add_theme_constant_override("margin_left", 8 * EDSCALE);
	state_container->add_theme_constant_override("margin_right", 8 * EDSCALE);
	state_container->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
#ifdef MACOS_ENABLED
	state_container->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
#endif
	panel->add_child(state_container);

	state_label = heap_new(Label);
	state_container->add_child(state_label);
	state_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	state_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	state_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	state_label->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
}

void GameView::_connect_sources() {
	debugger->connect("session_started", member_callable(this, &GameView::_sessions_changed));
	debugger->connect("session_stopped", member_callable(this, &GameView::_sessions_changed));
	debugger->connect("setup_complete", member_callable(this, &GameView::_setup_complete));

	window_wrapper->set_override_close_request(true);
	window_wrapper->connect("window_close_requested", member_callable(this, &GameView::_window_close_request));
	window_wrapper->connect("window_size_changed", member_callable(this, &GameView::_update_floating_window_settings));

	EditorDebuggerNode::get_singleton()->connect("breaked", member_callable(this, &GameView::_debugger_breaked));
	EditorFeatureProfileManager::get_singleton()->connect("current_feature_profile_changed", member_callable(this, &GameView::_feature_profile_changed));
}

GameView::GameView(Ref<GameViewDebugger> in_debugger, EmbeddedProcessBase *in_embedded_process, WindowWrapper *in_wrapper) {
	singleton = this;
	game_dock = game_view_create_dock();
	dock_singleton = game_dock;

	debugger = in_debugger;
	window_wrapper = in_wrapper;
	embedded_process = in_embedded_process;

	_build_toolbar();
	_build_game_panel();
	camera_controls->restore_mode();
	_update_debugger_buttons();
	_connect_sources();
}

#ifndef ANDROID_ENABLED
void GameViewPluginBase::set_window_layout(Ref<ConfigFile> in_layout) {
	game_view->set_window_layout(in_layout);
}

void GameViewPluginBase::get_window_layout(Ref<ConfigFile> in_layout) {
	game_view->get_window_layout(in_layout);
}

void GameViewPluginBase::setup(Ref<GameViewDebugger> in_debugger, EmbeddedProcessBase *in_embedded_process) {
	debugger = in_debugger;

	window_wrapper = heap_new(WindowWrapper);
	window_wrapper->set_margins_enabled(true);

	game_view = heap_new(GameView(debugger, in_embedded_process, window_wrapper));
	game_view->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	window_wrapper->set_wrapped_control(game_view, nullptr);

	EditorDock *game_dock = GameView::get_dock();
	game_dock->add_child(window_wrapper);
	game_dock->connect(SCENE_NAME(visibility_changed), member_callable(this, &GameViewPluginBase::_dock_visibility_changed).bind(game_dock));

	// Shown in the dock while the view itself floats.
	empty_dock_info = heap_new(Label(TTRC("The Game dock is embedded in a floating window and is not available here.")));
	empty_dock_info->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_dock_info->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	empty_dock_info->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	game_dock->add_child(empty_dock_info);
	empty_dock_info->hide();

	EditorDockManager::get_singleton()->add_dock(game_dock);
	window_wrapper->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	window_wrapper->connect("window_visibility_changed", member_callable(this, &GameViewPlugin::_window_visibility_changed));
}
#endif // ANDROID_ENABLED

void GameViewPluginBase::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
#ifndef ANDROID_ENABLED
			window_wrapper->set_window_title(vformat(TTR("%s - Orblit Engine"), TTR("Game Workspace")));
#endif
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			add_debugger_plugin(debugger);
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			remove_debugger_plugin(debugger);
		} break;
	}
}

void GameViewPluginBase::register_members() {
#ifdef ANDROID_ENABLED
	ADD_SIGNAL(MethodInfo("show_android_game_dock"));
#endif
}

void GameViewPluginBase::_window_visibility_changed(bool in_visible) {
	empty_dock_info->set_visible(in_visible);
	_focus_another_editor();
}

// Moves the main screen off the Game tab, to the last one used if it is open.
void GameViewPluginBase::_focus_another_editor() {
	DockTabContainer *main_screen = EditorNode::get_editor_main_screen();
	EditorDock *game_dock = GameView::get_dock();
	if (main_screen->get_current_tab_control() != game_dock) {
		return;
	}

	EditorDock *previous = main_screen->get_dock(main_screen->get_previous_tab());
	if (previous && previous != game_dock && previous->is_dock_open()) {
		EditorDockManager::get_singleton()->force_focus_dock(previous);
		return;
	}
	// The last tab may have been closed, so take the first other one.
	for (int i = 0; i < main_screen->get_tab_count(); i++) {
		if (main_screen->get_dock(i) != game_dock) {
			EditorDockManager::get_singleton()->force_focus_dock(main_screen->get_dock(i));
			break;
		}
	}
}

void GameViewPluginBase::_dock_visibility_changed(EditorDock *in_dock) {
	if (!in_dock->is_visible_in_stage()) {
		return;
	}
	if (!window_wrapper) {
		_focus_another_editor();
		return;
	}
	if (EditorRunBar::get_singleton()->is_playing() && window_wrapper->get_window_enabled()) {
		_focus_another_editor();
		window_wrapper->grab_window_focus();
	}
}

GameViewPluginBase::GameViewPluginBase() {
#ifdef ANDROID_ENABLED
	debugger.instantiate();
#endif
}

GameViewPlugin::GameViewPlugin() {
#ifndef ANDROID_ENABLED
	Ref<GameViewDebugger> game_view_debugger;
	game_view_debugger.instantiate();
	EmbeddedProcess *embedded_process = heap_new(EmbeddedProcess);
	setup(game_view_debugger, embedded_process);
#else
	setup_android();
#endif
}

#ifdef ANDROID_ENABLED
void GameViewPluginBase::setup_android() {
	EditorDock *game_dock = game_view_create_dock();
	GameView::dock_singleton = game_dock;
	EditorDockManager::get_singleton()->add_dock(game_dock);
	game_dock->connect(SCENE_NAME(visibility_changed), member_callable(this, &GameViewPluginBase::_dock_visibility_changed).bind(game_dock));

	// The Game view is a separate activity on Android, opened from this button.
	Button *show_game_dock = heap_new(Button(TTRC("Tap to show Game dock")));
	show_game_dock->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	show_game_dock->connect(SCENE_NAME(pressed), member_callable(this, &GameViewPluginBase::_on_show_game_dock));
	game_dock->add_child(show_game_dock);
}

void GameViewPluginBase::_on_show_game_dock() {
	emit_signal(CACHED_NAME("show_android_game_dock"));
}
#endif
