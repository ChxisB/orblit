/**************************************************************************/
/*  quest_log.h                                                           */

#pragma once

#include "quest_definition.h"
#include "quest_table.h"

#include "core/containers/hash_map.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"
#include "scene/stage/entity.h"

// The quests of one player. It wraps a QuestTable and turns the table's queued changes into signals. It never
// steps, so it costs nothing per frame. The game reports events by key, and only the objectives that wait for
// that key do any work.
class QuestLog final : public Entity {
	ORBLIT_CLASS(QuestLog, Entity);

public:
	// The values are the table's own, so the two cannot drift apart.
	enum QuestState {
		QUEST_NOT_STARTED = QuestTable::STATE_NOT_STARTED,
		QUEST_ACTIVE = QuestTable::STATE_ACTIVE,
		QUEST_COMPLETED = QuestTable::STATE_COMPLETED,
		QUEST_FAILED = QuestTable::STATE_FAILED,
	};

private:
	static constexpr int JOURNAL_VERSION = 1;

	TypedArray<QuestDefinition> quests;
	HashMap<StringName, Ref<QuestDefinition>> known;
	QuestTable table;

	void _publish();
	void _rebuild_known();
	void _load_quest(const Variant &in_key, const Variant &in_saved);
	[[nodiscard]] Ref<QuestDefinition> _find_quest(const StringName &in_quest_id) const;
	[[nodiscard]] static Ref<QuestObjective> _objective_at(const Ref<QuestDefinition> &in_quest, int in_index);
	[[nodiscard]] static int _find_objective_index(const Ref<QuestDefinition> &in_quest, const StringName &in_objective_id);
	[[nodiscard]] static bool _read_whole(const Variant &in_value, int &out_value_arg);
	[[nodiscard]] static bool _read_entry(const Variant &in_saved, int in_objective_count, int &out_state_arg, LocalVector<int> &out_counts);
	static void _warn_objectives(const Ref<QuestDefinition> &in_quest, PackedStringArray &out_warnings);

protected:
	static void register_members();

public:
	// The quests this log can start. start_quest and set_journal look quests up here by quest_id.
	void set_quests(const TypedArray<QuestDefinition> &in_quests);
	TypedArray<QuestDefinition> get_quests() const { return quests; }

	// Does nothing for a quest that is active or completed. A failed quest starts again from zero.
	void start_quest(const StringName &in_quest_id);
	// Adds in_amount to every objective of an active quest that waits for the key.
	void report(const StringName &in_event_key, int in_amount = 1);
	void fail_quest(const StringName &in_quest_id);

	QuestState get_quest_state(const StringName &in_quest_id) const { return QuestState(table.get_state(in_quest_id)); }
	bool is_quest_active(const StringName &in_quest_id) const { return table.get_state(in_quest_id) == QuestTable::STATE_ACTIVE; }
	bool is_quest_completed(const StringName &in_quest_id) const { return table.get_state(in_quest_id) == QuestTable::STATE_COMPLETED; }
	Ref<QuestDefinition> get_quest(const StringName &in_quest_id) const { return _find_quest(in_quest_id); }
	// The active quests, in the order they started.
	TypedArray<QuestDefinition> get_active_quests() const;
	int get_objective_progress(const StringName &in_quest_id, const StringName &in_objective_id) const;
	bool is_objective_complete(const StringName &in_quest_id, const StringName &in_objective_id) const;

	// Plain data of every quest that has started. It holds only strings and numbers, so it can be written as JSON.
	Dictionary get_journal() const;
	void set_journal(const Dictionary &in_journal);

	PackedStringArray get_configuration_warnings() const override;
};

DECLARE_VARIANT_ENUM(QuestLog::QuestState);
