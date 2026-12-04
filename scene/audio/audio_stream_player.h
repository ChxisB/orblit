/**************************************************************************/
/*  audio_stream_player.h                                                 */

#pragma once

#include "scene/stage/entity.h"
#include "systems/audio/audio_system_enums.h"

struct AudioFrame;
class AudioStream;
class AudioStreamPlayback;
class AudioStreamPlayerInternal;

class AudioStreamPlayer : public Entity {
	ORBLIT_CLASS(AudioStreamPlayer, Entity);

public:
	enum MixTarget {
		MIX_TARGET_STEREO,
		MIX_TARGET_SURROUND,
		MIX_TARGET_CENTER
	};

private:
	AudioStreamPlayerInternal *internal = nullptr;

	MixTarget mix_target = MIX_TARGET_STEREO;

	void _set_playing(bool in_enable);
	bool _is_active() const;

	Vector<AudioFrame> _get_volume_vector();

protected:
	void _notification(int in_what);
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	void set_stream(Ref<AudioStream> in_stream);
	Ref<AudioStream> get_stream() const;

	void set_volume_db(float in_volume);
	float get_volume_db() const;

	void set_volume_linear(float in_volume);
	float get_volume_linear() const;

	void set_pitch_scale(float in_pitch_scale);
	float get_pitch_scale() const;

	void set_max_polyphony(int in_max_polyphony);
	int get_max_polyphony() const;

	void play(float in_from_pos = 0.0);
	void seek(float in_seconds);
	void stop();
	bool is_playing() const;
	float get_playback_position();

	void set_bus(const StringName &in_bus);
	StringName get_bus() const;

	void set_autoplay(bool in_enable);
	bool is_autoplay_enabled() const;

	void set_mix_target(MixTarget in_target);
	MixTarget get_mix_target() const;

	void set_stream_paused(bool in_pause);
	bool get_stream_paused() const;

	bool has_stream_playback();
	Ref<AudioStreamPlayback> get_stream_playback();

	AuSE::PlaybackType get_playback_type() const;
	void set_playback_type(AuSE::PlaybackType in_playback_type);

	AudioStreamPlayer();
	~AudioStreamPlayer();
};

DECLARE_VARIANT_ENUM(AudioStreamPlayer::MixTarget)
