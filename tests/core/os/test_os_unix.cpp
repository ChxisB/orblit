/**************************************************************************/
/*  test_os_unix.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_os_unix)

#ifdef UNIX_ENABLED

#include "backends/unix/os_unix_iconv.h"
#include "backends/unix/os_unix_memory.h"
#include "backends/unix/os_unix_paths.h"
#include "backends/unix/os_unix_process.h"
#include "backends/unix/os_unix_stdio.h"
#include "backends/unix/os_unix_text.h"
#include "backends/unix/os_unix_time.h"
#include "core/os/os.h"

#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstdio>

namespace TestOSUnix {

TEST_CASE("[OSUnix] Standard handle types") {
	int descriptors[2];
	REQUIRE(pipe(descriptors) == 0);
	FILE *read_end = fdopen(descriptors[0], "r");
	FILE *write_end = fdopen(descriptors[1], "w");
	CHECK(unix_std_handle_type(read_end) == OS::STD_HANDLE_PIPE);
	CHECK(unix_std_handle_type(write_end) == OS::STD_HANDLE_PIPE);
	fclose(read_end);
	fclose(write_end);

	FILE *file = tmpfile();
	REQUIRE(file != nullptr);
	CHECK(unix_std_handle_type(file) == OS::STD_HANDLE_FILE);
	fclose(file);

	// A character device is neither a terminal nor a pipe nor a file.
	FILE *null_device = fopen("/dev/null", "r");
	REQUIRE(null_device != nullptr);
	CHECK(unix_std_handle_type(null_device) == OS::STD_HANDLE_UNKNOWN);
	fclose(null_device);
}

TEST_CASE("[OSUnix] Text from bytes") {
	const String valid = unix_text_from_bytes("caf\xc3\xa9");
	CHECK(valid.length() == 4);
	CHECK(valid[3] == 0xe9);

	// A lone 0xE9 is not UTF-8, so it is read as Latin-1.
	const String latin = unix_text_from_bytes("caf\xe9");
	CHECK(latin.length() == 4);
	CHECK(latin[3] == 0xe9);

	CHECK(unix_text_from_bytes("").is_empty());
}

TEST_CASE("[OSUnix] Working directory") {
	String directory;
	REQUIRE(unix_read_working_directory(directory));
	CHECK(directory.is_absolute_path());
	CHECK(directory == OS::get_singleton()->get_cwd());
}

TEST_CASE("[OSUnix] Time zone offsets") {
	CHECK(unix_offset_minutes("+0000") == 0);
	CHECK(unix_offset_minutes("+0530") == 330);
	CHECK(unix_offset_minutes("+1245") == 765);
	CHECK(unix_offset_minutes("-0500") == -300);
	CHECK(unix_offset_minutes("-0100") == -60);
}

TEST_CASE("[OSUnix] Date and time from broken-down time") {
	// The epoch fell on a Thursday.
	tm epoch = {};
	const time_t zero = 0;
	gmtime_r(&zero, &epoch);
	const OS::DateTime date = unix_datetime(epoch);
	CHECK(date.year == 1970);
	CHECK(date.month == MONTH_JANUARY);
	CHECK(date.day == 1);
	CHECK(date.weekday == WEEKDAY_THURSDAY);
	CHECK(date.hour == 0);
	CHECK(date.minute == 0);
	CHECK(date.second == 0);

	const OS::TimeZoneInfo zone = unix_time_zone(epoch);
	CHECK(zone.bias == 0);
	CHECK_FALSE(zone.name.is_empty());
}

TEST_CASE("[OSUnix] Clock and sleep") {
	UnixClock clock;
	clock.start();
	const uint64_t before = clock.elapsed_usec();
	unix_sleep_usec(20000);
	const uint64_t after = clock.elapsed_usec();
	CHECK(after >= before + 19000);
	CHECK(after < before + 2000000);

	CHECK(unix_epoch_seconds() > 1.6e9);
}

TEST_CASE("[OSUnix] Memory figures from /proc/meminfo lines") {
	UnixProcMeminfo meminfo;
	meminfo.read_line("MemTotal:       16384 kB");
	meminfo.read_line("MemFree:         1024 kB");
	meminfo.read_line("Buffers:          512 kB");
	meminfo.read_line("SwapFree:        2048 kB");
	const UnixMemoryFigures figures = meminfo.figures();
	CHECK(figures.physical == 16384 * 1024);
	CHECK(figures.free == 1024 * 1024);
	CHECK(figures.available == (1024 + 2048) * 1024);

	UnixProcMeminfo empty;
	const UnixMemoryFigures unknown = empty.figures();
	CHECK(unknown.physical == -1);
	CHECK(unknown.free == -1);
	CHECK(unknown.available == -1);

	// A value without its unit is ignored.
	UnixProcMeminfo malformed;
	malformed.read_line("MemTotal: 4096");
	CHECK(malformed.figures().physical == -1);
}

TEST_CASE("[OSUnix] Memory info of the system") {
	const Dictionary info = unix_memory_info();
	CHECK(info.size() == 4);
	CHECK(int64_t(info["physical"]) > 0);
	CHECK(int64_t(info["stack"]) > 0);
	CHECK(info.has("free"));
	CHECK(info.has("available"));
}

TEST_CASE("[OSUnix] Path expansion") {
	OS *os = OS::get_singleton();
	os->set_environment("ORBLIT_TEST_EXPAND", "value");
	os->set_environment("ORBLIT_TEST_EXPAND_UNDER", "x_y");

	CHECK(unix_expand_path(*os, "/a/$ORBLIT_TEST_EXPAND/b") == "/a/value/b");
	CHECK(unix_expand_path(*os, "$ORBLIT_TEST_EXPAND-$ORBLIT_TEST_EXPAND_UNDER") == "value-x_y");
	CHECK(unix_expand_path(*os, "$ORBLIT_TEST_EXPAND.txt") == "value.txt");
	// An unset name, a lone dollar sign and a digit after it stay as written.
	CHECK(unix_expand_path(*os, "/a/$ORBLIT_TEST_NOT_SET/b") == "/a/$ORBLIT_TEST_NOT_SET/b");
	CHECK(unix_expand_path(*os, "/a/b$") == "/a/b$");
	CHECK(unix_expand_path(*os, "/a/$1/b") == "/a/$1/b");
	CHECK(unix_expand_path(*os, "$$ORBLIT_TEST_EXPAND") == "$value");
	CHECK(unix_expand_path(*os, "plain/path") == "plain/path");

	const String home = os->get_environment("HOME");
	if (!home.is_empty()) {
		CHECK(unix_expand_path(*os, "~") == home);
		CHECK(unix_expand_path(*os, "~/x") == home + "/x");
	}
	CHECK(unix_expand_path(*os, "~other/x") == "~other/x");

	os->unset_environment("ORBLIT_TEST_EXPAND");
	os->unset_environment("ORBLIT_TEST_EXPAND_UNDER");
}

TEST_CASE("[OSUnix] Conversion between encodings") {
	UnixIconv iconv;
	if (!iconv.is_usable()) {
		return;
	}

	PackedByteArray latin;
	for (const uint8_t byte : { uint8_t('c'), uint8_t('a'), uint8_t('f'), uint8_t(0xe9) }) {
		latin.push_back(byte);
	}
	LocalVector<char> utf8;
	REQUIRE(iconv.to_utf8("ISO-8859-1", latin, utf8));
	CHECK(String::utf8(utf8.ptr(), utf8.size()) == String::utf8("caf\xc3\xa9"));

	// One byte that needs two bytes of output used to stall the conversion.
	PackedByteArray single;
	single.push_back(0xe9);
	REQUIRE(iconv.to_utf8("ISO-8859-1", single, utf8));
	CHECK(utf8.size() == 2);

	PackedByteArray empty;
	REQUIRE(iconv.to_utf8("UTF-8", empty, utf8));
	CHECK(utf8.size() == 0);

	PackedByteArray bytes;
	REQUIRE(iconv.from_utf8("ISO-8859-1", String::utf8("caf\xc3\xa9"), bytes));
	// The terminating zero is converted as well.
	REQUIRE(bytes.size() == 5);
	CHECK(bytes[3] == 0xe9);
	CHECK(bytes[4] == 0);

	// UTF-16 starts with a byte order mark, so one character needs more room than its input.
	REQUIRE(iconv.from_utf8("UTF-16LE", "a", bytes));
	CHECK(bytes.size() == 4);
	CHECK(bytes[0] == 'a');
	REQUIRE(iconv.from_utf8("UTF-16", "a", bytes));
	CHECK(bytes.size() > 4);
}

TEST_CASE("[OSUnix] Conversion failures") {
	UnixIconv iconv;
	if (!iconv.is_usable()) {
		return;
	}
	MUTE_ERROR_PRINTING
	LocalVector<char> text;
	PackedByteArray bytes;
	PackedByteArray input;
	input.push_back('A');
	CHECK_FALSE(iconv.to_utf8("NO-SUCH-ENCODING", input, text));
	CHECK_FALSE(iconv.from_utf8("NO-SUCH-ENCODING", "A", bytes));

	// 0xFF can never start UTF-8.
	PackedByteArray invalid;
	invalid.push_back(0xff);
	CHECK_FALSE(iconv.to_utf8("UTF-8", invalid, text));
	UNMUTE_ERROR_PRINTING
}

#if defined(MACOS_ENABLED) || defined(LINUXBSD_ENABLED)

static List<String> shell_arguments(const String &in_script) {
	List<String> arguments;
	arguments.push_back("-c");
	arguments.push_back(in_script);
	return arguments;
}

static void wait_until_finished(UnixChildTable &io_table, pid_t in_pid) {
	for (int attempt = 0; attempt < 500 && io_table.is_running(in_pid); attempt++) {
		unix_sleep_usec(10000);
	}
}

TEST_CASE("[OSUnix] Shell command line") {
	List<String> arguments;
	arguments.push_back("a");
	arguments.push_back("b c");
	CHECK(unix_shell_command("/bin/tool", arguments, true) == "\"/bin/tool\" \"a\" \"b c\" 2>&1");
	CHECK(unix_shell_command("/bin/tool", List<String>(), false) == "\"/bin/tool\" 2>/dev/null");
}

TEST_CASE("[OSUnix] Captured output and exit code") {
	String text;
	int exit_code = -1;
	Mutex mutex;
	const String command = unix_shell_command("/bin/sh", shell_arguments("printf 'a\\nb'; exit 2"), false);
	CHECK(unix_capture_output(command, text, &mutex, &exit_code) == OK);
	CHECK(text == "a\nb");
	CHECK(exit_code == 2);

	// Bytes that are not UTF-8 are read as Latin-1.
	text = "";
	CHECK(unix_capture_output(unix_shell_command("/bin/sh", shell_arguments("printf '\\351'"), false), text, nullptr, nullptr) == OK);
	CHECK(text.length() == 1);
	CHECK(text[0] == 0xe9);

	// What the command prints on its error stream is only kept when asked for.
	text = "";
	CHECK(unix_capture_output(unix_shell_command("/bin/sh", shell_arguments("echo out; echo err 1>&2"), true), text, nullptr, nullptr) == OK);
	CHECK(text == "out\nerr\n");
}

TEST_CASE("[OSUnix] Child exit codes are remembered") {
	UnixChildTable table;
	UnixArguments arguments("/bin/sh", shell_arguments("exit 3"));
	const pid_t pid = unix_spawn(arguments, UnixSpawnOptions());
	REQUIRE(pid > 0);
	table.add(pid);

	wait_until_finished(table, pid);
	CHECK_FALSE(table.is_running(pid));
	CHECK(table.exit_code(pid) == 3);
	// The child is already reaped, and the table still knows the code.
	CHECK(table.exit_code(pid) == 3);
}

TEST_CASE("[OSUnix] A running child has no exit code yet") {
	UnixChildTable table;
	UnixArguments arguments("/bin/sh", shell_arguments("sleep 30"));
	UnixSpawnOptions options;
	options.new_session = true;
	const pid_t pid = unix_spawn(arguments, options);
	REQUIRE(pid > 0);
	table.add(pid);

	CHECK(table.is_running(pid));
	CHECK(table.exit_code(pid) == -1);

	REQUIRE(kill(pid, SIGKILL) == 0);
	wait_until_finished(table, pid);
	CHECK_FALSE(table.is_running(pid));
	// Not a normal exit, so the raw status comes back.
	CHECK(table.exit_code(pid) == SIGKILL);
}

TEST_CASE("[OSUnix] A process that is not a child is not running") {
	UnixChildTable table;
	MUTE_ERROR_PRINTING
	CHECK_FALSE(table.is_running(999999));
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[OSUnix] Waiting for a child") {
	UnixArguments arguments("/bin/sh", shell_arguments("exit 9"));
	const pid_t pid = unix_spawn(arguments, UnixSpawnOptions());
	REQUIRE(pid > 0);

	int status = 0;
	CHECK(unix_wait_for_child(pid, &status, 0) == 0);
	CHECK(WIFEXITED(status));
	CHECK(WEXITSTATUS(status) == 9);

	// With nothing left to wait for, the error of the system is returned.
	CHECK(unix_wait_for_child(pid, &status, 0) == ECHILD);
}

TEST_CASE("[OSUnix] Pipes carry the streams of a child") {
	UnixStdioPipes pipes;
	REQUIRE(pipes.open_all());

	UnixArguments arguments("/bin/cat", List<String>());
	UnixSpawnOptions options;
	options.pipes = &pipes;
	const pid_t pid = unix_spawn(arguments, options);
	REQUIRE(pid > 0);
	// The child holds its own ends.
	close(pipes.input[0]);
	close(pipes.output[1]);
	close(pipes.error[1]);

	const char message[] = "ping";
	REQUIRE(write(pipes.input[1], message, 4) == 4);
	close(pipes.input[1]);
	char reply[8] = {};
	CHECK(read(pipes.output[0], reply, sizeof(reply)) == 4);
	CHECK(String(reply) == "ping");
	close(pipes.output[0]);
	close(pipes.error[0]);

	int status = 0;
	CHECK(unix_wait_for_child(pid, &status, 0) == 0);
	CHECK(WEXITSTATUS(status) == 0);
}

TEST_CASE("[OSUnix] Closing the pipes") {
	UnixStdioPipes pipes;
	REQUIRE(pipes.open_all());
	CHECK(pipes.input[0] >= 0);
	CHECK(pipes.error[1] >= 0);
	pipes.close_all();
	CHECK(pipes.input[0] == -1);
	CHECK(pipes.output[1] == -1);
	CHECK(pipes.error[0] == -1);
	// Closing twice is harmless.
	pipes.close_all();
}

TEST_CASE("[OSUnix] A program that cannot start ends the child") {
	UnixArguments arguments("/nonexistent/orblit_program", List<String>());
	const pid_t pid = unix_spawn(arguments, UnixSpawnOptions());
	REQUIRE(pid > 0);

	int status = 0;
	CHECK(unix_wait_for_child(pid, &status, 0) == 0);
	CHECK(WIFSIGNALED(status));
	CHECK(WTERMSIG(status) == SIGKILL);
}

#endif // MACOS_ENABLED || LINUXBSD_ENABLED

} // namespace TestOSUnix

#endif // UNIX_ENABLED
