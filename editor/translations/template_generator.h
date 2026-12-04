/**************************************************************************/
/*  template_generator.h                                                  */

#pragma once

#include "core/io/file_access.h"
#include "core/string/translation.h"

class TranslationTemplateGenerator {
	static inline TranslationTemplateGenerator *singleton = nullptr;

	struct MessageData {
		String plural;
		HashSet<String> locations;
		HashSet<String> comments;
	};

	using MessageMap = HashMap<Translation::MessageKey, MessageData, Translation::MessageKey>;

	MessageMap parse(const Vector<String> &in_sources, bool in_add_builtin, bool in_add_title) const;

	void _write_to_pot(Ref<FileAccess> in_file, const MessageMap &in_map) const;
	void _write_to_csv(Ref<FileAccess> in_file, const MessageMap &in_map) const;

public:
	static TranslationTemplateGenerator *get_singleton();

	void generate(const String &in_file);

	~TranslationTemplateGenerator();
};
