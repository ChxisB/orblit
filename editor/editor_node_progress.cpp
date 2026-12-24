/**************************************************************************/
/*  editor_node_progress.cpp                                              */

#include "core/os/os.h"
#include "core/string/print_string.h"
#include "editor/editor_interface.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/rich_text_label.h"
#include "startup/main.h"
#include "systems/display/display_system.h"

namespace {
// The command line has no progress dialog, so it prints a line when the progress changes.
struct CommandLineProgress {
	HashMap<String, int> total_steps;
	String last_task;
	String last_state;
	int last_step = 0;
	double last_time = 0;
};

CommandLineProgress cmdline_progress;

void print_cmdline_step(const String &in_task, const String &in_state, int in_step) {
	const double now = USEC_TO_SEC(OS::get_singleton()->get_ticks_usec());
	CommandLineProgress &seen = cmdline_progress;
	const bool changed = in_task != seen.last_task || in_state != seen.last_state || in_step != seen.last_step;
	// A repeated line is still printed once a second. Printing every repeat would bloat the log of a multithreaded import.
	if (!changed && now - seen.last_time < 1.0) {
		return;
	}

	const int percent = (in_step / float(seen.total_steps[in_task] + 1)) * 100;
	print_line_rich(vformat("[%4d%% ] [color=gray][b]%s[/b] | %s[/color]", percent, in_task, in_state));
	seen.last_task = in_task;
	seen.last_state = in_state;
	seen.last_step = in_step;
	seen.last_time = now;
}

// What the worker thread and the dialog that shows its output share.
struct ExecuteOutputProcess {
	String path;
	List<String> args;
	String output;
	Thread execute_output_thread;
	Mutex execute_output_mutex;
	int exitcode = 0;
	SafeFlag done;
};

void run_process_thread(void *in_args) {
	ExecuteOutputProcess *args = static_cast<ExecuteOutputProcess *>(in_args);
	const Error error = OS::get_singleton()->execute(args->path, args->args, &args->output, &args->exitcode, true, &args->execute_output_mutex);
	print_verbose("Thread exit status: " + itos(args->exitcode));
	if (error != OK) {
		args->exitcode = error;
	}
	args->done.set();
}
} // namespace

void EditorNode::progress_add_task(const String &in_task, const String &in_label, int in_steps, bool in_can_cancel) {
	if (!singleton) {
		return;
	}
	if (singleton->cmdline_mode) {
		print_line_rich(vformat("[   0%% ] [color=gray][b]%s[/b] | Started %s (%d steps)[/color]", in_task, in_label, in_steps));
		cmdline_progress.total_steps[in_task] = in_steps;
		return;
	}
	if (singleton->progress_dialog) {
		singleton->progress_dialog->add_task(in_task, in_label, in_steps, in_can_cancel);
	}
}

bool EditorNode::progress_task_step(const String &in_task, const String &in_state_arg, int in_step_arg, bool in_force_refresh) {
	if (!singleton) {
		return false;
	}
	if (singleton->cmdline_mode) {
		print_cmdline_step(in_task, in_state_arg, in_step_arg);
		return false;
	}
	return singleton->progress_dialog && singleton->progress_dialog->task_step(in_task, in_state_arg, in_step_arg, in_force_refresh);
}

void EditorNode::progress_end_task(const String &in_task) {
	if (!singleton) {
		return;
	}
	if (singleton->cmdline_mode) {
		cmdline_progress.total_steps.erase(in_task);
		print_line_rich(vformat("[color=green][ DONE ][/color] [b]%s[/b]\n", in_task));
		return;
	}
	if (singleton->progress_dialog) {
		singleton->progress_dialog->end_task(in_task);
	}
}

void EditorNode::progress_add_task_bg(const String &in_task, const String &in_label, int in_steps) {
	singleton->progress_hb->add_task(in_task, in_label, in_steps);
}

void EditorNode::progress_task_step_bg(const String &in_task, int in_step_arg) {
	singleton->progress_hb->task_step(in_task, in_step_arg);
}

void EditorNode::progress_end_task_bg(const String &in_task) {
	singleton->progress_hb->end_task(in_task);
}

void EditorNode::_progress_dialog_visibility_changed() {
	// The errors wait until the progress dialog is gone, so the error popup does not get it as parent.
	if (!load_errors_queued_to_display || progress_dialog->is_visible()) {
		return;
	}
	EditorInterface::get_singleton()->popup_dialog_centered_ratio(singleton->load_error_dialog, 0.5);
	load_errors_queued_to_display = false;
}

void EditorNode::_load_error_dialog_visibility_changed() {
	if (load_error_dialog->is_visible()) {
		return;
	}
	load_errors->clear();
}

void EditorNode::_log_io_message(const StringName &in_icon, const String &in_text) {
	ASSERT_IN_DEV_BUILD(Thread::get_caller_id() == Thread::get_main_id());
	singleton->load_errors->add_image(singleton->theme->get_icon(in_icon, EditorStringName(EditorIcons)));
	singleton->load_errors->add_text(in_text + "\n");
	// A popup opened over the progress dialog would take it as parent, so it is shown after the dialog closes.
	if (singleton->progress_dialog->is_visible()) {
		singleton->load_errors_queued_to_display = true;
		return;
	}
	EditorInterface::get_singleton()->popup_dialog_centered_ratio(singleton->load_error_dialog, 0.5);
}

void EditorNode::add_io_error(const String &in_error_arg) {
	_log_io_message(CACHED_NAME("Error"), in_error_arg);
}

void EditorNode::add_io_warning(const String &in_warning) {
	_log_io_message(CACHED_NAME("Warning"), in_warning);
}

int EditorNode::execute_and_show_output(const String &in_title, const String &in_path, const List<String> &in_arguments, bool in_close_on_ok, bool in_close_on_errors, String *out_output) {
	if (execute_output_dialog) {
		execute_output_dialog->set_title(in_title);
		execute_output_dialog->get_ok_button()->set_disabled(true);
		execute_outputs->clear();
		execute_outputs->set_scroll_follow(true);
		EditorInterface::get_singleton()->popup_dialog_centered_ratio(execute_output_dialog);
	}

	ExecuteOutputProcess process;
	process.path = in_path;
	process.args = in_arguments;
	process.exitcode = 255;
	process.execute_output_thread.start(run_process_thread, &process);

	int shown_length = 0;
	const auto show_new_output = [&]() {
		MutexLock lock(process.execute_output_mutex);
		if (shown_length == process.output.length()) {
			return;
		}
		const String fresh_output = process.output.substr(shown_length);
		shown_length = process.output.length();
		execute_outputs->add_text(fresh_output);
		DisplaySystem::get_singleton()->process_events(); // Clears the events that piled up.
		Main::iteration();
	};
	while (!process.done.is_set()) {
		show_new_output();
		OS::get_singleton()->delay_usec(1000);
	}

	process.execute_output_thread.wait_to_finish();
	execute_outputs->add_text("\nExit Code: " + itos(process.exitcode));

	if (execute_output_dialog) {
		const bool failed = process.exitcode != 0;
		if (failed ? in_close_on_errors : in_close_on_ok) {
			execute_output_dialog->hide();
		}
		execute_output_dialog->get_ok_button()->set_disabled(false);
	}

	if (out_output) {
		*out_output = process.output;
	}
	return process.exitcode;
}
