/**************************************************************************/
/*  doc_tools.h                                                           */

#pragma once

#include "core/containers/rb_set.h"
#include "core/doc_data.h"

class XMLParser;

class DocTools {
public:
	String version;
	HashMap<String, DocData::ClassDoc> class_list;
	HashMap<String, RBSet<String, NaturalNoCaseComparator>> inheriting;

	static Error erase_classes(const String &in_dir_arg);

	void merge_from(const DocTools &in_data_arg);
	void add_doc(const DocData::ClassDoc &in_class_doc);
	void remove_doc(const String &in_class_name);
	void remove_script_doc_by_path(const String &in_path);
	bool has_doc(const String &in_class_name);
	enum GenerateFlags {
		GENERATE_FLAG_SKIP_BASIC_TYPES = (1 << 0),
		GENERATE_FLAG_EXTENSION_CLASSES_ONLY = (1 << 1),
	};
	void generate(BitField<GenerateFlags> in_flags_arg = {});
	Error load_classes(const String &in_dir_arg);
	Error save_classes(const String &in_default_path, const HashMap<String, String> &in_class_path, bool in_use_relative_schema = true);

	Error _load(Ref<XMLParser> parser);
	Error load_compressed(const uint8_t *in_data_arg, int64_t in_compressed_size, int64_t in_uncompressed_size);
	Error load_xml(const uint8_t *in_data_arg, int64_t in_size_arg);
};
