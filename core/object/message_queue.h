/**************************************************************************/
/*  message_queue.h                                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "core/object/object_id.h"
#include "core/os/mutex.h"
#include "core/variant/variant.h"

class Object;

class CallQueue {
	friend class MessageQueue;

public:
	enum {
		PAGE_SIZE_BYTES = 4096
	};

	struct Page {
		uint8_t data[PAGE_SIZE_BYTES];
	};

	// Needs to be public to be able to define it outside the class.
	// Needs to lock because there can be multiple of these allocators in several threads.
	typedef PagedAllocator<Page, true> Allocator;

private:
	enum {
		TYPE_CALL,
		TYPE_NOTIFICATION,
		TYPE_SET,
		TYPE_END, // End marker.
		FLAG_NULL_IS_OK = 1 << 13,
		FLAG_SHOW_ERROR = 1 << 14,
		FLAG_MASK = FLAG_NULL_IS_OK - 1,
	};

	Mutex mutex;

	Allocator *allocator = nullptr;
	bool allocator_is_custom = false;

	LocalVector<Page *> pages;
	LocalVector<uint32_t> page_bytes;
	uint32_t max_pages = 0;
	uint32_t pages_used = 0;
	bool flushing = false;

#ifdef DEV_ENABLED
	bool is_current_thread_override = false;
#endif

	struct Message {
		Callable callable;
		int16_t type;
		union {
			int16_t notification;
			int16_t args;
		};
	};

	_FORCE_INLINE_ void _ensure_first_page() {
		if (unlikely(pages.is_empty())) {
			pages.push_back(allocator->alloc());
			page_bytes.push_back(0);
			pages_used = 1;
		}
	}

	void _add_page();

	void _call_function(const Callable &in_callable, const Variant *in_args, int in_argcount, bool in_show_error);

	String error_text;

public:
	Error push_callp(ObjectID in_id_arg, const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error = false);
	template <typename... VarArgs>
	Error push_call(ObjectID in_id_arg, const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		return push_callp(in_id_arg, in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	Error push_callablep(const Callable &in_callable, const Variant **in_args, int in_argcount, bool in_show_error = false);
	Error push_set(ObjectID in_id_arg, const StringName &in_prop, const Variant &in_value);
	Error push_notification(ObjectID in_id_arg, int in_notification);

	template <typename... VarArgs>
	Error push_callable(const Callable &in_callable, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		return push_callablep(in_callable, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	Error push_callp(Object *in_object, const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error = false);

	Error push_notification(Object *in_object, int in_notification);
	Error push_set(Object *in_object, const StringName &in_prop, const Variant &in_value);

	Error flush();
	void clear();
	void statistics();

	bool has_messages() const;

	bool is_flushing() const;
	int get_max_buffer_usage() const;

	CallQueue(Allocator *in_custom_allocator = nullptr, uint32_t in_max_pages = 8192, const String &in_error_text = String());
	virtual ~CallQueue();
};

class MessageQueue : public CallQueue {
	static CallQueue *main_singleton;
	static thread_local CallQueue *thread_singleton;
	friend class CallQueue;

public:
	_FORCE_INLINE_ static CallQueue *get_singleton() { return thread_singleton ? thread_singleton : main_singleton; }
	_FORCE_INLINE_ static CallQueue *get_main_singleton() { return main_singleton; }

	static void set_thread_singleton_override(CallQueue *in_thread_singleton);

	MessageQueue();
	~MessageQueue();
};
