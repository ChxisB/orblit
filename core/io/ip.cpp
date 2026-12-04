/**************************************************************************/
/*  ip.cpp                                                                */

#include "ip.h"

#include "core/containers/hash_map.h"
#include "core/object/class_registry.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/variant/typed_array.h"

/************* RESOLVER ******************/

struct _IP_ResolverPrivate {
	struct QueueItem {
		SafeNumeric<IP::ResolverStatus> status;

		List<IPAddress> response;

		String hostname;
		IP::Type type;

		void clear() {
			status.set(IP::RESOLVER_STATUS_NONE);
			response.clear();
			type = IP::TYPE_NONE;
			hostname = "";
		}

		QueueItem() {
			clear();
		}
	};

	QueueItem queue[IP::RESOLVER_MAX_QUERIES];

	IP::ResolverID find_empty_id() const {
		for (int i = 0; i < IP::RESOLVER_MAX_QUERIES; i++) {
			if (queue[i].status.get() == IP::RESOLVER_STATUS_NONE) {
				return i;
			}
		}
		return IP::RESOLVER_INVALID_ID;
	}

	Mutex mutex;
	Semaphore sem;

	Thread thread;
	SafeFlag thread_abort;

	void resolve_queues() {
		for (int i = 0; i < IP::RESOLVER_MAX_QUERIES; i++) {
			if (queue[i].status.get() != IP::RESOLVER_STATUS_WAITING) {
				continue;
			}

			MutexLock lock(mutex);
			List<IPAddress> response;
			String hostname = queue[i].hostname;
			IP::Type type = queue[i].type;
			lock.temp_unlock();

			// We should not lock while resolving the hostname,
			// only when modifying the queue.
			IP::get_singleton()->_resolve_hostname(response, hostname, type);

			lock.temp_relock();
			// Could have been completed by another function, or deleted.
			if (queue[i].status.get() != IP::RESOLVER_STATUS_WAITING) {
				continue;
			}
			// We might be overriding another result, but we don't care as long as the result is valid.
			if (response.size()) {
				String key = get_cache_key(hostname, type);
				cache[key] = response;
			}
			queue[i].response = response;
			queue[i].status.set(response.is_empty() ? IP::RESOLVER_STATUS_ERROR : IP::RESOLVER_STATUS_DONE);
		}
	}

	static void _thread_function(void *in_self) {
		_IP_ResolverPrivate *ipr = static_cast<_IP_ResolverPrivate *>(in_self);

		while (!ipr->thread_abort.is_set()) {
			ipr->sem.wait();
			ipr->resolve_queues();
		}
	}

	HashMap<String, List<IPAddress>> cache;

	static String get_cache_key(const String &in_hostname, IP::Type in_type_arg) {
		return itos(in_type_arg) + in_hostname;
	}
};

IPAddress IP::resolve_hostname(const String &in_hostname, IP::Type in_type_arg) {
	const PackedStringArray addresses = resolve_hostname_addresses(in_hostname, in_type_arg);
	return addresses.size() ? (IPAddress)addresses[0] : IPAddress();
}

PackedStringArray IP::resolve_hostname_addresses(const String &in_hostname, Type in_type_arg) {
	List<IPAddress> res;
	String key = _IP_ResolverPrivate::get_cache_key(in_hostname, in_type_arg);

	{
		MutexLock lock(resolver->mutex);
		if (resolver->cache.has(key)) {
			res = resolver->cache[key];
		} else {
			// This should be run unlocked so the resolver thread can keep resolving
			// other requests.
			lock.temp_unlock();
			_resolve_hostname(res, in_hostname, in_type_arg);
			lock.temp_relock();
			// We might be overriding another result, but we don't care as long as the result is valid.
			if (res.size()) {
				resolver->cache[key] = res;
			}
		}
	}

	PackedStringArray result;
	for (const IPAddress &E : res) {
		result.push_back(String(E));
	}
	return result;
}

