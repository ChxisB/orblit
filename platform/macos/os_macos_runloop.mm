/**************************************************************************/
/*  os_macos_runloop.mm                                                   */

#import "application.h"
#import "application_delegate.h"
#import "display_system_macos.h"
#import "os_macos.h"

#ifdef TOOLS_ENABLED
#import "display_system_macos_embedded.h"
#endif

#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/os/main_loop.h"
#include "core/profiling/profiling.h"
#include "startup/main.h"

#include <csignal>

// MARK: - OS_MacOS

bool OS_MacOS::setup_engine() {
	@autoreleasepool {
		const Error error = Main::setup(execpath, argc, argv);
		if (error == OK) {
			return true;
		}
		// --help and --version end with ERR_HELP, which counts as success.
		set_exit_code(error == ERR_HELP ? EXIT_SUCCESS : EXIT_FAILURE);
		return false;
	}
}

void OS_MacOS::run_engine_loop(bool (^in_step)()) {
	@autoreleasepool {
		main_loop->initialize();
	}

	bool finished = false;
	while (!finished) {
		@autoreleasepool {
			@try {
				finished = in_step();
				if (!finished) {
					CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, 0);
				}
			} @catch (NSException *exception) {
				PRINT_ERROR("NSException: " + String::utf8([exception reason].UTF8String));
			}
		}
	}

	main_loop->finalize();
}

// MARK: - OS_MacOS_NSApp

static bool interrupt_received = false;

static void handle_interrupt(int in_signal) {
	if (in_signal == SIGINT) {
		interrupt_received = true;
	}
}

static void catch_interrupt_signal() {
	struct sigaction action = {};
	action.sa_handler = handle_interrupt;
	sigaction(SIGINT, &action, nullptr);
}

void OS_MacOS_NSApp::run() {
	runs_app = true;
	[NSApp run]; // Note: this call will never return. Use `OS_MacOS_NSApp::cleanup()` for cleanup.
}

void OS_MacOS_NSApp::process_frame(DisplaySystem *in_display, DisplaySystemMacOS *in_display_macos) {
	@autoreleasepool {
		@try {
			OrblitProfileFrameMark;
			OrblitProfileZone("macOS main loop");

			if (in_display_macos) {
				in_display_macos->_process_events(false);
			} else if (in_display) {
				in_display->process_events();
			}
			process_joypad_events();

			if (Main::iteration() || interrupt_received) {
				terminate();
			}
		} @catch (NSException *exception) {
			PRINT_ERROR("NSException: " + String::utf8([exception reason].UTF8String));
		}
	}
	if (wait_timer == nil) {
		CFRunLoopWakeUp(CFRunLoopGetCurrent()); // Prevent main loop from sleeping.
	}
}

void OS_MacOS_NSApp::install_frame_observer() {
	@autoreleasepool {
		main_loop->initialize();
	}
	DisplaySystem *display = DisplaySystem::get_singleton();
	DisplaySystemMacOS *display_macos = Object::cast_to<DisplaySystemMacOS>(display);

	// Frames run when the run loop is about to wait, so the app keeps handling its events between them.
	pre_wait_observer = CFRunLoopObserverCreateWithHandler(kCFAllocatorDefault, kCFRunLoopBeforeWaiting, true, 0, ^(CFRunLoopObserverRef observer, CFRunLoopActivity activity) {
		process_frame(display, display_macos);
	});
	CFRunLoopAddObserver(CFRunLoopGetCurrent(), pre_wait_observer, kCFRunLoopCommonModes);
}

void OS_MacOS_NSApp::start_main() {
	main_started = setup_engine();
	if (main_started) {
		int start_result;
		@autoreleasepool {
			start_result = Main::start();
		}
		if (start_result != EXIT_SUCCESS) {
			set_exit_code(EXIT_FAILURE);
		} else if (main_loop) {
			install_frame_observer();
			return;
		}
	}
	terminate();
}

