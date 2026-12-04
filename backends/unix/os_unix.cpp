/**************************************************************************/
/*  os_unix.cpp                                                           */

#include "os_unix.h"

#ifdef UNIX_ENABLED

#include "backends/unix/dir_access_unix.h"
#include "backends/unix/file_access_unix.h"
#include "backends/unix/file_access_unix_pipe.h"
#include "backends/unix/thread_posix.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/script_debugger.h"
#include "core/string/char_utils.h"

#ifndef UNIX_SOCKET_UNAVAILABLE
#include "backends/unix/ip_unix.h"
#include "backends/unix/net_socket_unix.h"
#endif

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <mach/host_info.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/mach_time.h>
#include <sys/sysctl.h>
#endif

#if defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#include <sys/param.h>
#include <sys/sysctl.h>
#endif

#if defined(__FreeBSD__)
#include <kvm.h>
#endif

#if defined(__OpenBSD__)
#include <sys/swap.h>
#include <uvm/uvmexp.h>
#endif

#if defined(__NetBSD__)
#include <uvm/uvm_extern.h>
#endif

#include <dlfcn.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#ifndef RTLD_DEEPBIND
#define RTLD_DEEPBIND 0
#endif

#ifndef ASAN_ENABLED
#define ORBLIT_DLOPEN_MODE RTLD_NOW | RTLD_DEEPBIND
#else
#define ORBLIT_DLOPEN_MODE RTLD_NOW
#endif

/// Clock Setup function (used by get_ticks_usec)
static uint64_t _clock_start = 0;
#if defined(__APPLE__)
static double _clock_scale = 0;
static void _setup_clock() {
	mach_timebase_info_data_t info;
	kern_return_t ret = mach_timebase_info(&info);
	RETURN_IF_MSG(ret != 0, "OS CLOCK IS NOT WORKING!");
	_clock_scale = ((double)info.numer / (double)info.denom) / 1000.0;
	_clock_start = mach_absolute_time() * _clock_scale;
}
#else
#if defined(CLOCK_MONOTONIC_RAW) && !defined(WEB_ENABLED) // This is a better clock on Linux.
#define ORBLIT_CLOCK CLOCK_MONOTONIC_RAW
#else
#define ORBLIT_CLOCK CLOCK_MONOTONIC
#endif
static void _setup_clock() {
	struct timespec tv_now = { 0, 0 };
	RETURN_IF_MSG(clock_gettime(ORBLIT_CLOCK, &tv_now) != 0, "OS CLOCK IS NOT WORKING!");
	_clock_start = ((uint64_t)tv_now.tv_nsec / 1000L) + (uint64_t)tv_now.tv_sec * 1000000L;
}
#endif

struct sigaction old_action;

static void handle_interrupt(int sig) {
	if (!EngineDebugger::is_active()) {
		return;
	}

	EngineDebugger::get_script_debugger()->set_depth(-1);
	EngineDebugger::get_script_debugger()->set_lines_left(1);

	// Ensure we call the old action if it was configured.
	if (old_action.sa_handler && old_action.sa_handler != SIG_IGN && old_action.sa_handler != SIG_DFL) {
		old_action.sa_handler(sig);
	}
}

void OS_Unix::initialize_debugging() {
	if (EngineDebugger::is_active()) {
		struct sigaction action;
		memset(&action, 0, sizeof(action));
		action.sa_handler = handle_interrupt;
		sigaction(SIGINT, &action, &old_action);
	}
}

int OS_Unix::unix_initialize_audio(int in_audio_driver) {
	return 0;
}

void OS_Unix::initialize_core() {
#ifdef THREADS_ENABLED
	init_thread_posix();
#endif

	FileAccess::make_default<FileAccessUnix>(FileAccess::ACCESS_RESOURCES);
	FileAccess::make_default<FileAccessUnix>(FileAccess::ACCESS_USERDATA);
	FileAccess::make_default<FileAccessUnix>(FileAccess::ACCESS_FILESYSTEM);
	FileAccess::make_default<FileAccessUnixPipe>(FileAccess::ACCESS_PIPE);
	DirAccess::make_default<DirAccessUnix>(DirAccess::ACCESS_RESOURCES);
	DirAccess::make_default<DirAccessUnix>(DirAccess::ACCESS_USERDATA);
	DirAccess::make_default<DirAccessUnix>(DirAccess::ACCESS_FILESYSTEM);

#ifndef UNIX_SOCKET_UNAVAILABLE
	NetSocketUnix::make_default();
	IPUnix::make_default();
#endif
	process_map = heap_new((HashMap<ProcessID, ProcessInfo>));

	_setup_clock();
}

void OS_Unix::finalize_core() {
	heap_delete(process_map);
#ifndef UNIX_SOCKET_UNAVAILABLE
	NetSocketUnix::cleanup();
#endif
}

Vector<String> OS_Unix::get_video_adapter_driver_info() const {
	return Vector<String>();
}

String OS_Unix::get_stdin_string(int64_t in_buffer_size) {
	Vector<uint8_t> data;
	data.resize(in_buffer_size);
	if (fgets((char *)data.ptrw(), data.size(), stdin)) {
		return String::utf8((char *)data.ptr()).replace("\r\n", "\n").rstrip("\n");
	}
	return String();
}

PackedByteArray OS_Unix::get_stdin_buffer(int64_t in_buffer_size) {
	Vector<uint8_t> data;
	data.resize(in_buffer_size);
	size_t sz = fread((void *)data.ptrw(), 1, data.size(), stdin);
	if (sz > 0) {
		data.resize(sz);
		return data;
	}
	return PackedByteArray();
}

