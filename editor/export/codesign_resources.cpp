/**************************************************************************/
/*  codesign_resources.cpp                                                */

#include "codesign_resources.h"

#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/plist.h"
#include "editor/export/codesign_binaries.h"
#include "editor/export/codesign_blobs.h"
#include "editor/export/codesign_layout.h"
#include "editor/export/codesign_requirements.h"
#include "editor/export/lipo.h"
#include "editor/export/macho.h"

// The rule sets Apple's tool writes. The bundle carries them, so the system applies the
// same ones when it checks the signature.
struct SealRule {
	const char *pattern;
	const char *option;
	int weight;
	bool is_written;
};

static const SealRule FLAT_RULES_1[] = {
	{ "^.*", "", 0, true },
	{ "^.*\\.lproj/", "optional", 100, true },
	{ "^.*\\.lproj/locversion.plist$", "omit", 1100, true },
	{ "^Base\\.lproj/", "", 1010, true },
	{ "^version.plist$", "", 0, true },
};

static const SealRule FLAT_RULES_2[] = {
	{ ".*\\.dSYM($|/)", "", 11, true },
	{ "^(.*/)?\\.DS_Store$", "omit", 2000, true },
	{ "^.*", "", 0, true },
	{ "^.*\\.lproj/", "optional", 1000, true },
	{ "^.*\\.lproj/locversion.plist$", "omit", 1100, true },
	{ "^Base\\.lproj/", "", 1010, true },
	{ "^Info\\.plist$", "omit", 20, true },
	{ "^PkgInfo$", "omit", 20, true },
	{ "^embedded\\.provisionprofile$", "", 10, true },
	{ "^version\\.plist$", "", 20, true },
	{ "^_MASReceipt", "omit", 2000, false },
	{ "^_CodeSignature", "omit", 2000, false },
	{ "^CodeResources", "omit", 2000, false },
};

static const SealRule MACOS_RULES_1[] = {
	{ "^Resources($|/)", "", 0, true },
	{ "^Resources/.*\\.lproj/", "optional", 1000, true },
	{ "^Resources/.*\\.lproj/locversion.plist$", "omit", 1100, true },
	{ "^Resources/Base\\.lproj/", "", 1010, true },
	{ "^version.plist$", "", 0, true },
};

static const SealRule MACOS_RULES_2[] = {
	{ ".*\\.dSYM($|/)", "", 11, true },
	{ "^(.*/)?\\.DS_Store$", "omit", 2000, true },
	{ "^(Frameworks|SharedFrameworks|PlugIns|Plug-ins|XPCServices|Helpers|MacOS|Library/(Automator|Spotlight|LoginItems))/", "nested", 10, true },
	{ "^.*", "", 0, true },
	{ "^Info\\.plist$", "omit", 20, true },
	{ "^PkgInfo$", "omit", 20, true },
	{ "^Resources($|/)", "", 20, true },
	{ "^Resources/.*\\.lproj/", "optional", 1000, true },
	{ "^Resources/.*\\.lproj/locversion.plist$", "omit", 1100, true },
	{ "^Resources/Base\\.lproj/", "", 1010, true },
	{ "^[^/]+$", "nested", 10, true },
	{ "^embedded\\.provisionprofile$", "", 10, true },
	{ "^version\\.plist$", "", 20, true },
	{ "^_MASReceipt", "omit", 2000, false },
	{ "^_CodeSignature", "omit", 2000, false },
	{ "^CodeResources", "omit", 2000, false },
};

CodeSignResources::CodeSignResources(const String &in_root, bool in_is_flat) :
		root(in_root) {
	const auto load = [](Vector<Rule> &r_rules, const SealRule *in_table, size_t in_count) {
		for (size_t i = 0; i < in_count; i++) {
			const SealRule &source = in_table[i];
			r_rules.push_back({ source.pattern, RegEx::create_from_string(source.pattern), source.option, source.weight, source.is_written });
		}
	};
	if (in_is_flat) {
		load(rules1, FLAT_RULES_1, std_size(FLAT_RULES_1));
		load(rules2, FLAT_RULES_2, std_size(FLAT_RULES_2));
	} else {
		load(rules1, MACOS_RULES_1, std_size(MACOS_RULES_1));
		load(rules2, MACOS_RULES_2, std_size(MACOS_RULES_2));
	}
}

// The heaviest matching rule wins, a later one on a tie. Any omit rule ends the search.
CodeSignResources::Match CodeSignResources::_match(const Vector<Rule> &in_rules, const String &in_path) {
	Match found = Match::NONE;
	int weight = 0;
	for (const Rule &rule : in_rules) {
		if (rule.regex->search(in_path).is_null()) {
			continue;
		}
		if (rule.option == "omit") {
			return Match::NONE;
		}
		if (weight > rule.weight) {
			continue;
		}
		weight = rule.weight;
		if (rule.option == "nested") {
			found = Match::NESTED;
		} else {
			found = rule.option == "optional" ? Match::OPTIONAL : Match::PLAIN;
		}
	}
	return found;
}

