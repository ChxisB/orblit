/**************************************************************************/
/*  ai_reference_tools.h                                                  */

#pragma once

#include "core/doc_data.h"
#include "editor/ai/ai_tool.h"

class AiCatalogue;

struct AiReferenceHooks {
	// The reference of a class, or null when there is none.
	std::function<const DocData::ClassDoc *(const String &in_class)> find_class;
};

// The tool that reads the class reference the editor's own help shows.
class AiReferenceTools {
	AiReferenceHooks hooks;

	AiResult _read(const AiArgs &in_args) const;

public:
	explicit AiReferenceTools(const AiReferenceHooks &in_hooks) :
			hooks(in_hooks) {}

	void add_tools(AiCatalogue &in_catalogue);
};
