/**************************************************************************/
/*  test_quest_log.h                                                      */

#pragma once

#include "../quest_log.h"

#include "core/io/json.h"
#include "core/object/callable_mp.h"
#include "scene/stage/stage.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestQuestLog {

constexpr const char *SIGNALS[] = { "quest_started", "objective_progressed", "objective_completed", "quest_completed", "quest_failed", "journal_loaded" };

Ref<QuestObjective> _objective(const char *in_id_arg, const char *in_key, int in_required = 1) {
	Ref<QuestObjective> objective;
	objective.instantiate();
	objective->set_objective_id(in_id_arg);
	objective->set_event_key(in_key);
	objective->set_required(in_required);
	return objective;
}

Ref<QuestDefinition> _quest(const char *in_id_arg, const TypedArray<QuestObjective> &in_objectives, bool in_ordered = false) {
	Ref<QuestDefinition> quest;
	quest.instantiate();
	quest->set_quest_id(in_id_arg);
	quest->set_ordered(in_ordered);
	quest->set_objectives(in_objectives);
	return quest;
}

TypedArray<QuestObjective> _objectives(std::initializer_list<Ref<QuestObjective>> in_list_arg) {
	TypedArray<QuestObjective> objectives;
	for (const Ref<QuestObjective> &objective : in_list_arg) {
		objectives.push_back(objective);
	}
	return objectives;
}

// One emission, then every emission in order, in the shape SIGNAL_CHECK reads.
Array _call(std::initializer_list<Variant> in_args) {
	Array call;
	for (const Variant &arg : in_args) {
		call.push_back(arg);
	}
	return call;
}

Array _calls(std::initializer_list<Array> in_calls) {
	Array calls;
	for (const Array &call : in_calls) {
		calls.push_back(call);
	}
	return calls;
}

// Two quests the tests share. herbs has two objectives in any order, and intro has one.
struct Rig {
	QuestLog *log = heap_new(QuestLog);
	Ref<QuestObjective> gather = _objective("gather", "herb", 3);
	Ref<QuestObjective> deliver = _objective("deliver", "talk_healer");
	Ref<QuestDefinition> herbs = _quest("herbs", _objectives({ gather, deliver }));
	Ref<QuestDefinition> intro = _quest("intro", _objectives({ _objective("greet", "greeted") }));

	Rig() {
		TypedArray<QuestDefinition> list;
		list.push_back(herbs);
		list.push_back(intro);
		log->set_quests(list);
		for (const char *name : SIGNALS) {
			SIGNAL_WATCH(log, name);
		}
	}

	~Rig() {
		for (const char *name : SIGNALS) {
			SIGNAL_UNWATCH(log, name);
		}
		heap_delete(log);
	}
};

TEST_CASE("[QuestLog] An objective needs at least one event") {
	const Ref<QuestObjective> objective = _objective("x", "y", -5);
	CHECK(objective->get_required() == 1);
}

TEST_CASE("[Stage][QuestLog] Starting a quest tells listeners and marks it active") {
	Rig rig;
	CHECK(rig.log->get_quest_state("herbs") == QuestLog::QUEST_NOT_STARTED);

	rig.log->start_quest("herbs");
	CHECK(rig.log->get_quest_state("herbs") == QuestLog::QUEST_ACTIVE);
	CHECK(rig.log->is_quest_active("herbs"));
	CHECK_FALSE(rig.log->is_quest_completed("herbs"));
	CHECK(rig.log->get_quest("herbs") == rig.herbs);
	SIGNAL_CHECK("quest_started", _calls({ _call({ rig.herbs }) }));

	const TypedArray<QuestDefinition> active = rig.log->get_active_quests();
	REQUIRE(active.size() == 1);
	CHECK(Ref<QuestDefinition>(active[0]) == rig.herbs);
}

TEST_CASE("[Stage][QuestLog] Starting a quest twice sends one signal") {
	Rig rig;
	rig.log->start_quest("herbs");
	rig.log->start_quest("herbs");
	SIGNAL_CHECK("quest_started", _calls({ _call({ rig.herbs }) }));
}

TEST_CASE("[Stage][QuestLog] A quest that is not in the list cannot start") {
	Rig rig;
	MUTE_ERROR_PRINTING;
	rig.log->start_quest("missing");
	UNMUTE_ERROR_PRINTING;
	CHECK(rig.log->get_quest_state("missing") == QuestLog::QUEST_NOT_STARTED);
	SIGNAL_CHECK_FALSE("quest_started");
}

