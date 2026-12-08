/**************************************************************************/
/*  swarm_debugger_panel.h                                                */

#pragma once

#include "core/variant/callable.h"
#include "scene/ui/box_container.h"

class Label;
class Timer;
class Tree;

// Lists the tables and the systems of a running game's Swarm world.
class SwarmDebuggerPanel final : public VBoxContainer {
	ORBLIT_CLASS(SwarmDebuggerPanel, VBoxContainer);

private:
	Label *summary = nullptr;
	Tree *tables = nullptr;
	Tree *systems = nullptr;
	Timer *refresh_timer = nullptr;
	Callable request_snapshot;

	void _tick();
	void _fill_tables(const Array &in_tables);
	void _fill_systems(const Array &in_systems);

public:
	// Shows `in_snapshot` as SwarmDebugger::make_snapshot builds it. An empty array shows that the game has
	// no Swarm world.
	void set_snapshot(const Array &in_snapshot);
	void started();
	void stopped();

	// `in_request_snapshot` is called once a second while a game runs and the panel is on screen.
	explicit SwarmDebuggerPanel(const Callable &in_request_snapshot);
};
