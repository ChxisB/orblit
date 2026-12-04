/**************************************************************************/
/*  export_rules.cpp                                                      */

#include "export_rules.h"

#include "core/math/random_pcg.h"

int ExportRules::padding_to(int in_alignment, uint64_t in_position) {
	const int past = int(in_position % uint64_t(in_alignment));
	return past > 0 ? in_alignment - past : 0;
}

Vector<String> ExportRules::split_list(const String &in_list) {
	Vector<String> items;
	for (const String &part : in_list.split(",", false)) {
		const String item = part.strip_edges();
		if (!item.is_empty()) {
			items.push_back(item);
		}
	}
	return items;
}

bool ExportRules::matches_any(const String &in_path, const Vector<String> &in_filters) {
	const String local = in_path.trim_prefix("res://");
	for (const String &filter : in_filters) {
		if (in_path.matchn(filter) || local.matchn(filter)) {
			return true;
		}
	}
	return false;
}

uint64_t ExportRules::mix_seed(uint64_t in_seed, uint64_t in_value) {
	return ((in_seed << 5) + in_seed) ^ in_value;
}

Vector<uint8_t> ExportRules::iv_from_seed(uint64_t in_seed) {
	RandomPCG random(in_seed);
	Vector<uint8_t> iv;
	iv.resize(16);
	for (uint8_t &byte : iv) {
		byte = random.rand() % 256;
	}
	return iv;
}

Vector<uint8_t> ExportRules::remap_file(const String &in_target) {
	const CharString text = ("[remap]\n\npath=\"" + in_target.c_escape() + "\"\n").utf8();
	Vector<uint8_t> content;
	content.resize(text.length());
	memcpy(content.ptrw(), text.get_data(), content.size());
	return content;
}

Vector<String> ExportRules::ssh_options(const String &in_port_flag, const String &in_port) {
	// Batch mode fails at once where ssh would otherwise ask for a password.
	return { in_port_flag, in_port, "-q",
		"-o", "LogLevel=error",
		"-o", "BatchMode=yes",
		"-o", "StrictHostKeyChecking=no" };
}