void OS_MacOS_NSApp::terminate() {
	// Note: This method only sends app termination request. Use `OS_MacOS_NSApp::cleanup()` for cleanup.
	if (pre_wait_observer) {
		CFRunLoopRemoveObserver(CFRunLoopGetCurrent(), pre_wait_observer, kCFRunLoopCommonModes);
		CFRelease(pre_wait_observer);
		pre_wait_observer = nil;
	}

	should_terminate = true;
	[NSApp terminate:nil];
}

void OS_MacOS_NSApp::cleanup() {
	if (main_loop) {
		main_loop->finalize();
	}
	if (main_started) {
		@autoreleasepool {
			Main::cleanup();
		}
	}
	cleanup_profiler();
}

OS_MacOS_NSApp::OS_MacOS_NSApp(const char *in_execpath, int in_argc, char **in_argv) :
		OS_MacOS(in_execpath, in_argc, in_argv) {
	// Implicitly create shared NSApplication instance.
	[OrblitApplication sharedApplication];

	// In case we are unbundled, make us a proper UI application.
	[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

	// The menu bar has to be set up between sharedApplication above and
	// finishLaunching below, so that it works as it does under NSApplicationMain.
	NSMenu *main_menu = [[NSMenu alloc] initWithTitle:@""];
	[NSApp setMainMenu:main_menu];

	delegate = [[OrblitApplicationDelegate alloc] initWithOS:this];
	RETURN_IF_NULL(delegate);
	[NSApp setDelegate:delegate];
	[NSApp registerUserInterfaceItemSearchHandler:delegate];

	catch_interrupt_signal();
}

// MARK: - OS_MacOS_Headless

void OS_MacOS_Headless::alert(const String &in_alert, const String &in_title) {
	PRINT_WARNING(in_alert);
}

void OS_MacOS_Headless::run() {
	CFRunLoopGetCurrent();
	if (!setup_engine()) {
		return;
	}

	int start_result;
	@autoreleasepool {
		start_result = Main::start();
	}
	if (start_result == EXIT_SUCCESS && main_loop) {
		run_engine_loop(^bool {
			if (Input::get_singleton()) {
				Input::get_singleton()->flush_buffered_events();
			}
			return Main::iteration();
		});
	}
	Main::cleanup();
}

OS_MacOS_Headless::OS_MacOS_Headless(const char *in_execpath, int in_argc, char **in_argv) :
		OS_MacOS(in_execpath, in_argc, in_argv) {
}

// MARK: - OS_MacOS_Embedded

#ifdef TOOLS_ENABLED

void OS_MacOS_Embedded::alert(const String &in_alert, const String &in_title) {
	if (EngineDebugger::get_singleton()) {
		Array message = { in_alert, in_title };
		EngineDebugger::get_singleton()->send_message("game_view:alert", message);
	} else {
		PRINT_WARNING(in_alert);
	}
}

void OS_MacOS_Embedded::run() {
	CFRunLoopGetCurrent();
	if (!setup_engine()) {
		return;
	}

	int start_result;
	@autoreleasepool {
		start_result = Main::start();
	}

	DisplaySystemMacOSEmbedded *display = Object::cast_to<DisplaySystemMacOSEmbedded>(DisplaySystem::get_singleton());
	if (!display) {
		RETURN_AFTER_ERROR_MSG("DisplaySystemMacOSEmbedded is not initialized.");
	}

	if (start_result == EXIT_SUCCESS && main_loop) {
		run_engine_loop(^bool {
			OrblitProfileFrameMark;
			OrblitProfileZone("macOS embedded main loop");

			display->process_events();
			process_joypad_events();
			return Main::iteration();
		});
	}
	Main::cleanup();
}

OS_MacOS_Embedded::OS_MacOS_Embedded(const char *in_execpath, int in_argc, char **in_argv) :
		OS_MacOS(in_execpath, in_argc, in_argv) {
	DisplaySystemMacOSEmbedded::register_embedded_driver();
}

#endif // TOOLS_ENABLED