OS_Unix::StdHandleType OS_Unix::get_stdin_type() const {
	int h = fileno(stdin);
	if (h == -1) {
		return STD_HANDLE_INVALID;
	}

	if (isatty(h)) {
		return STD_HANDLE_CONSOLE;
	}
	struct stat statbuf;
	if (fstat(h, &statbuf) < 0) {
		return STD_HANDLE_UNKNOWN;
	}
	if (S_ISFIFO(statbuf.st_mode)) {
		return STD_HANDLE_PIPE;
	} else if (S_ISREG(statbuf.st_mode) || S_ISLNK(statbuf.st_mode)) {
		return STD_HANDLE_FILE;
	}
	return STD_HANDLE_UNKNOWN;
}

OS_Unix::StdHandleType OS_Unix::get_stdout_type() const {
	int h = fileno(stdout);
	if (h == -1) {
		return STD_HANDLE_INVALID;
	}

	if (isatty(h)) {
		return STD_HANDLE_CONSOLE;
	}
	struct stat statbuf;
	if (fstat(h, &statbuf) < 0) {
		return STD_HANDLE_UNKNOWN;
	}
	if (S_ISFIFO(statbuf.st_mode)) {
		return STD_HANDLE_PIPE;
	} else if (S_ISREG(statbuf.st_mode) || S_ISLNK(statbuf.st_mode)) {
		return STD_HANDLE_FILE;
	}
	return STD_HANDLE_UNKNOWN;
}

OS_Unix::StdHandleType OS_Unix::get_stderr_type() const {
	int h = fileno(stderr);
	if (h == -1) {
		return STD_HANDLE_INVALID;
	}

	if (isatty(h)) {
		return STD_HANDLE_CONSOLE;
	}
	struct stat statbuf;
	if (fstat(h, &statbuf) < 0) {
		return STD_HANDLE_UNKNOWN;
	}
	if (S_ISFIFO(statbuf.st_mode)) {
		return STD_HANDLE_PIPE;
	} else if (S_ISREG(statbuf.st_mode) || S_ISLNK(statbuf.st_mode)) {
		return STD_HANDLE_FILE;
	}
	return STD_HANDLE_UNKNOWN;
}

String OS_Unix::get_name() const {
	return "Unix";
}

String OS_Unix::get_distribution_name() const {
	return "";
}

String OS_Unix::get_version() const {
	return "";
}

String OS_Unix::get_temp_path() const {
	return "/tmp";
}

double OS_Unix::get_unix_time() const {
	struct timeval tv_now;
	gettimeofday(&tv_now, nullptr);
	return (double)tv_now.tv_sec + double(tv_now.tv_usec) / 1000000;
}

OS::DateTime OS_Unix::get_datetime(bool in_utc) const {
	time_t t = time(nullptr);
	struct tm lt;
	if (in_utc) {
		gmtime_r(&t, &lt);
	} else {
		localtime_r(&t, &lt);
	}
	DateTime ret;
	ret.year = 1900 + lt.tm_year;
	// Index starting at 1 to match OS_Unix::get_date
	//   and Windows SYSTEMTIME and tm_mon follows the typical structure
	//   of 0-11, noted here: http://www.cplusplus.com/reference/ctime/tm/
	ret.month = (Month)(lt.tm_mon + 1);
	ret.day = lt.tm_mday;
	ret.weekday = (Weekday)lt.tm_wday;
	ret.hour = lt.tm_hour;
	ret.minute = lt.tm_min;
	ret.second = lt.tm_sec;
	ret.dst = lt.tm_isdst;

	return ret;
}

OS::TimeZoneInfo OS_Unix::get_time_zone_info() const {
	time_t t = time(nullptr);
	struct tm lt;
	localtime_r(&t, &lt);
	char name[16];
	strftime(name, 16, "%Z", &lt);
	name[15] = 0;
	TimeZoneInfo ret;
	ret.name = name;

	char bias_buf[16];
	strftime(bias_buf, 16, "%z", &lt);
	int bias;
	bias_buf[15] = 0;
	sscanf(bias_buf, "%d", &bias);

	// convert from ISO 8601 (1 minute=1, 1 hour=100) to minutes
	int hour = (int)bias / 100;
	int minutes = bias % 100;
	if (bias < 0) {
		ret.bias = hour * 60 - minutes;
	} else {
		ret.bias = hour * 60 + minutes;
	}

	return ret;
}

void OS_Unix::delay_usec(uint32_t in_usec) const {
	struct timespec requested = { static_cast<time_t>(in_usec / 1000000), (static_cast<long>(in_usec) % 1000000) * 1000 };
	struct timespec remaining;
	while (nanosleep(&requested, &remaining) == -1 && errno == EINTR) {
		requested.tv_sec = remaining.tv_sec;
		requested.tv_nsec = remaining.tv_nsec;
	}
}

uint64_t OS_Unix::get_ticks_usec() const {
#if defined(__APPLE__)
	uint64_t longtime = mach_absolute_time() * _clock_scale;
#else
	// Unchecked return. Static analyzers might complain.
	// If _setup_clock() succeeded, we assume clock_gettime() works.
	struct timespec tv_now = { 0, 0 };
	clock_gettime(ORBLIT_CLOCK, &tv_now);
	uint64_t longtime = ((uint64_t)tv_now.tv_nsec / 1000L) + (uint64_t)tv_now.tv_sec * 1000000L;
#endif
	longtime -= _clock_start;

	return longtime;
}