IP::ResolverID IP::resolve_hostname_queue_item(const String &in_hostname, IP::Type in_type_arg) {
	MutexLock lock(resolver->mutex);

	ResolverID id = resolver->find_empty_id();

	if (id == RESOLVER_INVALID_ID) {
		PRINT_WARNING("Out of resolver queries");
		return id;
	}

	String key = _IP_ResolverPrivate::get_cache_key(in_hostname, in_type_arg);
	resolver->queue[id].hostname = in_hostname;
	resolver->queue[id].type = in_type_arg;
	if (resolver->cache.has(key)) {
		resolver->queue[id].response = resolver->cache[key];
		resolver->queue[id].status.set(IP::RESOLVER_STATUS_DONE);
	} else {
		resolver->queue[id].response = List<IPAddress>();
		resolver->queue[id].status.set(IP::RESOLVER_STATUS_WAITING);
		if (resolver->thread.is_started()) {
			resolver->sem.post();
		} else {
			resolver->resolve_queues();
		}
	}

	return id;
}

IP::ResolverStatus IP::get_resolve_item_status(ResolverID in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_id_arg, IP::RESOLVER_MAX_QUERIES, IP::RESOLVER_STATUS_NONE, vformat("Too many concurrent DNS resolver queries (%d, but should be %d at most). Try performing less network requests at once.", in_id_arg, IP::RESOLVER_MAX_QUERIES));

	IP::ResolverStatus res = resolver->queue[in_id_arg].status.get();
	if (res == IP::RESOLVER_STATUS_NONE) {
		PRINT_ERROR("Condition status == IP::RESOLVER_STATUS_NONE");
		return IP::RESOLVER_STATUS_NONE;
	}
	return res;
}

IPAddress IP::get_resolve_item_address(ResolverID in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_id_arg, IP::RESOLVER_MAX_QUERIES, IPAddress(), vformat("Too many concurrent DNS resolver queries (%d, but should be %d at most). Try performing less network requests at once.", in_id_arg, IP::RESOLVER_MAX_QUERIES));

	MutexLock lock(resolver->mutex);

	if (resolver->queue[in_id_arg].status.get() != IP::RESOLVER_STATUS_DONE) {
		PRINT_ERROR(vformat("Resolve of '%s' didn't complete yet.", resolver->queue[in_id_arg].hostname));
		return IPAddress();
	}

	List<IPAddress> res(resolver->queue[in_id_arg].response);

	for (const IPAddress &E : res) {
		if (E.is_valid()) {
			return E;
		}
	}
	return IPAddress();
}

Array IP::get_resolve_item_addresses(ResolverID in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_id_arg, IP::RESOLVER_MAX_QUERIES, Array(), vformat("Too many concurrent DNS resolver queries (%d, but should be %d at most). Try performing less network requests at once.", in_id_arg, IP::RESOLVER_MAX_QUERIES));
	MutexLock lock(resolver->mutex);

	if (resolver->queue[in_id_arg].status.get() != IP::RESOLVER_STATUS_DONE) {
		PRINT_ERROR(vformat("Resolve of '%s' didn't complete yet.", resolver->queue[in_id_arg].hostname));
		return Array();
	}

	List<IPAddress> res(resolver->queue[in_id_arg].response);

	Array result;
	for (const IPAddress &E : res) {
		if (E.is_valid()) {
			result.push_back(String(E));
		}
	}
	return result;
}

void IP::erase_resolve_item(ResolverID in_id_arg) {
	RETURN_IF_BAD_INDEX_MSG(in_id_arg, IP::RESOLVER_MAX_QUERIES, vformat("Too many concurrent DNS resolver queries (%d, but should be %d at most). Try performing less network requests at once.", in_id_arg, IP::RESOLVER_MAX_QUERIES));

	resolver->queue[in_id_arg].status.set(IP::RESOLVER_STATUS_NONE);
}

void IP::clear_cache(const String &in_hostname) {
	MutexLock lock(resolver->mutex);

	if (in_hostname.is_empty()) {
		resolver->cache.clear();
	} else {
		resolver->cache.erase(_IP_ResolverPrivate::get_cache_key(in_hostname, IP::TYPE_NONE));
		resolver->cache.erase(_IP_ResolverPrivate::get_cache_key(in_hostname, IP::TYPE_IPV4));
		resolver->cache.erase(_IP_ResolverPrivate::get_cache_key(in_hostname, IP::TYPE_IPV6));
		resolver->cache.erase(_IP_ResolverPrivate::get_cache_key(in_hostname, IP::TYPE_ANY));
	}
}

