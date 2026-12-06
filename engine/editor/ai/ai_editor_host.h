/**************************************************************************/
/*  ai_editor_host.h                                                      */

#pragma once

#include "engine/editor/ai/ai_catalogue.h"
#include "engine/editor/ai/ai_chat_settings.h"
#include "engine/editor/ai/ai_client_config.h"
#include "engine/editor/ai/ai_graph_tools.h"
#include "engine/editor/ai/ai_link_service.h"
#include "engine/editor/ai/ai_project_tools.h"
#include "engine/editor/ai/ai_render_tools.h"
#include "engine/editor/ai/ai_scene_tools.h"
#include "engine/editor/ai/ai_undo.h"

// The AI tools wired to the running editor: the open scene, the project's files and settings, and the editor's undo
// history. The chat dock reads its tools, keys and choice from here, and the link panel its link and client files.
class AiEditorHost {
	AiUndo undo;
	AiSceneTools scene_tools;
	AiProjectTools project_tools;
	AiGraphTools graph_tools;
	AiRenderTools render_tools;
	AiCatalogue catalog;
	AiKeys keys;
	AiChoice choice;
	AiLinkService link;
	AiClientConfig clients;

	static void _push(const AiStep &p_step);
	static AiSceneHooks _make_scene_hooks();
	static AiProjectHooks _make_project_hooks();
	static AiGraphHooks _make_graph_hooks();
	static AiRenderHooks _make_render_hooks();
	static AiStore _make_user_store();
	static AiStore _make_project_store();
	static AiLinkSetup _make_link_setup();
	static AiClientConfig _make_clients();

public:
	AiEditorHost();
	AiEditorHost(const AiEditorHost &) = delete;
	AiEditorHost &operator=(const AiEditorHost &) = delete;

	AiCatalogue &get_catalogue() { return catalog; }
	AiKeys &get_keys() { return keys; }
	AiChoice &get_choice() { return choice; }
	AiLinkService &get_link() { return link; }
	AiClientConfig &get_clients() { return clients; }
};
