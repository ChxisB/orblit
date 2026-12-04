/**************************************************************************/
/*  editor_import_blend_runner.h                                          */

#pragma once

#include "core/io/http_client.h"
#include "core/os/process_id.h"
#include "scene/stage/entity.h"
#include "scene/stage/timer.h"

class EditorImportBlendRunner : public Entity {
	ORBLIT_CLASS(EditorImportBlendRunner, Entity);

	static EditorImportBlendRunner *singleton;

	Timer *kill_timer;
	void _resources_reimported(const PackedStringArray &in_files_arg);
	void _kill_blender();
	void _notification(int in_what);
	bool _extract_error_message_xml(const Vector<uint8_t> &in_response_data, String &out_error_message);

protected:
	int rpc_port = 0;
	ProcessID blender_pid = 0;
	Error start_blender(const String &in_python_script, bool in_blocking);
	Error do_import_direct(const Dictionary &in_options);
	Error do_import_rpc(const Dictionary &in_options);

public:
	static EditorImportBlendRunner *get_singleton() { return singleton; }

	bool is_running();
	bool is_using_rpc() { return rpc_port != 0; }
	Error do_import(const Dictionary &in_options);
	HTTPClient::Status connect_blender_rpc(const Ref<HTTPClient> &in_client, int in_timeout_usecs);

	EditorImportBlendRunner();
};