PackedStringArray IP::_get_local_addresses() const {
	PackedStringArray addresses;
	List<IPAddress> ip_addresses;
	get_local_addresses(&ip_addresses);
	for (const IPAddress &E : ip_addresses) {
		addresses.push_back(String(E));
	}

	return addresses;
}

TypedArray<Dictionary> IP::_get_local_interfaces() const {
	TypedArray<Dictionary> results;
	HashMap<String, Interface_Info> interfaces;
	get_local_interfaces(&interfaces);
	for (KeyValue<String, Interface_Info> &E : interfaces) {
		Interface_Info &c = E.value;
		Dictionary rc;
		rc["name"] = c.name;
		rc["friendly"] = c.name_friendly;
		rc["index"] = c.index;

		Array ips;
		for (const IPAddress &F : c.ip_addresses) {
			ips.push_front(F);
		}
		rc["addresses"] = ips;

		results.push_front(rc);
	}

	return results;
}

void IP::get_local_addresses(List<IPAddress> *out_addresses) const {
	HashMap<String, Interface_Info> interfaces;
	get_local_interfaces(&interfaces);
	for (const KeyValue<String, Interface_Info> &E : interfaces) {
		for (const IPAddress &F : E.value.ip_addresses) {
			out_addresses->push_front(F);
		}
	}
}

void IP::register_members() {
	ClassRegistry::bind_method(D_METHOD("resolve_hostname", "host", "ip_type"), &IP::resolve_hostname, DEFVAL(IP::TYPE_ANY));
	ClassRegistry::bind_method(D_METHOD("resolve_hostname_addresses", "host", "ip_type"), &IP::resolve_hostname_addresses, DEFVAL(IP::TYPE_ANY));
	ClassRegistry::bind_method(D_METHOD("resolve_hostname_queue_item", "host", "ip_type"), &IP::resolve_hostname_queue_item, DEFVAL(IP::TYPE_ANY));
	ClassRegistry::bind_method(D_METHOD("get_resolve_item_status", "id"), &IP::get_resolve_item_status);
	ClassRegistry::bind_method(D_METHOD("get_resolve_item_address", "id"), &IP::get_resolve_item_address);
	ClassRegistry::bind_method(D_METHOD("get_resolve_item_addresses", "id"), &IP::get_resolve_item_addresses);
	ClassRegistry::bind_method(D_METHOD("erase_resolve_item", "id"), &IP::erase_resolve_item);
	ClassRegistry::bind_method(D_METHOD("get_local_addresses"), &IP::_get_local_addresses);
	ClassRegistry::bind_method(D_METHOD("get_local_interfaces"), &IP::_get_local_interfaces);
	ClassRegistry::bind_method(D_METHOD("clear_cache", "hostname"), &IP::clear_cache, DEFVAL(""));

	BIND_ENUM_VALUE(RESOLVER_STATUS_NONE);
	BIND_ENUM_VALUE(RESOLVER_STATUS_WAITING);
	BIND_ENUM_VALUE(RESOLVER_STATUS_DONE);
	BIND_ENUM_VALUE(RESOLVER_STATUS_ERROR);

	BIND_CONSTANT(RESOLVER_MAX_QUERIES);
	BIND_CONSTANT(RESOLVER_INVALID_ID);

	BIND_ENUM_VALUE(TYPE_NONE);
	BIND_ENUM_VALUE(TYPE_IPV4);
	BIND_ENUM_VALUE(TYPE_IPV6);
	BIND_ENUM_VALUE(TYPE_ANY);
}

IP *IP::get_singleton() {
	return singleton;
}

IP *(*IP::_create)() = nullptr;

IP *IP::create() {
	RETURN_VALUE_IF_MSG(singleton, nullptr, "IP singleton already exists.");
	RETURN_VALUE_IF_NULL(_create, nullptr);
	return _create();
}

IP::IP() {
	singleton = this;
	resolver = heap_new(_IP_ResolverPrivate);

	resolver->thread_abort.clear();
	resolver->thread.start(_IP_ResolverPrivate::_thread_function, resolver);
}

IP::~IP() {
	resolver->thread_abort.set();
	resolver->sem.post();
	resolver->thread.wait_to_finish();

	heap_delete(resolver);
}
