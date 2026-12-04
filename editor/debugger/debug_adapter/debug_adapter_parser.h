/**************************************************************************/
/*  debug_adapter_parser.h                                                */

#pragma once

#include "core/config/project_settings.h"
#include "core/debugger/remote_debugger.h"
#include "editor/debugger/debug_adapter/debug_adapter_types.h"

struct DAPeer;
class DebugAdapterProtocol;

class DebugAdapterParser : public Object {
	ORBLIT_CLASS(DebugAdapterParser, Object);

private:
	friend DebugAdapterProtocol;

	_FORCE_INLINE_ bool is_valid_path(const String &in_path) const {
		// If path contains \, it's a Windows path, so we need to convert it to /, and check as case-insensitive.
		if (in_path.contains_char('\\')) {
			String project_path = ProjectSettings::get_singleton()->get_resource_path();
			String path = in_path.replace_char('\\', '/');
			return path.containsn(project_path);
		}
		return in_path.begins_with(ProjectSettings::get_singleton()->get_resource_path());
	}

protected:
	static void register_members();

	Dictionary prepare_base_event() const;
	Dictionary prepare_success_response(const Dictionary &in_params) const;
	Dictionary prepare_error_response(const Dictionary &in_params, DAP::ErrorType err_type, const Dictionary &variables = Dictionary()) const;

	Dictionary ev_stopped() const;

public:
	// Requests
	Dictionary req_initialize(const Dictionary &in_params) const;
	Dictionary req_launch(const Dictionary &in_params) const;
	Dictionary req_disconnect(const Dictionary &in_params) const;
	Dictionary req_attach(const Dictionary &in_params) const;
	Dictionary req_restart(const Dictionary &in_params) const;
	Dictionary req_terminate(const Dictionary &in_params) const;
	Dictionary req_configurationDone(const Dictionary &in_params) const;
	Dictionary req_pause(const Dictionary &in_params) const;
	Dictionary req_continue(const Dictionary &in_params) const;
	Dictionary req_threads(const Dictionary &in_params) const;
	Dictionary req_stackTrace(const Dictionary &in_params) const;
	Dictionary req_setBreakpoints(const Dictionary &in_params) const;
	Dictionary req_breakpointLocations(const Dictionary &in_params) const;
	Dictionary req_scopes(const Dictionary &in_params) const;
	Dictionary req_variables(const Dictionary &in_params) const;
	Dictionary req_next(const Dictionary &in_params) const;
	Dictionary req_stepIn(const Dictionary &in_params) const;
	Dictionary req_evaluate(const Dictionary &in_params) const;
	Dictionary req_orblit_put_msg(const Dictionary &in_params) const;

	// Internal requests
	Vector<String> _extract_play_arguments(const Dictionary &in_args) const;
	Dictionary _launch_process(const Dictionary &in_params) const;

	// Events
	Dictionary ev_initialized() const;
	Dictionary ev_process(const String &in_command) const;
	Dictionary ev_terminated() const;
	Dictionary ev_exited(const int &in_exitcode) const;
	Dictionary ev_stopped_paused() const;
	Dictionary ev_stopped_exception(const String &in_error_arg) const;
	Dictionary ev_stopped_breakpoint(const int &in_id_arg) const;
	Dictionary ev_stopped_step() const;
	Dictionary ev_continued() const;
	Dictionary ev_output(const String &in_message, RemoteDebugger::MessageType in_type_arg) const;
	Dictionary ev_custom_data(const String &in_msg_arg, const Array &in_data_arg) const;
	Dictionary ev_breakpoint(const DAP::Breakpoint &in_breakpoint, const bool &in_enabled) const;
};
