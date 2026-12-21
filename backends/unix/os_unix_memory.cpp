/**************************************************************************/
/*  os_unix_memory.cpp                                                    */

#include "os_unix_memory.h"

#ifdef UNIX_ENABLED

#include "core/io/file_access.h"
#include "core/string/print_string.h"

#include <sys/resource.h>
#include <unistd.h>

#include <cerrno>

#if defined(__APPLE__)
#include <mach/host_info.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <sys/sysctl.h>
#elif defined(__FreeBSD__)
#include <kvm.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#elif defined(__OpenBSD__)
#include <sys/param.h>
#include <sys/swap.h>
#include <sys/sysctl.h>
#include <uvm/uvmexp.h>
#elif defined(__NetBSD__)
#include <sys/param.h>
#include <sys/sysctl.h>
#include <uvm/uvm_extern.h>
#endif

#if defined(__APPLE__) || defined(__FreeBSD__)
// Failures are reported and leave the value as it was.
template <typename Value>
static void read_sysctl(const char *in_name, Value &io_value) {
	size_t length = sizeof(Value);
	if (sysctlbyname(in_name, &io_value, &length, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get %s, error code: %d - %s", in_name, errno, strerror(errno)));
	}
}
#endif

// Zero from a platform call means it had nothing to say.
static void set_if_known(int64_t &out_figure, int64_t in_value) {
	if (in_value != 0) {
		out_figure = in_value;
	}
}

bool UnixProcMeminfo::read_kilobytes(const String &in_line, const String &in_key, uint64_t &out_bytes) {
	if (!in_line.begins_with(in_key)) {
		return false;
	}
	const Vector<String> parts = in_line.replace(in_key, "").strip_edges().split(" ");
	if (parts.size() != 2) {
		return false;
	}
	out_bytes = parts[0].to_int() * 1024;
	return true;
}

void UnixProcMeminfo::read_line(const String &in_line) {
	const String line = in_line.strip_edges();
	if (read_kilobytes(line, "MemTotal:", total_bytes)) {
		return;
	}
	if (read_kilobytes(line, "MemFree:", free_bytes)) {
		return;
	}
	read_kilobytes(line, "SwapFree:", swap_free_bytes);
}

UnixMemoryFigures UnixProcMeminfo::figures() const {
	UnixMemoryFigures figures;
	set_if_known(figures.physical, total_bytes);
	set_if_known(figures.free, free_bytes);
	set_if_known(figures.available, free_bytes + swap_free_bytes);
	return figures;
}

#if defined(__APPLE__)
static UnixMemoryFigures read_system_memory() {
	int64_t physical = 0;
	read_sysctl("hw.memsize", physical);

	vm_statistics64_data_t counters = {};
	mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
	if (host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&counters), &count) != KERN_SUCCESS) {
		PRINT_ERROR("Could not get host vm statistics.");
	}
	const int64_t used = (counters.active_count + counters.inactive_count + counters.speculative_count + counters.wire_count + counters.compressor_page_count - counters.purgeable_count - counters.external_page_count) * static_cast<int64_t>(vm_page_size);

	UnixMemoryFigures figures;
	set_if_known(figures.physical, physical);
	set_if_known(figures.free, used != 0 ? physical - used : 0);
#if defined(APPLE_EMBEDDED_ENABLED)
	figures.available = figures.free;
#else
	xsw_usage swap = {};
	read_sysctl("vm.swapusage", swap);
	set_if_known(figures.available, swap.xsu_avail + (physical - used));
#endif
	return figures;
}
#elif defined(__FreeBSD__)
// Counts the swap space the kernel reports in total and in use.
static void read_swap_totals(uint64_t &out_total, uint64_t &out_used) {
	char message[_POSIX2_LINE_MAX] = {};
	kvm_t *kernel = kvm_openfiles(nullptr, "/dev/null", nullptr, 0, message);
	if (kernel == nullptr) {
		PRINT_ERROR(vformat("kvm_openfiles failed, error: %s", message));
		return;
	}
	kvm_swap devices[32];
	const int device_count = kvm_getswapinfo(kernel, devices, 32, 0);
	for (int i = 0; i < device_count; i++) {
		out_total += devices[i].ksw_total;
		out_used += devices[i].ksw_used;
	}
	kvm_close(kernel);
}

