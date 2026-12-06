/**************************************************************************/
/*  ai_guide.h                                                            */

#pragma once

#include "engine/editor/ai/ai_tool.h"

class AiCatalogue;

// The guide tool. An assistant reads it by topic to learn how the tools fit together. It is text that ships with the
// editor, so the tool needs no project and no hook and holds no state.
class AiGuide {
	static AiResult _read(const AiArgs &p_args);

public:
	// The topic names, in the order the guide gives them.
	static Vector<String> get_topics();

	// The text of one topic, or an empty string for a name that is not a topic.
	static String get_topic_text(const String &p_topic);

	static void add_tools(AiCatalogue &p_catalogue);
};
