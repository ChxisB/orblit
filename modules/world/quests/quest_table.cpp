/**************************************************************************/
/*  quest_table.cpp                                                       */

#include "quest_table.h"

QuestTable::Entry QuestTable::_make_entry(const QuestRules &in_rules, State in_state_arg) {
	Entry entry;
	entry.rules = in_rules;
	entry.state = in_state_arg;
	entry.counts.resize(in_rules.objectives.size());
	for (uint32_t i = 0; i < entry.counts.size(); i++) {
		entry.counts[i] = 0;
		// An objective that needs nothing could never be reported, so it needs one.
		entry.rules.objectives[i].required = MAX(entry.rules.objectives[i].required, 1);
	}
	return entry;
}

void QuestTable::_queue(ChangeKind in_kind, const StringName &in_quest, int in_objective, int in_count) {
	Change change;
	change.kind = in_kind;
	change.quest = in_quest;
	change.objective = in_objective;
	change.count = in_count;
	changes.push_back(change);
}

void QuestTable::_watch(const StringName &in_quest, const Entry &in_entry, int in_objective) {
	const StringName &key = in_entry.rules.objectives[in_objective].key;
	// An objective with no key cannot be reported, and an empty key must never match one.
	if (key.is_empty()) {
		return;
	}
	Watch watch;
	watch.quest = in_quest;
	watch.objective = in_objective;
	watchers[key].push_back(watch);
}

void QuestTable::_unwatch(const StringName &in_quest, const Entry &in_entry, int in_objective) {
	const StringName &key = in_entry.rules.objectives[in_objective].key;
	LocalVector<Watch> *list = watchers.getptr(key);
	if (list == nullptr) {
		return;
	}
	for (uint32_t i = 0; i < list->size(); i++) {
		if ((*list)[i].quest == in_quest && (*list)[i].objective == in_objective) {
			// Order matters: two quests waiting for one key hear it in the order they started.
			list->remove_at(i);
			break;
		}
	}
	if (list->is_empty()) {
		watchers.erase(key);
	}
}

void QuestTable::_open(const StringName &in_quest, Entry &in_entry) {
	in_entry.remaining = 0;
	in_entry.current = -1;
	for (int i = 0; i < int(in_entry.counts.size()); i++) {
		if (in_entry.counts[i] >= in_entry.rules.objectives[i].required) {
			continue;
		}
		in_entry.remaining++;
		if (in_entry.current < 0) {
			in_entry.current = i;
		}
		if (!in_entry.rules.ordered) {
			_watch(in_quest, in_entry, i);
		}
	}
	if (in_entry.remaining == 0) {
		_finish(in_quest, in_entry, STATE_COMPLETED);
	} else if (in_entry.rules.ordered) {
		_watch(in_quest, in_entry, in_entry.current);
	}
}

void QuestTable::_finish(const StringName &in_quest, Entry &in_entry, State in_state_arg) {
	in_entry.state = in_state_arg;
	for (int i = 0; i < int(in_entry.counts.size()); i++) {
		_unwatch(in_quest, in_entry, i);
	}
	_queue(in_state_arg == STATE_COMPLETED ? CHANGE_COMPLETED : CHANGE_FAILED, in_quest);
}

void QuestTable::_finish_objective(const StringName &in_quest, Entry &in_entry, int in_objective) {
	_queue(CHANGE_OBJECTIVE_DONE, in_quest, in_objective);
	_unwatch(in_quest, in_entry, in_objective);
	in_entry.remaining--;
	if (in_entry.remaining == 0) {
		_finish(in_quest, in_entry, STATE_COMPLETED);
	} else if (in_entry.rules.ordered) {
		// Everything after the current objective is still at zero, so the next one is the one that counts.
		in_entry.current = in_objective + 1;
		_watch(in_quest, in_entry, in_entry.current);
	}
}

void QuestTable::_progress(const Watch &in_hit, int in_amount) {
	Entry *entry = entries.getptr(in_hit.quest);
	// An earlier hit of the same report may have ended the quest.
	if (entry == nullptr || entry->state != STATE_ACTIVE) {
		return;
	}
	const int required = entry->rules.objectives[in_hit.objective].required;
	int &count = entry->counts[in_hit.objective];
	if (count >= required) {
		return;
	}
	count += MIN(in_amount, required - count);
	_queue(CHANGE_PROGRESSED, in_hit.quest, in_hit.objective, count);
	if (count >= required) {
		_finish_objective(in_hit.quest, *entry, in_hit.objective);
	}
}

void QuestTable::start(const StringName &in_quest, const QuestRules &in_rules) {
	const Entry *existing = entries.getptr(in_quest);
	if (existing != nullptr && (existing->state == STATE_ACTIVE || existing->state == STATE_COMPLETED)) {
		return;
	}
	Entry &stored = entries.insert(in_quest, _make_entry(in_rules, STATE_ACTIVE))->value;
	_queue(CHANGE_STARTED, in_quest);
	_open(in_quest, stored);
}

void QuestTable::report(const StringName &in_key, int in_amount) {
	const LocalVector<Watch> *list = watchers.getptr(in_key);
	if (list == nullptr || in_amount < 1) {
		return;
	}
	// Finishing an objective edits the list, so this walks a copy.
	const LocalVector<Watch> hits(*list);
	for (const Watch &hit : hits) {
		_progress(hit, in_amount);
	}
}

void QuestTable::fail(const StringName &in_quest) {
	Entry *entry = entries.getptr(in_quest);
	if (entry != nullptr && entry->state == STATE_ACTIVE) {
		_finish(in_quest, *entry, STATE_FAILED);
	}
}

void QuestTable::restore(const StringName &in_quest, const QuestRules &in_rules, State in_state_arg, const LocalVector<int> &in_counts) {
	RETURN_IF_MSG(in_state_arg == STATE_NOT_STARTED, "A quest that has not started is not written.");
	const Entry *old = entries.getptr(in_quest);
	for (int i = 0; old != nullptr && i < int(old->counts.size()); i++) {
		_unwatch(in_quest, *old, i);
	}
	Entry entry = _make_entry(in_rules, in_state_arg);
	bool gated = false;
	for (uint32_t i = 0; i < entry.counts.size(); i++) {
		const int required = entry.rules.objectives[i].required;
		const int saved = i < in_counts.size() ? CLAMP(in_counts[i], 0, required) : 0;
		entry.counts[i] = gated ? 0 : saved;
		gated = gated || (in_rules.ordered && saved < required);
	}
	const uint32_t queued = changes.size();
	Entry &stored = entries.insert(in_quest, entry)->value;
	if (in_state_arg == STATE_ACTIVE) {
		_open(in_quest, stored);
	}
	changes.resize(queued);
}

void QuestTable::clear() {
	entries.clear();
	watchers.clear();
	changes.clear();
}

QuestTable::State QuestTable::get_state(const StringName &in_quest) const {
	const Entry *entry = entries.getptr(in_quest);
	return entry == nullptr ? STATE_NOT_STARTED : entry->state;
}

int QuestTable::get_count(const StringName &in_quest, int in_objective) const {
	const Entry *entry = entries.getptr(in_quest);
	if (entry == nullptr || in_objective < 0 || in_objective >= int(entry->counts.size())) {
		return 0;
	}
	return entry->counts[in_objective];
}
