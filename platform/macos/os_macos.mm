/**************************************************************************/
/*  os_macos.mm                                                           */

#import "os_macos.h"

#import "dir_access_macos.h"
#import "display_system_macos.h"
#import "os_macos_cf.h"
#import "os_macos_sandbox.h"
#import "os_macos_version.h"

#include "backends/apple/os_log_logger.h"
#include "core/crypto/crypto_core.h"
#include "core/io/file_access.h"
#include "core/os/main_loop.h"
#include "core/version_generated.gen.h"

#ifdef SDL_ENABLED
#include "backends/sdl/joypad_sdl.h"
#endif

#include <dlfcn.h>
#include <libproc.h>
#include <sys/sysctl.h>

namespace {

// Reads a text value from the kernel. Returns how many bytes it gave, or -1 on failure.
ssize_t read_sysctl_text(const char *in_name, String &out_text) {
	char buffer[256];
	size_t length = sizeof(buffer);
	if (sysctlbyname(in_name, &buffer, &length, nullptr, 0) != 0) {
		return -1;
	}
	out_text = String::utf8(buffer, length);
	return length;
}

String utf8_string(NSString *in_text) {
	String text;
	if (in_text) {
		text.append_utf8([in_text UTF8String]);
	}
	return text;
}

// A tool that moves windows around needs the loop to wake for events while the engine waits.
bool is_window_manager_running() {
	NSArray<NSRunningApplication *> *running = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.crowdcafe.windowmagnet"];
	return running && running.count > 0;
}

bool search_path_directory(OS::SystemDir in_dir, NSSearchPathDirectory &out_directory) {
	switch (in_dir) {
		case OS::SYSTEM_DIR_DESKTOP:
			out_directory = NSDesktopDirectory;
			return true;
		case OS::SYSTEM_DIR_DOCUMENTS:
			out_directory = NSDocumentDirectory;
			return true;
		case OS::SYSTEM_DIR_DOWNLOADS:
			out_directory = NSDownloadsDirectory;
			return true;
		case OS::SYSTEM_DIR_MOVIES:
			out_directory = NSMoviesDirectory;
			return true;
		case OS::SYSTEM_DIR_MUSIC:
			out_directory = NSMusicDirectory;
			return true;
		case OS::SYSTEM_DIR_PICTURES:
			out_directory = NSPicturesDirectory;
			return true;
		default:
			return false;
	}
}

// A framework keeps its binary inside the bundle. A folder without a bundle
// description may still hold a binary named like the folder.
String get_framework_executable(const String &in_path) {
	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);

	NSURL *url = [NSURL fileURLWithPath:@(in_path.utf8().get_data())];
	NSBundle *bundle = url ? [NSBundle bundleWithURL:url] : nil;
	if (bundle) {
		const String executable = String::utf8([[bundle executablePath] UTF8String]);
		if (access->file_exists(executable)) {
			return executable;
		}
	}

	const String same_name = in_path.path_join(in_path.get_file().get_basename());
	if (access->dir_exists(in_path) && access->file_exists(same_name)) {
		return same_name;
	}
	// Not a framework, so it is loaded as a .dylib.
	return in_path;
}

// Tries the path as given, then the executable folder, then the Frameworks folder beside it.
String find_library_file(const OS &in_os, const String &in_path) {
	const String executable_folder = in_os.get_executable_path().get_base_dir();
	const String name = in_path.get_file();
	for (const String &candidate : { in_path, executable_folder.path_join(name), executable_folder.path_join("../Frameworks").path_join(name) }) {
		const String file = get_framework_executable(candidate);
		if (FileAccess::exists(file)) {
			return file;
		}
	}
	// System libraries under /usr/lib are not files on disk. They load from the shared cache.
	return in_path;
}

// One certificate in PEM form. The scratch array holds the base64 text.
String pem_certificate(SecCertificateRef in_certificate, PackedByteArray &io_scratch) {
	const CFOwned<CFDataRef> der(SecCertificateCopyData(in_certificate));
	const int der_length = CFDataGetLength(der.get());
	if (io_scratch.size() < der_length * 3) {
		io_scratch.resize(der_length * 3);
	}
	size_t base64_length = 0;
	const Error error = CryptoCore::b64_encode(io_scratch.ptrw(), io_scratch.size(), &base64_length, (unsigned char *)CFDataGetBytePtr(der.get()), der_length);
	RETURN_VALUE_IF(error != OK, String());
	return "-----BEGIN CERTIFICATE-----\n" + String::ascii(Span((char *)io_scratch.ptr(), base64_length)) + "\n-----END CERTIFICATE-----\n";
}

} // namespace

