/**************************************************************************/
/*  progress_dialog.cpp                                                   */

#include "progress_dialog.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/panel_container.h"
#include "startup/main.h"
#include "systems/display/display_system.h"

void BackgroundProgress::_add_task(const String &in_task, const String &in_label, int in_steps) {
	_THREAD_SAFE_METHOD_
	RETURN_IF_MSG(tasks.has(in_task), "Task '" + in_task + "' already exists.");
	BackgroundProgress::Task t;
	t.hb = heap_new(HBoxContainer);
	Label *l = heap_new(Label);
	l->set_text(in_label + " ");
	t.hb->add_child(l);
	t.progress = heap_new(ProgressBar);
	t.progress->set_theme_type_variation("PopupProgressBar");
	t.progress->set_max(in_steps);
	t.progress->set_value(in_steps);
	Control *ec = heap_new(Control);
	ec->set_h_size_flags(SIZE_EXPAND_FILL);
	ec->set_v_size_flags(SIZE_EXPAND_FILL);
	t.progress->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	ec->add_child(t.progress);
	ec->set_custom_minimum_size(Size2(80, 5) * EDSCALE);
	t.hb->add_child(ec);

	add_child(t.hb);

	tasks[in_task] = t;
}

void BackgroundProgress::_update() {
	_THREAD_SAFE_METHOD_

	for (const KeyValue<String, int> &E : updates) {
		if (tasks.has(E.key)) {
			_task_step(E.key, E.value);
		}
	}

	updates.clear();
}

void BackgroundProgress::_task_step(const String &in_task, int in_step_arg) {
	_THREAD_SAFE_METHOD_

	RETURN_IF(!tasks.has(in_task));

	Task &t = tasks[in_task];
	if (in_step_arg < 0) {
		t.progress->set_value(t.progress->get_value() + 1);
	} else {
		t.progress->set_value(in_step_arg);
	}
}

void BackgroundProgress::_end_task(const String &in_task) {
	_THREAD_SAFE_METHOD_

	RETURN_IF(!tasks.has(in_task));
	Task &t = tasks[in_task];

	heap_delete(t.hb);
	tasks.erase(in_task);
}

void BackgroundProgress::add_task(const String &in_task, const String &in_label, int in_steps) {
	member_callable(this, &BackgroundProgress::_add_task).call_deferred(in_task, in_label, in_steps);
}

void BackgroundProgress::task_step(const String &in_task, int in_step_arg) {
	//this code is weird, but it prevents deadlock.
	bool no_updates = true;
	{
		_THREAD_SAFE_METHOD_
		no_updates = updates.is_empty();
	}

	if (no_updates) {
		member_callable(this, &BackgroundProgress::_update).call_deferred();
	}

	{
		_THREAD_SAFE_METHOD_
		updates[in_task] = in_step_arg;
	}
}

void BackgroundProgress::end_task(const String &in_task) {
	member_callable(this, &BackgroundProgress::_end_task).call_deferred(in_task);
}

////////////////////////////////////////////////

ProgressDialog *ProgressDialog::singleton = nullptr;

void ProgressDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			Window *base_window = get_window();
			if (base_window) {
				base_window->set_taskbar_progress_value(0.0);
				if (is_visible()) {
					base_window->set_taskbar_progress_state(DisplaySystemEnums::PROGRESS_STATE_NORMAL);
				} else {
					base_window->set_taskbar_progress_state(DisplaySystemEnums::PROGRESS_STATE_NOPROGRESS);
				}
			}
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			Ref<StyleBox> style = main->get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("PopupMenu"));
			main_border_size = style->get_minimum_size();
			main->set_offset(SIDE_LEFT, style->get_margin(SIDE_LEFT));
			main->set_offset(SIDE_RIGHT, -style->get_margin(SIDE_RIGHT));
			main->set_offset(SIDE_TOP, style->get_margin(SIDE_TOP));
			main->set_offset(SIDE_BOTTOM, -style->get_margin(SIDE_BOTTOM));

			center_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), "PopupPanel"));
		} break;
	}
}

void ProgressDialog::_update_ui() {
	// Run main loop for two frames.
	if (is_inside_stage()) {
		DisplaySystem::get_singleton()->process_events();
		Main::iteration();
	}
}

void ProgressDialog::_popup() {
	// Activate processing of all inputs in EditorNode, and the EditorNode::input method
	// will discard every key input.
	EditorNode::get_singleton()->set_input_enabled(true);
	// Disable all other windows to prevent interaction with them.
	for (ObjectID wid : host_windows) {
		Window *w = ObjectRegistry::get_instance<Window>(wid);
		if (w) {
			w->set_run_mode(RUN_MODE_DISABLED);
		}
	}

	Size2 ms = main->get_combined_minimum_size();
	ms.width = MAX(500 * EDSCALE, ms.width);
	ms += main_border_size;

	center_panel->set_custom_minimum_size(ms);

	if (is_ready()) {
		_reparent_and_show();
	} else {
		member_callable(this, &ProgressDialog::_reparent_and_show).call_deferred();
	}
}

