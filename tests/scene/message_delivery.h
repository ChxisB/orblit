/**************************************************************************/
/*  message_delivery.h                                                    */

#pragma once

#include "core/object/message_queue.h"

// Runs the calls that were deferred to the message queue. Controls lay out
// and resize from the queue, so tests call this before they read a size or a
// position.
inline void deliver_messages() {
	MessageQueue::get_singleton()->flush();
}
