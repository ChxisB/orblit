/**************************************************************************/
/*  ai_catalogue.h                                                        */

#pragma once

#include "engine/editor/ai/ai_tool.h"
#include "engine/editor/ai/ai_undo.h"

#include "core/containers/hash_map.h"

// Every tool an assistant can call, behind one entry point. The tool server and the chat both call it, so a tool
// behaves the same from each. It makes each edit one undo step and takes back a failed one.
class AiCatalogue {
	HashMap<String, AiTool> tools;
	Vector<String> order;
	AiUndo &undo;
	std::function<void(const String &, bool)> on_called;

	AiResult _run(const AiTool &p_tool, const Dictionary &p_args) const;
	AiResult _run_batch(const AiArgs &p_args);
	AiResult _check_for_batch(const String &p_name, const Dictionary &p_args, const AiTool **r_tool) const;

public:
	explicit AiCatalogue(AiUndo &p_undo);
	AiCatalogue(const AiCatalogue &) = delete;
	AiCatalogue &operator=(const AiCatalogue &) = delete;

	void add(const AiTool &p_tool);

	// The tool names in the order they were added. A tool holds a std::function, which a Vector would move
	// with memcpy and break, so the catalog hands out tools one at a time.
	const Vector<String> &get_tool_names() const { return order; }
	// Null when there is no such tool. The pointer stays valid until the catalog is destroyed.
	const AiTool *get_tool(const String &p_name) const;
	bool has_tool(const String &p_name) const { return tools.has(p_name); }

	// Called after each call with the tool's name and whether it worked. It never gets the arguments or the answer.
	void set_on_called(const std::function<void(const String &, bool)> &p_on_called) { on_called = p_on_called; }

	// A failure comes back as an error result.
	AiResult call(const String &p_name, const Dictionary &p_args);
};
