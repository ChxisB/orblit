/**************************************************************************/
/*  quest_log.cpp                                                         */

#include "quest_log.h"

#include "core/containers/hash_set.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

Ref<QuestDefinition> QuestLog::_find_quest(const StringName &p_quest_id) const {
	const Ref<QuestDefinition> *found = known.getptr(p_quest_id);
	return found ? *found : Ref<QuestDefinition>();
}

Ref<QuestObjective> QuestLog::_objective_at(const Ref<QuestDefinition> &p_quest, int p_index) {
	if (p_quest.is_null() || p_index < 0 || p_index >= p_quest->get_objectives().size()) {
		return Ref<QuestObjective>();
	}
	return p_quest->get_objectives()[p_index];
}

int QuestLog::_find_objective_index(const Ref<QuestDefinition> &p_quest, const StringName &p_objective_id) {
	if (p_quest.is_null()) {
		return -1;
	}
	const TypedArray<QuestObjective> objectives = p_quest->get_objectives();
	for (int i = 0; i < objectives.size(); i++) {
		const Ref<QuestObjective> objective = objectives[i];
		if (objective.is_valid() && objective->get_objective_id() == p_objective_id) {
			return i;
		}
	}
	return -1;
}

void QuestLog::_publish() {
	// A handler may change the log again, and that nested call publishes its own changes. So the queue is cleared
	// before the first signal goes out.
	const LocalVector<QuestTable::Change> changes(table.get_changes());
	table.clear_changes();
	for (const QuestTable::Change &change : changes) {
		const Ref<QuestDefinition> quest = _find_quest(change.quest);
		const Ref<QuestObjective> objective = _objective_at(quest, change.objective);
		switch (change.kind) {
			case QuestTable::CHANGE_STARTED: {
				emit_signal(SNAME("quest_started"), quest);
			} break;
			case QuestTable::CHANGE_PROGRESSED: {
				emit_signal(SNAME("objective_progressed"), quest, objective, change.count);
			} break;
			case QuestTable::CHANGE_OBJECTIVE_DONE: {
				emit_signal(SNAME("objective_completed"), quest, objective);
			} break;
			case QuestTable::CHANGE_COMPLETED: {
				emit_signal(SNAME("quest_completed"), quest);
			} break;
			case QuestTable::CHANGE_FAILED: {
				emit_signal(SNAME("quest_failed"), quest);
			} break;
		}
	}
}

void QuestLog::_rebuild_known() {
	known.clear();
	for (int i = 0; i < quests.size(); i++) {
		const Ref<QuestDefinition> quest = quests[i];
		if (quest.is_valid() && !quest->get_quest_id().is_empty()) {
			known.insert(quest->get_quest_id(), quest);
		}
	}
}

void QuestLog::set_quests(const TypedArray<QuestDefinition> &p_quests) {
	quests = p_quests;
	_rebuild_known();
}

void QuestLog::start_quest(const StringName &p_quest_id) {
	const Ref<QuestDefinition> quest = _find_quest(p_quest_id);
	ERR_FAIL_COND_MSG(quest.is_null(), vformat("There is no quest \"%s\" in the quests list.", p_quest_id));
	table.start(p_quest_id, quest->get_rules());
	_publish();
}

void QuestLog::report(const StringName &p_event_key, int p_amount) {
	ERR_FAIL_COND_MSG(p_event_key.is_empty(), "An event key is needed.");
	ERR_FAIL_COND_MSG(p_amount < 1, "The amount to report must be at least 1.");
	table.report(p_event_key, p_amount);
	_publish();
}

void QuestLog::fail_quest(const StringName &p_quest_id) {
	table.fail(p_quest_id);
	_publish();
}

TypedArray<QuestDefinition> QuestLog::get_active_quests() const {
	TypedArray<QuestDefinition> active;
	for (const KeyValue<StringName, QuestTable::Entry> &kv : table.get_entries()) {
		// A quest dropped from the list after it started has no definition to show.
		const Ref<QuestDefinition> quest = kv.value.state == QuestTable::STATE_ACTIVE ? _find_quest(kv.key) : Ref<QuestDefinition>();
		if (quest.is_valid()) {
			active.push_back(quest);
		}
	}
	return active;
}

int QuestLog::get_objective_progress(const StringName &p_quest_id, const StringName &p_objective_id) const {
	const int index = _find_objective_index(_find_quest(p_quest_id), p_objective_id);
	return table.get_count(p_quest_id, index);
}

