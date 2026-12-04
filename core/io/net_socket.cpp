/**************************************************************************/
/*  net_socket.cpp                                                        */

#include "net_socket.h"

Ref<NetSocket> (*NetSocket::_create)() = nullptr;

Ref<NetSocket> NetSocket::create() {
	if (_create) {
		return _create();
	}

	PRINT_ERROR("Unable to create network socket, platform not supported");
	return nullptr;
}
