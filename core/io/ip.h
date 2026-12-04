/**************************************************************************/
/*  ip.h                                                                  */

#pragma once

#include "core/io/ip_address.h"
#include "core/variant/type_info.h"

template <typename T>
class TypedArray;

struct _IP_ResolverPrivate;

class IP : public Object {
	ORBLIT_CLASS(IP, Object);

public:
	enum ResolverStatus {
		RESOLVER_STATUS_NONE,
		RESOLVER_STATUS_WAITING,
		RESOLVER_STATUS_DONE,
		RESOLVER_STATUS_ERROR,
	};

	enum Type {
		TYPE_NONE = 0,
		TYPE_IPV4 = 1,
		TYPE_IPV6 = 2,
		TYPE_ANY = 3,
	};

	enum {
		RESOLVER_MAX_QUERIES = 256,
		RESOLVER_INVALID_ID = -1
	};

	typedef int ResolverID;

private:
	_IP_ResolverPrivate *resolver = nullptr;

protected:
	static inline IP *singleton = nullptr;
	static void register_members();

	PackedStringArray _get_local_addresses() const;
	TypedArray<Dictionary> _get_local_interfaces() const;

	static IP *(*_create)();

public:
	struct Interface_Info {
		String name;
		String name_friendly;
		String index;
		List<IPAddress> ip_addresses;
	};

	IPAddress resolve_hostname(const String &in_hostname, Type in_type_arg = TYPE_ANY);
	PackedStringArray resolve_hostname_addresses(const String &in_hostname, Type in_type_arg = TYPE_ANY);
	// async resolver hostname
	ResolverID resolve_hostname_queue_item(const String &in_hostname, Type in_type_arg = TYPE_ANY);
	ResolverStatus get_resolve_item_status(ResolverID in_id_arg) const;
	IPAddress get_resolve_item_address(ResolverID in_id_arg) const;
	virtual void get_local_addresses(List<IPAddress> *out_addresses) const;

	virtual void _resolve_hostname(List<IPAddress> &out_addresses, const String &in_hostname, Type in_type_arg = TYPE_ANY) const = 0;
	Array get_resolve_item_addresses(ResolverID in_id_arg) const;

	virtual void get_local_interfaces(HashMap<String, Interface_Info> *out_interfaces) const = 0;
	void erase_resolve_item(ResolverID in_id_arg);

	void clear_cache(const String &in_hostname = "");

	static IP *get_singleton();

	static IP *create();

	IP();
	~IP();
};

DECLARE_VARIANT_ENUM(IP::Type);
DECLARE_VARIANT_ENUM(IP::ResolverStatus);
