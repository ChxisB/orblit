/**************************************************************************/
/*  string_name.cpp                                                       */

#include "string_name.h"

#include "core/containers/paged_allocator.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/string/print_string.h"

const StringName StringName::EMPTY;

struct StringName::Table {
	constexpr static uint32_t TABLE_BITS = 16;
	constexpr static uint32_t TABLE_LEN = 1 << TABLE_BITS;
	constexpr static uint32_t TABLE_MASK = TABLE_LEN - 1;

	static _Data *table[TABLE_LEN];
	static BinaryMutex mutex;
	static PagedAllocator<_Data> allocator;
	static bool configured;
};

// Defined out-of-class instead of using static inline so the compiler can
// place the table in the zero-fill region (.bss) instead of the initialized
// data section (.data). Because the zero-fill region is allocated at runtime,
// this shrinks the binary size on disk.
StringName::_Data *StringName::Table::table[TABLE_LEN];
BinaryMutex StringName::Table::mutex;
PagedAllocator<StringName::_Data> StringName::Table::allocator;
bool StringName::Table::configured = false;

void StringName::setup() {
	RETURN_IF(Table::configured);
	for (uint32_t i = 0; i < Table::TABLE_LEN; i++) {
		Table::table[i] = nullptr;
	}
	Table::configured = true;
}

void StringName::cleanup() {
	MutexLock lock(Table::mutex);

#ifdef DEBUG_ENABLED
	if (unlikely(debug_stringname)) {
		Vector<_Data *> data;
		for (uint32_t i = 0; i < Table::TABLE_LEN; i++) {
			_Data *d = Table::table[i];
			while (d) {
				data.push_back(d);
				d = d->next;
			}
		}

		print_line("\nStringName reference ranking (from most to least referenced):\n");

		data.sort_custom<DebugSortReferences>();
		int unreferenced_stringnames = 0;
		int rarely_referenced_stringnames = 0;
		const int data_size = data.size();
		for (int i = 0; i < data_size; i++) {
			print_line(itos(i + 1) + ": " + data[i]->name + " - " + itos(data[i]->debug_references));
			if (data[i]->debug_references == 0) {
				unreferenced_stringnames += 1;
			} else if (data[i]->debug_references < 5) {
				rarely_referenced_stringnames += 1;
			}
		}

		print_line(vformat("\nOut of %d StringNames, %d StringNames were never referenced during this run (0 times) (%.2f%%).", data_size, unreferenced_stringnames, unreferenced_stringnames / float(data_size) * 100));
		print_line(vformat("Out of %d StringNames, %d StringNames were rarely referenced during this run (1-4 times) (%.2f%%).", data_size, rarely_referenced_stringnames, rarely_referenced_stringnames / float(data_size) * 100));
	}
#endif
	int lost_strings = 0;
	for (uint32_t i = 0; i < Table::TABLE_LEN; i++) {
		while (Table::table[i]) {
			_Data *d = Table::table[i];
			if (d->static_count.get() != d->refcount.get()) {
				lost_strings++;

				if (OS::get_singleton()->is_stdout_verbose()) {
					print_line(vformat("Orphan StringName: %s (static: %d, total: %d)", d->name, d->static_count.get(), d->refcount.get()));
				}
			}

			Table::table[i] = Table::table[i]->next;
			Table::allocator.free(d);
		}
	}
	if (lost_strings) {
		print_verbose(vformat("StringName: %d unclaimed string names at exit.", lost_strings));
	}
	Table::configured = false;
}

void StringName::unref() {
	if (unlikely(!Table::configured)) {
		// Most likely tearing down. It's possible someone is genuinely
		// misusing StringName, but they'll hopefully know soon enough
		// without us printing because something down the line breaks.
		return;
	}

	if (_data && _data->refcount.unref()) {
		MutexLock lock(Table::mutex);

		if (CoreGlobals::leak_reporting_enabled && _data->static_count.get() > 0) {
			PRINT_ERROR("BUG: Unreferenced static string to 0: " + _data->name);
		}
		if (_data->prev) {
			_data->prev->next = _data->next;
		} else {
			const uint32_t idx = _data->hash & Table::TABLE_MASK;
			Table::table[idx] = _data->next;
		}

		if (_data->next) {
			_data->next->prev = _data->prev;
		}
		Table::allocator.free(_data);
	}

	_data = nullptr;
}

uint32_t StringName::get_empty_hash() {
	static uint32_t empty_hash = String::hash("");
	return empty_hash;
}

bool StringName::operator==(const String &in_name_arg) const {
	if (_data) {
		return _data->name == in_name_arg;
	}

	return in_name_arg.is_empty();
}

