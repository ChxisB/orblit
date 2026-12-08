/**************************************************************************/
/*  rts_controller_3d.h                                                   */

#pragma once

#include "rts_formation.h"
#include "rts_selection_set.h"
#include "rts_unit_definition.h"

#include "core/input/input_event.h"
#include "core/string/entity_path.h"
#include "scene/stage/entity.h"

class RtsCamera3D;
class RtsMatch;
class RtsResourceNode3D;
class RtsUnit3D;

// The player's hands in a strategy game. It picks units, gives them orders, places structures and drives an RtsCamera3D.
// Every action is a method, so a game with its own input calls those and turns use_default_input off.
// The default input is the left button to pick or drag a box, the right button to order, the wheel to zoom, the middle
// button to turn the view, the arrow keys and the screen edge to scroll, A then a click to attack-move, S to stop,
// H to hold, Escape to cancel, a digit to recall a control group and the command or control key with a digit to set one.
// shortcut: picking uses the ground point under the cursor, not the model, so a tall unit is picked low down.
class RtsController3D final : public Entity {
	ORBLIT_CLASS(RtsController3D, Entity);

	// A press that moves less than this many pixels is a click, not a box.
	static constexpr float CLICK_PIXELS = 4.0f;
	// Radians of turn for each pixel of a middle button drag.
	static constexpr float TURN_PER_PIXEL = 0.005f;

	EntityPath camera_path;
	int team = 0;
	RtsFormationShape formation_shape = RtsFormationShape::LINE;
	float formation_spacing = 2.0f;
	// How far outside a unit a click still picks it, in meters.
	float pick_slack = 0.5f;
	bool use_default_input = true;
	bool edge_scroll = true;

	RtsSelectionSet selection;
	Ref<RtsUnitDefinition> placement;
	Vector3 placement_point;
	bool placement_valid = false;
	bool attack_move_armed = false;
	// Set while a held key keeps placing, so the builders take each new structure after the last.
	bool chain_builds = false;
	bool dragging = false;
	Vector2 drag_start;
	Vector2 drag_current;

	[[nodiscard]] RtsCamera3D *_get_camera() const;
	[[nodiscard]] RtsMatch *_get_match() const;
	// False when there is no camera to read the ground from, so an order never lands on the origin by accident.
	[[nodiscard]] bool _get_ground(const Vector2 &in_screen, Vector3 &out_point) const;
	[[nodiscard]] LocalVector<RtsUnit3D *> _get_selected() const;
	[[nodiscard]] RtsUnit3D *_pick(const Vector3 &in_point, bool in_enemy) const;
	[[nodiscard]] RtsUnit3D *_pick_site(const Vector3 &in_point) const;
	[[nodiscard]] RtsResourceNode3D *_pick_node(const Vector3 &in_point) const;
	[[nodiscard]] bool _is_on_screen(const RtsUnit3D *in_unit) const;
	void _selection_changed();
	void _prune_dead();
	void _prefer_movers();
	void _order_move(const Vector3 &in_point, bool in_queued, bool in_attack_move);
	void _scroll_camera(float in_delta_arg);
	void _press_left(const Ref<InputEventMouseButton> &in_event);
	void _release_left(const Ref<InputEventMouseButton> &in_event);
	void _press_right(const Ref<InputEventMouseButton> &in_event);
	void _handle_button(const Ref<InputEventMouseButton> &in_event);
	void _handle_motion(const Ref<InputEventMouseMotion> &in_event);
	void _handle_key(const Ref<InputEventKey> &in_event);

protected:
	void _notification(int in_what);
	static void register_members();
	void unhandled_input(const Ref<InputEvent> &in_event) override;

public:
	// What the default input does with an event. A game that wires its own input can forward events here.
	void handle_input(const Ref<InputEvent> &in_event);

	// Picks the unit of this team under the screen point. A held key adds it, or removes it when it is picked already.
	// A point with no unit under it clears the selection unless a key is held.
	void select_at(const Vector2 &in_screen, bool in_additive = false);
	// Picks every unit of this team whose center is inside the rectangle. When it holds units that walk, structures
	// inside it are left out.
	void select_in_rect(const Rect2 &in_screen_rect, bool in_additive = false);
	// Picks every unit on screen that is the same kind as the one under the point.
	void select_same_kind(const Vector2 &in_screen);
	void clear_selection();
	void focus_selection();
	void assign_group(int in_group_arg);
	void recall_group(int in_group_arg);

	// An enemy under the point is attacked. A structure of the team that is unfinished or hurt is built or repaired by
	// the units that can, and the others ignore it. A resource node the team has seen is gathered by the units that can
	// gather, and the others ignore it. Else units that walk go to slots of a formation around the point, and structures that
	// make units set their rally point. A queued order goes after the orders a unit has.
	void command_at(const Vector2 &in_screen, bool in_queued = false);
	void attack_move_at(const Vector2 &in_screen, bool in_queued = false);
	void stop();
	void hold();

	// Starts placing a structure. Moving the cursor shows where it would stand. Null or a unit that is not a
	// structure is an error.
	void begin_placement(const Ref<RtsUnitDefinition> &in_definition);
	void cancel_placement();
	void update_placement(const Vector2 &in_screen);
	// Places the structure where the point is and ends the placement unless it is told to go on. The selected units that
	// can build start on it, and when placing goes on each new structure joins their line. Null when it does not fit or
	// the team cannot pay.
	RtsUnit3D *confirm_placement(const Vector2 &in_screen, bool in_keep_placing = false);
	[[nodiscard]] bool is_placing() const { return placement.is_valid(); }
	[[nodiscard]] Vector3 get_placement_point() const { return placement_point; }
	[[nodiscard]] bool is_placement_valid() const { return placement_valid; }
	[[nodiscard]] bool is_attack_move_armed() const { return attack_move_armed; }

	[[nodiscard]] Array get_selected() const;
	[[nodiscard]] int get_selection_count() const { return selection.size(); }
	[[nodiscard]] bool is_dragging() const { return dragging; }
	// The box a drag has drawn so far, in screen pixels.
	[[nodiscard]] Rect2 get_drag_rect() const;

	void set_camera(const EntityPath &in_path) { camera_path = in_path; }
	EntityPath get_camera() const { return camera_path; }
	void set_team(int in_team) { team = MAX(in_team, 0); }
	int get_team() const { return team; }
	void set_formation(int in_shape);
	int get_formation() const { return int(formation_shape); }
	void set_formation_spacing(float in_spacing) { formation_spacing = MAX(in_spacing, 0.0f); }
	float get_formation_spacing() const { return formation_spacing; }
	void set_pick_slack(float in_slack) { pick_slack = MAX(in_slack, 0.0f); }
	float get_pick_slack() const { return pick_slack; }
	void set_use_default_input(bool in_use_arg) { use_default_input = in_use_arg; }
	bool get_use_default_input() const { return use_default_input; }
	void set_edge_scroll(bool in_scroll) { edge_scroll = in_scroll; }
	bool get_edge_scroll() const { return edge_scroll; }

	PackedStringArray get_configuration_warnings() const override;
};
