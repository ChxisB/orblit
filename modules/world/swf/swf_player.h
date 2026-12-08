/**************************************************************************/
/*  swf_player.h                                                          */

#pragma once

#include "swf_movie.h"

#include "scene/planar/entity_planar.h"

class SwfPlayer2D final : public Entity2D {
	ORBLIT_CLASS(SwfPlayer2D, Entity2D);

	Ref<SwfMovie> movie;
	bool playing = true;
	bool looping = true;
	real_t speed_scale = 1.0;
	// Frames since the start. A movie of one frame keeps counting, so its clips go on playing.
	double position = 0.0;
	// Whether finished was sent since the movie last started.
	bool finished = false;

	void _movie_changed();
	void _sync_processing();

protected:
	static void register_members();
	void _notification(int in_what);

public:
#ifdef DEBUG_ENABLED
	Rect2 _edit_get_rect() const override;
	bool _edit_use_rect() const override;
#endif // DEBUG_ENABLED

	void set_movie(const Ref<SwfMovie> &in_movie);
	Ref<SwfMovie> get_movie() const { return movie; }

	void set_playing(bool in_playing);
	bool is_playing() const { return playing; }

	void set_looping(bool in_looping) { looping = in_looping; }
	bool is_looping() const { return looping; }

	void set_speed_scale(real_t in_scale) { speed_scale = in_scale; }
	real_t get_speed_scale() const { return speed_scale; }

	void play();
	void pause();
	void stop();
	void seek(int in_frame_arg);
	// The frame of the movie on show.
	int get_frame() const;
	void advance(double in_seconds);
};
