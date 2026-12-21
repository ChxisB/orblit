/**************************************************************************/
/*  os_unix_process.cpp                                                   */

#include "os_unix_process.h"

#ifdef UNIX_ENABLED

#include "backends/unix/os_unix_text.h"

#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdio>

int unix_wait_for_child(pid_t in_pid, int *out_status, int in_options, pid_t *out_pid) {
	while (true) {
		const pid_t finished = waitpid(in_pid, out_status, in_options);
		if (finished != -1) {
			if (out_pid) {
				*out_pid = finished;
			}
			return 0;
		}
		// A debugger interrupts the wait with a signal, and the wait has to go on.
		// See https://stackoverflow.com/a/45472920/730797.
		if (errno != EINTR) {
			return errno;
		}
	}
}

void UnixChildTable::add(pid_t in_pid) {
	MutexLock lock(mutex);
	children.insert(in_pid, Child());
}

bool UnixChildTable::check_running(pid_t in_pid, int *out_status) {
	Child *child = children.getptr(in_pid);
	if (child && !child->running) {
		if (out_status) {
			*out_status = child->exit_code;
		}
		return false;
	}

	pid_t finished = -1;
	int status = 0;
	const int result = unix_wait_for_child(in_pid, &status, WNOHANG, &finished);
	if (result == 0 && finished == 0) {
		return true;
	}
	RETURN_VALUE_IF_MSG(result != 0 && errno == ECHILD, false, vformat("The process %d does not exist or is not a child of the calling process.", (int)in_pid));
	RETURN_VALUE_IF_MSG(result != 0, false, vformat("waitpid for process %d failed with errno: %d", (int)in_pid, errno));

	status = WIFEXITED(status) ? WEXITSTATUS(status) : status;
	if (child) {
		child->running = false;
		child->exit_code = status;
	}
	if (out_status) {
		*out_status = status;
	}
	return false;
}

bool UnixChildTable::is_running(pid_t in_pid) {
	MutexLock lock(mutex);
	return check_running(in_pid, nullptr);
}

int UnixChildTable::exit_code(pid_t in_pid) {
	MutexLock lock(mutex);
	int code = 0;
	return check_running(in_pid, &code) ? -1 : code;
}

#ifndef __EMSCRIPTEN__
UnixArguments::UnixArguments(const String &in_path, const List<String> &in_arguments) {
	storage.push_back(in_path.utf8());
	for (const String &argument : in_arguments) {
		storage.push_back(argument.utf8());
	}
	for (int i = 0; i < storage.size(); i++) {
		pointers.push_back(const_cast<char *>(storage[i].get_data()));
	}
	pointers.push_back(nullptr);
}

void UnixArguments::replace_process() {
	execvp(pointers[0], pointers.ptrw());
	fprintf(stderr, "Could not create child process: %s\n", pointers[0]);
	raise(SIGKILL);
}

static void close_if_open(int &io_descriptor) {
	if (io_descriptor >= 0) {
		::close(io_descriptor);
		io_descriptor = -1;
	}
}

bool UnixStdioPipes::open_all() {
	int *const pairs[] = { input, output, error };
	for (int *pair : pairs) {
		if (pipe(pair) != 0) {
			close_all();
			return false;
		}
	}
	return true;
}

void UnixStdioPipes::close_all() {
	for (int *pair : { input, output, error }) {
		close_if_open(pair[0]);
		close_if_open(pair[1]);
	}
}

pid_t unix_spawn(UnixArguments &io_arguments, const UnixSpawnOptions &in_options) {
	const pid_t child = fork();
	if (child != 0) {
		return child;
	}

	if (in_options.new_session) {
		setsid();
	}
	if (UnixStdioPipes *pipes = in_options.pipes) {
		dup2(pipes->input[0], STDIN_FILENO);
		dup2(pipes->output[1], STDOUT_FILENO);
		dup2(pipes->error[1], STDERR_FILENO);
		pipes->close_all();
	}
	io_arguments.replace_process();
	return child;
}

String unix_shell_command(const String &in_path, const List<String> &in_arguments, bool in_read_stderr) {
	String command = "\"" + in_path + "\"";
	for (const String &argument : in_arguments) {
		command += " \"" + argument + "\"";
	}
	return command + (in_read_stderr ? " 2>&1" : " 2>/dev/null");
}

Error unix_capture_output(const String &in_command, String &out_text, Mutex *in_text_mutex, int *out_exit_code) {
	FILE *stream = popen(in_command.utf8().get_data(), "r");
	RETURN_VALUE_IF_NULL_MSG(stream, ERR_CANT_OPEN, "Cannot create pipe from command: " + in_command + ".");

	constexpr int chunk_size = 65535;
	char chunk[chunk_size];
	while (fgets(chunk, chunk_size, stream)) {
		if (in_text_mutex) {
			in_text_mutex->lock();
		}
		out_text += unix_text_from_bytes(chunk);
		if (in_text_mutex) {
			in_text_mutex->unlock();
		}
	}
	const int status = pclose(stream);
	if (out_exit_code) {
		*out_exit_code = WEXITSTATUS(status);
	}
	return OK;
}
#endif // __EMSCRIPTEN__

#endif // UNIX_ENABLED
