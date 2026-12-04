/**************************************************************************/
/*  ip_windows.h                                                          */

#pragma once

#if defined(WINDOWS_ENABLED)

#include "core/io/ip.h"

class IPWindows : public IP {
	ORBLIT_SOFTCLASS(IPWindows, IP);

	virtual void _resolve_hostname(List<IPAddress> &out_addresses, const String &in_hostname, Type in_type_arg = TYPE_ANY) const override;

	static IP *_create_unix();

public:
	virtual void get_local_interfaces(HashMap<String, Interface_Info> *out_interfaces) const override;

	static void make_default();
	IPWindows();
};

#endif // WINDOWS_ENABLED