static UnixMemoryFigures read_system_memory() {
	int page_size = 0;
	read_sysctl("vm.stats.vm.v_page_size", page_size);
	uint64_t total_pages = 0;
	read_sysctl("vm.stats.vm.v_page_count", total_pages);
	uint64_t free_pages = 0;
	read_sysctl("vm.stats.vm.v_free_count", free_pages);

	uint64_t swap_total = 0;
	uint64_t swap_used = 0;
	read_swap_totals(swap_total, swap_used);

	UnixMemoryFigures figures;
	set_if_known(figures.physical, total_pages * page_size);
	set_if_known(figures.free, free_pages * page_size);
	set_if_known(figures.available, (free_pages + swap_total - swap_used) * page_size);
	return figures;
}
#elif defined(__OpenBSD__)
// Counts the swap space in use and in total, in disk blocks.
static void read_swap_blocks(uint64_t &out_total, uint64_t &out_used) {
	const int device_count = swapctl(SWAP_NSWAP, 0, 0);
	if (device_count <= 0) {
		return;
	}
	Vector<swapent> devices;
	devices.resize(device_count);
	const int listed = swapctl(SWAP_STATS, devices.ptrw(), device_count);
	for (int i = 0; i < listed; i++) {
		if (devices[i].se_flags & SWF_ENABLE) {
			out_used += devices[i].se_inuse;
			out_total += devices[i].se_nblks;
		}
	}
}

static UnixMemoryFigures read_system_memory() {
	const int page_size = sysconf(_SC_PAGESIZE);

	const int mib[] = { CTL_VM, VM_UVMEXP };
	uvmexp counters;
	size_t length = sizeof(counters);
	if (sysctl(mib, 2, &counters, &length, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get CTL_VM, VM_UVMEXP, error code: %d - %s", errno, strerror(errno)));
	}

	uint64_t swap_total = 0;
	uint64_t swap_used = 0;
	read_swap_blocks(swap_total, swap_used);

	UnixMemoryFigures figures;
	set_if_known(figures.physical, counters.npages * page_size);
	set_if_known(figures.free, counters.free * page_size);
	set_if_known(figures.available, (counters.free * page_size) + (swap_total - swap_used) * DEV_BSIZE);
	return figures;
}
#elif defined(__NetBSD__)
static UnixMemoryFigures read_system_memory() {
	const int page_size = sysconf(_SC_PAGESIZE);

	const int mib[] = { CTL_VM, VM_UVMEXP2 };
	uvmexp_sysctl counters;
	size_t length = sizeof(counters);
	if (sysctl(mib, 2, &counters, &length, nullptr, 0) < 0) {
		PRINT_ERROR(vformat("Could not get CTL_VM, VM_UVMEXP2, error code: %d - %s", errno, strerror(errno)));
	}

	UnixMemoryFigures figures;
	set_if_known(figures.physical, counters.npages * page_size);
	set_if_known(figures.free, counters.free * page_size);
	set_if_known(figures.available, (counters.free + counters.swpages - counters.swpginuse) * page_size);
	return figures;
}
#else
static UnixMemoryFigures read_system_memory() {
	Error error;
	Ref<FileAccess> file = FileAccess::open("/proc/meminfo", FileAccess::READ, &error);
	UnixProcMeminfo meminfo;
	while (file.is_valid() && !file->eof_reached()) {
		meminfo.read_line(file->get_line());
	}
	return meminfo.figures();
}
#endif

Dictionary unix_memory_info() {
	const UnixMemoryFigures figures = read_system_memory();

	int64_t stack = -1;
	rlimit stack_limit = {};
	getrlimit(RLIMIT_STACK, &stack_limit);
	set_if_known(stack, static_cast<int64_t>(stack_limit.rlim_cur));

	Dictionary info;
	info["physical"] = figures.physical;
	info["free"] = figures.free;
	info["available"] = figures.available;
	info["stack"] = stack;
	return info;
}

#endif // UNIX_ENABLED