void OS_MacOS::add_frame_delay(bool in_can_draw, bool in_wake_for_events) {
	if (!in_wake_for_events && !is_window_manager_running()) {
		OS_Unix::add_frame_delay(in_can_draw, false);
		return;
	}

	const uint64_t delay = get_frame_delay(in_can_draw);
	if (delay == 0) {
		return;
	}
	release_wait_timer();
	const CFAbsoluteTime fire_time = CFAbsoluteTimeGetCurrent() + (double(delay) / 1000000.0);
	wait_timer = CFRunLoopTimerCreateWithHandler(kCFAllocatorDefault, fire_time, 0, 0, 0, ^(CFRunLoopTimerRef timer) {
		release_wait_timer();
	});
	CFRunLoopAddTimer(CFRunLoopGetCurrent(), wait_timer, kCFRunLoopCommonModes);
}

void OS_MacOS::release_wait_timer() {
	if (!wait_timer) {
		return;
	}
	CFRunLoopTimerInvalidate(wait_timer);
	CFRelease(wait_timer);
	wait_timer = nil;
}

void OS_MacOS::initialize() {
	crash_handler.initialize();

	initialize_core();
}

void OS_MacOS::initialize_core() {
	OS_Unix::initialize_core();

	for (const DirAccess::AccessType type : { DirAccess::ACCESS_RESOURCES, DirAccess::ACCESS_USERDATA, DirAccess::ACCESS_FILESYSTEM }) {
		DirAccess::make_default<DirAccessMacOS>(type);
	}
}

void OS_MacOS::finalize() {
	if (is_sandboxed()) {
		for (id bookmark in macos_stored_bookmarks()) {
			[macos_resolve_bookmark(bookmark) stopAccessingSecurityScopedResource];
		}
	}

#ifdef COREMIDI_ENABLED
	midi_driver.close();
#endif

	delete_main_loop();

#ifdef SDL_ENABLED
	heap_delete(joypad_sdl);
#endif
}

void OS_MacOS::initialize_joypads() {
#ifdef SDL_ENABLED
	joypad_sdl = heap_new(JoypadSDL());
	if (joypad_sdl->initialize() != OK) {
		PRINT_ERROR("Couldn't initialize SDL joypad input driver.");
		heap_delete(joypad_sdl);
		joypad_sdl = nullptr;
	}
#endif
}

void OS_MacOS::process_joypad_events() {
#ifdef SDL_ENABLED
	if (joypad_sdl) {
		joypad_sdl->process_events();
	}
#endif
}

void OS_MacOS::set_main_loop(MainLoop *in_main_loop) {
	main_loop = in_main_loop;
}

void OS_MacOS::delete_main_loop() {
	if (!main_loop) {
		return;
	}

	heap_delete(main_loop);
	main_loop = nullptr;
}

MainLoop *OS_MacOS::get_main_loop() const {
	return main_loop;
}

void OS_MacOS::set_cmdline_platform_args(const List<String> &in_args) {
	launch_service_args = in_args;
}

List<String> OS_MacOS::get_cmdline_platform_args() const {
	return List<String>(launch_service_args);
}

String OS_MacOS::get_model_name() const {
	String model;
	if (read_sysctl_text("hw.model", model) > 0) {
		return model;
	}
	return OS_Unix::get_model_name();
}

String OS_MacOS::get_processor_name() const {
	String name;
	if (read_sysctl_text("machdep.cpu.brand_string", name) >= 0) {
		return name;
	}
	RETURN_VALUE_AFTER_ERROR_MSG("", String("Couldn't get the CPU model name. Returning an empty string."));
}

bool OS_MacOS::is_sandboxed() const {
	return has_environment("APP_SANDBOX_CONTAINER_ID");
}

bool OS_MacOS::request_permission(const String &in_name_arg) {
	if (in_name_arg != "macos.permission.RECORD_SCREEN") {
		return false;
	}
	if (CGPreflightScreenCaptureAccess()) {
		return true;
	}
	CGRequestScreenCaptureAccess();
	return false;
}

Vector<String> OS_MacOS::get_granted_permissions() const {
	Vector<String> granted;
	if (CGPreflightScreenCaptureAccess()) {
		granted.push_back("macos.permission.RECORD_SCREEN");
	}
	if (is_sandboxed()) {
		for (id bookmark in macos_stored_bookmarks()) {
			NSURL *url = macos_resolve_bookmark(bookmark);
			if (url) {
				granted.push_back(String::utf8([[url path] UTF8String]));
			}
		}
	}
	return granted;
}

void OS_MacOS::revoke_granted_permissions() {
	if (is_sandboxed()) {
		macos_store_bookmarks(nil);
	}
}

#ifdef TOOLS_ENABLED

bool OS_MacOS::is_debugger_attached() {
	// A tracing parent sets P_TRACED in the process information. Failing to read it counts as no debugger.
	int query[] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid() };
	kinfo_proc info = {};
	size_t size = sizeof(info);
	if (sysctl(query, std::size(query), &info, &size, nullptr, 0) != 0) {
		perror("sysctl");
		return false;
	}
	return (info.kp_proc.p_flag & P_TRACED) != 0;
}