bool StringName::operator==(const char *in_name_arg) const {
	if (_data) {
		return _data->name == in_name_arg;
	}

	return in_name_arg[0] == 0;
}

bool StringName::operator!=(const String &in_name_arg) const {
	return !(operator==(in_name_arg));
}

bool StringName::operator!=(const char *in_name_arg) const {
	return !(operator==(in_name_arg));
}

char32_t StringName::operator[](int in_index) const {
	if (_data) {
		return _data->name[in_index];
	}

	CRASH_IF_BAD_INDEX(in_index, 0);
	return 0;
}

int StringName::length() const {
	if (_data) {
		return _data->name.length();
	}

	return 0;
}

StringName &StringName::operator=(const StringName &in_name_arg) {
	if (this == &in_name_arg) {
		return *this;
	}

	unref();

	if (in_name_arg._data && in_name_arg._data->refcount.ref()) {
		_data = in_name_arg._data;
	}

	return *this;
}

StringName::StringName(const StringName &in_name_arg) {
	_data = nullptr;

	RETURN_IF(!Table::configured);

	if (in_name_arg._data && in_name_arg._data->refcount.ref()) {
		_data = in_name_arg._data;
	}
}

StringName::StringName(const char *in_name_arg, bool in_static) {
	_data = nullptr;

	RETURN_IF(!Table::configured);

	if (!in_name_arg || in_name_arg[0] == 0) {
		return; //empty, ignore
	}

	const uint32_t hash = String::hash(in_name_arg);
	const uint32_t idx = hash & Table::TABLE_MASK;

	MutexLock lock(Table::mutex);
	_data = Table::table[idx];

	while (_data) {
		// compare hash first
		if (_data->hash == hash && _data->name == in_name_arg) {
			break;
		}
		_data = _data->next;
	}

	if (_data && _data->refcount.ref()) {
		// exists
		if (in_static) {
			_data->static_count.increment();
		}
#ifdef DEBUG_ENABLED
		if (unlikely(debug_stringname)) {
			_data->debug_references++;
		}
#endif
		return;
	}

	_data = Table::allocator.alloc();
	_data->name = in_name_arg;
	_data->refcount.init();
	_data->static_count.set(in_static ? 1 : 0);
	_data->hash = hash;
	_data->next = Table::table[idx];
	_data->prev = nullptr;

#ifdef DEBUG_ENABLED
	if (unlikely(debug_stringname)) {
		// Keep in memory, force static.
		_data->refcount.ref();
		_data->static_count.increment();
	}
#endif
	if (Table::table[idx]) {
		Table::table[idx]->prev = _data;
	}
	Table::table[idx] = _data;
}

StringName::StringName(const String &in_name_arg, bool in_static) {
	_data = nullptr;

	RETURN_IF(!Table::configured);

	if (in_name_arg.is_empty()) {
		return;
	}

	const uint32_t hash = in_name_arg.hash();
	const uint32_t idx = hash & Table::TABLE_MASK;

	MutexLock lock(Table::mutex);
	_data = Table::table[idx];

	while (_data) {
		if (_data->hash == hash && _data->name == in_name_arg) {
			break;
		}
		_data = _data->next;
	}

	if (_data && _data->refcount.ref()) {
		// exists
		if (in_static) {
			_data->static_count.increment();
		}
#ifdef DEBUG_ENABLED
		if (unlikely(debug_stringname)) {
			_data->debug_references++;
		}
#endif
		return;
	}

	_data = Table::allocator.alloc();
	_data->name = in_name_arg;
	_data->refcount.init();
	_data->static_count.set(in_static ? 1 : 0);
	_data->hash = hash;
	_data->next = Table::table[idx];
	_data->prev = nullptr;
#ifdef DEBUG_ENABLED
	if (unlikely(debug_stringname)) {
		// Keep in memory, force static.
		_data->refcount.ref();
		_data->static_count.increment();
	}
#endif

	if (Table::table[idx]) {
		Table::table[idx]->prev = _data;
	}
	Table::table[idx] = _data;
}

bool operator==(const String &in_name_arg, const StringName &in_string_name) {
	return in_string_name.operator==(in_name_arg);
}
bool operator!=(const String &in_name_arg, const StringName &in_string_name) {
	return in_string_name.operator!=(in_name_arg);
}

bool operator==(const char *in_name_arg, const StringName &in_string_name) {
	return in_string_name.operator==(in_name_arg);
}
bool operator!=(const char *in_name_arg, const StringName &in_string_name) {
	return in_string_name.operator!=(in_name_arg);
}
