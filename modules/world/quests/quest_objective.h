/**************************************************************************/
/*  quest_objective.h                                                     */

#pragma once

#include "core/io/resource.h"

// One goal of a quest, written in the inspector: "Collect 3 herbs" or "Speak to the elder". The game reports
// events by key, and the objective counts the ones whose key matches event_key.
// shortcut: a count only goes up and every objective is required, add a way to lower a count or mark an objective optional when a game needs "drop 3 herbs" or bonus goals.
class QuestObjective final : public Resource {
	ORBLIT_CLASS(QuestObjective, Resource);

	StringName objective_id;
	String description;
	StringName event_key;
	int required = 1;

protected:
	static void register_members();

public:
	void set_objective_id(const StringName &in_objective_id) { objective_id = in_objective_id; }
	StringName get_objective_id() const { return objective_id; }
	void set_description(const String &in_description) { description = in_description; }
	String get_description() const { return description; }
	void set_event_key(const StringName &in_event_key) { event_key = in_event_key; }
	StringName get_event_key() const { return event_key; }
	void set_required(int in_required) { required = MAX(in_required, 1); }
	int get_required() const { return required; }
};