TEST_CASE("[Stage][QuestLog] Reporting counts toward an objective and completes the quest") {
	Rig rig;
	rig.log->start_quest("herbs");

	rig.log->report("herb", 2);
	CHECK(rig.log->get_objective_progress("herbs", "gather") == 2);
	CHECK_FALSE(rig.log->is_objective_complete("herbs", "gather"));
	SIGNAL_CHECK("objective_progressed", _calls({ _call({ rig.herbs, rig.gather, 2 }) }));

	rig.log->report("herb", 5);
	CHECK(rig.log->get_objective_progress("herbs", "gather") == 3);
	CHECK(rig.log->is_objective_complete("herbs", "gather"));
	SIGNAL_CHECK("objective_completed", _calls({ _call({ rig.herbs, rig.gather }) }));
	SIGNAL_CHECK_FALSE("quest_completed");

	rig.log->report("talk_healer");
	CHECK(rig.log->is_quest_completed("herbs"));
	CHECK(rig.log->get_active_quests().is_empty());
	SIGNAL_CHECK("quest_completed", _calls({ _call({ rig.herbs }) }));
}

TEST_CASE("[Stage][QuestLog] An event nobody waits for sends nothing") {
	Rig rig;
	rig.log->start_quest("herbs");
	rig.log->report("dance");
	SIGNAL_CHECK_FALSE("objective_progressed");
}

TEST_CASE("[Stage][QuestLog] A report with no key or a bad amount is refused") {
	Rig rig;
	rig.log->start_quest("herbs");
	MUTE_ERROR_PRINTING;
	rig.log->report("", 1);
	rig.log->report("herb", 0);
	UNMUTE_ERROR_PRINTING;
	CHECK(rig.log->get_objective_progress("herbs", "gather") == 0);
	SIGNAL_CHECK_FALSE("objective_progressed");
}

TEST_CASE("[Stage][QuestLog] Asking about an unknown quest or objective gives zero and false") {
	Rig rig;
	rig.log->start_quest("herbs");
	CHECK(rig.log->get_objective_progress("missing", "gather") == 0);
	CHECK(rig.log->get_objective_progress("herbs", "missing") == 0);
	CHECK_FALSE(rig.log->is_objective_complete("herbs", "missing"));
	CHECK(rig.log->get_quest("missing").is_null());
}

TEST_CASE("[Stage][QuestLog] A failed quest ignores events and can start again") {
	Rig rig;
	rig.log->start_quest("herbs");
	rig.log->report("herb", 2);

	rig.log->fail_quest("herbs");
	CHECK(rig.log->get_quest_state("herbs") == QuestLog::QUEST_FAILED);
	CHECK(rig.log->get_active_quests().is_empty());
	SIGNAL_CHECK("quest_failed", _calls({ _call({ rig.herbs }) }));

	rig.log->report("herb", 1);
	CHECK(rig.log->get_objective_progress("herbs", "gather") == 2);

	rig.log->start_quest("herbs");
	CHECK(rig.log->is_quest_active("herbs"));
	CHECK(rig.log->get_objective_progress("herbs", "gather") == 0);
}

class Chainer : public Object {
	ORBLIT_CLASS(Chainer, Object);

public:
	QuestLog *log = nullptr;

	void on_completed(const Ref<QuestDefinition> &in_quest) { log->start_quest("herbs"); }
};

TEST_CASE("[Stage][QuestLog] A handler of quest_completed can start the next quest") {
	Rig rig;
	Chainer *handler = heap_new(Chainer);
	handler->log = rig.log;
	rig.log->connect("quest_completed", member_callable(handler, &Chainer::on_completed));

	rig.log->start_quest("intro");
	rig.log->report("greeted");
	CHECK(rig.log->is_quest_completed("intro"));
	CHECK(rig.log->is_quest_active("herbs"));
	SIGNAL_CHECK("quest_started", _calls({ _call({ rig.intro }), _call({ rig.herbs }) }));
	heap_delete(handler);
}

TEST_CASE("[Stage][QuestLog] The journal carries progress to a new log and play goes on") {
	Rig rig;
	rig.log->start_quest("herbs");
	rig.log->report("herb", 2);
	rig.log->start_quest("intro");
	rig.log->report("greeted");
	rig.log->fail_quest("herbs");
	rig.log->start_quest("herbs");
	rig.log->report("herb", 2);
	const Dictionary journal = rig.log->get_journal();

	Rig other;
	// The watcher keys by signal name, so drop what the first log sent.
	SIGNAL_DISCARD("quest_started");
	other.log->set_journal(journal);
	CHECK(other.log->is_quest_active("herbs"));
	CHECK(other.log->is_quest_completed("intro"));
	CHECK(other.log->get_objective_progress("herbs", "gather") == 2);
	SIGNAL_CHECK("journal_loaded", _calls({ _call({}) }));
	SIGNAL_CHECK_FALSE("quest_started");

	other.log->report("herb", 1);
	CHECK(other.log->is_objective_complete("herbs", "gather"));
	other.log->report("talk_healer");
	CHECK(other.log->is_quest_completed("herbs"));
}

TEST_CASE("[Stage][QuestLog] The journal survives being written as JSON") {
	Rig rig;
	rig.log->start_quest("herbs");
	rig.log->report("herb", 2);
	const Variant parsed = JSON::parse_string(JSON::stringify(rig.log->get_journal()));
	REQUIRE(parsed.get_type() == Variant::DICTIONARY);

	Rig other;
	other.log->set_journal(parsed);
	CHECK(other.log->is_quest_active("herbs"));
	CHECK(other.log->get_objective_progress("herbs", "gather") == 2);
}

