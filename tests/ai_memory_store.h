/**************************************************************************/
/*  ai_memory_store.h                                                     */

#pragma once

#ifdef TOOLS_ENABLED

#include "core/containers/hash_map.h"
#include "editor/ai/ai_chat_settings.h"

// An in-memory store for the keys, the choice and the link, so a test never touches the editor settings.
class AiMemoryStore {
	HashMap<String, String> values;

public:
	AiStore get_store() {
		AiStore store;
		store.get = [this](const String &in_key) { return values.has(in_key) ? values[in_key] : String(); };
		store.set = [this](const String &in_key, const String &in_value) {
			if (in_value.is_empty()) {
				values.erase(in_key);
			} else {
				values[in_key] = in_value;
			}
			return OK;
		};
		return store;
	}

	bool has(const String &in_key) const { return values.has(in_key); }
};

#endif // TOOLS_ENABLED