Dictionary OS_Unix::get_memory_info() const {
	Dictionary meminfo;

	meminfo["physical"] = -1;
	meminfo["free"] = -1;
	meminfo["available"] = -1;
	meminfo["stack"] = -1;

#if defined(__APPLE__)
	int64_t phy_mem = 0;
	size_t len = sizeof(phy_mem);
	if (sysctlbyname("hw.memsize", &phy_mem, &len, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get hw.memsize, error code: %d - %s", errno, strerror(errno)));
	}

	mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
	vm_statistics64_data_t vmstat;
	if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vmstat, &count) != KERN_SUCCESS) {
		PRINT_ERROR("Could not get host vm statistics.");
	}
	int64_t used = (vmstat.active_count + vmstat.inactive_count + vmstat.speculative_count + vmstat.wire_count + vmstat.compressor_page_count - vmstat.purgeable_count - vmstat.external_page_count) * (int64_t)vm_page_size;

#if !defined(APPLE_EMBEDDED_ENABLED)
	struct xsw_usage swap_used = {};
	len = sizeof(swap_used);
	if (sysctlbyname("vm.swapusage", &swap_used, &len, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get vm.swapusage, error code: %d - %s", errno, strerror(errno)));
	}
#endif

	if (phy_mem != 0) {
		meminfo["physical"] = phy_mem;
	}
	if (used != 0) {
		meminfo["free"] = phy_mem - used;
	}
#if defined(APPLE_EMBEDDED_ENABLED)
	meminfo["available"] = meminfo["free"];
#else
	if (swap_used.xsu_avail + (phy_mem - used) != 0) {
		meminfo["available"] = swap_used.xsu_avail + (phy_mem - used);
	}
#endif

#elif defined(__FreeBSD__)
	int pagesize = 0;
	size_t len = sizeof(pagesize);
	if (sysctlbyname("vm.stats.vm.v_page_size", &pagesize, &len, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get vm.stats.vm.v_page_size, error code: %d - %s", errno, strerror(errno)));
	}

	uint64_t mtotal = 0;
	len = sizeof(mtotal);
	if (sysctlbyname("vm.stats.vm.v_page_count", &mtotal, &len, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get vm.stats.vm.v_page_count, error code: %d - %s", errno, strerror(errno)));
	}
	uint64_t mfree = 0;
	len = sizeof(mfree);
	if (sysctlbyname("vm.stats.vm.v_free_count", &mfree, &len, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get vm.stats.vm.v_free_count, error code: %d - %s", errno, strerror(errno)));
	}

	uint64_t stotal = 0;
	uint64_t sused = 0;
	char errmsg[_POSIX2_LINE_MAX] = {};
	kvm_t *kd = kvm_openfiles(nullptr, "/dev/null", nullptr, 0, errmsg);
	if (kd == nullptr) {
		PRINT_ERROR(vformat("kvm_openfiles failed, error: %s", errmsg));
	} else {
		struct kvm_swap swap_info[32];
		int count = kvm_getswapinfo(kd, swap_info, 32, 0);
		for (int i = 0; i < count; i++) {
			stotal += swap_info[i].ksw_total;
			sused += swap_info[i].ksw_used;
		}
		kvm_close(kd);
	}

	if (mtotal * pagesize != 0) {
		meminfo["physical"] = mtotal * pagesize;
	}
	if (mfree * pagesize != 0) {
		meminfo["free"] = mfree * pagesize;
	}
	if ((mfree + stotal - sused) * pagesize != 0) {
		meminfo["available"] = (mfree + stotal - sused) * pagesize;
	}
#elif defined(__OpenBSD__)
	int pagesize = sysconf(_SC_PAGESIZE);

	const int mib[] = { CTL_VM, VM_UVMEXP };
	uvmexp uvmexp_info;
	size_t len = sizeof(uvmexp_info);
	if (sysctl(mib, 2, &uvmexp_info, &len, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get CTL_VM, VM_UVMEXP, error code: %d - %s", errno, strerror(errno)));
	}

	uint64_t stotal = 0;
	uint64_t sused = 0;
	int count = swapctl(SWAP_NSWAP, 0, 0);
	if (count > 0) {
		swapent swap_info[count];
		count = swapctl(SWAP_STATS, swap_info, count);

		for (int i = 0; i < count; i++) {
			if (swap_info[i].se_flags & SWF_ENABLE) {
				sused += swap_info[i].se_inuse;
				stotal += swap_info[i].se_nblks;
			}
		}
	}

	if (uvmexp_info.npages * pagesize != 0) {
		meminfo["physical"] = uvmexp_info.npages * pagesize;
	}
	if (uvmexp_info.free * pagesize != 0) {
		meminfo["free"] = uvmexp_info.free * pagesize;
	}
	if ((uvmexp_info.free * pagesize) + (stotal - sused) * DEV_BSIZE != 0) {
		meminfo["available"] = (uvmexp_info.free * pagesize) + (stotal - sused) * DEV_BSIZE;
	}
#elif defined(__NetBSD__)
	int pagesize = sysconf(_SC_PAGESIZE);

	const int mib[] = { CTL_VM, VM_UVMEXP2 };
	uvmexp_sysctl uvmexp_info;
	size_t len = sizeof(uvmexp_info);
	if (sysctl(mib, 2, &uvmexp_info, &len, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get CTL_VM, VM_UVMEXP2, error code: %d - %s", errno, strerror(errno)));
	}

	if (uvmexp_info.npages * pagesize != 0) {
		meminfo["physical"] = uvmexp_info.npages * pagesize;
	}
	if (uvmexp_info.free * pagesize != 0) {
		meminfo["free"] = uvmexp_info.free * pagesize;
	}
	if ((uvmexp_info.free + uvmexp_info.swpages - uvmexp_info.swpginuse) * pagesize != 0) {
		meminfo["available"] = (uvmexp_info.free + uvmexp_info.swpages - uvmexp_info.swpginuse) * pagesize;
	}
#else
	Error err;
	Ref<FileAccess> f = FileAccess::open("/proc/meminfo", FileAccess::READ, &err);
	uint64_t mtotal = 0;
	uint64_t mfree = 0;
	uint64_t sfree = 0;
	while (f.is_valid() && !f->eof_reached()) {
		String s = f->get_line().strip_edges();
		if (s.begins_with("MemTotal:")) {
			Vector<String> stok = s.replace("MemTotal:", "").strip_edges().split(" ");
			if (stok.size() == 2) {
				mtotal = stok[0].to_int() * 1024;
			}
		}
		if (s.begins_with("MemFree:")) {
			Vector<String> stok = s.replace("MemFree:", "").strip_edges().split(" ");
			if (stok.size() == 2) {
				mfree = stok[0].to_int() * 1024;
			}
		}
		if (s.begins_with("SwapFree:")) {
			Vector<String> stok = s.replace("SwapFree:", "").strip_edges().split(" ");
			if (stok.size() == 2) {
				sfree = stok[0].to_int() * 1024;
			}
		}
	}

	if (mtotal != 0) {
		meminfo["physical"] = mtotal;
	}
	if (mfree != 0) {
		meminfo["free"] = mfree;
	}
	if (mfree + sfree != 0) {
		meminfo["available"] = mfree + sfree;
	}
#endif

	rlimit stackinfo = {};
	getrlimit(RLIMIT_STACK, &stackinfo);

	if (stackinfo.rlim_cur != 0) {
		meminfo["stack"] = (int64_t)stackinfo.rlim_cur;
	}

	return meminfo;
}

#if !defined(__GLIBC__) && !defined(WEB_ENABLED)
void OS_Unix::_load_iconv() {
#if defined(MACOS_ENABLED) || defined(IOS_ENABLED)
	String iconv_lib_aliases[] = { "/usr/lib/libiconv.2.dylib" };
	String iconv_func_aliases[] = { "iconv" };
	String charset_lib_aliases[] = { "/usr/lib/libcharset.1.dylib" };
#else
	String iconv_lib_aliases[] = { "", "libiconv.2.so", "libiconv.so" };
	String iconv_func_aliases[] = { "libiconv", "iconv", "bsd_iconv", "rpl_iconv" };
	String charset_lib_aliases[] = { "", "libcharset.1.so", "libcharset.so" };
#endif

	for (size_t i = 0; i < sizeof(iconv_lib_aliases) / sizeof(iconv_lib_aliases[0]); i++) {
		void *iconv_lib = iconv_lib_aliases[i].is_empty() ? RTLD_NEXT : dlopen(iconv_lib_aliases[i].utf8().get_data(), RTLD_NOW);
		if (iconv_lib) {
			for (size_t j = 0; j < sizeof(iconv_func_aliases) / sizeof(iconv_func_aliases[0]); j++) {
				gd_iconv_open = (PIConvOpen)dlsym(iconv_lib, (iconv_func_aliases[j] + "_open").utf8().get_data());
				gd_iconv = (PIConv)dlsym(iconv_lib, (iconv_func_aliases[j]).utf8().get_data());
				gd_iconv_close = (PIConvClose)dlsym(iconv_lib, (iconv_func_aliases[j] + "_close").utf8().get_data());
				if (gd_iconv_open && gd_iconv && gd_iconv_close) {
					break;
				}
			}
			if (gd_iconv_open && gd_iconv && gd_iconv_close) {
				break;
			}
			if (!iconv_lib_aliases[i].is_empty()) {
				dlclose(iconv_lib);
			}
		}
	}

	for (size_t i = 0; i < sizeof(charset_lib_aliases) / sizeof(charset_lib_aliases[0]); i++) {
		void *cs_lib = charset_lib_aliases[i].is_empty() ? RTLD_NEXT : dlopen(charset_lib_aliases[i].utf8().get_data(), RTLD_NOW);
		if (cs_lib) {
			gd_locale_charset = (PIConvLocaleCharset)dlsym(cs_lib, "locale_charset");
			if (gd_locale_charset) {
				break;
			}
			if (!charset_lib_aliases[i].is_empty()) {
				dlclose(cs_lib);
			}
		}
	}
	_iconv_ok = gd_iconv_open && gd_iconv && gd_iconv_close && gd_locale_charset;
}
#endif

String OS_Unix::multibyte_to_string(const String &in_encoding, const PackedByteArray &in_array) const {
	RETURN_VALUE_IF_MSG(!_iconv_ok, String(), "Conversion failed: Unable to load libiconv");

	LocalVector<char> chars;
#if defined(__GLIBC__) || defined(WEB_ENABLED)
	gd_iconv_t ctx = gd_iconv_open("UTF-8", in_encoding.is_empty() ? nl_langinfo(CODESET) : in_encoding.utf8().get_data());
#else
	gd_iconv_t ctx = gd_iconv_open("UTF-8", in_encoding.is_empty() ? gd_locale_charset() : in_encoding.utf8().get_data());
#endif
	RETURN_VALUE_IF_MSG(ctx == (gd_iconv_t)(-1), String(), "Conversion failed: Unknown encoding");

	char *in_ptr = (char *)in_array.ptr();
	size_t in_size = in_array.size();

	chars.resize(in_size);
	char *out_ptr = (char *)chars.ptr();
	size_t out_size = chars.size();

	while (gd_iconv(ctx, &in_ptr, &in_size, &out_ptr, &out_size) == (size_t)-1) {
		if (errno != E2BIG) {
			gd_iconv_close(ctx);
			RETURN_VALUE_AFTER_ERROR_MSG(String(), vformat("Conversion failed: %d - %s", errno, strerror(errno)));
		}
		int64_t rate = (chars.size()) / (in_array.size() - in_size);
		size_t oldpos = chars.size() - out_size;
		chars.resize(chars.size() + in_size * rate);
		out_ptr = (char *)chars.ptr() + oldpos;
		out_size = chars.size() - oldpos;
	}
	chars.resize(chars.size() - out_size);
	gd_iconv_close(ctx);

	return String::utf8((const char *)chars.ptr(), chars.size());
}

PackedByteArray OS_Unix::string_to_multibyte(const String &in_encoding, const String &in_string_arg) const {
	RETURN_VALUE_IF_MSG(!_iconv_ok, PackedByteArray(), "Conversion failed: Unable to load libiconv");

	CharString charstr = in_string_arg.utf8();

	PackedByteArray ret;
#if defined(__GLIBC__) || defined(WEB_ENABLED)
	gd_iconv_t ctx = gd_iconv_open(in_encoding.is_empty() ? nl_langinfo(CODESET) : in_encoding.utf8().get_data(), "UTF-8");
#else
	gd_iconv_t ctx = gd_iconv_open(in_encoding.is_empty() ? gd_locale_charset() : in_encoding.utf8().get_data(), "UTF-8");
#endif
	RETURN_VALUE_IF_MSG(ctx == (gd_iconv_t)(-1), PackedByteArray(), "Conversion failed: Unknown encoding");

	char *in_ptr = (char *)charstr.ptr();
	size_t in_size = charstr.size();

	ret.resize(in_size);
	char *out_ptr = (char *)ret.ptrw();
	size_t out_size = ret.size();

	while (gd_iconv(ctx, &in_ptr, &in_size, &out_ptr, &out_size) == (size_t)-1) {
		if (errno != E2BIG) {
			gd_iconv_close(ctx);
			RETURN_VALUE_AFTER_ERROR_MSG(PackedByteArray(), vformat("Conversion failed: %d - %s", errno, strerror(errno)));
		}
		int64_t rate = (ret.size()) / (charstr.size() - in_size);
		size_t oldpos = ret.size() - out_size;
		ret.resize(ret.size() + in_size * rate);
		out_ptr = (char *)ret.ptrw() + oldpos;
		out_size = ret.size() - oldpos;
	}
	ret.resize(ret.size() - out_size);
	gd_iconv_close(ctx);

	return ret;
}

Dictionary OS_Unix::execute_with_pipe(const String &in_path, const List<String> &in_arguments, bool in_blocking) {
#define CLEAN_PIPES \
	if (pipe_in[0] >= 0) { \
		::close(pipe_in[0]); \
	} \
	if (pipe_in[1] >= 0) { \
		::close(pipe_in[1]); \
	} \
	if (pipe_out[0] >= 0) { \
		::close(pipe_out[0]); \
	} \
	if (pipe_out[1] >= 0) { \
		::close(pipe_out[1]); \
	} \
	if (pipe_err[0] >= 0) { \
		::close(pipe_err[0]); \
	} \
	if (pipe_err[1] >= 0) { \
		::close(pipe_err[1]); \
	}

	Dictionary ret;
#ifdef __EMSCRIPTEN__
	// Don't compile this code at all to avoid undefined references.
	// Actual virtual call goes to OS_Web.
	RETURN_VALUE_AFTER_ERROR(ret);
#else
	// Create pipes.
	int pipe_in[2] = { -1, -1 };
	int pipe_out[2] = { -1, -1 };
	int pipe_err[2] = { -1, -1 };

	RETURN_VALUE_IF(pipe(pipe_in) != 0, ret);
	if (pipe(pipe_out) != 0) {
		CLEAN_PIPES
		RETURN_VALUE_AFTER_ERROR(ret);
	}
	if (pipe(pipe_err) != 0) {
		CLEAN_PIPES
		RETURN_VALUE_AFTER_ERROR(ret);
	}

	// Create process.
	pid_t pid = fork();
	if (pid < 0) {
		CLEAN_PIPES
		RETURN_VALUE_AFTER_ERROR(ret);
	}

	if (pid == 0) {
		// The new process
		// Create a new session-ID so parent won't wait for it.
		// This ensures the process won't go zombie at the end.
		setsid();

		// The child process.
		Vector<CharString> cs;
		cs.push_back(in_path.utf8());
		for (const String &arg : in_arguments) {
			cs.push_back(arg.utf8());
		}

		Vector<char *> args;
		for (int i = 0; i < cs.size(); i++) {
			args.push_back((char *)cs[i].get_data());
		}
		args.push_back(0);

		::close(STDIN_FILENO);
		::dup2(pipe_in[0], STDIN_FILENO);

		::close(STDOUT_FILENO);
		::dup2(pipe_out[1], STDOUT_FILENO);

		::close(STDERR_FILENO);
		::dup2(pipe_err[1], STDERR_FILENO);

		CLEAN_PIPES

		execvp(in_path.utf8().get_data(), &args[0]);
		// The execvp() function only returns if an error occurs.
		fprintf(stderr, "Could not create child process: %s\n", in_path.utf8().get_data());
		raise(SIGKILL);
	}
	::close(pipe_in[0]);
	::close(pipe_out[1]);
	::close(pipe_err[1]);

	Ref<FileAccessUnixPipe> main_pipe;
	main_pipe.instantiate();
	main_pipe->open_existing(pipe_out[0], pipe_in[1], in_blocking);

	Ref<FileAccessUnixPipe> err_pipe;
	err_pipe.instantiate();
	err_pipe->open_existing(pipe_err[0], -1, in_blocking);

	ProcessInfo pi;
	process_map_mutex.lock();
	process_map->insert(pid, pi);
	process_map_mutex.unlock();

	ret["stdio"] = main_pipe;
	ret["stderr"] = err_pipe;
	ret["pid"] = pid;

#undef CLEAN_PIPES
	return ret;
#endif
}

int OS_Unix::_wait_for_pid_completion(const pid_t in_pid, int *out_status, int in_options, pid_t *out_pid) {
	while (true) {
		pid_t pid = waitpid(in_pid, out_status, in_options);
		if (pid != -1) {
			// When `in_options` has `WNOHANG`, 0 can be returned if the process is still running.
			if (out_pid) {
				*out_pid = pid;
			}
			return 0;
		}
		const int error = errno;
		if (error == EINTR) {
			// We're in a debugger, should call waitpid again.
			// See https://stackoverflow.com/a/45472920/730797.
			continue;
		}
		return error;
	}
}

bool OS_Unix::_check_pid_is_running(const pid_t in_pid, int *out_status) const {
	const ProcessInfo *pi = process_map->getptr(in_pid);

	if (pi && !pi->is_running) {
		// Can return cached value.
		if (out_status) {
			*out_status = pi->exit_code;
		}
		return false;
	}

	pid_t pid = -1;
	int status = 0;
	const int result = _wait_for_pid_completion(in_pid, &status, WNOHANG, &pid);
	if (result == 0 && pid == 0) {
		// Thread is still running.
		return true;
	}
	RETURN_VALUE_IF_MSG(result != 0 && errno == ECHILD, false, vformat("The process %d does not exist or is not a child of the calling process.", (int)in_pid));
	RETURN_VALUE_IF_MSG(result != 0, false, vformat("waitpid for process %d failed with errno: %d", (int)in_pid, errno));

	// Thread exited normally.
	status = WIFEXITED(status) ? WEXITSTATUS(status) : status;

	if (pi) {
		pi->is_running = false;
		pi->exit_code = status;
	}

	if (out_status) {
		*out_status = status;
	}

	return false;
}

Error OS_Unix::execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg, int *out_exitcode, bool read_stderr, Mutex *in_pipe_mutex, bool in_open_console) {
#ifdef __EMSCRIPTEN__
	// Don't compile this code at all to avoid undefined references.
	// Actual virtual call goes to OS_Web.
	RETURN_VALUE_AFTER_ERROR(ERR_BUG);
#else
	if (out_pipe_arg) {
		String command = "\"" + in_path + "\"";
		for (const String &arg : in_arguments) {
			command += String(" \"") + arg + "\"";
		}
		if (read_stderr) {
			command += " 2>&1"; // Include stderr
		} else {
			command += " 2>/dev/null"; // Silence stderr
		}

		FILE *f = popen(command.utf8().get_data(), "r");
		RETURN_VALUE_IF_NULL_MSG(f, ERR_CANT_OPEN, "Cannot create pipe from command: " + command + ".");
		char buf[65535];
		while (fgets(buf, 65535, f)) {
			if (in_pipe_mutex) {
				in_pipe_mutex->lock();
			}
			String pipe_out;
			if (pipe_out.append_utf8(buf) == OK) {
				(*out_pipe_arg) += pipe_out;
			} else {
				(*out_pipe_arg) += String(buf); // If not valid UTF-8 try decode as Latin-1
			}
			if (in_pipe_mutex) {
				in_pipe_mutex->unlock();
			}
		}
		int rv = pclose(f);

		if (out_exitcode) {
			*out_exitcode = WEXITSTATUS(rv);
		}
		return OK;
	}

	pid_t pid = fork();
	RETURN_VALUE_IF(pid < 0, ERR_CANT_FORK);

	if (pid == 0) {
		// The child process
		Vector<CharString> cs;
		cs.push_back(in_path.utf8());
		for (const String &arg : in_arguments) {
			cs.push_back(arg.utf8());
		}

		Vector<char *> args;
		for (int i = 0; i < cs.size(); i++) {
			args.push_back((char *)cs[i].get_data());
		}
		args.push_back(0);

		execvp(in_path.utf8().get_data(), &args[0]);
		// The execvp() function only returns if an error occurs.
		fprintf(stderr, "Could not create child process: %s\n", in_path.utf8().get_data());
		raise(SIGKILL);
	}

	int status = 0;
	const int result = _wait_for_pid_completion(pid, &status, 0);
	if (out_exitcode) {
		*out_exitcode = WIFEXITED(status) ? WEXITSTATUS(status) : status;
	}
	return result ? FAILED : OK;
#endif
}

Error OS_Unix::create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id, bool in_open_console) {
#ifdef __EMSCRIPTEN__
	// Don't compile this code at all to avoid undefined references.
	// Actual virtual call goes to OS_Web.
	RETURN_VALUE_AFTER_ERROR(ERR_BUG);
#else
	pid_t pid = fork();
	RETURN_VALUE_IF(pid < 0, ERR_CANT_FORK);

	if (pid == 0) {
		// The new process
		// Create a new session-ID so parent won't wait for it.
		// This ensures the process won't go zombie at the end.
		setsid();

		Vector<CharString> cs;
		cs.push_back(in_path.utf8());
		for (const String &arg : in_arguments) {
			cs.push_back(arg.utf8());
		}

		Vector<char *> args;
		for (int i = 0; i < cs.size(); i++) {
			args.push_back((char *)cs[i].get_data());
		}
		args.push_back(0);

		execvp(in_path.utf8().get_data(), &args[0]);
		// The execvp() function only returns if an error occurs.
		fprintf(stderr, "Could not create child process: %s\n", in_path.utf8().get_data());
		raise(SIGKILL);
	}

	ProcessInfo pi;
	process_map_mutex.lock();
	process_map->insert(pid, pi);
	process_map_mutex.unlock();

	if (out_child_id) {
		*out_child_id = pid;
	}
	return OK;
#endif
}

Error OS_Unix::kill(const ProcessID &in_pid) {
	int ret = ::kill(in_pid, SIGKILL);
	if (!ret) {
		//avoid zombie process
		int st;
		_wait_for_pid_completion(in_pid, &st, 0);
	}
	return ret ? ERR_INVALID_PARAMETER : OK;
}

int OS_Unix::get_process_id() const {
	return getpid();
}

bool OS_Unix::is_process_running(const ProcessID &in_pid) const {
	MutexLock lock(process_map_mutex);
	return _check_pid_is_running(in_pid, nullptr);
}

int OS_Unix::get_process_exit_code(const ProcessID &in_pid) const {
	MutexLock lock(process_map_mutex);

	int exit_code = 0;
	if (_check_pid_is_running(in_pid, &exit_code)) {
		// Thread is still running
		return -1;
	}

	return exit_code;
}

String OS_Unix::get_locale() const {
	if (!has_environment("LANG")) {
		return "en";
	}

	String locale = get_environment("LANG");
	int tp = locale.find_char('.');
	if (tp != -1) {
		locale = locale.substr(0, tp);
	}
	return locale;
}

Error OS_Unix::open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg) {
	String path = in_path;

	if (FileAccess::exists(path) && path.is_relative_path()) {
		// dlopen expects a slash, in this case a leading ./ for it to be interpreted as a relative path,
		//  otherwise it will end up searching various system directories for the lib instead and finally failing.
		path = "./" + path;
	}

	if (!FileAccess::exists(path)) {
		// This code exists so NativeExtension can load .so files from within the executable path.
		path = get_executable_path().get_base_dir().path_join(in_path.get_file());
	}

	if (!FileAccess::exists(path)) {
		// This code exists so NativeExtension can load .so files from a standard unix location.
		path = get_executable_path().get_base_dir().path_join("../lib").path_join(in_path.get_file());
	}

	RETURN_VALUE_IF_MSG(!FileAccess::exists(path), ERR_FILE_NOT_FOUND, vformat("Can't open dynamic library, file not found: '%s'.", in_path));

	in_library_handle = dlopen(path.utf8().get_data(), ORBLIT_DLOPEN_MODE);
	RETURN_VALUE_IF_NULL_MSG(in_library_handle, ERR_CANT_OPEN, vformat("Can't open dynamic library: %s. Error: %s.", in_path, dlerror()));

	if (in_data_arg != nullptr && in_data_arg->out_resolved_path != nullptr) {
		*in_data_arg->out_resolved_path = path;
	}

	return OK;
}

Error OS_Unix::close_dynamic_library(void *in_library_handle) {
	if (dlclose(in_library_handle)) {
		return FAILED;
	}
	return OK;
}

Error OS_Unix::get_dynamic_library_symbol_handle(void *in_library_handle, const String &in_name_arg, void *&in_symbol_handle, bool in_optional) {
	const char *error;
	dlerror(); // Clear existing errors

	in_symbol_handle = dlsym(in_library_handle, in_name_arg.utf8().get_data());

	error = dlerror();
	if (error != nullptr) {
		RETURN_VALUE_IF_MSG(!in_optional, ERR_CANT_RESOLVE, "Can't resolve symbol " + in_name_arg + ". Error: " + error + ".");

		return ERR_CANT_RESOLVE;
	}
	return OK;
}

Error OS_Unix::set_cwd(const String &in_cwd) {
	if (chdir(in_cwd.utf8().get_data()) != 0) {
		return ERR_CANT_OPEN;
	}

	return OK;
}

String OS_Unix::get_cwd() const {
	String dir;
	char real_current_dir_name[2048];
	RETURN_VALUE_IF_NULL(getcwd(real_current_dir_name, 2048), ".");
	if (dir.append_utf8(real_current_dir_name) != OK) {
		dir = real_current_dir_name;
	}
	return dir;
}

bool OS_Unix::has_environment(const String &in_var_arg) const {
	return getenv(in_var_arg.utf8().get_data()) != nullptr;
}

String OS_Unix::get_environment(const String &in_var_arg) const {
	const char *val = getenv(in_var_arg.utf8().get_data());
	if (val == nullptr) { // Not set; return empty string
		return "";
	}
	String s;
	if (s.append_utf8(val) == OK) {
		return s;
	}
	return String(val); // Not valid UTF-8, so return as-is
}

void OS_Unix::set_environment(const String &in_var_arg, const String &in_value) const {
	RETURN_IF_MSG(in_var_arg.is_empty() || in_var_arg.contains_char('='), vformat("Invalid environment variable name '%s', cannot be empty or include '='.", in_var_arg));
	int err = setenv(in_var_arg.utf8().get_data(), in_value.utf8().get_data(), /* overwrite: */ 1);
	RETURN_IF_MSG(err != 0, vformat("Failed setting environment variable '%s', the system is out of memory.", in_var_arg));
}

void OS_Unix::unset_environment(const String &in_var_arg) const {
	RETURN_IF_MSG(in_var_arg.is_empty() || in_var_arg.contains_char('='), vformat("Invalid environment variable name '%s', cannot be empty or include '='.", in_var_arg));
	unsetenv(in_var_arg.utf8().get_data());
}

String OS_Unix::get_user_data_dir(const String &in_user_dir) const {
	return get_data_path().path_join(in_user_dir);
}

String OS_Unix::get_executable_path() const {
#ifdef __linux__
	//fix for running from a symlink
	char buf[PATH_MAX];
	memset(buf, 0, PATH_MAX);
	ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf));
	String b;
	if (len > 0) {
		b.append_utf8(buf, len);
	}
	if (b.is_empty()) {
		PRINT_WARNING("Couldn't get executable path from /proc/self/exe, using argv[0]");
		return OS::get_executable_path();
	}
	return b;
#elif defined(__OpenBSD__)
	char resolved_path[MAXPATHLEN];

	realpath(OS::get_executable_path().utf8().get_data(), resolved_path);

	return String(resolved_path);
#elif defined(__NetBSD__)
	int mib[4] = { CTL_KERN, KERN_PROC_ARGS, -1, KERN_PROC_PATHNAME };
	char buf[MAXPATHLEN];
	size_t len = sizeof(buf);
	if (sysctl(mib, 4, buf, &len, nullptr, 0) != 0) {
		PRINT_WARNING("Couldn't get executable path from sysctl");
		return OS::get_executable_path();
	}

	// NetBSD does not always return a normalized path. For example if argv[0] is "./a.out" then executable path is "/home/netbsd/./a.out". Normalize with realpath:
	char resolved_path[MAXPATHLEN];

	realpath(buf, resolved_path);

	return String(resolved_path);
#elif defined(__FreeBSD__)
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
	char buf[MAXPATHLEN];
	size_t len = sizeof(buf);
	if (sysctl(mib, 4, buf, &len, nullptr, 0) != 0) {
		PRINT_WARNING("Couldn't get executable path from sysctl");
		return OS::get_executable_path();
	}

	return String::utf8(buf);
#elif defined(__APPLE__)
	char temp_path[1];
	uint32_t buff_size = 1;
	_NSGetExecutablePath(temp_path, &buff_size);

	char *resolved_path = new char[buff_size + 1];

	if (_NSGetExecutablePath(resolved_path, &buff_size) == 1) {
		PRINT_WARNING("MAXPATHLEN is too small");
	}

	String path = String::utf8(resolved_path);
	delete[] resolved_path;

	return path;
#else
	PRINT_ERROR("Warning, don't know how to obtain executable path on this OS! Please override this function properly.");
	return OS::get_executable_path();
#endif
}

