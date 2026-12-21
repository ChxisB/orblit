/**************************************************************************/
/*  os_macos_process.mm                                                   */

#import "os_macos.h"
#import "os_macos_shell_env.h"

#include "backends/unix/os_unix_text.h"
#include "core/config/engine.h"
#include "core/io/dir_access.h"

#import <AppKit/AppKit.h>

namespace {

// How long to wait for a launched app to report back.
constexpr int64_t launch_timeout_ns = 20 * NSEC_PER_SEC;

struct LaunchResult {
	Error error = ERR_TIMEOUT;
	pid_t pid = 0;
};

typedef void (^LaunchHandler)(NSRunningApplication *, NSError *);

// Starts a request on NSWorkspace and waits for its completion handler.
LaunchResult wait_for_launch(const char *in_failure_text, void (^in_start)(LaunchHandler in_handler)) {
	__block dispatch_semaphore_t finished = dispatch_semaphore_create(0);
	__block LaunchResult result;

	in_start(^(NSRunningApplication *app, NSError *error) {
		if (error) {
			result.error = ERR_CANT_FORK;
			NSLog(@"%s: %@", in_failure_text, error.localizedDescription);
		} else {
			result.pid = [app processIdentifier];
			result.error = OK;
		}
		dispatch_semaphore_signal(finished);
	});
	dispatch_semaphore_wait(finished, dispatch_time(DISPATCH_TIME_NOW, launch_timeout_ns));
	return result;
}

NSURL *file_url(const String &in_path) {
	return [NSURL fileURLWithPath:@(in_path.utf8().get_data())];
}

NSString *ns_string(const String &in_text) {
	return [NSString stringWithUTF8String:in_text.utf8().get_data()];
}

// The engine started from the editor to run the project, not the editor itself.
bool is_project_run_from_editor() {
#ifdef TOOLS_ENABLED
	return Engine::get_singleton() && !Engine::get_singleton()->is_project_manager_hint() && !Engine::get_singleton()->is_editor_hint();
#else
	return false;
#endif
}

bool has_headless_argument(const List<String> &in_arguments) {
	for (const char *argument : OS_MacOS::headless_args) {
		if (in_arguments.find(String(argument))) {
			return true;
		}
	}
	return false;
}

// Percent-escapes what a file URL cannot hold and turns the text into a URL.
NSURL *escaped_url(NSString *in_text) {
	return [[NSURL alloc] initWithString:[in_text stringByAddingPercentEncodingWithAllowedCharacters:[NSCharacterSet URLFragmentAllowedCharacterSet]]];
}

} // namespace

Error OS_MacOS::shell_show_in_file_manager(String in_path, bool in_open_folder) {
	bool open_folder = false;
	if (in_open_folder) {
		Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		open_folder = dir->dir_exists(in_path) && !dir->is_bundle(in_path);
	}

	if (!in_path.begins_with("file://")) {
		in_path = String("file://") + in_path;
	}
	NSURL *url = escaped_url(ns_string(in_path));
	if (open_folder) {
		[[NSWorkspace sharedWorkspace] openURL:url];
	} else {
		[[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ url ]];
	}
	return OK;
}

Error OS_MacOS::shell_open(const String &in_uri) {
	NSString *text = ns_string(in_uri);
	NSURL *url = [[NSURL alloc] initWithString:text];
	if (!url || !url.scheme || [url.scheme isEqual:@"file"]) {
		// With no scheme the text is a path, so it becomes a "file://" URL with its special characters escaped.
		if (!in_uri.begins_with("file://")) {
			text = ns_string("file://" + in_uri);
		}
		url = escaped_url(text);
	}
	[[NSWorkspace sharedWorkspace] openURL:url];
	return OK;
}

