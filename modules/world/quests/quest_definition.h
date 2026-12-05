/**************************************************************************/
/*  quest_definition.h                                                    */

#pragma once

#include "quest_objective.h"
#include "quest_table.h"

#include "core/io/resource.h"
#include "core/variant/typed_array.h"

// One quest, written in the inspector: a title, a text and a list of objectives. A QuestLog finds it by quest_id.
// shortcut: a definition holds no reward, so a game gives one from a quest_completed handler, add a reward list when games share one shape.
class QuestDefinition final : public Resource {
	ORBLIT_CLASS(QuestDefinition, Resource);

	StringName quest_id;
	String title;
	String description;
	bool ordered = false;
	TypedArray<QuestObjective> objectives;

protected:
	static void register_members();

public:
	// One entry per element of objectives, in the same order. An empty slot becomes an objective nothing can
	// finish, so the numbers a log keeps stay in step with this list.
	[[nodiscard]] QuestRules get_rules() const;

	void set_quest_id(const StringName &in_quest_id) { quest_id = in_quest_id; }
	StringName get_quest_id() const { return quest_id; }
	void set_title(const String &in_title) { title = in_title; }
	String get_title() const { return title; }
	void set_description(const String &in_description) { description = in_description; }
	String get_description() const { return description; }
	void set_ordered(bool in_ordered) { ordered = in_ordered; }
	bool is_ordered() const { return ordered; }
	void set_objectives(const TypedArray<QuestObjective> &in_objectives) { objectives = in_objectives; }
	TypedArray<QuestObjective> get_objectives() const { return objectives; }
};
