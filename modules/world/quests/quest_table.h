/**************************************************************************/
/*  quest_table.h                                                         */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/string/string_name.h"

// What the table needs to know about one objective: the event key that moves it and how many events finish it.
struct ObjectiveRules {
	StringName key;
	int required = 1;
};

// What the table needs to know about a quest, copied in when the quest starts. The table keeps its copy, so
// reporting an event needs no lookup of any resource.
struct QuestRules {
	LocalVector<ObjectiveRules> objectives;
	bool ordered = false;
};

// The progress of every quest in one log and the rules for moving it. It knows nothing about resources or
// signals. Changes are queued, and the owner turns them into signals.
//
// An event reaches only the objectives that wait for its key. The table keeps a list of those per key, so the
// cost of report is the number of objectives that match, however many quests are active.
class QuestTable {
public:
	enum State {
		STATE_NOT_STARTED,
		STATE_ACTIVE,
		STATE_COMPLETED,
		STATE_FAILED,
	};

	struct Entry {
		QuestRules rules;
		State state = STATE_NOT_STARTED;
		LocalVector<int> counts;
		// Objectives that are not finished. The quest completes when it reaches zero.
		int remaining = 0;
		// In an ordered quest, the one objective that counts now.
		int current = 0;
	};

	enum ChangeKind {
		CHANGE_STARTED,
		CHANGE_PROGRESSED,
		CHANGE_OBJECTIVE_DONE,
		CHANGE_COMPLETED,
		CHANGE_FAILED,
	};

	// CHANGE_PROGRESSED carries the new count. The two objective kinds name the objective by index. The rest
	// name only the quest.
	struct Change {
		ChangeKind kind = CHANGE_STARTED;
		StringName quest;
		int objective = -1;
		int count = 0;
	};

private:
	struct Watch {
		StringName quest;
		int objective = 0;
	};

	HashMap<StringName, Entry> entries;
	HashMap<StringName, LocalVector<Watch>> watchers;
	LocalVector<Change> changes;

	[[nodiscard]] static Entry _make_entry(const QuestRules &p_rules, State p_state);
	void _queue(ChangeKind p_kind, const StringName &p_quest, int p_objective = -1, int p_count = 0);
	void _watch(const StringName &p_quest, const Entry &p_entry, int p_objective);
	void _unwatch(const StringName &p_quest, const Entry &p_entry, int p_objective);
	void _open(const StringName &p_quest, Entry &p_entry);
	void _finish(const StringName &p_quest, Entry &p_entry, State p_state);
	void _progress(const Watch &p_hit, int p_amount);
	void _finish_objective(const StringName &p_quest, Entry &p_entry, int p_objective);

public:
	// Starts a quest, or starts a failed one again. A quest that is active or completed is left as it is. A
	// quest with no objectives completes at once.
	void start(const StringName &p_quest, const QuestRules &p_rules);
	// Adds p_amount to every objective waiting for the key. A count stops at the number the objective needs.
	void report(const StringName &p_key, int p_amount);
	// Fails an active quest. Anything else is left as it is.
	void fail(const StringName &p_quest);
	// Writes a quest as it was saved. It queues nothing. The counts are cut to what each objective needs, and in
	// an ordered quest everything after the first unfinished objective is cleared. An active quest whose
	// counts are all full completes without a change being queued.
	void restore(const StringName &p_quest, const QuestRules &p_rules, State p_state, const LocalVector<int> &p_counts);
	void clear();

	[[nodiscard]] State get_state(const StringName &p_quest) const;
	// Zero for a quest that has not started or an objective that does not exist.
	[[nodiscard]] int get_count(const StringName &p_quest, int p_objective) const;
	[[nodiscard]] const HashMap<StringName, Entry> &get_entries() const { return entries; }

	[[nodiscard]] const LocalVector<Change> &get_changes() const { return changes; }
	void clear_changes() { changes.clear(); }
};