static String _base64(const PackedByteArray &in_bytes) {
	return CryptoCore::b64_encode_str(in_bytes.ptr(), in_bytes.size());
}

// Adds a file to the version 1 and version 2 lists, when their rules ask for it.
// False when the rules call it code and it cannot be sealed as code.
bool CodeSignResources::_add_file(const String &in_path) {
	const String full = root.path_join(in_path);
	const Match first = _match(rules1, in_path);
	if (first == Match::PLAIN || first == Match::OPTIONAL) {
		Entry entry;
		entry.name = in_path;
		entry.is_optional = first == Match::OPTIONAL;
		entry.hash = _base64(codesign_hash_file(full, CodeSignHash::SHA1));
		print_verbose(vformat("CodeSign/CodeResources: File(V1) %s hash1:%s", entry.name, entry.hash));
		files1.push_back(entry);
	}

	const Match second = _match(rules2, in_path);
	// A script or other file without code in a code folder has no signature, so it is sealed by hash.
	if (second == Match::NESTED && (LipO::is_lipo(full) || MachO::is_macho(full))) {
		return _add_nested(in_path, full);
	}
	if (second == Match::NONE) {
		return true;
	}
	Entry entry;
	entry.name = in_path;
	entry.is_optional = second == Match::OPTIONAL;
	entry.hash = _base64(codesign_hash_file(full, CodeSignHash::SHA1));
	entry.hash2 = _base64(codesign_hash_file(full, CodeSignHash::SHA256));
	print_verbose(vformat("CodeSign/CodeResources: File(V2) %s hash1:%s hash2:%s", entry.name, entry.hash, entry.hash2));
	files2.push_back(entry);
	return true;
}

// What a signed nested binary says about itself: its code directory hash, cut to the
// SHA-1 length, and the requirement another signature names it by.
static bool _identify(const String &in_binary, const String &in_name, String &r_hash, String &r_requirement) {
	MachO macho;
	RETURN_VALUE_IF_MSG(!macho.open_file(in_binary), false, "CodeSign/CodeResources: Invalid executable file.");
	PackedByteArray hash = macho.get_cdhash_sha256();
	if (hash.size() != 32) {
		hash = macho.get_cdhash_sha1();
		RETURN_VALUE_IF_MSG(hash.size() != 20, false, "CodeSign/CodeResources: Unsigned nested executable file.");
	}
	hash.resize(20);
	r_hash = _base64(hash);

	const PackedByteArray requirements = macho.get_requirements();
	if (requirements.size() > 8) {
		for (const String &line : codesign_parse_requirements(requirements)) {
			if (line.begins_with("designated => ")) {
				r_requirement = line.replace("designated => ", "");
			}
		}
	}
	if (r_requirement.is_empty()) {
		r_requirement = "cdhash H\"" + String::hex_encode_buffer(hash.ptr(), hash.size()) + "\"";
	}
	print_verbose(vformat("CodeSign/CodeResources: Nested object %s (cputype: %d) cdhash:%s designated rq:%s", in_name, macho.get_cputype(), r_hash, r_requirement));
	return true;
}

bool CodeSignResources::_add_nested(const String &in_path, const String &in_executable) {
	CodeSignBinaries binaries;
	const CodeSignBinaries::Kind kind = binaries.open(in_executable, "_rqexe_");
	RETURN_VALUE_IF_MSG(kind == CodeSignBinaries::Kind::NO_TEMP_DIR, false, vformat("CodeSign/CodeResources: Failed to create \"%s\" subfolder.", CodeSignBinaries::get_temp_dir()));
	RETURN_VALUE_IF_MSG(kind == CodeSignBinaries::Kind::EXTRACT_FAILED, false, "CodeSign/CodeResources: Failed to extract thin binary.");

	Entry entry;
	entry.name = in_path;
	entry.is_nested = true;
	// Each architecture of a universal binary adds its requirement, when they differ.
	const Vector<String> &paths = binaries.get_paths();
	for (int i = 0; i < paths.size(); i++) {
		String requirement;
		if (!_identify(paths[i], entry.name, entry.hash, requirement)) {
			return false;
		}
		if (entry.requirement != requirement) {
			if (i != 0) {
				entry.requirement += " or ";
			}
			entry.requirement += requirement;
		}
	}
	files2.push_back(entry);
	return true;
}

// The executable a nested bundle names. Empty, with the reason printed, when it names none.
static String _nested_executable(const CodeSignBundle &in_bundle) {
	PList plist;
	RETURN_VALUE_IF_MSG(!plist.load_file(in_bundle.info_plist), String(), "CodeSign/CodeResources: Invalid Info.plist, can't load.");
	const Ref<PListNode> top = plist.get_root();
	RETURN_VALUE_IF_MSG(top->data_type != PList::PLNodeType::PL_NODE_TYPE_DICT || !top->data_dict.has("CFBundleExecutable"), String(), "CodeSign/CodeResources: Invalid Info.plist, no exe name.");
	return in_bundle.executable_dir.path_join(String::utf8(top->data_dict["CFBundleExecutable"]->data_string.get_data()));
}