void ProgressDialog::_reparent_and_show() {
	Window *current_window = Stage::get_singleton()->get_root()->get_last_exclusive_window();
	RETURN_IF_NULL(current_window);
	reparent(current_window);

	// Ensures that events are properly released before the dialog blocks input.
	bool window_is_input_disabled = current_window->is_input_disabled();
	current_window->set_disable_input(!window_is_input_disabled);
	current_window->set_disable_input(window_is_input_disabled);

	show();
}

void ProgressDialog::add_task(const String &in_task, const String &in_label, int in_steps, bool in_can_cancel) {
	if (MessageQueue::get_singleton()->is_flushing()) {
		PRINT_ERROR("Do not use progress dialog (task) while flushing the message queue or using call_deferred()!");
		return;
	}

	RETURN_IF_MSG(tasks.has(in_task), "Task '" + in_task + "' already exists.");
	ProgressDialog::Task t;
	t.vb = heap_new(VBoxContainer);
	VBoxContainer *vb2 = heap_new(VBoxContainer);
	t.vb->add_margin_child(in_label, vb2);
	t.progress = heap_new(ProgressBar);
	t.progress->set_theme_type_variation("PopupProgressBar");
	t.progress->set_max(in_steps);
	t.progress->set_value(in_steps);
	vb2->add_child(t.progress);
	t.state = heap_new(Label);
	t.state->set_clip_text(true);
	vb2->add_child(t.state);
	main->add_child(t.vb);

	tasks[in_task] = t;
	if (in_can_cancel) {
		cancel_hb->show();
	} else {
		cancel_hb->hide();
	}
	cancel_hb->move_to_front();
	canceled = false;
	_popup();
	if (in_can_cancel) {
		cancel->grab_focus();
	}
	_update_ui();
}

bool ProgressDialog::task_step(const String &in_task, const String &in_state_arg, int in_step_arg, bool in_force_redraw) {
	RETURN_VALUE_IF(!tasks.has(in_task), canceled);

	Task &t = tasks[in_task];
	if (!in_force_redraw) {
		uint64_t tus = OS::get_singleton()->get_ticks_usec();
		if (tus - t.last_progress_tick < 200000) { //200ms
			return canceled;
		}
	}
	if (in_step_arg < 0) {
		t.progress->set_value(t.progress->get_value() + 1);
	} else {
		t.progress->set_value(in_step_arg);
	}

	Window *base_window = get_window();
	if (base_window) {
		base_window->set_taskbar_progress_value(t.progress->get_as_ratio());
	}

	t.state->set_text(in_state_arg);
	t.last_progress_tick = OS::get_singleton()->get_ticks_usec();
	_update_ui();

	return canceled;
}

void ProgressDialog::end_task(const String &in_task) {
	RETURN_IF(!tasks.has(in_task));
	Task &t = tasks[in_task];

	heap_delete(t.vb);
	tasks.erase(in_task);

	if (tasks.is_empty()) {
		hide();
		EditorNode::get_singleton()->set_input_enabled(false);
		for (ObjectID wid : host_windows) {
			Window *w = ObjectRegistry::get_instance<Window>(wid);
			if (w) {
				w->set_run_mode(RUN_MODE_INHERIT);
			}
		}
	} else {
		_popup();
	}
}

void ProgressDialog::add_host_window(ObjectID in_window_arg) {
	host_windows.push_back(in_window_arg);
}

void ProgressDialog::remove_host_window(ObjectID in_window_arg) {
	host_windows.erase(in_window_arg);
}

void ProgressDialog::_cancel_pressed() {
	canceled = true;
}

ProgressDialog::ProgressDialog() {
	// We want to cover the entire screen to prevent the user from interacting with the Editor.
	set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	// Be sure it's the top most component.
	set_z_index(RenderingSystemEnums::CANVAS_ITEM_Z_MAX);
	singleton = this;
	hide();

	center_panel = heap_new(PanelContainer);
	add_child(center_panel);
	center_panel->set_h_size_flags(SIZE_SHRINK_BEGIN);
	center_panel->set_v_size_flags(SIZE_SHRINK_BEGIN);

	main = heap_new(VBoxContainer);
	center_panel->add_child(main);

	cancel_hb = heap_new(HBoxContainer);
	main->add_child(cancel_hb);
	cancel_hb->hide();
	cancel = heap_new(Button);
	cancel_hb->add_spacer();
	cancel_hb->add_child(cancel);
	cancel->set_text(TTR("Cancel"));
	cancel_hb->add_spacer();
	cancel->connect(SCENE_NAME(pressed), member_callable(this, &ProgressDialog::_cancel_pressed));
}

ProgressDialog::~ProgressDialog() {
	singleton = nullptr;
}
