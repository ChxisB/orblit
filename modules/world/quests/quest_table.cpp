/**************************************************************************/
/*  quest_table.cpp                                                       */

#include "quest_table.h"

QuestTable::Entry QuestTable::_make_entry(const QuestRules &p_rules, State p_state) {
	Entry entry;
	entry.rules = p_rules;
	entry.state = p_state;
	entry.counts.resize(p_rules.objectives.size());
	for (uint32_t i = 0; i < entry.counts.size(); i++) {
		entry.counts[i] = 0;
		// An objective that needs nothing could never be reported, so it needs one.
		entry.rules.objectives[i].required = MAX(entry.rules.objectives[i].required, 1);
	}
	return entry;
}

void QuestTable::_queue(ChangeKind p_kind, const StringName &p_quest, int p_objective, int p_count) {
	Change change;
	change.kind = p_kind;
	change.quest = p_quest;
	change.objective = p_objective;
	change.count = p_count;
	changes.push_back(change);
}

void QuestTable::_watch(const StringName &p_quest, const Entry &p_entry, int p_objective) {
	const StringName &key = p_entry.rules.objectives[p_objective].key;
	// An objective with no key cannot be reported, and an empty key must never match one.
	if (key.is_empty()) {
		return;
	}
	Watch watch;
	watch.quest = p_quest;
	watch.objective = p_objective;
	watchers[key].push_back(watch);
}

void QuestTable::_unwatch(const StringName &p_quest, const Entry &p_entry, int p_objective) {
	const StringName &key = p_entry.rules.objectives[p_objective].key;
	LocalVector<Watch> *list = watchers.getptr(key);
	if (list == nullptr) {
		return;
	}
	for (uint32_t i = 0; i < list->size(); i++) {
		if ((*list)[i].quest == p_quest && (*list)[i].objective == p_objective) {
			// Order matters: two quests waiting for one key hear it in the order they started.
			list->remove_at(i);
			break;
		}
	}
	if (list->is_empty()) {
		watchers.erase(key);
	}
}

void QuestTable::_open(const StringName &p_quest, Entry &p_entry) {
	p_entry.remaining = 0;
	p_entry.current = -1;
	for (int i = 0; i < int(p_entry.counts.size()); i++) {
		if (p_entry.counts[i] >= p_entry.rules.objectives[i].required) {
			continue;
		}
		p_entry.remaining++;
		if (p_entry.current < 0) {
			p_entry.current = i;
		}
		if (!p_entry.rules.ordered) {
			_watch(p_quest, p_entry, i);
		}
	}
	if (p_entry.remaining == 0) {
		_finish(p_quest, p_entry, STATE_COMPLETED);
	} else if (p_entry.rules.ordered) {
		_watch(p_quest, p_entry, p_entry.current);
	}
}

void QuestTable::_finish(const StringName &p_quest, Entry &p_entry, State p_state) {
	p_entry.state = p_state;
	for (int i = 0; i < int(p_entry.counts.size()); i++) {
		_unwatch(p_quest, p_entry, i);
	}
	_queue(p_state == STATE_COMPLETED ? CHANGE_COMPLETED : CHANGE_FAILED, p_quest);
}

void QuestTable::_finish_objective(const StringName &p_quest, Entry &p_entry, int p_objective) {
	_queue(CHANGE_OBJECTIVE_DONE, p_quest, p_objective);
	_unwatch(p_quest, p_entry, p_objective);
	p_entry.remaining--;
	if (p_entry.remaining == 0) {
		_finish(p_quest, p_entry, STATE_COMPLETED);
	} else if (p_entry.rules.ordered) {
		// Everything after the current objective is still at zero, so the next one is the one that counts.
		p_entry.current = p_objective + 1;
		_watch(p_quest, p_entry, p_entry.current);
	}
}

void QuestTable::_progress(const Watch &p_hit, int p_amount) {
	Entry *entry = entries.getptr(p_hit.quest);
	// An earlier hit of the same report may have ended the quest.
	if (entry == nullptr || entry->state != STATE_ACTIVE) {
		return;
	}
	const int required = entry->rules.objectives[p_hit.objective].required;
	int &count = entry->counts[p_hit.objective];
	if (count >= required) {
		return;
	}
	count += MIN(p_amount, required - count);
	_queue(CHANGE_PROGRESSED, p_hit.quest, p_hit.objective, count);
	if (count >= required) {
		_finish_objective(p_hit.quest, *entry, p_hit.objective);
	}
}

void QuestTable::start(const StringName &p_quest, const QuestRules &p_rules) {
	const Entry *existing = entries.getptr(p_quest);
	if (existing != nullptr && (existing->state == STATE_ACTIVE || existing->state == STATE_COMPLETED)) {
		return;
	}
	Entry &stored = entries.insert(p_quest, _make_entry(p_rules, STATE_ACTIVE))->value;
	_queue(CHANGE_STARTED, p_quest);
	_open(p_quest, stored);
}

void QuestTable::report(const StringName &p_key, int p_amount) {
	const LocalVector<Watch> *list = watchers.getptr(p_key);
	if (list == nullptr || p_amount < 1) {
		return;
	}
	// Finishing an objective edits the list, so this walks a copy.
	const LocalVector<Watch> hits(*list);
	for (const Watch &hit : hits) {
		_progress(hit, p_amount);
	}
}

void QuestTable::fail(const StringName &p_quest) {
	Entry *entry = entries.getptr(p_quest);
	if (entry != nullptr && entry->state == STATE_ACTIVE) {
		_finish(p_quest, *entry, STATE_FAILED);
	}
}

void QuestTable::restore(const StringName &p_quest, const QuestRules &p_rules, State p_state, const LocalVector<int> &p_counts) {
	ERR_FAIL_COND_MSG(p_state == STATE_NOT_STARTED, "A quest that has not started is not written.");
	const Entry *old = entries.getptr(p_quest);
	for (int i = 0; old != nullptr && i < int(old->counts.size()); i++) {
		_unwatch(p_quest, *old, i);
	}
	Entry entry = _make_entry(p_rules, p_state);
	bool gated = false;
	for (uint32_t i = 0; i < entry.counts.size(); i++) {
		const int required = entry.rules.objectives[i].required;
		const int saved = i < p_counts.size() ? CLAMP(p_counts[i], 0, required) : 0;
		entry.counts[i] = gated ? 0 : saved;
		gated = gated || (p_rules.ordered && saved < required);
	}
	const uint32_t queued = changes.size();
	Entry &stored = entries.insert(p_quest, entry)->value;
	if (p_state == STATE_ACTIVE) {
		_open(p_quest, stored);
	}
	changes.resize(queued);
}

void QuestTable::clear() {
	entries.clear();
	watchers.clear();
	changes.clear();
}

QuestTable::State QuestTable::get_state(const StringName &p_quest) const {
	const Entry *entry = entries.getptr(p_quest);
	return entry == nullptr ? STATE_NOT_STARTED : entry->state;
}

int QuestTable::get_count(const StringName &p_quest, int p_objective) const {
	const Entry *entry = entries.getptr(p_quest);
	if (entry == nullptr || p_objective < 0 || p_objective >= int(entry->counts.size())) {
		return 0;
	}
	return entry->counts[p_objective];
}