TEST_CASE("[Stage][QuestLog] Loading replaces what the log held") {
	Rig rig;
	rig.log->start_quest("intro");
	rig.log->report("greeted");

	Rig other;
	other.log->start_quest("herbs");
	other.log->set_journal(rig.log->get_journal());
	CHECK(other.log->is_quest_completed("intro"));
	CHECK(other.log->get_quest_state("herbs") == QuestLog::QUEST_NOT_STARTED);
}

TEST_CASE("[Stage][QuestLog] A journal without quests or of another version changes nothing") {
	Rig rig;
	rig.log->start_quest("herbs");
	Dictionary no_quests;
	no_quests["version"] = 1;
	Dictionary wrong_version = rig.log->get_journal();
	wrong_version["version"] = 2;

	MUTE_ERROR_PRINTING;
	rig.log->set_journal(Dictionary());
	rig.log->set_journal(no_quests);
	rig.log->set_journal(wrong_version);
	UNMUTE_ERROR_PRINTING;
	CHECK(rig.log->is_quest_active("herbs"));
	SIGNAL_CHECK_FALSE("journal_loaded");
}

Dictionary _journal_with(const Variant &in_key, const Variant &in_entry) {
	Dictionary quests;
	quests[in_key] = in_entry;
	Dictionary journal;
	journal["version"] = 1;
	journal["quests"] = quests;
	return journal;
}

Dictionary _entry(const Variant &in_state_arg, const Variant &in_counts) {
	Dictionary entry;
	entry["state"] = in_state_arg;
	entry["counts"] = in_counts;
	return entry;
}

TEST_CASE("[Stage][QuestLog] A bad quest in a journal is skipped and the rest load") {
	Rig rig;
	rig.log->start_quest("intro");
	rig.log->report("greeted");
	Dictionary journal = rig.log->get_journal();
	Dictionary quests = journal["quests"];
	quests["ghost"] = _entry(1, _call({ 0 }));
	quests["herbs"] = _entry(1, _call({ 1 }));

	Rig other;
	MUTE_ERROR_PRINTING;
	other.log->set_journal(journal);
	UNMUTE_ERROR_PRINTING;
	CHECK(other.log->is_quest_completed("intro"));
	CHECK(other.log->get_quest_state("herbs") == QuestLog::QUEST_NOT_STARTED);
	CHECK(other.log->get_quest_state("ghost") == QuestLog::QUEST_NOT_STARTED);
}

TEST_CASE("[Stage][QuestLog] Numbers that are not whole counts are refused") {
	const Variant bad_numbers[] = { -1, 1.5, Math::NaN, Math::INF, 3.0e12, "2" };
	for (const Variant &bad : bad_numbers) {
		Rig rig;
		MUTE_ERROR_PRINTING;
		rig.log->set_journal(_journal_with("herbs", _entry(1, _call({ bad, 0 }))));
		rig.log->set_journal(_journal_with("herbs", _entry(bad, _call({ 0, 0 }))));
		UNMUTE_ERROR_PRINTING;
		CHECK(rig.log->get_quest_state("herbs") == QuestLog::QUEST_NOT_STARTED);
	}
}

TEST_CASE("[Stage][QuestLog] A state that is not active, completed or failed is refused") {
	Rig rig;
	MUTE_ERROR_PRINTING;
	rig.log->set_journal(_journal_with("herbs", _entry(0, _call({ 0, 0 }))));
	rig.log->set_journal(_journal_with("herbs", _entry(4, _call({ 0, 0 }))));
	UNMUTE_ERROR_PRINTING;
	CHECK(rig.log->get_quest_state("herbs") == QuestLog::QUEST_NOT_STARTED);
}

TEST_CASE("[Stage][QuestLog] The list of quests is checked for mistakes") {
	QuestLog *log = heap_new(QuestLog);
	const int clean = log->get_configuration_warnings().size();

	TypedArray<QuestDefinition> list;
	list.push_back(_quest("ok", _objectives({ _objective("a", "key") })));
	log->set_quests(list);
	CHECK(log->get_configuration_warnings().size() == clean);

	list.push_back(Ref<QuestDefinition>());
	list.push_back(_quest("ok", _objectives({ _objective("a", "key") })));
	list.push_back(_quest("empty", TypedArray<QuestObjective>()));
	list.push_back(_quest("nokey", _objectives({ _objective("a", "") })));
	list.push_back(_quest("noid", _objectives({ _objective("", "key") })));
	list.push_back(_quest("twin", _objectives({ _objective("a", "k1"), _objective("a", "k2") })));
	log->set_quests(list);
	CHECK(log->get_configuration_warnings().size() == clean + 6);
	heap_delete(log);
}

} // namespace TestQuestLog
