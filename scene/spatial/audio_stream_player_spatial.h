/**************************************************************************/
/*  audio_stream_player_spatial.h                                              */

#pragma once

#include "core/containers/fixed_vector.h"
#include "scene/spatial/entity_spatial.h"
#include "systems/audio/audio_system_constants.h"
#include "systems/audio/audio_system_enums.h"

#ifndef PHYSICS_SPATIAL_DISABLED
class Area3D;
#endif // PHYSICS_SPATIAL_DISABLED
struct AudioFrame;
class AudioStream;
class AudioStreamPlayback;
class AudioStreamPlayerInternal;
class VelocityTracker3D;

class AudioStreamPlayer3D : public Entity3D {
	ORBLIT_CLASS(AudioStreamPlayer3D, Entity3D);

public:
	enum AttenuationModel {
		ATTENUATION_INVERSE_DISTANCE,
		ATTENUATION_INVERSE_SQUARE_DISTANCE,
		ATTENUATION_LOGARITHMIC,
		ATTENUATION_DISABLED,
	};

	enum DopplerTracking {
		DOPPLER_TRACKING_DISABLED,
		DOPPLER_TRACKING_IDLE_STEP,
		DOPPLER_TRACKING_PHYSICS_STEP
	};

private:
	enum {
		MAX_OUTPUTS = 8,
		MAX_INTERSECT_AREAS = 32

	};

	static constexpr int64_t VOLUME_VECTOR_SIZE = AuSC::MAX_CHANNELS_PER_BUS;

	AudioStreamPlayerInternal *internal = nullptr;

	SafeNumeric<float> setplay{ -1.0 };
	Ref<AudioStreamPlayback> setplayback;

	AttenuationModel attenuation_model = ATTENUATION_INVERSE_DISTANCE;
	float unit_size = 10.0;
	float max_db = 3.0;
	// Internally used to take doppler tracking into account.
	float actual_pitch_scale = 1.0;

	uint64_t last_mix_count = -1;
	bool force_update_panning = false;

	static void _calc_output_vol(const Vector3 &source_dir, real_t tightness, FixedVector<AudioFrame, VOLUME_VECTOR_SIZE> &output);
	static AudioFrame _calc_output_vol_stereo(const Vector3 &source_dir, real_t panning_strength);

#ifndef PHYSICS_SPATIAL_DISABLED
	void _calc_reverb_vol(Area3D *area, Vector3 listener_area_pos, const FixedVector<AudioFrame, VOLUME_VECTOR_SIZE> &direct_path_vol, FixedVector<AudioFrame, VOLUME_VECTOR_SIZE> &reverb_vol);
#endif // PHYSICS_SPATIAL_DISABLED

	static void _listener_changed_cb(void *self) { reinterpret_cast<AudioStreamPlayer3D *>(self)->force_update_panning = true; }

	void _set_playing(bool in_enable);
	bool _is_active() const;
	StringName _get_actual_bus();
#ifndef PHYSICS_SPATIAL_DISABLED
	Area3D *_get_overriding_area();
#endif // PHYSICS_SPATIAL_DISABLED
	Vector<AudioFrame> _update_panning();

	uint32_t area_mask = 0;

	AuSE::PlaybackType playback_type = AuSE::PlaybackType::PLAYBACK_TYPE_DEFAULT;

	bool emission_angle_enabled = false;
	float emission_angle = 45.0;
	float emission_angle_filter_attenuation_db = -12.0;
	float attenuation_filter_cutoff_hz = 5000.0;
	float attenuation_filter_db = -24.0;

	float linear_attenuation = 0;

	float max_distance = 0.0;
	bool was_further_than_max_distance_last_frame = false;

	Ref<VelocityTracker3D> velocity_tracker;

	DopplerTracking doppler_tracking = DOPPLER_TRACKING_DISABLED;

	float _get_attenuation_db(float in_distance) const;

	float panning_strength = 1.0f;
	float cached_global_panning_strength = 0.5f;

	/// Hash map storing the bus volumes during the panning update.
	/// This hash map is stored as member for efficiency reasons.
	HashMap<StringName, Vector<AudioFrame>> bus_volumes;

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

	void set_unit_size(float in_volume);
	float get_unit_size() const;

	void set_max_db(float in_boost);
	float get_max_db() const;

	void set_pitch_scale(float in_pitch_scale);
	float get_pitch_scale() const;

	void play(float in_from_pos = 0.0);
	void seek(float in_seconds);
	void stop();
	bool is_playing() const;
	float get_playback_position();

	void set_bus(const StringName &in_bus);
	StringName get_bus() const;

	void set_max_polyphony(int in_max_polyphony);
	int get_max_polyphony() const;

	void set_autoplay(bool in_enable);
	bool is_autoplay_enabled() const;

	void set_max_distance(float in_metres);
	float get_max_distance() const;

	void set_area_mask(uint32_t in_mask_arg);
	uint32_t get_area_mask() const;

	void set_emission_angle_enabled(bool in_enable);
	bool is_emission_angle_enabled() const;

	void set_emission_angle(float in_angle);
	float get_emission_angle() const;

	void set_emission_angle_filter_attenuation_db(float in_angle_attenuation_db);
	float get_emission_angle_filter_attenuation_db() const;

	void set_attenuation_filter_cutoff_hz(float in_hz);
	float get_attenuation_filter_cutoff_hz() const;

	void set_attenuation_filter_db(float in_db);
	float get_attenuation_filter_db() const;

	void set_attenuation_model(AttenuationModel in_model);
	AttenuationModel get_attenuation_model() const;

	void set_doppler_tracking(DopplerTracking in_tracking);
	DopplerTracking get_doppler_tracking() const;

	void set_stream_paused(bool in_pause);
	bool get_stream_paused() const;

	void set_panning_strength(float in_panning_strength);
	float get_panning_strength() const;

	bool has_stream_playback();
	Ref<AudioStreamPlayback> get_stream_playback();

	AuSE::PlaybackType get_playback_type() const;
	void set_playback_type(AuSE::PlaybackType in_playback_type);

	AudioStreamPlayer3D();
	~AudioStreamPlayer3D();
};

DECLARE_VARIANT_ENUM(AudioStreamPlayer3D::AttenuationModel)
DECLARE_VARIANT_ENUM(AudioStreamPlayer3D::DopplerTracking)
