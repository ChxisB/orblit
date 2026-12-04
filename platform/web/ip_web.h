/**************************************************************************/
/*  ip_web.h                                                              */

#pragma once

#include "core/io/ip.h"

class IPWeb : public IP {
	ORBLIT_SOFTCLASS(IPWeb, IP);

	virtual void _resolve_hostname(List<IPAddress> &out_addresses, const String &in_hostname, Type in_type_arg = TYPE_ANY) const override {}

private:
	static IP *_create_web() {
		return heap_new(IPWeb);
	}

public:
	virtual void get_local_interfaces(HashMap<String, Interface_Info> *out_interfaces) const override {}

	static void make_default() {
		_create = _create_web;
	}
};
