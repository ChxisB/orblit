/**************************************************************************/
/*  profiling.cpp                                                         */

#include "profiling.h"

#if defined(ORBLIT_USE_TRACY)
// Use the tracy profiler.

#include "core/containers/paged_allocator.h"
#include "core/os/mutex.h"

namespace tracy {
static bool configured = false;

static const char dummy_string[] = "dummy";
static tracy::SourceLocationData dummy_source_location = tracy::SourceLocationData{ dummy_string, dummy_string, dummy_string, 0, 0 };

// Implementation similar to StringName.
struct StringInternData {
	StringName name;
	CharString name_utf8;

	uint32_t hash = 0;
	StringInternData *prev = nullptr;
	StringInternData *next = nullptr;

	StringInternData() {}
};

struct SourceLocationInternData {
	const StringInternData *file;
	const StringInternData *function;
	const StringInternData *name;

	tracy::SourceLocationData source_location_data;

	uint32_t function_ptr_hash = 0;
	SourceLocationInternData *prev = nullptr;
	SourceLocationInternData *next = nullptr;

	SourceLocationInternData() {}
};

struct TracyInternTable {
	constexpr static uint32_t TABLE_BITS = 16;
	constexpr static uint32_t TABLE_LEN = 1 << TABLE_BITS;
	constexpr static uint32_t TABLE_MASK = TABLE_LEN - 1;

	static inline BinaryMutex mutex;

	static inline SourceLocationInternData *source_location_table[TABLE_LEN];
	static inline PagedAllocator<SourceLocationInternData> source_location_allocator;

	static inline StringInternData *string_table[TABLE_LEN];
	static inline PagedAllocator<StringInternData> string_allocator;
};

const StringInternData *_intern_name(const StringName &in_name_arg) {
	CRASH_IF(!configured);

	const uint32_t hash = in_name_arg.hash();
	const uint32_t idx = hash & TracyInternTable::TABLE_MASK;

	StringInternData *_data = TracyInternTable::string_table[idx];

	while (_data) {
		if (_data->hash == hash) {
			return _data;
		}
		_data = _data->next;
	}

	_data = TracyInternTable::string_allocator.alloc();
	_data->name = in_name_arg;
	_data->name_utf8 = in_name_arg.string().utf8();

	_data->next = TracyInternTable::string_table[idx];
	_data->prev = nullptr;

	if (TracyInternTable::string_table[idx]) {
		TracyInternTable::string_table[idx]->prev = _data;
	}
	TracyInternTable::string_table[idx] = _data;

	return _data;
}

const tracy::SourceLocationData *intern_source_location(const void *in_function_ptr, const StringName &in_file, const StringName &in_function, const StringName &in_name_arg, uint32_t in_line, bool in_is_script) {
	RETURN_VALUE_IF(!configured, &dummy_source_location);

	const uint32_t hash = HashMapHasherDefault::hash(in_function_ptr);
	const uint32_t idx = hash & TracyInternTable::TABLE_MASK;

	MutexLock lock(TracyInternTable::mutex);
	SourceLocationInternData *_data = TracyInternTable::source_location_table[idx];

	while (_data) {
		if (_data->function_ptr_hash == hash && _data->source_location_data.line == in_line && _data->file->name == in_file && _data->function->name == in_function && _data->name->name == in_name_arg) {
			return &_data->source_location_data;
		}
		_data = _data->next;
	}

	_data = TracyInternTable::source_location_allocator.alloc();

	_data->function_ptr_hash = hash;
	_data->file = _intern_name(in_file);
	_data->function = _intern_name(in_function);
	_data->name = _intern_name(in_name_arg);

	_data->source_location_data.file = _data->file->name_utf8.get_data();
	_data->source_location_data.function = _data->function->name_utf8.get_data();
	_data->source_location_data.name = _data->name->name_utf8.get_data();

	_data->source_location_data.line = in_line;
	_data->source_location_data.color = in_is_script ? 0x478cbf : 0; // orblit_logo_blue

	_data->next = TracyInternTable::source_location_table[idx];
	_data->prev = nullptr;

	if (TracyInternTable::source_location_table[idx]) {
		TracyInternTable::source_location_table[idx]->prev = _data;
	}
	TracyInternTable::source_location_table[idx] = _data;

	return &_data->source_location_data;
}
} // namespace tracy

void init_profiler() {
	MutexLock lock(tracy::TracyInternTable::mutex);
	RETURN_IF(tracy::configured);

	for (uint32_t i = 0; i < tracy::TracyInternTable::TABLE_LEN; i++) {
		tracy::TracyInternTable::source_location_table[i] = nullptr;
	}
	for (uint32_t i = 0; i < tracy::TracyInternTable::TABLE_LEN; i++) {
		tracy::TracyInternTable::string_table[i] = nullptr;
	}

	tracy::configured = true;

	// Send our first event to tracy; otherwise it doesn't start collecting data.
	// FrameMark is kind of fitting because it communicates "this is where we started tracing".
	FrameMark;
}

void cleanup_profiler() {
	MutexLock lock(tracy::TracyInternTable::mutex);
	RETURN_IF(!tracy::configured);

	for (uint32_t i = 0; i < tracy::TracyInternTable::TABLE_LEN; i++) {
		while (tracy::TracyInternTable::source_location_table[i]) {
			tracy::SourceLocationInternData *d = tracy::TracyInternTable::source_location_table[i];
			tracy::TracyInternTable::source_location_table[i] = tracy::TracyInternTable::source_location_table[i]->next;
			tracy::TracyInternTable::source_location_allocator.free(d);
		}
	}
	for (uint32_t i = 0; i < tracy::TracyInternTable::TABLE_LEN; i++) {
		while (tracy::TracyInternTable::string_table[i]) {
			tracy::StringInternData *d = tracy::TracyInternTable::string_table[i];
			tracy::TracyInternTable::string_table[i] = tracy::TracyInternTable::string_table[i]->next;
			tracy::TracyInternTable::string_allocator.free(d);
		}
	}

	tracy::configured = false;
}

#elif defined(ORBLIT_USE_PERFETTO)
PERFETTO_TRACK_EVENT_STATIC_STORAGE();

void init_profiler() {
	perfetto::TracingInitArgs args;

	args.backends |= perfetto::kSystemBackend;

	perfetto::Tracing::Initialize(args);
	perfetto::TrackEvent::Register();
}

void cleanup_profiler() {
	// Stub
}

#elif defined(ORBLIT_USE_INSTRUMENTS)

namespace apple::instruments {

os_log_t LOG;
os_log_t LOG_TRACING;

} // namespace apple::instruments

void init_profiler() {
	static bool initialized = false;
	if (initialized) {
		return;
	}
	initialized = true;
	apple::instruments::LOG = os_log_create("org.orblitengine.orblit", OS_LOG_CATEGORY_POINTS_OF_INTEREST);
#ifdef INSTRUMENTS_SAMPLE_CALLSTACKS
	apple::instruments::LOG_TRACING = os_log_create("org.orblitengine.orblit", OS_LOG_CATEGORY_DYNAMIC_STACK_TRACING);
#else
	apple::instruments::LOG_TRACING = os_log_create("org.orblitengine.orblit", "tracing");
#endif
}

void cleanup_profiler() {
}

#else
void init_profiler() {
	// Stub
}

void cleanup_profiler() {
	// Stub
}
#endif
