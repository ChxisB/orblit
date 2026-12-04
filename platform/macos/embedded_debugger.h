/**************************************************************************/
/*  embedded_debugger.h                                                   */

#pragma once

#include "core/containers/hash_map.h"
#include "core/variant/array.h"

class DisplaySystemMacOSEmbedded;

/// @brief Singleton class to process embedded debugging message in the child process.
class EmbeddedDebugger {
	inline static EmbeddedDebugger *singleton = nullptr;

	EmbeddedDebugger(DisplaySystemMacOSEmbedded *in_ds);

public:
	static void initialize(DisplaySystemMacOSEmbedded *in_ds);
	static void deinitialize();

	~EmbeddedDebugger();

#ifdef DEBUG_ENABLED
private:
	DisplaySystemMacOSEmbedded *ds;

	/// Message handler function for parse_message.
	typedef Error (EmbeddedDebugger::*ParseMessageFunc)(const Array &in_args);
	static HashMap<String, ParseMessageFunc> parse_message_handlers;
	static void _init_parse_message_handlers();

	Error _msg_window_size(const Array &in_args);
	Error _msg_mouse_set_mode(const Array &in_args);
	Error _msg_event(const Array &in_args);
	Error _msg_win_event(const Array &in_args);
	Error _msg_notification(const Array &in_args);
	Error _msg_ime_update(const Array &in_args);
	Error _msg_ds_state(const Array &in_args);

public:
	static Error parse_message(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured);
#endif
};
