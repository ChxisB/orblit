/**************************************************************************/
/*  swf_movie.h                                                           */

#pragma once

#include "swf_data.h"

#include "core/io/resource.h"

class SwfMovie final : public Resource {
	ORBLIT_CLASS(SwfMovie, Resource);

	SwfData data;

protected:
	static void register_members();

public:
	// Replaces the movie with the one in in_bytes_arg. A file that fails to load leaves the movie as it was.
	Error load_bytes(const PackedByteArray &in_bytes_arg);

	[[nodiscard]] real_t get_frame_rate() const { return data.frame_rate; }
	[[nodiscard]] int get_frame_count() const { return data.root.frames.size(); }
	[[nodiscard]] Rect2 get_stage_rect() const { return data.stage; }
	[[nodiscard]] Color get_background_color() const { return data.background; }
	[[nodiscard]] const SwfData &get_data() const { return data; }
};