void OS_MacOS::wait_for_debugger(uint32_t in_msec) {
	if (in_msec == 0) {
		return;
	}

	const CFAbsoluteTime deadline = CFAbsoluteTimeGetCurrent() + in_msec / 1000.0;
	NSTimer *timer = [NSTimer timerWithTimeInterval:0.100
											repeats:YES
											  block:^(NSTimer *t) {
												  if (is_debugger_attached() || CFAbsoluteTimeGetCurrent() > deadline) {
													  [NSApp stopModalWithCode:NSModalResponseContinue];
													  [t invalidate];
												  }
											  }];
	[[NSRunLoop mainRunLoop] addTimer:timer forMode:NSModalPanelRunLoopMode];

	alert(vformat("Attach debugger to pid: %d", getpid()));
	print("continue...");
}

#endif // TOOLS_ENABLED

String OS_MacOS::get_name() const {
	return "macOS";
}

String OS_MacOS::get_distribution_name() const {
	return get_name();
}

String OS_MacOS::get_version() const {
	const NSOperatingSystemVersion version = [NSProcessInfo processInfo].operatingSystemVersion;
	return vformat("%d.%d.%d", (int64_t)version.majorVersion, (int64_t)version.minorVersion, (int64_t)version.patchVersion);
}

String OS_MacOS::get_version_alias() const {
	const NSOperatingSystemVersion version = [NSProcessInfo processInfo].operatingSystemVersion;
	return vformat("%s (%s)", macos_release_name(version.majorVersion, version.minorVersion), get_version());
}

void OS_MacOS::alert(const String &in_alert, const String &in_title) {
	NSAlert *window = [[NSAlert alloc] init];
	NSTextField *text_field = [NSTextField labelWithString:[NSString stringWithUTF8String:in_alert.utf8().get_data()]];
	[text_field setAlignment:NSTextAlignmentCenter];
	[window addButtonWithTitle:@"OK"];
	[window setMessageText:[NSString stringWithUTF8String:in_title.utf8().get_data()]];
	[window setAccessoryView:text_field];
	[window setAlertStyle:NSAlertStyleWarning];

	// The alert takes the focus, so the window that had it gets it back afterwards.
	id key_window = [[NSApplication sharedApplication] keyWindow];
	[window runModal];
	[key_window makeKeyAndOrderFront:nil];
}

Error OS_MacOS::open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg) {
	const String path = find_library_file(*this, in_path);

	in_library_handle = dlopen(path.utf8().get_data(), RTLD_NOW);
	RETURN_VALUE_IF_NULL_MSG(in_library_handle, ERR_CANT_OPEN, vformat("Can't open dynamic library: %s. Error: %s.", in_path, dlerror()));

	if (in_data_arg != nullptr && in_data_arg->out_resolved_path != nullptr) {
		*in_data_arg->out_resolved_path = path;
	}
	return OK;
}

String OS_MacOS::get_config_path() const {
	if (!has_environment("HOME")) {
		return ".";
	}
	return get_environment("HOME").path_join("Library/Application Support");
}

String OS_MacOS::get_data_path() const {
	return get_config_path();
}

String OS_MacOS::get_cache_path() const {
	if (!has_environment("HOME")) {
		return get_config_path();
	}
	return get_environment("HOME").path_join("Library/Caches");
}

String OS_MacOS::get_temp_path() const {
	static String temp_path;
	if (temp_path.is_empty()) {
		NSURL *url = [NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES];
		if (url) {
			temp_path = String::utf8([url.path UTF8String]).trim_prefix("file://");
		}
	}
	return temp_path;
}

String OS_MacOS::get_bundle_resource_dir() const {
	return utf8_string([[NSBundle mainBundle] resourcePath]);
}

String OS_MacOS::get_bundle_or_executable_path() const {
	const String bundle = utf8_string([[NSBundle mainBundle] bundlePath]);
	return bundle.is_empty() ? get_executable_path() : bundle;
}

