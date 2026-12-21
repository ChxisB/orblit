/**************************************************************************/
/*  os_unix_process.h                                                     */

#pragma once

#ifdef UNIX_ENABLED

#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/os/mutex.h"
#include "core/os/os.h"

#include <sys/types.h>

// Waits for a child, and repeats the wait when a signal interrupts it. Returns
// 0 or the errno that stopped the wait. With WNOHANG, out_pid is 0 while the
// child still runs.
int unix_wait_for_child(pid_t in_pid, int *out_status, int in_options, pid_t *out_pid = nullptr);

// Remembers the children this process started, so a child that was already
// reaped still has an exit code to report.
class UnixChildTable final {
	struct Child {
		bool running = true;
		int exit_code = -1;
	};

	HashMap<ProcessID, Child> children;
	Mutex mutex;

	bool check_running(pid_t in_pid, int *out_status);

public:
	void add(pid_t in_pid);
	bool is_running(pid_t in_pid);

	// Returns -1 while the child runs.
	int exit_code(pid_t in_pid);
};

#ifndef __EMSCRIPTEN__
// The argument vector for execvp, built before the fork so the child only has to exec.
class UnixArguments final {
	Vector<CharString> storage;
	Vector<char *> pointers;

public:
	UnixArguments(const String &in_path, const List<String> &in_arguments);

	// Does not return unless the program cannot be started. In that case it
	// logs to the standard error stream and kills the calling process.
	void replace_process();
};

// Three pipes that carry the standard streams of a child.
// Index 0 of each pair is the read end and index 1 the write end.
struct UnixStdioPipes {
	int input[2] = { -1, -1 };
	int output[2] = { -1, -1 };
	int error[2] = { -1, -1 };

	// Closes every end that is open. Returns false if a pipe cannot be made.
	[[nodiscard]] bool open_all();
	void close_all();
};

struct UnixSpawnOptions {
	// Gives the child its own session, so that it is not left as a zombie.
	bool new_session = false;
	// Connects the child streams to these pipes. The caller keeps its own ends.
	UnixStdioPipes *pipes = nullptr;
};

// Returns the child id, or -1 when the fork fails.
pid_t unix_spawn(UnixArguments &io_arguments, const UnixSpawnOptions &in_options);

String unix_shell_command(const String &in_path, const List<String> &in_arguments, bool in_read_stderr);

// Runs a command through the shell and appends what it prints to out_text.
// The mutex guards out_text and may be null.
Error unix_capture_output(const String &in_command, String &out_text, Mutex *in_text_mutex, int *out_exit_code);
#endif // __EMSCRIPTEN__

#endif // UNIX_ENABLED