bool CodeSignResources::_add_bundle_or_folder(const String &in_path, const String &in_main_executable) {
	const CodeSignBundle bundle = codesign_find_bundle(root.path_join(in_path));
	if (bundle.info_plist.is_empty() || _match(rules2, in_path) != Match::NESTED) {
		return _add_folder(in_path, in_main_executable);
	}
	const String executable = _nested_executable(bundle);
	return !executable.is_empty() && _add_nested(in_path, executable);
}

bool CodeSignResources::_add_folder(const String &in_path, const String &in_main_executable) {
	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	RETURN_VALUE_IF(dir.is_null(), false);
	RETURN_VALUE_IF(dir->change_dir(root.path_join(in_path)) != OK, false);

	bool ok = true;
	dir->list_dir_begin();
	for (String name = dir->get_next(); !name.is_empty(); name = dir->get_next()) {
		const String path = in_path.path_join(name);
		if (name == "." || name == ".." || root.path_join(path) == in_main_executable) {
			continue;
		}
		// One failure stops the rest.
		if (!ok) {
			continue;
		}
		if (dir->current_is_dir()) {
			ok = _add_bundle_or_folder(path, in_main_executable);
		} else {
			ok = _add_file(path);
		}
	}
	dir->list_dir_end();
	return ok;
}

// A rule with no option and no weight is written as true.
void CodeSignResources::_write_rules(const Ref<PListNode> &in_dict, const Vector<Rule> &in_rules) {
	for (const Rule &rule : in_rules) {
		if (!rule.is_written) {
			continue;
		}
		if (rule.option.is_empty() && rule.weight <= 0) {
			in_dict->push_subnode(PListNode::new_bool(true), rule.pattern);
			continue;
		}
		const Ref<PListNode> item = PListNode::new_dict();
		in_dict->push_subnode(item, rule.pattern);
		if (!rule.option.is_empty()) {
			item->push_subnode(PListNode::new_bool(true), rule.option);
		}
		if (rule.weight != 1) {
			item->push_subnode(PListNode::new_real(rule.weight), "weight");
		}
	}
}

// The first list keeps one hash for each file.
void CodeSignResources::_write_files(const Ref<PListNode> &in_dict) const {
	for (const Entry &entry : files1) {
		if (!entry.is_optional) {
			in_dict->push_subnode(PListNode::new_data(entry.hash), entry.name);
			continue;
		}
		const Ref<PListNode> item = PListNode::new_dict();
		in_dict->push_subnode(item, entry.name);
		item->push_subnode(PListNode::new_data(entry.hash), "hash");
		item->push_subnode(PListNode::new_bool(true), "optional");
	}
}

// The second list also seals nested code by its signature.
void CodeSignResources::_write_files2(const Ref<PListNode> &in_dict) const {
	for (const Entry &entry : files2) {
		const Ref<PListNode> item = PListNode::new_dict();
		in_dict->push_subnode(item, entry.name);
		if (entry.is_nested) {
			item->push_subnode(PListNode::new_data(entry.hash), "cdhash");
			item->push_subnode(PListNode::new_string(entry.requirement), "requirement");
			continue;
		}
		item->push_subnode(PListNode::new_data(entry.hash), "hash");
		item->push_subnode(PListNode::new_data(entry.hash2), "hash2");
		if (entry.is_optional) {
			item->push_subnode(PListNode::new_bool(true), "optional");
		}
	}
}

bool CodeSignResources::save_to_file(const String &in_path) const {
	PList plist;
	print_verbose(vformat("CodeSign/CodeResources: Writing to file: %s", in_path));

	const Ref<PListNode> list1 = PListNode::new_dict();
	plist.get_root()->push_subnode(list1, "files");
	_write_files(list1);
	const Ref<PListNode> list2 = PListNode::new_dict();
	plist.get_root()->push_subnode(list2, "files2");
	_write_files2(list2);

	const Ref<PListNode> rule_list1 = PListNode::new_dict();
	plist.get_root()->push_subnode(rule_list1, "rules");
	_write_rules(rule_list1, rules1);
	const Ref<PListNode> rule_list2 = PListNode::new_dict();
	plist.get_root()->push_subnode(rule_list2, "rules2");
	_write_rules(rule_list2, rules2);

	const String text = plist.save_text();
	RETURN_VALUE_IF_MSG(text.is_empty(), false, "CodeSign/CodeResources: Generating resources PList failed.");
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(file.is_null(), false, vformat("CodeSign/CodeResources: Can't open file: \"%s\".", in_path));
	const CharString utf8 = text.utf8();
	file->store_buffer((const uint8_t *)utf8.ptr(), utf8.length());
	return true;
}