String OS_MacOS::get_bundle_icon_path() const {
	return utf8_string([[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleIconFile"]);
}

String OS_MacOS::get_bundle_icon_name() const {
	return utf8_string([[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleIconName"]);
}

// The engine name with capital letters, as system folders spell it.
String OS_MacOS::get_orblit_dir_name() const {
	return String(ORBLIT_VERSION_SHORT_NAME).capitalize();
}

String OS_MacOS::get_system_dir(SystemDir in_dir_arg, bool in_shared_storage) const {
	NSSearchPathDirectory directory;
	if (!search_path_directory(in_dir_arg, directory)) {
		return String();
	}
	NSArray *paths = NSSearchPathForDirectoriesInDomains(directory, NSUserDomainMask, YES);
	return paths ? utf8_string([paths firstObject]) : String();
}

String OS_MacOS::get_locale() const {
	NSString *locale_code = [[NSLocale preferredLanguages] objectAtIndex:0];
	return String([locale_code UTF8String]).replace_char('-', '_');
}

Vector<String> OS_MacOS::get_preferred_locales() const {
	Vector<String> locales;
	for (NSString *locale_code in [NSLocale preferredLanguages]) {
		locales.push_back(String([locale_code UTF8String]).replace_char('-', '_'));
	}
	return locales;
}

String OS_MacOS::get_executable_path() const {
	char path[PROC_PIDPATHINFO_MAXSIZE];
	if (proc_pidpath(getpid(), path, sizeof(path)) <= 0) {
		return OS::get_executable_path();
	}
	return String::utf8(path);
}

String OS_MacOS::get_unique_id() const {
	static String serial_number;
	if (!serial_number.is_empty()) {
		return serial_number;
	}

#if MAC_OS_X_VERSION_MIN_REQUIRED < 120000
	const io_service_t platform_expert = IOServiceGetMatchingService(kIOMasterPortDefault, IOServiceMatching("IOPlatformExpertDevice"));
#else
	const io_service_t platform_expert = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("IOPlatformExpertDevice"));
#endif
	if (!platform_expert) {
		return serial_number;
	}
	const CFOwned<CFStringRef> serial(static_cast<CFStringRef>(IORegistryEntryCreateCFProperty(platform_expert, CFSTR(kIOPlatformSerialNumberKey), kCFAllocatorDefault, 0)));
	IOObjectRelease(platform_expert);
	if (serial) {
		serial_number.append_utf8([(__bridge NSString *)serial.get() UTF8String]);
	}
	return serial_number;
}

bool OS_MacOS::_check_internal_feature_support(const String &in_feature) {
	return in_feature == "system_fonts" || in_feature == "pc";
}

void OS_MacOS::disable_crash_handler() {
	crash_handler.disable();
}

bool OS_MacOS::is_disable_crash_handler() const {
	return crash_handler.is_disabled();
}

Error OS_MacOS::move_to_trash(const String &in_path) {
	NSError *error;
	NSURL *url = [NSURL fileURLWithPath:@(in_path.utf8().get_data())];
	if (![[NSFileManager defaultManager] trashItemAtURL:url resultingItemURL:nil error:&error]) {
		PRINT_ERROR("trashItemAtURL error: " + String::utf8(error.localizedDescription.UTF8String));
		return FAILED;
	}
	return OK;
}

String OS_MacOS::get_system_ca_certificates() {
	CFArrayRef anchors;
	RETURN_VALUE_IF(SecTrustCopyAnchorCertificates(&anchors) != noErr, "");
	const CFOwned<CFArrayRef> owned_anchors(anchors);

	String certificates;
	PackedByteArray scratch;
	for (CFIndex i = 0; i < CFArrayGetCount(anchors); i++) {
		certificates += pem_certificate((SecCertificateRef)CFArrayGetValueAtIndex(anchors, i), scratch);
	}
	return certificates;
}

Error OS_MacOS::get_entropy(uint8_t *out_buffer_arg, int in_bytes_arg) {
	return SecRandomCopyBytes(kSecRandomDefault, in_bytes_arg, out_buffer_arg) == errSecSuccess ? OK : FAILED;
}

OS::PreferredTextureFormat OS_MacOS::get_preferred_texture_format() const {
	// ARM Macs support both formats. S3TC/BPTC is preferred for compatibility with x86 platforms.
	return PREFERRED_TEXTURE_FORMAT_S3TC_BPTC;
}

OS_MacOS::OS_MacOS(const char *in_execpath, int in_argc, char **in_argv) {
	execpath = in_execpath;
	argc = in_argc;
	argv = in_argv;

	if (is_sandboxed()) {
		// Request access again to the saved folders, and drop the bookmarks that went stale or stopped working.
		NSMutableArray *kept = [[NSMutableArray alloc] init];
		for (id bookmark in macos_stored_bookmarks()) {
			if ([macos_resolve_bookmark(bookmark) startAccessingSecurityScopedResource]) {
				[kept addObject:bookmark];
			}
		}
		macos_store_bookmarks(kept);
	}

	Vector<Logger *> loggers;
	loggers.push_back(heap_new(OsLogLogger(NSBundle.mainBundle.bundleIdentifier.UTF8String)));
	loggers.push_back(heap_new(UnixTerminalLogger));
	_set_logger(heap_new(CompositeLogger(loggers)));

#ifdef COREAUDIO_ENABLED
	AudioDriverManager::add_driver(&audio_driver);
#endif

	DisplaySystemMacOS::register_macos_driver();
}
