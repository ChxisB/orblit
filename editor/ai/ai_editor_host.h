/**************************************************************************/
/*  ai_editor_host.h                                                      */

#pragma once

#include "editor/ai/ai_build_tools.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_client_config.h"
#include "editor/ai/ai_file_tools.h"
#include "editor/ai/ai_graph_tools.h"
#include "editor/ai/ai_link_service.h"
#include "editor/ai/ai_project_tools.h"
#include "editor/ai/ai_reference_tools.h"
#include "editor/ai/ai_render_tools.h"
#include "editor/ai/ai_run_tools.h"
#include "editor/ai/ai_scene_tools.h"
#include "editor/ai/ai_undo.h"

// The AI tools wired to the running editor: the open scene, the project's files and settings, and the editor's undo
// history. The link panel reads its link and client files from here.
class AiEditorHost {
	AiUndo undo;
	AiSceneTools scene_tools;
	AiProjectTools project_tools;
	AiGraphTools graph_tools;
	AiRenderTools render_tools;
	AiFileTools file_tools;
	AiRunTools run_tools;
	AiBuildTools build_tools;
	AiReferenceTools reference_tools;
	AiCatalogue catalog;
	AiLinkService link;
	AiClientConfig clients;

	static void _push(const AiStep &in_step_arg);
	static AiSceneHooks _make_scene_hooks();
	static AiProjectHooks _make_project_hooks();
	static AiGraphHooks _make_graph_hooks();
	static AiRenderHooks _make_render_hooks();
	static AiFileHooks _make_file_hooks();
	static AiRunHooks _make_run_hooks();
	static AiBuildHooks _make_build_hooks();
	static AiReferenceHooks _make_reference_hooks();
	static AiStore _make_user_store();
	static AiLinkSetup _make_link_setup();
	static AiClientConfig _make_clients();
	static void _erase_chat_keys();

public:
	// Takes the API keys the AI chat saved out of every version's settings file. False if one could not be written.
	[[nodiscard]] static bool drop_chat_keys(const String &in_settings_folder);

	AiEditorHost();
	AiEditorHost(const AiEditorHost &) = delete;
	AiEditorHost &operator=(const AiEditorHost &) = delete;

	AiLinkService &get_link() { return link; }
	AiClientConfig &get_clients() { return clients; }
};
