/**************************************************************************/
/*  launch_splash.h                                                       */

#pragma once

#include "scene/stage/canvas_layer.h"

class ColorRect;
class InputEvent;
class Texture2D;
class VideoStream;
class VideoStreamPlayer;

// The screens an exported game shows before its main scene: the Orblit screen,
// then the videos and images the project lists.
//
// The main scene enters the stage, paused, once the last still screen is opaque. Its first
// frames build pipelines and upload resources there, behind the screen. The screen fades out
// when frames are quick again, and the game runs from then on.
//
// shortcut: the screens draw inside the root viewport, so a project that uses
// the viewport stretch mode shows them at its base resolution. Draw them in a
// window of their own if that matters.
//
// shortcut: a video follows the project's time scale, so a scale of 0 holds it
// until a key press. Drive playback from real time if a project needs that.
class LaunchSplash final : public CanvasLayer {
	// Not in ClassRegistry, so no script or scene can make one.
	ORBLIT_SOFTCLASS(LaunchSplash, CanvasLayer);

	Entity *main_scene = nullptr; // Owned until it enters the stage.
	bool warming = false; // The main scene is in the stage, paused, behind the last screen.
	bool was_paused = false;
	int quiet_frames = 0;
	double warm_time = 0.0;
	const PackedStringArray entries;
	int next_entry = 0;
	String screen_entry;
	ColorRect *backdrop = nullptr;
	ColorRect *screen = nullptr;
	VideoStreamPlayer *video = nullptr;
	double screen_time = 0.0;
	uint64_t last_ticks = 0;

	void _add_screen(const Color &p_color);
	void _add_picture(const Ref<Texture2D> &p_texture, const Rect2 &p_area);
	void _show_orblit_screen();
	[[nodiscard]] bool _show_entry(const String &p_entry);
	void _play_video(const Ref<VideoStream> &p_stream, float p_ratio);
	void _show_next();
	void _warm_up();
	void _hold_until_quiet(double p_seconds);
	void _enter_main_scene();
	[[nodiscard]] bool _is_showing() const { return main_scene || warming; }

protected:
	void _notification(int p_what);
	void input(const Ref<InputEvent> &p_event) override;

public:
	// Moves the screens on by this much time. One call ends at most one screen.
	void advance(double p_seconds);

	// The entry on screen. Empty on the Orblit screen.
	[[nodiscard]] String get_screen() const { return screen_entry; }
	[[nodiscard]] float get_opacity() const;

	LaunchSplash(Entity *p_main_scene, const PackedStringArray &p_entries);
	~LaunchSplash() override;
};