bool QuestLog::is_objective_complete(const StringName &p_quest_id, const StringName &p_objective_id) const {
	const Ref<QuestDefinition> quest = _find_quest(p_quest_id);
	const int index = _find_objective_index(quest, p_objective_id);
	const Ref<QuestObjective> objective = _objective_at(quest, index);
	return objective.is_valid() && table.get_count(p_quest_id, index) >= objective->get_required();
}

Dictionary QuestLog::get_journal() const {
	Dictionary saved;
	for (const KeyValue<StringName, QuestTable::Entry> &kv : table.get_entries()) {
		Array counts;
		for (const int count : kv.value.counts) {
			counts.push_back(count);
		}
		Dictionary entry;
		entry["state"] = int(kv.value.state);
		entry["counts"] = counts;
		saved[String(kv.key)] = entry;
	}
	Dictionary document;
	document["version"] = JOURNAL_VERSION;
	document["quests"] = saved;
	return document;
}

bool QuestLog::_read_whole(const Variant &p_value, int &r_value) {
	// A saved file read as JSON holds its numbers as floats.
	if (p_value.get_type() != Variant::INT && p_value.get_type() != Variant::FLOAT) {
		return false;
	}
	const double number = p_value;
	if (!Math::is_finite(number) || number != Math::floor(number) || number < 0.0 || number > double(INT32_MAX)) {
		return false;
	}
	r_value = int(number);
	return true;
}

bool QuestLog::_read_entry(const Variant &p_saved, int p_objective_count, int &r_state, LocalVector<int> &r_counts) {
	if (p_saved.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary entry = p_saved;
	if (!entry.has("state") || !entry.has("counts") || entry["counts"].get_type() != Variant::ARRAY) {
		return false;
	}
	const Array counts = entry["counts"];
	if (!_read_whole(entry["state"], r_state) || r_state < QuestTable::STATE_ACTIVE || r_state > QuestTable::STATE_FAILED || counts.size() != p_objective_count) {
		return false;
	}
	r_counts.resize(counts.size());
	for (int i = 0; i < counts.size(); i++) {
		if (!_read_whole(counts[i], r_counts[i])) {
			return false;
		}
	}
	return true;
}

void QuestLog::_load_quest(const Variant &p_key, const Variant &p_saved) {
	const bool named = p_key.get_type() == Variant::STRING || p_key.get_type() == Variant::STRING_NAME;
	const Ref<QuestDefinition> quest = named ? _find_quest(StringName(String(p_key))) : Ref<QuestDefinition>();
	if (quest.is_null()) {
		WARN_PRINT(vformat("The saved quest \"%s\" is not in the quests list, so it is skipped.", p_key));
		return;
	}
	int state = 0;
	LocalVector<int> counts;
	if (!_read_entry(p_saved, quest->get_objectives().size(), state, counts)) {
		WARN_PRINT(vformat("The saved quest \"%s\" does not match its definition, so it is skipped.", p_key));
		return;
	}
	table.restore(quest->get_quest_id(), quest->get_rules(), QuestTable::State(state), counts);
}

void QuestLog::set_journal(const Dictionary &p_journal) {
	ERR_FAIL_COND_MSG(!p_journal.has("quests") || p_journal["quests"].get_type() != Variant::DICTIONARY, "The journal has no quests entry.");
	int version = 0;
	ERR_FAIL_COND_MSG(!_read_whole(p_journal.get("version", JOURNAL_VERSION), version) || version != JOURNAL_VERSION, "The journal is not a version this build reads.");
	table.clear();
	const Dictionary saved = p_journal["quests"];
	const Array keys = saved.keys();
	for (int i = 0; i < keys.size(); i++) {
		_load_quest(keys[i], saved[keys[i]]);
	}
	emit_signal(SNAME("journal_loaded"));
}

void QuestLog::_warn_objectives(const Ref<QuestDefinition> &p_quest, PackedStringArray &r_warnings) {
	const TypedArray<QuestObjective> objectives = p_quest->get_objectives();
	const String id = String(p_quest->get_quest_id());
	if (objectives.is_empty()) {
		r_warnings.push_back(vformat(RTR("The quest \"%s\" has no objectives, so it completes as soon as it starts."), id));
	}
	HashSet<StringName> seen;
	for (int i = 0; i < objectives.size(); i++) {
		const Ref<QuestObjective> objective = objectives[i];
		if (objective.is_null() || objective->get_event_key().is_empty()) {
			r_warnings.push_back(vformat(RTR("An objective of the quest \"%s\" is empty or has no event_key, so nothing can finish it."), id));
		} else if (objective->get_objective_id().is_empty() || seen.has(objective->get_objective_id())) {
			r_warnings.push_back(vformat(RTR("An objective of the quest \"%s\" has no objective_id or repeats one, so it cannot be asked about by id."), id));
		}
		if (objective.is_valid()) {
			seen.insert(objective->get_objective_id());
		}
	}
}

PackedStringArray QuestLog::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	HashSet<StringName> seen;
	for (int i = 0; i < quests.size(); i++) {
		const Ref<QuestDefinition> quest = quests[i];
		if (quest.is_null() || quest->get_quest_id().is_empty()) {
			warnings.push_back(RTR("A quest in the list is empty or has no quest_id."));
			continue;
		}
		if (seen.has(quest->get_quest_id())) {
			warnings.push_back(vformat(RTR("Two quests share the quest_id \"%s\", so only the last can be started."), String(quest->get_quest_id())));
		}
		seen.insert(quest->get_quest_id());
		_warn_objectives(quest, warnings);
	}
	return warnings;
}

