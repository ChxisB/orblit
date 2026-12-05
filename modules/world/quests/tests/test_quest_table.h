/**************************************************************************/
/*  test_quest_table.h                                                    */

#pragma once

#include "../quest_table.h"

#include "tests/test_macros.h"

namespace TestQuestTable {

QuestRules _rules(std::initializer_list<ObjectiveRules> in_objectives, bool in_ordered = false) {
	QuestRules rules;
	rules.ordered = in_ordered;
	for (const ObjectiveRules &objective : in_objectives) {
		rules.objectives.push_back(objective);
	}
	return rules;
}

ObjectiveRules _goal(const char *in_key, int in_required = 1) {
	ObjectiveRules goal;
	goal.key = in_key;
	goal.required = in_required;
	return goal;
}

// The queued changes as one line, for example "started q progress q.0=1 done q.0 completed q".
String _changes(const QuestTable &in_table_arg) {
	Vector<String> parts;
	for (const QuestTable::Change &change : in_table_arg.get_changes()) {
		switch (change.kind) {
			case QuestTable::CHANGE_STARTED: {
				parts.push_back(vformat("started %s", change.quest));
			} break;
			case QuestTable::CHANGE_PROGRESSED: {
				parts.push_back(vformat("progress %s.%d=%d", change.quest, change.objective, change.count));
			} break;
			case QuestTable::CHANGE_OBJECTIVE_DONE: {
				parts.push_back(vformat("done %s.%d", change.quest, change.objective));
			} break;
			case QuestTable::CHANGE_COMPLETED: {
				parts.push_back(vformat("completed %s", change.quest));
			} break;
			case QuestTable::CHANGE_FAILED: {
				parts.push_back(vformat("failed %s", change.quest));
			} break;
		}
	}
	return String(" ").join(parts);
}

TEST_CASE("[QuestTable] A started quest is active and has zero progress") {
	QuestTable table;
	CHECK(table.get_state("q") == QuestTable::STATE_NOT_STARTED);

	table.start("q", _rules({ _goal("kill", 3) }));
	CHECK(table.get_state("q") == QuestTable::STATE_ACTIVE);
	CHECK(table.get_count("q", 0) == 0);
	CHECK(_changes(table) == "started q");
}

TEST_CASE("[QuestTable] Reporting moves only the objectives that wait for the key") {
	QuestTable table;
	table.start("q", _rules({ _goal("kill", 3), _goal("talk") }));
	table.clear_changes();

	table.report("kill", 1);
	CHECK(table.get_count("q", 0) == 1);
	CHECK(table.get_count("q", 1) == 0);
	CHECK(_changes(table) == "progress q.0=1");

	table.clear_changes();
	table.report("dance", 1);
	CHECK(_changes(table).is_empty());
}

TEST_CASE("[QuestTable] A count stops at what the objective needs") {
	QuestTable table;
	table.start("q", _rules({ _goal("herb", 3), _goal("other") }));
	table.clear_changes();

	table.report("herb", 100);
	CHECK(table.get_count("q", 0) == 3);
	CHECK(_changes(table) == "progress q.0=3 done q.0");

	table.clear_changes();
	table.report("herb", 1);
	CHECK(_changes(table).is_empty());
}

TEST_CASE("[QuestTable] An amount below one changes nothing") {
	QuestTable table;
	table.start("q", _rules({ _goal("kill", 3) }));
	table.clear_changes();

	table.report("kill", 0);
	table.report("kill", -2);
	CHECK(table.get_count("q", 0) == 0);
	CHECK(_changes(table).is_empty());
}

TEST_CASE("[QuestTable] Finishing every objective completes the quest, in any order") {
	QuestTable table;
	table.start("q", _rules({ _goal("a"), _goal("b") }));
	table.clear_changes();

	table.report("b", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_ACTIVE);
	table.report("a", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
	CHECK(_changes(table) == "progress q.1=1 done q.1 progress q.0=1 done q.0 completed q");
}

TEST_CASE("[QuestTable] An ordered quest ignores a later objective until the earlier one is done") {
	QuestTable table;
	table.start("q", _rules({ _goal("a"), _goal("b", 2) }, true));
	table.clear_changes();

	table.report("b", 1);
	CHECK(table.get_count("q", 1) == 0);
	CHECK(_changes(table).is_empty());

	table.report("a", 1);
	table.clear_changes();
	table.report("b", 1);
	CHECK(table.get_count("q", 1) == 1);
	CHECK(_changes(table) == "progress q.1=1");

	table.report("b", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
}

TEST_CASE("[QuestTable] An ordered quest does not advance twice on one report") {
	QuestTable table;
	table.start("q", _rules({ _goal("x"), _goal("x") }, true));
	table.clear_changes();

	table.report("x", 1);
	CHECK(table.get_count("q", 0) == 1);
	CHECK(table.get_count("q", 1) == 0);
	CHECK(table.get_state("q") == QuestTable::STATE_ACTIVE);

	table.report("x", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
}

TEST_CASE("[QuestTable] Two quests that wait for one key both hear it, in the order they started") {
	QuestTable table;
	table.start("first", _rules({ _goal("x", 2) }));
	table.start("second", _rules({ _goal("x", 2) }));
	table.clear_changes();

	table.report("x", 1);
	CHECK(_changes(table) == "progress first.0=1 progress second.0=1");
}

TEST_CASE("[QuestTable] A quest with no objectives completes as it starts") {
	QuestTable table;
	table.start("q", _rules({}));
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
	CHECK(_changes(table) == "started q completed q");
}

TEST_CASE("[QuestTable] An objective that needs less than one needs one") {
	QuestTable table;
	table.start("q", _rules({ _goal("a", 0) }));
	CHECK(table.get_state("q") == QuestTable::STATE_ACTIVE);

	table.report("a", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
}

TEST_CASE("[QuestTable] An objective with no key is never reached by an empty key") {
	QuestTable table;
	table.start("q", _rules({ _goal("") }));
	table.clear_changes();

	table.report("", 1);
	CHECK(table.get_count("q", 0) == 0);
	CHECK(_changes(table).is_empty());
}

TEST_CASE("[QuestTable] Starting a quest that is active or completed changes nothing") {
	QuestTable table;
	table.start("q", _rules({ _goal("a", 2) }));
	table.report("a", 1);
	table.clear_changes();

	table.start("q", _rules({ _goal("a", 2) }));
	CHECK(table.get_count("q", 0) == 1);
	CHECK(_changes(table).is_empty());

	table.report("a", 1);
	table.clear_changes();
	table.start("q", _rules({ _goal("a", 2) }));
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
	CHECK(_changes(table).is_empty());
}

TEST_CASE("[QuestTable] A completed quest stops listening") {
	QuestTable table;
	table.start("q", _rules({ _goal("a") }));
	table.report("a", 1);
	table.clear_changes();

	table.report("a", 1);
	CHECK(_changes(table).is_empty());
	CHECK(table.get_count("q", 0) == 1);
}

TEST_CASE("[QuestTable] A failed quest stops listening and starts again from zero") {
	QuestTable table;
	table.start("q", _rules({ _goal("a", 2) }));
	table.report("a", 1);
	table.clear_changes();

	table.fail("q");
	CHECK(table.get_state("q") == QuestTable::STATE_FAILED);
	CHECK(_changes(table) == "failed q");

	table.clear_changes();
	table.report("a", 1);
	CHECK(_changes(table).is_empty());
	CHECK(table.get_count("q", 0) == 1);

	table.start("q", _rules({ _goal("a", 2) }));
	CHECK(table.get_state("q") == QuestTable::STATE_ACTIVE);
	CHECK(table.get_count("q", 0) == 0);
	table.clear_changes();
	table.report("a", 1);
	CHECK(_changes(table) == "progress q.0=1");
}

TEST_CASE("[QuestTable] Failing a quest that is not active changes nothing") {
	QuestTable table;
	table.fail("missing");
	table.start("q", _rules({ _goal("a") }));
	table.report("a", 1);
	table.clear_changes();

	table.fail("q");
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
	CHECK(_changes(table).is_empty());
}

TEST_CASE("[QuestTable] Asking about an unknown quest or objective gives zero") {
	QuestTable table;
	table.start("q", _rules({ _goal("a") }));
	CHECK(table.get_count("missing", 0) == 0);
	CHECK(table.get_count("q", 1) == 0);
	CHECK(table.get_count("q", -1) == 0);
}

TEST_CASE("[QuestTable] Restore keeps the saved counts and queues nothing") {
	QuestTable table;
	LocalVector<int> counts;
	counts.push_back(2);
	counts.push_back(0);
	table.restore("q", _rules({ _goal("a", 3), _goal("b") }), QuestTable::STATE_ACTIVE, counts);
	CHECK(table.get_state("q") == QuestTable::STATE_ACTIVE);
	CHECK(table.get_count("q", 0) == 2);
	CHECK(_changes(table).is_empty());

	table.report("a", 1);
	table.report("b", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
}

TEST_CASE("[QuestTable] Restore cuts a count to what the objective needs") {
	QuestTable table;
	LocalVector<int> counts;
	counts.push_back(9);
	counts.push_back(-4);
	table.restore("q", _rules({ _goal("a", 3), _goal("b", 2) }), QuestTable::STATE_ACTIVE, counts);
	CHECK(table.get_count("q", 0) == 3);
	CHECK(table.get_count("q", 1) == 0);
}

TEST_CASE("[QuestTable] Restore of an ordered quest clears what follows the first unfinished objective") {
	QuestTable table;
	LocalVector<int> counts;
	counts.push_back(0);
	counts.push_back(1);
	table.restore("q", _rules({ _goal("a"), _goal("b") }, true), QuestTable::STATE_ACTIVE, counts);
	CHECK(table.get_count("q", 1) == 0);

	table.report("b", 1);
	CHECK(table.get_count("q", 1) == 0);
	table.report("a", 1);
	table.report("b", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
}

TEST_CASE("[QuestTable] Restore of an active quest with every count full completes it quietly") {
	QuestTable table;
	LocalVector<int> counts;
	counts.push_back(1);
	table.restore("q", _rules({ _goal("a") }), QuestTable::STATE_ACTIVE, counts);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
	CHECK(_changes(table).is_empty());
}

TEST_CASE("[QuestTable] Restore over an active quest drops what the old copy waited for") {
	QuestTable table;
	table.start("q", _rules({ _goal("old") }));

	LocalVector<int> counts;
	counts.push_back(0);
	table.restore("q", _rules({ _goal("new") }), QuestTable::STATE_ACTIVE, counts);
	table.report("old", 1);
	CHECK(table.get_count("q", 0) == 0);
	table.report("new", 1);
	CHECK(table.get_state("q") == QuestTable::STATE_COMPLETED);
}

TEST_CASE("[QuestTable] Restore of a failed quest leaves it failed and deaf") {
	QuestTable table;
	LocalVector<int> counts;
	counts.push_back(0);
	table.restore("q", _rules({ _goal("a") }), QuestTable::STATE_FAILED, counts);
	CHECK(table.get_state("q") == QuestTable::STATE_FAILED);

	table.report("a", 1);
	CHECK(table.get_count("q", 0) == 0);
}

TEST_CASE("[QuestTable] Clear forgets every quest and every wait") {
	QuestTable table;
	table.start("q", _rules({ _goal("a") }));
	table.clear();
	CHECK(table.get_state("q") == QuestTable::STATE_NOT_STARTED);
	CHECK(table.get_entries().is_empty());

	table.report("a", 1);
	CHECK(_changes(table).is_empty());
}

} // namespace TestQuestTable
