/**************************************************************************/
/*  editor_quick_open_history.cpp                                         */

#include "editor_quick_open_history.h"

static const char *const QUICK_OPEN_HISTORY_SECTION = "selected_history";

static Vector<ResourceUID::ID> get_existing_quick_open_uids(const PackedStringArray &in_texts) {
	Vector<ResourceUID::ID> uids;
	for (const String &text : in_texts) {
		const ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(text);
		if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
			uids.push_back(uid);
		}
	}
	return uids;
}

QuickOpenHistory::QuickOpenHistory() {
	file.instantiate();
}

void QuickOpenHistory::load(const String &in_path) {
	path = in_path;
	if (file->load(path) != OK) {
		return;
	}

	bool dropped_any = false;
	for (const String &type : file->get_section_keys(QUICK_OPEN_HISTORY_SECTION)) {
		const PackedStringArray stored = file->get_value(QUICK_OPEN_HISTORY_SECTION, type);
		const Vector<ResourceUID::ID> existing = get_existing_quick_open_uids(stored);
		picks.insert(type, existing);
		if (existing.size() < stored.size()) {
			_write_to_file(type, existing);
			dropped_any = true;
		}
	}
	if (dropped_any) {
		file->save(path);
	}
}

void QuickOpenHistory::prune(const StringName &in_type) {
	Vector<ResourceUID::ID> *stored = picks.getptr(in_type);
	if (!stored) {
		return;
	}

	Vector<ResourceUID::ID> existing;
	for (const ResourceUID::ID &uid : *stored) {
		if (ResourceUID::get_singleton()->has_id(uid)) {
			existing.push_back(uid);
		}
	}
	if (existing.size() == stored->size()) {
		return;
	}

	if (existing.is_empty()) {
		picks.erase(in_type);
	} else {
		*stored = existing;
	}
	file->save(path);
}

void QuickOpenHistory::record(const StringName &in_type, ResourceUID::ID in_uid) {
	Vector<ResourceUID::ID> &uids = picks[in_type];
	uids.erase(in_uid);
	uids.insert(0, in_uid);
	if (uids.size() > MAX_PICKS) {
		uids.resize(MAX_PICKS);
	}
	_write_to_file(in_type, uids);
	file->save(path);
}

// A type with no picks left has no key in the file.
void QuickOpenHistory::_write_to_file(const StringName &in_type, const Vector<ResourceUID::ID> &in_uids) {
	if (in_uids.is_empty()) {
		file->erase_section_key(QUICK_OPEN_HISTORY_SECTION, in_type);
		return;
	}

	PackedStringArray texts;
	for (const ResourceUID::ID &uid : in_uids) {
		texts.push_back(ResourceUID::get_singleton()->id_to_text(uid));
	}
	file->set_value(QUICK_OPEN_HISTORY_SECTION, in_type, texts);
}