Error OS_MacOS::create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id, bool in_open_console) {
	NSURL *url = file_url(in_path);
	// An app bundle starts through NSWorkspace. Anything else is a plain executable.
	if (![NSBundle bundleWithURL:url]) {
		return OS_Unix::create_process(in_path, in_arguments, out_child_id, in_open_console);
	}

	NSMutableArray *arguments = [[NSMutableArray alloc] init];
	for (const String &argument : in_arguments) {
		[arguments addObject:ns_string(argument)];
	}
	NSWorkspaceOpenConfiguration *configuration = [[NSWorkspaceOpenConfiguration alloc] init];
	[configuration setArguments:arguments];
	[configuration setCreatesNewApplicationInstance:YES];
	[configuration setEnvironment:[[NSProcessInfo processInfo] environment]];

	const LaunchResult launch = wait_for_launch("Failed to execute", ^(LaunchHandler handler) {
		[[NSWorkspace sharedWorkspace] openApplicationAtURL:url configuration:configuration completionHandler:handler];
	});
	if (launch.error == OK && out_child_id) {
		*out_child_id = static_cast<ProcessID>(launch.pid);
	}
	return launch.error;
}

Error OS_MacOS::create_instance(const List<String> &in_arguments, ProcessID *out_child_id) {
	// A headless instance never reports that it finished launching, so an app bundle would count as a failed start.
	if (has_headless_argument(in_arguments)) {
		return OS_Unix::create_process(get_executable_path(), in_arguments, out_child_id, false);
	}

	// A bundled executable starts its instances as an app bundle, so that the window is registered and activated.
	if ([[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleName"] == nil) {
		return create_process(get_executable_path(), in_arguments, out_child_id, false);
	}
	const String bundle_path = String::utf8([[[NSBundle mainBundle] bundlePath] UTF8String]);

	char working_directory[PATH_MAX];
	if (is_project_run_from_editor() && ::getcwd(working_directory, sizeof(working_directory)) != nullptr) {
		// The new instance gets the working directory of this one through the "path" argument.
		List<String> arguments(in_arguments);
		arguments.push_back("--path");
		arguments.push_back(String::utf8(working_directory));
		return create_process(bundle_path, arguments, out_child_id, false);
	}
	return create_process(bundle_path, in_arguments, out_child_id, false);
}

Error OS_MacOS::open_with_program(const String &in_program_path, const List<String> &in_paths) {
	NSURL *program_url = file_url(in_program_path);
	if (!program_url) {
		return ERR_INVALID_PARAMETER;
	}
	if (![NSBundle bundleWithURL:program_url]) {
		return OS_Unix::create_process(in_program_path, in_paths);
	}

	NSMutableArray *urls = [[NSMutableArray alloc] init];
	for (const String &path : in_paths) {
		NSURL *url = file_url(path);
		if (url) {
			[urls addObject:url];
		}
	}
	if ([urls count] == 0) {
		return ERR_INVALID_PARAMETER;
	}

	NSWorkspaceOpenConfiguration *configuration = [[NSWorkspaceOpenConfiguration alloc] init];
	[configuration setCreatesNewApplicationInstance:NO];
	return wait_for_launch("Failed to open paths", ^(LaunchHandler handler) {
		[[NSWorkspace sharedWorkspace] openURLs:urls withApplicationAtURL:program_url configuration:configuration completionHandler:handler];
	}).error;
}

bool OS_MacOS::is_process_running(const ProcessID &in_pid) const {
	NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:static_cast<pid_t>(in_pid)];
	if (!app) {
		return OS_Unix::is_process_running(in_pid);
	}
	return ![app isTerminated];
}

void OS_MacOS::start_shell_environment_load() const {
	if (shell_env_pipe || has_environment("TERM") || has_environment("__ORBLIT_SHELL_ENV_SET")) {
		return; // Already started, started from a terminal, or another instance already has the shell environment.
	}
	shell_env_pipe = popen("\"zsh\" \"-c\" \". /etc/zshrc;. /etc/zprofile;. ~/.zshenv;. ~/.zshrc;. ~/.zprofile;env\" 2>/dev/null", "r");
}

void OS_MacOS::finish_shell_environment_load() const {
	if (!shell_env_pipe) {
		return;
	}
	String output;
	char chunk[65535];
	while (fgets(chunk, sizeof(chunk), shell_env_pipe)) {
		output += unix_text_from_bytes(chunk);
	}
	pclose(shell_env_pipe);
	shell_env_pipe = nullptr;

	for (const ShellVariable &variable : macos_parse_shell_environment(output)) {
		set_environment(variable.name, variable.value);
	}
	set_environment("__ORBLIT_SHELL_ENV_SET", "1");
}