String OS_Unix::expand_path(const String &in_path) const {
	String path = in_path;

	if (path.begins_with("~/") || path == "~") {
		String home = get_environment("HOME");
		if (!home.is_empty()) {
			path = home + path.substr(1);
		}
	}

	int pos = 0;

	while (pos < path.length()) {
		int dollar = path.find_char('$', pos);
		if (dollar == -1) {
			break;
		}

		const int begin = dollar + 1;
		if (begin >= path.length()) {
			break;
		}

		if (!(is_ascii_alphabet_char(path[begin]) || is_underscore(path[begin]))) {
			pos = dollar + 1;
			continue;
		}

		int end = begin + 1;
		while (end < path.length()) {
			const char32_t c = path[end];

			if (!(is_ascii_alphanumeric_char(c) || is_underscore(c))) {
				break;
			}
			end++;
		}

		const String var_name = path.substr(begin, end - begin);
		const String value = get_environment(var_name);

		if (!value.is_empty()) {
			path = path.substr(0, dollar) + value + path.substr(end);
			pos = dollar + value.length();
		} else {
			pos = end;
		}
	}

	return path;
}

void UnixTerminalLogger::log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify, ErrorType in_type_arg, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces) {
	if (!should_log(true)) {
		return;
	}

	const char *err_details;
	if (in_rationale && in_rationale[0]) {
		err_details = in_rationale;
	} else {
		err_details = in_code_arg;
	}

	// Disable color codes if stdout is not a TTY.
	// This prevents Orblit from writing ANSI escape codes when redirecting
	// stdout and stderr to a file.
	const bool tty = isatty(fileno(stdout));
	const char *gray = tty ? "\E[0;90m" : "";
	const char *red = tty ? "\E[0;91m" : "";
	const char *red_bold = tty ? "\E[1;31m" : "";
	const char *yellow = tty ? "\E[0;93m" : "";
	const char *yellow_bold = tty ? "\E[1;33m" : "";
	const char *magenta = tty ? "\E[0;95m" : "";
	const char *magenta_bold = tty ? "\E[1;35m" : "";
	const char *cyan = tty ? "\E[0;96m" : "";
	const char *cyan_bold = tty ? "\E[1;36m" : "";
	const char *reset = tty ? "\E[0m" : "";

	const char *bold_color;
	const char *normal_color;
	switch (in_type_arg) {
		case ERR_WARNING:
			bold_color = yellow_bold;
			normal_color = yellow;
			break;
		case ERR_SCRIPT:
			bold_color = magenta_bold;
			normal_color = magenta;
			break;
		case ERR_SHADER:
			bold_color = cyan_bold;
			normal_color = cyan;
			break;
		case ERR_ERROR:
		default:
			bold_color = red_bold;
			normal_color = red;
			break;
	}

	logf_error("%s%s:%s %s\n", bold_color, error_type_string(in_type_arg), normal_color, err_details);
	logf_error("%s%sat: %s (%s:%i)%s\n", gray, error_type_indent(in_type_arg), in_function, in_file, in_line, reset);

	for (const Ref<ScriptBacktrace> &backtrace : in_script_backtraces) {
		if (!backtrace->is_empty()) {
			logf_error("%s%s%s\n", gray, backtrace->format(strlen(error_type_indent(in_type_arg))).utf8().get_data(), reset);
		}
	}
}

UnixTerminalLogger::~UnixTerminalLogger() {}

OS_Unix::OS_Unix() {
#if !defined(__GLIBC__) && !defined(WEB_ENABLED)
	_load_iconv();
#endif

	Vector<Logger *> loggers;
	loggers.push_back(heap_new(UnixTerminalLogger));
	_set_logger(heap_new(CompositeLogger(loggers)));
}

#endif