void QuestLog::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_quests", "quests"), &QuestLog::set_quests);
	ClassRegistry::bind_method(D_METHOD("get_quests"), &QuestLog::get_quests);
	ClassRegistry::bind_method(D_METHOD("start_quest", "quest_id"), &QuestLog::start_quest);
	ClassRegistry::bind_method(D_METHOD("report", "event_key", "amount"), &QuestLog::report, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("fail_quest", "quest_id"), &QuestLog::fail_quest);
	ClassRegistry::bind_method(D_METHOD("get_quest_state", "quest_id"), &QuestLog::get_quest_state);
	ClassRegistry::bind_method(D_METHOD("is_quest_active", "quest_id"), &QuestLog::is_quest_active);
	ClassRegistry::bind_method(D_METHOD("is_quest_completed", "quest_id"), &QuestLog::is_quest_completed);
	ClassRegistry::bind_method(D_METHOD("get_quest", "quest_id"), &QuestLog::get_quest);
	ClassRegistry::bind_method(D_METHOD("get_active_quests"), &QuestLog::get_active_quests);
	ClassRegistry::bind_method(D_METHOD("get_objective_progress", "quest_id", "objective_id"), &QuestLog::get_objective_progress);
	ClassRegistry::bind_method(D_METHOD("is_objective_complete", "quest_id", "objective_id"), &QuestLog::is_objective_complete);
	ClassRegistry::bind_method(D_METHOD("get_journal"), &QuestLog::get_journal);
	ClassRegistry::bind_method(D_METHOD("set_journal", "journal"), &QuestLog::set_journal);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "quests", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("QuestDefinition")), "set_quests", "get_quests");

	ADD_SIGNAL(MethodInfo("quest_started", PropertyInfo(Variant::OBJECT, "quest", PROPERTY_HINT_RESOURCE_TYPE, "QuestDefinition")));
	ADD_SIGNAL(MethodInfo("objective_progressed", PropertyInfo(Variant::OBJECT, "quest", PROPERTY_HINT_RESOURCE_TYPE, "QuestDefinition"), PropertyInfo(Variant::OBJECT, "objective", PROPERTY_HINT_RESOURCE_TYPE, "QuestObjective"), PropertyInfo(Variant::INT, "count")));
	ADD_SIGNAL(MethodInfo("objective_completed", PropertyInfo(Variant::OBJECT, "quest", PROPERTY_HINT_RESOURCE_TYPE, "QuestDefinition"), PropertyInfo(Variant::OBJECT, "objective", PROPERTY_HINT_RESOURCE_TYPE, "QuestObjective")));
	ADD_SIGNAL(MethodInfo("quest_completed", PropertyInfo(Variant::OBJECT, "quest", PROPERTY_HINT_RESOURCE_TYPE, "QuestDefinition")));
	ADD_SIGNAL(MethodInfo("quest_failed", PropertyInfo(Variant::OBJECT, "quest", PROPERTY_HINT_RESOURCE_TYPE, "QuestDefinition")));
	ADD_SIGNAL(MethodInfo("journal_loaded"));

	BIND_ENUM_CONSTANT(QUEST_NOT_STARTED);
	BIND_ENUM_CONSTANT(QUEST_ACTIVE);
	BIND_ENUM_CONSTANT(QUEST_COMPLETED);
	BIND_ENUM_CONSTANT(QUEST_FAILED);
}
