/**************************************************************************/
/*  swarm_view.h                                                          */

#pragma once

#include "swarm_query.h"

#include "scene/resources/multimesh.h"
#include "scene/stage/entity.h"

#include <optional>

// Where a value sits in the columns of a span. The view's own bookkeeping, in a header so the fill code in the
// source file can name it.
struct SwarmViewSource {
	ComponentId component = INVALID_COMPONENT;
	SwarmFieldType type = FIELD_FLOAT;
	// The column of the value in a span.
	uint32_t column = 0;
	uint32_t component_size = 0;
	uint32_t field_offset = 0;
};

// How a mote becomes one instance of the buffer, worked out once so a frame only loops.
struct SwarmViewLayout {
	enum RowKind : uint8_t {
		ROW_TRANSFORM_3D,
		ROW_TRANSFORM_3D_AS_2D,
		ROW_POSITION_2D,
	};

	RowKind kind = ROW_TRANSFORM_3D;
	// The floats of one instance, with the color and the custom data the MultiMesh asks for.
	uint32_t stride = 0;
	// The floats the transform takes. The color follows them.
	uint32_t transform_floats = 0;
	SwarmViewSource transform;
	std::optional<SwarmViewSource> color;
};

// Draws the motes that have a transform with one MultiMesh, so a million motes cost one draw and no nodes.
// Each frame it copies every matching mote's transform, and its color when asked, from the world's columns
// into the MultiMesh buffer. A MultiMeshInstance3D or MultiMeshInstance2D shows the MultiMesh as usual.
//
// A source is written "Component.field". A 3D MultiMesh reads a Transform3D field. A 2D MultiMesh reads a
// Vector2 field as a position, or a Transform3D field for its x and y axes and origin. The view fills the
// MultiMesh after the PRE_UPDATE and UPDATE phases of the frame, so POST_UPDATE changes show a frame later.
class SwarmView final : public Entity {
	ORBLIT_CLASS(SwarmView, Entity);

public:
	// The most instances one view draws. A bigger world draws the first ones.
	static constexpr uint32_t MAX_INSTANCES = 1 << 24;

private:
	Ref<MultiMesh> multimesh;
	String transform_source;
	String color_source;
	PackedStringArray without;

	std::optional<SwarmViewLayout> layout;
	std::optional<SwarmQuery> query;
	Vector<float> buffer;
	uint32_t capacity = 0;
	uint32_t drawn = 0;
	// False until the MultiMesh was told how many instances to show, and again after it is resized.
	bool visible_set = false;
	// A problem is printed once, and the view goes on trying each frame in case the component appears.
	bool reported = false;

	void _reset();
	// What is wrong with the sources, or an empty string when `out_layout` is filled in.
	[[nodiscard]] String _read_layout(const SwarmWorld &in_world, SwarmViewLayout &out_layout) const;
	[[nodiscard]] bool _resolve();
	[[nodiscard]] uint32_t _count_rows();
	void _fit_buffer(uint32_t in_count);
	void _publish(uint32_t in_count);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_multimesh(const Ref<MultiMesh> &in_multimesh);
	[[nodiscard]] Ref<MultiMesh> get_multimesh() const { return multimesh; }
	void set_transform_source(const String &in_source);
	[[nodiscard]] String get_transform_source() const { return transform_source; }
	void set_color_source(const String &in_source);
	[[nodiscard]] String get_color_source() const { return color_source; }
	void set_without(const PackedStringArray &in_components);
	[[nodiscard]] PackedStringArray get_without() const { return without; }

	// Fills the MultiMesh now. The view does it every frame it is in a stage, so a call is for a script that
	// changed the world after that and wants it drawn at once.
	void refresh();

	// The floats sent to the MultiMesh by the last refresh. Rows past `get_drawn_count()` are not drawn.
	[[nodiscard]] const Vector<float> &get_buffer() const { return buffer; }
	// How many instances the last refresh drew.
	[[nodiscard]] uint32_t get_drawn_count() const { return drawn; }

	SwarmView();
};
