/**************************************************************************/
/*  ai_link_service.h                                                     */

#pragma once

#include "engine/editor/ai/ai_call_log.h"
#include "engine/editor/ai/ai_catalogue.h"
#include "engine/editor/ai/ai_chat_settings.h"
#include "engine/editor/ai/ai_live_link.h"
#include "engine/editor/ai/ai_mcp_server.h"

// What the editor gives the link: the name it reports, where its record goes, where the person's choice to have it on
// is kept, and the clock the log reads.
struct AiLinkSetup {
	String version;
	String record_file;
	AiStore store;
	std::function<String()> get_time;
};

// The live link wired to the catalog: the server that answers each message, the log of calls and the record that
// tells a client where to connect. The person's choice to have the link on is kept, so it comes back on with the
// editor.
class AiLinkService {
	AiMcpServer server;
	AiCallLog log;
	AiLiveLink link;
	AiStore store;
	String record_file;

	Error _start();
	void _stop();

public:
	AiLinkService(AiCatalogue &p_catalogue, const AiLinkSetup &p_setup);
	~AiLinkService();
	AiLinkService(const AiLinkService &) = delete;
	AiLinkService &operator=(const AiLinkService &) = delete;

	// Turns the link on if the person left it on. A link that cannot start stays off.
	Error restore();
	// The person's choice. It is kept only when the change worked.
	Error set_on(bool p_on);

	bool is_on() const { return link.is_on(); }
	AiCallLog &get_log() { return log; }
};
