/**************************************************************************/
/*  animation_state_machine_rules.h                                       */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/rect2.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "scene/animation/animation_node_state_machine.h"

// The decisions behind the state machine graph: which box or line a click lands on, how a node
// is renamed, what a drag snaps to and how bright each part is drawn. Nothing here reads the
// scene tree, the theme or the undo stack.
namespace StateMachineRules {

// The part of a node box the pointer can act on.
enum class NodeArea {
	NONE,
	PLAY,
	EDIT,
};

// Where one state box was drawn. The draw pass places the parts and input handling reads them.
struct NodeRect {
	StringName node_name;
	Rect2 node;
	Rect2 play;
	Rect2 name;
	Rect2 edit;
	int title_width = 0;
	bool can_edit = false;
};

// Where one transition was drawn, with the state it was drawn in.
struct TransitionLine {
	int transition_index = 0;
	StringName from_node;
	StringName to_node;
	Vector2 from;
	Vector2 to;
	float width = 0;
	AnimationNodeStateMachineTransition::SwitchMode mode = AnimationNodeStateMachineTransition::SWITCH_MODE_IMMEDIATE;
	bool disabled = false;
	bool auto_advance = false;
	StringName advance_condition_name;
	bool advance_condition_state = false;
	bool is_across_group = false;
	bool selected = false;
	bool travel = false;
	float fade_ratio = 0;
	bool hidden = false;
};

// What the user has picked in the graph. A transition and a node are never picked together.
struct Selection {
	StringName node;
	HashSet<StringName> nodes;
	StringName transition_from;
	StringName transition_to;
	int transition_index = -1;
	// The picked node and its neighbors, used to dim everything else.
	HashSet<StringName> connected;

	// True when a node or a transition is picked, even a node the box select has since dropped.
	bool has_any() const;
	bool picks_nothing() const;
	bool has_transition_pair() const;
	void drop_transition();
	void drop_all();
};

struct Link {
	StringName from;
	StringName to;
};

// One reading of the playback of the edited machine.
struct PlaybackSample {
	bool playing = false;
	StringName current;
	StringName fading_from;
	Vector<StringName> travel_path;
	float play_pos = 0.0f;
	float length = 0.0f;
	float fade_from_pos = 0.0f;
	float fade_from_length = 0.0f;
	float fading_time = 0.0f;
	float fading_pos = 0.0f;

	// Whether the graph must be redrawn to show this reading after `in_seen`. A change of the play
	// position alone only moves the progress line.
	bool needs_redraw_after(const PlaybackSample &in_seen) const;
};

enum class LinkVerdict {
	VALID,
	UNCHANGED,
	SELF,
	TO_START,
	FROM_END,
	EXISTS,
};

bool is_valid_node_name(const String &in_name);

// The first of "name", "name 2", "name 3" and so on that `in_exists` does not know.
template <typename Exists>
String unused_name(const String &in_base, Exists &&in_exists) {
	String name = in_base;
	for (int count = 2; in_exists(name); count++) {
		name = in_base + " " + itos(count);
	}
	return name;
}

// The name a node gets when renamed to `in_wanted`. Empty when the node already owns the first
// free name, which makes the rename a no-op.
template <typename Exists>
String rename_target(const String &in_wanted, const String &in_current, Exists &&in_exists) {
	String name = in_wanted;
	for (int count = 2; in_exists(name); count++) {
		if (name == in_current) {
			return String();
		}
		name = in_wanted + " " + itos(count);
	}
	return name;
}

// The transition `in_old` after one of its ends moves to `in_target`.
Link relinked(const Link &in_old, const StringName &in_target, bool in_moves_start);
LinkVerdict judge_new_link(const Link &in_link, bool in_exists);
LinkVerdict judge_relink(const Link &in_old, const Link &in_new, bool in_new_exists);

int index_of_node(const Vector<NodeRect> &in_rects, const StringName &in_name);
// The box drawn last wins, as it covers the others. Returns -1 when no box holds the point.
int topmost_node(const Vector<NodeRect> &in_rects, const Point2 &in_point, const StringName &in_skip = StringName());
// The line a click selects. Lines that are about as close are told apart by their midpoints.
int pick_transition(const Vector<TransitionLine> &in_lines, const Point2 &in_point);

struct LineHover {
	int tooltip_line = -1;
	int highlight_line = -1;
	bool highlight_start = false;
};

// Which line gets the tooltip and which line end glows when the pointer is near it.
LineHover hover_on_lines(const Vector<TransitionLine> &in_lines, const Point2 &in_point);

// Pulls a dragged node onto a neighbor on one axis when it comes within five pixels.
struct AxisSnap {
	StringName peer;
	float best = 1e20;

	void offer(const StringName &in_peer, float in_current, float in_other, float &io_offset);
};

// A box select flips each box it covers against how it was selected before the drag started.
bool selected_after_box(bool in_in_box, bool in_was_selected);
Rect2 span_between(const Point2 &in_first, const Point2 &in_second);

float line_opacity(const Selection &in_selection, const TransitionLine &in_line);
float node_opacity(const Selection &in_selection, const StringName &in_name);

bool is_travel_step(const Vector<StringName> &in_path, const StringName &in_current, const StringName &in_from, const StringName &in_to);
bool same_names(const Vector<StringName> &in_first, const Vector<StringName> &in_second);

// Moves an end of a line out of the box it starts in, one pixel at a time.
void trim_start_inside(Vector2 &io_from, const Vector2 &in_to, const Rect2 &in_rect);
void trim_end_inside(const Vector2 &in_from, Vector2 &io_to, const Rect2 &in_rect);
// Moves a line aside so it does not cover the transition that runs the other way.
Vector2 opposite_lane_shift(const Vector2 &in_from, const Vector2 &in_to, float in_width);
// How far from an end the glow and the hover test reach.
float endpoint_reach(const Vector2 &in_from, const Vector2 &in_to);

struct Glow {
	Vector2 start;
	Vector2 end;
};

Glow endpoint_glow(const Vector2 &in_from, const Vector2 &in_to, bool in_at_start);
int arrow_icon_index(AnimationNodeStateMachineTransition::SwitchMode in_mode, bool in_auto_advance, int in_icon_count);
// The area the scroll bars cover: every box plus one view of room on each side.
Rect2 padded_scroll_range(const Rect2 &in_boxes, const Size2 &in_view);
Color with_alpha_scaled(const Color &in_color, float in_factor);

PlaybackSample sample_playback(const Ref<AnimationNodeStateMachinePlayback> &in_playback);
// How far a clip has played, from 0 to 1.
float progress_ratio(float in_pos, float in_length);

String arrow_text(const StringName &in_from, const StringName &in_to);
String node_tooltip(const StringName &in_name, NodeArea in_area);

struct ProgressLine {
	Vector2 from;
	Vector2 to;
};

// The line under a state that fills as its clip plays.
ProgressLine progress_span(const NodeRect &in_rect);

} // namespace StateMachineRules
