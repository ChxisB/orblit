/**************************************************************************/
/*  audio_system.cpp                                                      */

#include "audio_system.h"

#include "core/config/project_settings.h"
#include "core/debugger/engine_debugger.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/scene_string_names.h"
#include "systems/audio/audio_bus_layout.h"
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_frame.h"
#include "systems/audio/effects/audio_effect_compressor.h"

// The driver takes 32 bit samples that carry 21 significant bits.
static int32_t _to_output_sample(float in_sample) {
	const float clamped = CLAMP(in_sample, -1.0, 1.0);
	const int32_t scaled = clamped * ((1 << 20) - 1);
	return (scaled < 0 ? -1 : 1) * (Math::abs(scaled) << 11);
}

static float _read_input_sample(const Vector<int32_t> &in_buffer, int &io_position) {
	const float sample = (in_buffer[io_position++] >> 16) / 32768.f;
	if (io_position >= in_buffer.size()) {
		io_position = 0;
	}
	return sample;
}

static AudioFrame _apply_volume_and_get_peak(AudioFrame *io_buffer, uint32_t in_count, float in_volume) {
	AudioFrame peak(0, 0);
	for (uint32_t i = 0; i < in_count; i++) {
		io_buffer[i] *= in_volume;
		peak.left = MAX(Math::abs(io_buffer[i].left), peak.left);
		peak.right = MAX(Math::abs(io_buffer[i].right), peak.right);
	}
	return peak;
}

// Calls visit for every effect that runs in a mix, from the last bus to the first.
template <typename Buses, typename Visitor>
static void _for_each_running_effect(const Buses &in_buses, Visitor in_visit) {
	for (int i = in_buses.size() - 1; i >= 0; i--) {
		auto *bus = in_buses[i];
		if (bus->bypass) {
			continue;
		}
		for (int j = 0; j < bus->effects.size(); j++) {
			if (bus->effects[j].enabled) {
				in_visit(bus, j);
			}
		}
	}
}

#ifdef DEBUG_ENABLED
static void _subtract_if_greater(uint64_t &io_total, uint64_t in_part) {
	if (io_total > in_part) {
		io_total -= in_part;
	}
}
#endif // DEBUG_ENABLED

template <typename Item>
static void _insert_callback(SafeList<Item *> &io_list, AudioSystem::AudioCallback in_callback, void *in_userdata) {
	// SafeList frees items with delete, so they are made with new.
	Item *item = new Item();
	item->callback = in_callback;
	item->userdata = in_userdata;
	io_list.insert(item);
}

template <typename Item>
static void _erase_callback(SafeList<Item *> &io_list, AudioSystem::AudioCallback in_callback, void *in_userdata) {
	for (Item *item : io_list) {
		if (item->callback == in_callback && item->userdata == in_userdata) {
			io_list.erase(item, [](Item *p_item) { delete p_item; });
		}
	}
}

void AudioSystem::_mark_edited() {
#ifdef TOOLS_ENABLED
	set_edited(true);
#endif
}

// Interleaves the master bus into the driver's buffer, one stereo pair for each channel.
void AudioSystem::_write_master_to_output(int32_t *out_samples, int in_from, int in_count) const {
	const Bus *master = buses[0];
	const int pairs = master->channels.size();
	for (int k = 0; k < pairs; k++) {
		bool audible = master->channels[k].active;
#ifdef DEBUG_ENABLED
		audible = audible && !debug_mute;
#endif // DEBUG_ENABLED
		const AudioFrame *buffer = master->channels[k].buffer.ptr();
		int32_t *out = &out_samples[k * 2];

		for (int j = 0; j < in_count; j++) {
			const AudioFrame frame = audible ? buffer[in_from + j] : AudioFrame(0, 0);
			out[0] = _to_output_sample(frame.left);
			out[1] = _to_output_sample(frame.right);
			out += pairs * 2;
		}
	}
}

void AudioSystem::_driver_process(int in_frames, int32_t *in_buffer_arg) {
	mix_count++;

#ifdef DEBUG_ENABLED
	const uint64_t start_usec = OS::get_singleton()->get_ticks_usec();
#endif

	// A new output device can have a different channel layout.
	if (channel_count != get_channel_count()) {
		init_channels_and_buffers();
	}

	RETURN_IF_MSG(buses.is_empty() && in_frames, "AudioSystem bus count is less than 1.");

	// The driver asks for any number of frames. Mixing happens in whole blocks.
	int written = 0;
	while (written < in_frames) {
		if (to_mix == 0) {
			_mix_step();
		}
		const int count = MIN(to_mix, in_frames - written);
		const int pairs = buses[0]->channels.size();
		_write_master_to_output(&in_buffer_arg[written * pairs * 2], buffer_size - to_mix, count);
		written += count;
		to_mix -= count;
	}

#ifdef DEBUG_ENABLED
	prof_time.add(OS::get_singleton()->get_ticks_usec() - start_usec);
#endif
}

// The master bus sends nowhere. Any other send must name an earlier bus, or it goes to the master.
AudioSystem::Bus *AudioSystem::_get_send_target(const Bus *in_bus) const {
	if (in_bus == buses[0]) {
		return nullptr;
	}
	if (!bus_map.has(in_bus->send)) {
		return buses[0];
	}
	Bus *target = bus_map[in_bus->send];
	return target->index_cache >= in_bus->index_cache ? buses[0] : target;
}

// Readies the buses for a mix and returns whether any is soloed. One pass does both, because the
// solo chain follows the indices this same pass records.
bool AudioSystem::_mark_soloed_buses() {
	bool any_solo = false;
	for (int i = 0; i < buses.size(); i++) {
		Bus *bus = buses[i];
		bus->index_cache = i; // The editor reorders buses.
		for (int k = 0; k < bus->channels.size(); k++) {
			bus->channels.write[k].used = false;
		}

		if (!bus->solo) {
			bus->soloed = false;
			continue;
		}
		any_solo = true;
		// A soloed bus is heard through every bus it sends to.
		for (Bus *next = bus; next; next = _get_send_target(next)) {
			next->soloed = true;
		}
	}
	return any_solo;
}

// Fills the mix buffer with the frames held back last time, then the next block. Holding some
// back leaves room to fade out a stream that stops short.
void AudioSystem::_read_stream(AudioStreamPlaybackListNode *io_playback) {
	AudioFrame *buffer = mix_buffer.ptrw();
	for (int i = 0; i < AuSC::LOOKAHEAD_BUFFER_SIZE; i++) {
		buffer[i] = io_playback->lookahead[i];
	}

	const unsigned int mixed = io_playback->stream_playback->mix(&buffer[AuSC::LOOKAHEAD_BUFFER_SIZE], io_playback->pitch_scale.get(), buffer_size);
	if (tag_used_audio_streams && io_playback->stream_playback->is_playing()) {
		io_playback->stream_playback->tag_used_streams();
	}

	if (mixed == buffer_size) {
		for (int i = 0; i < AuSC::LOOKAHEAD_BUFFER_SIZE; i++) {
			io_playback->lookahead[i] = buffer[buffer_size + i];
		}
		return;
	}

	// The stream ran out. 0.94 to the 64th is about 0.02, which all but hides the pop.
	static_assert(AuSC::LOOKAHEAD_BUFFER_SIZE == 64, "Choose a new fade step for this lookahead size.");
	const float fade_step = 0.94;
	float fade = 1;
	for (unsigned int i = mixed; i < buffer_size; i++) {
		fade *= fade_step;
		buffer[i] *= fade;
	}
	io_playback->state.store(AudioStreamPlaybackListNode::AWAITING_DELETION);
}

static AudioFrame _lerp_volume(const AudioFrame &in_from, const AudioFrame &in_to, float in_weight) {
	return in_to * in_weight + (1 - in_weight) * in_from;
}

// Adds the mix buffer into a bus channel. The volume ramps across the block to avoid clicks.
void AudioSystem::_mix_ramped(AudioFrame *io_out, const VolumeRamp &in_ramp, AudioStreamPlaybackListNode *io_playback, int in_channel) {
	const AudioFrame *source = mix_buffer.ptr();
	const float highshelf_gain = io_playback->highshelf_gain.get();

	if (highshelf_gain == 0) {
		for (unsigned int i = 0; i < buffer_size; i++) {
			io_out[i] += _lerp_volume(in_ramp.from, in_ramp.to, (float)i / buffer_size) * source[i];
		}
		return;
	}

	// 3D players muffle distant sounds with a high shelf.
	AudioFilterSW filter;
	filter.set_mode(AudioFilterSW::HIGHSHELF);
	filter.set_sampling_rate(get_mix_rate());
	filter.set_cutoff(io_playback->attenuation_filter_cutoff_hz.get());
	filter.set_resonance(1);
	filter.set_stages(1);
	filter.set_gain(highshelf_gain);

	AudioFilterSW::Processor &left = io_playback->filter_process[in_channel * 2];
	AudioFilterSW::Processor &right = io_playback->filter_process[in_channel * 2 + 1];
	// A channel that starts from silence has no history worth keeping.
	const bool is_just_started = in_ramp.from.left == 0 && in_ramp.from.right == 0;
	left.set_filter(&filter, is_just_started);
	left.update_coeffs(buffer_size);
	right.set_filter(&filter, is_just_started);
	right.update_coeffs(buffer_size);

	for (unsigned int i = 0; i < buffer_size; i++) {
		AudioFrame mixed = _lerp_volume(in_ramp.from, in_ramp.to, (float)i / buffer_size) * source[i];
		left.process_one_interp(mixed.left);
		right.process_one_interp(mixed.right);
		io_out[i] += mixed;
	}
}

// Mixes into every bus the playback is assigned to.
void AudioSystem::_mix_to_buses(AudioStreamPlaybackListNode *io_playback, AudioStreamPlaybackBusDetails &io_details, bool in_fading_out) {
	const AudioStreamPlaybackBusDetails &previous = *io_playback->prev_bus_details;
	for (int slot = 0; slot < AuSC::MAX_BUSES_PER_PLAYBACK; slot++) {
		if (!io_details.bus_active[slot]) {
			continue;
		}
		const int bus_index = thread_find_bus_index(io_details.bus[slot]);

		// The volume used last time for this bus, if it was mixed to, is where the ramp starts.
		int previous_slot = -1;
		for (int i = 0; i < AuSC::MAX_BUSES_PER_PLAYBACK; i++) {
			if (previous.bus_active[i] && previous.bus[i] == io_details.bus[slot]) {
				previous_slot = i;
				break;
			}
		}

		for (int channel = 0; channel < channel_count; channel++) {
			AudioFrame *out = thread_get_channel_mix_buffer(bus_index, channel);
			if (in_fading_out) {
				io_details.volume[slot][channel] = AudioFrame(0, 0);
			}
			const AudioFrame volume = io_details.volume[slot][channel];
			// A bus new to this playback starts at full volume, to keep the attack.
			const AudioFrame start = previous_slot != -1 ? previous.volume[previous_slot][channel] : volume;
			_mix_ramped(out, { start, volume }, io_playback, channel);
		}
	}
}

// Ramps down to silence on the buses the playback has just left.
void AudioSystem::_fade_out_dropped_buses(AudioStreamPlaybackListNode *io_playback, const AudioStreamPlaybackBusDetails &in_details) {
	const AudioStreamPlaybackBusDetails &previous = *io_playback->prev_bus_details;
	for (int slot = 0; slot < AuSC::MAX_BUSES_PER_PLAYBACK; slot++) {
		if (!previous.bus_active[slot]) {
			continue;
		}
		const int bus_index = thread_find_bus_index(previous.bus[slot]);

		bool is_still_assigned = false;
		for (int i = 0; i < AuSC::MAX_BUSES_PER_PLAYBACK; i++) {
			is_still_assigned = is_still_assigned || in_details.bus[i] == previous.bus[slot];
		}
		if (is_still_assigned) {
			continue;
		}

		for (int channel = 0; channel < channel_count; channel++) {
			AudioFrame *out = thread_get_channel_mix_buffer(bus_index, channel);
			_mix_ramped(out, { previous.volume[slot][channel], AudioFrame(0, 0) }, io_playback, channel);
		}
	}
}

// Finishes a stop or a pause once its fade has been mixed.
void AudioSystem::_settle_playback_state(AudioStreamPlaybackListNode *io_playback) {
	switch (io_playback->state.load()) {
		case AudioStreamPlaybackListNode::AWAITING_DELETION:
		case AudioStreamPlaybackListNode::FADE_OUT_TO_DELETION:
			_delete_stream_playback_list_node(io_playback);
			break;
		case AudioStreamPlaybackListNode::FADE_OUT_TO_PAUSE:
			io_playback->state.store(AudioStreamPlaybackListNode::PAUSED);
			break;
		case AudioStreamPlaybackListNode::PLAYING:
		case AudioStreamPlaybackListNode::PAUSED:
			break;
	}
}

// False if the playback has no bus details, which ends the whole mix step.
bool AudioSystem::_try_mix_playback(AudioStreamPlaybackListNode *io_playback) {
	const AudioStreamPlaybackListNode::PlaybackState state = io_playback->state.load();
	const bool fading_out = state == AudioStreamPlaybackListNode::FADE_OUT_TO_DELETION || state == AudioStreamPlaybackListNode::FADE_OUT_TO_PAUSE;

	_read_stream(io_playback);

	const AudioStreamPlaybackBusDetails *shared_details = io_playback->bus_details.load();
	RETURN_VALUE_IF(!shared_details, false);
	// A copy, so other threads can swap in new details while this mixes.
	AudioStreamPlaybackBusDetails details = *shared_details;

	_mix_to_buses(io_playback, details, fading_out);
	_fade_out_dropped_buses(io_playback, details);
	// The next step ramps from the volumes used here.
	*io_playback->prev_bus_details = details;

	_settle_playback_state(io_playback);
	return true;
}

void AudioSystem::_silence_unused_channels(Bus *io_bus) {
	for (int k = 0; k < io_bus->channels.size(); k++) {
		if (!io_bus->channels[k].active || io_bus->channels[k].used) {
			continue;
		}
		// Still active, but nothing was written to it this time.
		AudioFrame *buffer = io_bus->channels.write[k].buffer.ptrw();
		for (uint32_t j = 0; j < buffer_size; j++) {
			buffer[j] = AudioFrame(0, 0);
		}
	}
}

void AudioSystem::_process_effects(Bus *io_bus) {
	for (int j = 0; j < io_bus->effects.size(); j++) {
		if (!io_bus->effects[j].enabled) {
			continue;
		}
#ifdef DEBUG_ENABLED
		const uint64_t start_usec = OS::get_singleton()->get_ticks_usec();
#endif
		// An idle channel is still processed when the effect asks for silence, to play out its tail.
		for (int k = 0; k < io_bus->channels.size(); k++) {
			if (io_bus->channels[k].active || io_bus->channels[k].effect_instances[j]->process_silence()) {
				io_bus->channels.write[k].effect_instances.write[j]->process(io_bus->channels[k].buffer.ptr(), temp_buffer.write[k].ptrw(), buffer_size);
			}
		}
		// The output becomes the channel's buffer.
		for (int k = 0; k < io_bus->channels.size(); k++) {
			if (io_bus->channels[k].active || io_bus->channels[k].effect_instances[j]->process_silence()) {
				SWAP(io_bus->channels.write[k].buffer, temp_buffer.write[k]);
			}
		}
#ifdef DEBUG_ENABLED
		io_bus->effects.write[j].prof_time += OS::get_singleton()->get_ticks_usec() - start_usec;
#endif
	}
}

// Applies the bus volume to one channel, meters it and adds it to the send target.
void AudioSystem::_apply_bus_volume(Bus *io_bus, int in_channel, float in_volume, const Bus *in_send) {
	Bus::Channel &channel = io_bus->channels.write[in_channel];
	if (!channel.active) {
		channel.peak_volume = AudioFrame(AuSC::AUDIO_MIN_PEAK_DB, AuSC::AUDIO_MIN_PEAK_DB);
		return;
	}

	AudioFrame *buffer = channel.buffer.ptrw();
	const AudioFrame peak = _apply_volume_and_get_peak(buffer, buffer_size, in_volume);
	channel.peak_volume = AudioFrame(Math::linear_to_db(peak.left + AuSC::AUDIO_PEAK_OFFSET), Math::linear_to_db(peak.right + AuSC::AUDIO_PEAK_OFFSET));

	// A channel nothing played into, such as an effect tail, switches off once it stays quiet.
	if (!channel.used) {
		if (MAX(peak.right, peak.left) > Math::db_to_linear(channel_disable_threshold_db)) {
			channel.last_mix_with_audio = mix_frames;
		} else if (mix_frames - channel.last_mix_with_audio > channel_disable_frames) {
			channel.active = false;
			return;
		}
	}

	if (in_send) {
		AudioFrame *target = thread_get_channel_mix_buffer(in_send->index_cache, in_channel);
		for (uint32_t j = 0; j < buffer_size; j++) {
			target[j] += buffer[j];
		}
	}
}

void AudioSystem::_finish_bus(Bus *io_bus, bool in_solo_mode) {
	_silence_unused_channels(io_bus);
	if (!io_bus->bypass) {
		_process_effects(io_bus);
	}

	const Bus *send = _get_send_target(io_bus);
	// While any bus is soloed, solo alone decides what is heard.
	const bool silenced = in_solo_mode ? !io_bus->soloed : io_bus->mute;
	const float volume = silenced ? 0.0f : Math::db_to_linear(io_bus->volume_db);
	for (int k = 0; k < io_bus->channels.size(); k++) {
		_apply_bus_volume(io_bus, k, volume, send);
	}
}

// Mixes one block: streams into their buses, then each bus through its effects into its send.
void AudioSystem::_mix_step() {
	const bool solo_mode = _mark_soloed_buses();

	// For sources that write to the buses themselves, such as video players.
	for (CallbackItem *item : mix_callback_list) {
		item->callback(item->userdata);
	}

	for (AudioStreamPlaybackListNode *playback : playback_list) {
		// Samples are mixed by the driver.
		if (playback->state.load() == AudioStreamPlaybackListNode::PAUSED || playback->stream_playback->get_is_sample()) {
			continue;
		}
		if (!_try_mix_playback(playback)) {
			return;
		}
	}

	// Sends point to earlier buses, so going backwards finishes a bus after all that feed it.
	for (int i = buses.size() - 1; i >= 0; i--) {
		_finish_bus(buses[i], solo_mode);
	}

	mix_frames += buffer_size;
	to_mix = buffer_size;
}

AudioSystem::AudioStreamPlaybackListNode *AudioSystem::_find_playback_list_node(Ref<AudioStreamPlayback> in_playback) {
	for (AudioStreamPlaybackListNode *node : playback_list) {
		if (node->stream_playback == in_playback) {
			return node;
		}
	}
	return nullptr;
}

void AudioSystem::_delete_stream_playback(Ref<AudioStreamPlayback> in_playback) {
	RETURN_IF(in_playback.is_null());
	AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (node) {
		_delete_stream_playback_list_node(node);
	}
}

void AudioSystem::_set_output_driver_sleep(bool in_enable) {
	AudioDriver *driver = AudioDriver::get_singleton();
	if (!driver || !driver->can_output_device_sleep() || output_driver_sleeping == in_enable) {
		return;
	}
	if (driver->set_output_device_sleep(in_enable)) {
		output_driver_sleeping = in_enable;
	}
}

void AudioSystem::_delete_stream_playback_list_node(AudioStreamPlaybackListNode *in_node_arg) {
	// Both threads can get here. Only the first one counts.
	if (!in_node_arg->removed_from_playback_list.set_if_clear()) {
		return;
	}

	if (playback_stream_count.postdecrement() <= 0) {
		playback_stream_count.set(0);
		PRINT_ERROR("AudioSystem playback stream counter underflowed.");
	}

	// The node is freed later on the main thread, because freeing is not realtime safe.
	playback_list.erase(in_node_arg, [](AudioStreamPlaybackListNode *p_node) {
		delete p_node->prev_bus_details;
		delete p_node->bus_details.load();
		p_node->stream_playback.unref();
		delete p_node;
	});
}

bool AudioSystem::thread_has_channel_mix_buffer(int in_bus, int in_buffer_arg) const {
	return in_bus >= 0 && in_bus < buses.size() && in_buffer_arg >= 0 && in_buffer_arg < buses[in_bus]->channels.size();
}

AudioFrame *AudioSystem::thread_get_channel_mix_buffer(int in_bus, int in_buffer_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), nullptr);
	RETURN_VALUE_IF_BAD_INDEX(in_buffer_arg, buses[in_bus]->channels.size(), nullptr);

	Bus::Channel &channel = buses.write[in_bus]->channels.write[in_buffer_arg];
	AudioFrame *data = channel.buffer.ptrw();

	// The first writer of a mix clears what the last mix left.
	if (!channel.used) {
		channel.used = true;
		channel.active = true;
		channel.last_mix_with_audio = mix_frames;
		for (uint32_t i = 0; i < buffer_size; i++) {
			data[i] = AudioFrame(0, 0);
		}
	}
	return data;
}

int AudioSystem::thread_get_mix_buffer_size() const {
	return buffer_size;
}

int AudioSystem::thread_find_bus_index(const StringName &in_name_arg) {
	return bus_map.has(in_name_arg) ? bus_map[in_name_arg]->index_cache : 0;
}

#ifdef DEBUG_ENABLED
void AudioSystem::set_debug_mute(bool in_mute) {
	debug_mute = in_mute;
}

bool AudioSystem::get_debug_mute() const {
	return debug_mute;
}
#endif // DEBUG_ENABLED

void AudioSystem::_allocate_channels(Bus *io_bus) const {
	io_bus->channels.resize(channel_count);
	for (int j = 0; j < channel_count; j++) {
		io_bus->channels.write[j].buffer.resize(buffer_size);
	}
}

AudioSystem::Bus *AudioSystem::_create_bus() const {
	Bus *bus = heap_new(Bus);
	_allocate_channels(bus);
	return bus;
}

// The name itself if the first in_bus_count buses leave it free, else the name with a number.
String AudioSystem::_get_unused_bus_name(const String &in_name_arg, int in_bus_count) const {
	String candidate = in_name_arg;
	int number = 1;
	int i = 0;
	while (i < in_bus_count) {
		if (buses[i]->name != candidate) {
			i++;
			continue;
		}
		number++;
		candidate = in_name_arg + " " + itos(number);
		i = 0;
	}
	return candidate;
}

void AudioSystem::set_bus_count(int in_count) {
	RETURN_IF(in_count < 1);
	RETURN_IF_BAD_INDEX(in_count, 256);
	_mark_edited();

	lock();
	const int previous_count = buses.size();
	for (int i = in_count; i < previous_count; i++) {
		bus_map.erase(buses[i]->name);
		heap_delete(buses[i]);
	}
	buses.resize(in_count);

	for (int i = previous_count; i < in_count; i++) {
		Bus *bus = _create_bus();
		bus->name = _get_unused_bus_name("New Bus", i);
		if (i > 0) {
			bus->send = SCENE_NAME(Master);
		}
		buses.write[i] = bus;
		bus_map[bus->name] = bus;
	}
	unlock();

	AudioDriver::get_singleton()->set_sample_bus_count(in_count);
	emit_signal(CACHED_NAME("bus_layout_changed"));
}

void AudioSystem::remove_bus(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, buses.size());
	RETURN_IF(in_index == 0);
	_mark_edited();

	lock();
	bus_map.erase(buses[in_index]->name);
	heap_delete(buses[in_index]);
	buses.remove_at(in_index);
	unlock();

	AudioDriver::get_singleton()->remove_sample_bus(in_index);
	emit_signal(CACHED_NAME("bus_layout_changed"));
}

void AudioSystem::add_bus(int in_at_pos) {
	_mark_edited();

	// Nothing goes ahead of the master bus. -1 adds at the end.
	if (in_at_pos >= buses.size()) {
		in_at_pos = -1;
	} else if (in_at_pos == 0) {
		in_at_pos = buses.size() > 1 ? 1 : -1;
	}

	Bus *bus = _create_bus();
	bus->name = _get_unused_bus_name("New Bus", buses.size());
	bus_map[bus->name] = bus;

	if (in_at_pos == -1) {
		in_at_pos = buses.size();
		buses.push_back(bus);
	} else {
		buses.insert(in_at_pos, bus);
	}

	AudioDriver::get_singleton()->add_sample_bus(in_at_pos);
	emit_signal(CACHED_NAME("bus_layout_changed"));
}

void AudioSystem::move_bus(int in_bus, int in_to_pos) {
	RETURN_IF(in_bus < 1 || in_bus >= buses.size());
	RETURN_IF(in_to_pos != -1 && (in_to_pos < 1 || in_to_pos > buses.size()));
	_mark_edited();

	if (in_bus == in_to_pos) {
		return;
	}

	Bus *bus = buses[in_bus];
	buses.remove_at(in_bus);
	if (in_to_pos == -1) {
		buses.push_back(bus);
	} else {
		// Positions after the old one shifted down when it was removed.
		buses.insert(in_to_pos < in_bus ? in_to_pos : in_to_pos - 1, bus);
	}

	AudioDriver::get_singleton()->move_sample_bus(in_bus, in_to_pos);
	emit_signal(CACHED_NAME("bus_layout_changed"));
}

int AudioSystem::get_bus_count() const {
	return buses.size();
}

void AudioSystem::set_bus_name(int in_bus, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	// The first bus is always "Master".
	if (in_bus == 0 && in_name_arg != "Master") {
		return;
	}
	_mark_edited();

	lock();
	const StringName old_name = buses[in_bus]->name;
	if (old_name == in_name_arg) {
		unlock();
		return;
	}
	const String new_name = _get_unused_bus_name(in_name_arg, buses.size());
	bus_map.erase(old_name);
	buses[in_bus]->name = new_name;
	bus_map[new_name] = buses[in_bus];
	unlock();

	emit_signal(CACHED_NAME("bus_renamed"), in_bus, old_name, new_name);
}

String AudioSystem::get_bus_name(int in_bus) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), String());
	return buses[in_bus]->name;
}

int AudioSystem::get_bus_index(const StringName &in_bus_name) const {
	for (int i = 0; i < buses.size(); ++i) {
		if (buses[i]->name == in_bus_name) {
			return i;
		}
	}
	return -1;
}

void AudioSystem::set_bus_volume_db(int in_bus, float in_volume_db) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	_mark_edited();
	buses[in_bus]->volume_db = in_volume_db;
	AudioDriver::get_singleton()->set_sample_bus_volume_db(in_bus, in_volume_db);
}

float AudioSystem::get_bus_volume_db(int in_bus) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), 0);
	return buses[in_bus]->volume_db;
}

void AudioSystem::set_bus_volume_linear(int in_bus, float in_volume_linear) {
	set_bus_volume_db(in_bus, Math::linear_to_db(in_volume_linear));
}

float AudioSystem::get_bus_volume_linear(int in_bus) const {
	return Math::db_to_linear(get_bus_volume_db(in_bus));
}

int AudioSystem::get_bus_channels(int in_bus) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), 0);
	return buses[in_bus]->channels.size();
}

void AudioSystem::set_bus_send(int in_bus, const StringName &in_send) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	_mark_edited();
	buses[in_bus]->send = in_send;
	AudioDriver::get_singleton()->set_sample_bus_send(in_bus, in_send);
}

StringName AudioSystem::get_bus_send(int in_bus) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), StringName());
	return buses[in_bus]->send;
}

void AudioSystem::set_bus_solo(int in_bus, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	_mark_edited();
	buses[in_bus]->solo = in_enable;
	AudioDriver::get_singleton()->set_sample_bus_solo(in_bus, in_enable);
}

bool AudioSystem::is_bus_solo(int in_bus) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), false);
	return buses[in_bus]->solo;
}

void AudioSystem::set_bus_mute(int in_bus, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	_mark_edited();
	buses[in_bus]->mute = in_enable;
	AudioDriver::get_singleton()->set_sample_bus_mute(in_bus, in_enable);
}

bool AudioSystem::is_bus_mute(int in_bus) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), false);
	return buses[in_bus]->mute;
}

void AudioSystem::set_bus_bypass_effects(int in_bus, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	_mark_edited();
	buses[in_bus]->bypass = in_enable;
}

bool AudioSystem::is_bus_bypassing_effects(int in_bus) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), false);
	return buses[in_bus]->bypass;
}

// Every channel gets its own instance of each effect, so their states stay apart.
void AudioSystem::_update_bus_effects(int in_bus) {
	Bus *bus = buses[in_bus];
	for (int i = 0; i < bus->channels.size(); i++) {
		Vector<Ref<AudioEffectInstance>> &instances = bus->channels.write[i].effect_instances;
		instances.resize(bus->effects.size());
		for (int j = 0; j < bus->effects.size(); j++) {
			Ref<AudioEffectInstance> instance = bus->effects.write[j].effect->instantiate();
			// A compressor's side chain reads the matching channel.
			AudioEffectCompressorInstance *compressor = Object::cast_to<AudioEffectCompressorInstance>(*instance);
			if (compressor) {
				compressor->set_current_channel(i);
			}
			instances.write[j] = instance;
		}
	}
}

void AudioSystem::add_bus_effect(int in_bus, const Ref<AudioEffect> &in_effect, int in_at_pos) {
	RETURN_IF(in_effect.is_null());
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	_mark_edited();

	lock();
	Bus::Effect added;
	added.effect = in_effect;
	added.enabled = true;
	Vector<Bus::Effect> &effects = buses[in_bus]->effects;
	if (in_at_pos >= effects.size() || in_at_pos < 0) {
		effects.push_back(added);
	} else {
		effects.insert(in_at_pos, added);
	}
	_update_bus_effects(in_bus);
	unlock();
}

void AudioSystem::remove_bus_effect(int in_bus, int in_effect) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	_mark_edited();

	lock();
	buses[in_bus]->effects.remove_at(in_effect);
	_update_bus_effects(in_bus);
	unlock();
}

int AudioSystem::get_bus_effect_count(int in_bus) {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), 0);
	return buses[in_bus]->effects.size();
}

Ref<AudioEffectInstance> AudioSystem::get_bus_effect_instance(int in_bus, int in_effect, int in_channel) {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), Ref<AudioEffectInstance>());
	RETURN_VALUE_IF_BAD_INDEX(in_effect, buses[in_bus]->effects.size(), Ref<AudioEffectInstance>());
	RETURN_VALUE_IF_BAD_INDEX(in_channel, buses[in_bus]->channels.size(), Ref<AudioEffectInstance>());
	return buses[in_bus]->channels[in_channel].effect_instances[in_effect];
}

Ref<AudioEffect> AudioSystem::get_bus_effect(int in_bus, int in_effect) {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), Ref<AudioEffect>());
	RETURN_VALUE_IF_BAD_INDEX(in_effect, buses[in_bus]->effects.size(), Ref<AudioEffect>());
	return buses[in_bus]->effects[in_effect].effect;
}

void AudioSystem::swap_bus_effects(int in_bus, int in_effect, int in_by_effect) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	RETURN_IF_BAD_INDEX(in_effect, buses[in_bus]->effects.size());
	RETURN_IF_BAD_INDEX(in_by_effect, buses[in_bus]->effects.size());
	_mark_edited();

	lock();
	SWAP(buses.write[in_bus]->effects.write[in_effect], buses.write[in_bus]->effects.write[in_by_effect]);
	_update_bus_effects(in_bus);
	unlock();
}

void AudioSystem::set_bus_effect_enabled(int in_bus, int in_effect, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_bus, buses.size());
	RETURN_IF_BAD_INDEX(in_effect, buses[in_bus]->effects.size());
	_mark_edited();
	buses.write[in_bus]->effects.write[in_effect].enabled = in_enabled;
}

bool AudioSystem::is_bus_effect_enabled(int in_bus, int in_effect) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), false);
	RETURN_VALUE_IF_BAD_INDEX(in_effect, buses[in_bus]->effects.size(), false);
	return buses[in_bus]->effects[in_effect].enabled;
}

float AudioSystem::get_bus_peak_volume_left_db(int in_bus, int in_channel) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), 0);
	RETURN_VALUE_IF_BAD_INDEX(in_channel, buses[in_bus]->channels.size(), 0);
	return buses[in_bus]->channels[in_channel].peak_volume.left;
}

float AudioSystem::get_bus_peak_volume_right_db(int in_bus, int in_channel) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), 0);
	RETURN_VALUE_IF_BAD_INDEX(in_channel, buses[in_bus]->channels.size(), 0);
	return buses[in_bus]->channels[in_channel].peak_volume.right;
}

bool AudioSystem::is_bus_channel_active(int in_bus, int in_channel) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bus, buses.size(), false);
	RETURN_VALUE_IF_BAD_INDEX(in_channel, buses[in_bus]->channels.size(), false);
	return buses[in_bus]->channels[in_channel].active;
}

void AudioSystem::set_playback_speed_scale(float in_scale) {
	RETURN_IF(in_scale <= 0);
	playback_speed_scale = in_scale;
}

float AudioSystem::get_playback_speed_scale() const {
	return playback_speed_scale;
}

// Null if a volume list does not have one entry for each channel a bus can have.
AudioSystem::AudioStreamPlaybackBusDetails *AudioSystem::_try_create_bus_details(const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes) {
	// SafeList frees these with delete, so they are made with new.
	AudioStreamPlaybackBusDetails *details = new AudioStreamPlaybackBusDetails();
	int slot = 0;
	for (const KeyValue<StringName, Vector<AudioFrame>> &pair : in_bus_volumes) {
		if (slot == AuSC::MAX_BUSES_PER_PLAYBACK) {
			break;
		}
		if (pair.value.size() != AuSC::MAX_CHANNELS_PER_BUS) {
			delete details;
			return nullptr;
		}
		details->bus_active[slot] = true;
		details->bus[slot] = pair.key;
		for (int channel = 0; channel < AuSC::MAX_CHANNELS_PER_BUS; channel++) {
			details->volume[slot][channel] = pair.value[channel];
		}
		slot++;
	}
	return details;
}

void AudioSystem::start_playback_stream(Ref<AudioStreamPlayback> in_playback, const StringName &in_bus, Vector<AudioFrame> in_volume_db_vector, float in_start_time, float in_pitch_scale) {
	RETURN_IF(in_playback.is_null());

	HashMap<StringName, Vector<AudioFrame>> bus_volumes;
	bus_volumes[in_bus] = in_volume_db_vector;
	start_playback_stream(in_playback, bus_volumes, in_start_time, in_pitch_scale);
}

void AudioSystem::start_playback_stream(Ref<AudioStreamPlayback> in_playback, const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes, float in_start_time, float in_pitch_scale, float in_highshelf_gain, float in_attenuation_cutoff_hz) {
	RETURN_IF(in_playback.is_null());

	AudioStreamPlaybackListNode *node = new AudioStreamPlaybackListNode();
	node->stream_playback = in_playback;
	node->stream_playback->start(in_start_time);

	AudioStreamPlaybackBusDetails *details = _try_create_bus_details(in_bus_volumes);
	if (!details) {
		delete node;
		RETURN_AFTER_ERROR();
	}

	node->bus_details.store(details);
	node->prev_bus_details = new AudioStreamPlaybackBusDetails();
	node->pitch_scale.set(in_pitch_scale);
	node->highshelf_gain.set(in_highshelf_gain);
	node->attenuation_filter_cutoff_hz.set(in_attenuation_cutoff_hz);
	for (AudioFrame &frame : node->lookahead) {
		frame = AudioFrame(0, 0);
	}
	node->state.store(AudioStreamPlaybackListNode::PLAYING);

	// The mix thread sees the node from here on, so it is complete before this.
	playback_list.insert(node);
	playback_stream_count.increment();
	playback_stream_idle_since_msec = 0;
	_set_output_driver_sleep(false);
}

void AudioSystem::stop_playback_stream(Ref<AudioStreamPlayback> in_playback) {
	RETURN_IF(in_playback.is_null());

	if (in_playback->get_is_sample()) {
		if (in_playback->get_sample_playback().is_valid()) {
			stop_sample_playback(in_playback->get_sample_playback());
		} else {
			_delete_stream_playback(in_playback);
		}
		return;
	}

	if (!in_playback->is_playing()) {
		in_playback->stop();
	}

	AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (!node) {
		return;
	}
	// The mix thread fades it out. One that already awaits deletion does not fade again.
	AudioStreamPlaybackListNode::PlaybackState old_state = node->state.load();
	while (old_state != AudioStreamPlaybackListNode::AWAITING_DELETION && !node->state.compare_exchange_strong(old_state, AudioStreamPlaybackListNode::FADE_OUT_TO_DELETION)) {
	}
}

void AudioSystem::set_playback_bus_exclusive(Ref<AudioStreamPlayback> in_playback, const StringName &in_bus, Vector<AudioFrame> in_volumes) {
	RETURN_IF(in_volumes.size() != AuSC::MAX_CHANNELS_PER_BUS);

	HashMap<StringName, Vector<AudioFrame>> bus_volumes;
	bus_volumes[in_bus] = in_volumes;
	set_playback_bus_volumes_linear(in_playback, bus_volumes);
}

void AudioSystem::set_playback_bus_volumes_linear(Ref<AudioStreamPlayback> in_playback, const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes) {
	RETURN_IF(in_bus_volumes.size() > AuSC::MAX_BUSES_PER_PLAYBACK);
	RETURN_IF(in_playback.is_null());

	if (in_playback->get_is_sample() && in_playback->get_sample_playback().is_valid()) {
		AudioDriver::get_singleton()->set_sample_playback_bus_volumes_linear(in_playback->get_sample_playback(), in_bus_volumes);
		return;
	}

	AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (!node) {
		return;
	}
	AudioStreamPlaybackBusDetails *details = _try_create_bus_details(in_bus_volumes);
	if (!details) {
		RETURN_AFTER_ERROR();
	}

	// The mix thread may still be reading the old details, so they are not freed here.
	AudioStreamPlaybackBusDetails *old_details = node->bus_details.load();
	while (!node->bus_details.compare_exchange_strong(old_details, details)) {
	}
	bus_details_graveyard.insert(old_details);
}

void AudioSystem::set_playback_all_bus_volumes_linear(Ref<AudioStreamPlayback> in_playback, Vector<AudioFrame> in_volumes) {
	RETURN_IF(in_playback.is_null());
	RETURN_IF(in_volumes.size() != AuSC::MAX_CHANNELS_PER_BUS);

	AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (!node) {
		return;
	}
	const AudioStreamPlaybackBusDetails *details = node->bus_details.load();
	HashMap<StringName, Vector<AudioFrame>> bus_volumes;
	for (int slot = 0; slot < AuSC::MAX_BUSES_PER_PLAYBACK; slot++) {
		if (details->bus_active[slot]) {
			bus_volumes[details->bus[slot]] = in_volumes;
		}
	}
	set_playback_bus_volumes_linear(in_playback, bus_volumes);
}

void AudioSystem::set_playback_pitch_scale(Ref<AudioStreamPlayback> in_playback, float in_pitch_scale) {
	RETURN_IF(in_playback.is_null());

	if (in_playback->get_is_sample() && in_playback->get_sample_playback().is_valid()) {
		update_sample_playback_pitch_scale(in_playback->get_sample_playback(), in_pitch_scale);
		return;
	}

	AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (node) {
		node->pitch_scale.set(in_pitch_scale);
	}
}

void AudioSystem::set_playback_paused(Ref<AudioStreamPlayback> in_playback, bool in_paused) {
	RETURN_IF(in_playback.is_null());

	AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (!node) {
		return;
	}
	const AudioStreamPlaybackListNode::PlaybackState new_state = in_paused ? AudioStreamPlaybackListNode::FADE_OUT_TO_PAUSE : AudioStreamPlaybackListNode::PLAYING;
	AudioStreamPlaybackListNode::PlaybackState old_state = node->state.load();
	// The mix thread changes the state too, so retry until the change lands on the state checked.
	do {
		const bool is_done = in_paused ? (old_state == AudioStreamPlaybackListNode::PAUSED || old_state == AudioStreamPlaybackListNode::FADE_OUT_TO_PAUSE) : old_state == AudioStreamPlaybackListNode::PLAYING;
		if (is_done) {
			return;
		}
	} while (!node->state.compare_exchange_strong(old_state, new_state));
}

void AudioSystem::set_playback_highshelf_params(Ref<AudioStreamPlayback> in_playback, float in_gain, float in_attenuation_cutoff_hz) {
	RETURN_IF(in_playback.is_null());

	AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (node) {
		node->attenuation_filter_cutoff_hz.set(in_attenuation_cutoff_hz);
		node->highshelf_gain.set(in_gain);
	}
}

bool AudioSystem::is_playback_active(Ref<AudioStreamPlayback> in_playback) {
	RETURN_VALUE_IF(in_playback.is_null(), false);

	if (in_playback->get_is_sample()) {
		return in_playback->get_sample_playback().is_valid() && sample_playback_list.has(in_playback->get_sample_playback());
	}

	const AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	return node && node->state.load() == AudioStreamPlaybackListNode::PLAYING;
}

float AudioSystem::get_playback_position(Ref<AudioStreamPlayback> in_playback) {
	RETURN_VALUE_IF(in_playback.is_null(), 0);

	if (in_playback->get_is_sample() && in_playback->get_sample_playback().is_valid()) {
		return get_sample_playback_position(in_playback->get_sample_playback());
	}

	const AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	return node ? node->stream_playback->get_playback_position() : 0;
}

bool AudioSystem::is_playback_paused(Ref<AudioStreamPlayback> in_playback) {
	RETURN_VALUE_IF(in_playback.is_null(), false);

	const AudioStreamPlaybackListNode *node = _find_playback_list_node(in_playback);
	if (!node) {
		return false;
	}
	const AudioStreamPlaybackListNode::PlaybackState state = node->state.load();
	return state == AudioStreamPlaybackListNode::PAUSED || state == AudioStreamPlaybackListNode::FADE_OUT_TO_PAUSE;
}

uint64_t AudioSystem::get_mix_count() const {
	return mix_count;
}

uint64_t AudioSystem::get_mixed_frames() const {
	return mix_frames;
}

String AudioSystem::get_driver_name() const {
	return AudioDriver::get_singleton()->get_name();
}

void AudioSystem::notify_listener_changed() {
	for (CallbackItem *item : listener_changed_callback_list) {
		item->callback(item->userdata);
	}
}

void AudioSystem::init_channels_and_buffers() {
	channel_count = get_channel_count();
	mix_buffer.resize(buffer_size + AuSC::LOOKAHEAD_BUFFER_SIZE);

	temp_buffer.resize(channel_count);
	for (int i = 0; i < temp_buffer.size(); i++) {
		temp_buffer.write[i].resize(buffer_size);
	}

	for (int i = 0; i < buses.size(); i++) {
		_allocate_channels(buses[i]);
		_update_bus_effects(i);
	}
}

void AudioSystem::init() {
	channel_disable_threshold_db = DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "audio/buses/channel_disable_threshold_db", PROPERTY_HINT_RANGE, "-80,0,0.1,suffix:dB"), -60.0);
	channel_disable_frames = float(DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "audio/buses/channel_disable_time", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater"), 2.0)) * get_mix_rate();
	// Frames per block, about 11 ms at 44100 Hz. A setting for it would have to be a length of
	// time, and the volume ramps would have to stop depending on it.
	buffer_size = 512;

	init_channels_and_buffers();

	mix_count = 0;
	set_bus_count(1);
	set_bus_name(0, "Master");

	if (AudioDriver::get_singleton()) {
		AudioDriver::get_singleton()->start();
		AudioDriver::get_singleton()->set_sample_bus_count(1);
	}

#ifdef TOOLS_ENABLED
	set_edited(false); // Setting up is not an edit the editor should offer to save.
#endif

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "audio/video/video_delay_compensation_ms", PROPERTY_HINT_RANGE, "-1000,1000,1,suffix:ms"), 0);
}

#ifdef DEBUG_ENABLED
// Splits the driver's time into effects, the rest of the mixing, and the driver itself.
void AudioSystem::_report_profile() {
	uint64_t driver_time = AudioDriver::get_singleton()->get_profiling_time();
	uint64_t mix_usec = prof_time.get();
	_subtract_if_greater(driver_time, mix_usec);

	Array values;
	_for_each_running_effect(buses, [&](const Bus *in_bus, int in_effect) {
		const Bus::Effect &effect = in_bus->effects[in_effect];
		values.push_back(String(in_bus->name) + effect.effect->get_name());
		values.push_back(USEC_TO_SEC(effect.prof_time));
		_subtract_if_greater(driver_time, effect.prof_time);
		_subtract_if_greater(mix_usec, effect.prof_time);
	});
	values.push_back("audio_system");
	values.push_back(USEC_TO_SEC(mix_usec));
	values.push_back("audio_driver");
	values.push_back(USEC_TO_SEC(driver_time));
	values.push_front("audio_thread");
	EngineDebugger::profiler_add_frame_data("servers", values);
}

void AudioSystem::_reset_profile() {
	_for_each_running_effect(buses, [](Bus *io_bus, int in_effect) {
		io_bus->effects.write[in_effect].prof_time = 0;
	});
	AudioDriver::get_singleton()->reset_profiling_time();
	prof_time.set(0);
}
#endif // DEBUG_ENABLED

// Lets the output device sleep once nothing has played for a while.
void AudioSystem::_update_output_sleep() {
	bool any_callback_playing = false;
	for (CallbackItem *item : mix_callback_list) {
		any_callback_playing = any_callback_playing || item->is_playing;
	}

	if (!AudioDriver::get_singleton()->can_output_device_sleep()) {
		return;
	}
	if (playback_stream_count.get() != 0 || any_callback_playing) {
		playback_stream_idle_since_msec = 0;
		_set_output_driver_sleep(false);
		return;
	}

	const uint64_t now_msec = OS::get_singleton()->get_ticks_msec();
	if (playback_stream_idle_since_msec == 0) {
		playback_stream_idle_since_msec = now_msec;
	} else if (now_msec - playback_stream_idle_since_msec >= AUDIO_DRIVER_SLEEP_DELAY_MSEC) {
		_set_output_driver_sleep(true);
	}
}

void AudioSystem::update() {
#ifdef DEBUG_ENABLED
	if (EngineDebugger::is_profiling(CACHED_NAME("servers"))) {
		_report_profile();
	}
	_reset_profile();
#endif

	for (CallbackItem *item : update_callback_list) {
		item->callback(item->userdata);
	}
	_update_output_sleep();
	_cleanup_lists();
}

// Old bus details wait one update in each graveyard list before they are freed, so the mix
// thread has finished reading them.
void AudioSystem::_cleanup_lists() {
	mix_callback_list.maybe_cleanup();
	update_callback_list.maybe_cleanup();
	listener_changed_callback_list.maybe_cleanup();
	playback_list.maybe_cleanup();

	for (AudioStreamPlaybackBusDetails *details : bus_details_graveyard_frame_old) {
		bus_details_graveyard_frame_old.erase(details, [](AudioStreamPlaybackBusDetails *p_details) { delete p_details; });
	}
	for (AudioStreamPlaybackBusDetails *details : bus_details_graveyard) {
		bus_details_graveyard_frame_old.insert(details);
		bus_details_graveyard.erase(details);
	}
	bus_details_graveyard.maybe_cleanup();
	bus_details_graveyard_frame_old.maybe_cleanup();
}

void AudioSystem::load_default_bus_layout() {
	const String path = GET_PROJECT_SETTING("audio/buses/default_bus_layout");
	if (!ResourceLoader::exists(path)) {
		return;
	}
	const Ref<AudioBusLayout> layout = ResourceLoader::load(path);
	if (layout.is_valid()) {
		set_bus_layout(layout);
	}
}

void AudioSystem::finish() {
	for (int i = 0; i < AudioDriverManager::get_driver_count(); i++) {
		AudioDriverManager::get_driver(i)->finish();
	}
	for (int i = 0; i < buses.size(); i++) {
		heap_delete(buses[i]);
	}
	buses.clear();
}

void AudioSystem::lock() {
	AudioDriver::get_singleton()->lock();
}

void AudioSystem::unlock() {
	AudioDriver::get_singleton()->unlock();
}

AuSE::SpeakerMode AudioSystem::get_speaker_mode() const {
	return (AuSE::SpeakerMode)AudioDriver::get_singleton()->get_speaker_mode();
}

float AudioSystem::get_mix_rate() const {
	return AudioDriver::get_singleton()->get_mix_rate();
}

float AudioSystem::get_input_mix_rate() const {
	return AudioDriver::get_singleton()->get_input_mix_rate();
}

float AudioSystem::read_output_peak_db() const {
	return 0;
}

AudioSystem *AudioSystem::get_singleton() {
	return singleton;
}

double AudioSystem::get_output_latency() const {
	return AudioDriver::get_singleton()->get_latency();
}

double AudioSystem::get_time_to_next_mix() const {
	return AudioDriver::get_singleton()->get_time_to_next_mix();
}

double AudioSystem::get_time_since_last_mix() const {
	return AudioDriver::get_singleton()->get_time_since_last_mix();
}

AudioSystem *AudioSystem::singleton = nullptr;

void AudioSystem::add_update_callback(AudioCallback in_callback, void *in_userdata) {
	_insert_callback(update_callback_list, in_callback, in_userdata);
}

void AudioSystem::remove_update_callback(AudioCallback in_callback, void *in_userdata) {
	_erase_callback(update_callback_list, in_callback, in_userdata);
}

void AudioSystem::add_mix_callback(AudioCallback in_callback, void *in_userdata) {
	_insert_callback(mix_callback_list, in_callback, in_userdata);
}

void AudioSystem::set_mix_callback_state(AudioCallback in_callback, void *in_userdata, bool in_is_playing) {
	for (CallbackItem *item : mix_callback_list) {
		if (item->callback == in_callback && item->userdata == in_userdata) {
			item->is_playing = in_is_playing;
		}
	}
}

void AudioSystem::remove_mix_callback(AudioCallback in_callback, void *in_userdata) {
	_erase_callback(mix_callback_list, in_callback, in_userdata);
}

void AudioSystem::add_listener_changed_callback(AudioCallback in_callback, void *in_userdata) {
	_insert_callback(listener_changed_callback_list, in_callback, in_userdata);
}

void AudioSystem::remove_listener_changed_callback(AudioCallback in_callback, void *in_userdata) {
	_erase_callback(listener_changed_callback_list, in_callback, in_userdata);
}

void AudioSystem::set_bus_layout(const Ref<AudioBusLayout> &in_bus_layout) {
	RETURN_IF(in_bus_layout.is_null() || in_bus_layout->buses.is_empty());

	lock();
	for (int i = 0; i < buses.size(); i++) {
		heap_delete(buses[i]);
	}
	buses.resize(in_bus_layout->buses.size());
	bus_map.clear();

	AudioDriver *driver = AudioDriver::get_singleton();
	driver->set_sample_bus_count(buses.size());

	for (int i = 0; i < in_bus_layout->buses.size(); i++) {
		const auto &saved = in_bus_layout->buses[i];
		Bus *bus = _create_bus();
		if (i == 0) {
			bus->name = SCENE_NAME(Master);
		} else {
			bus->name = saved.name;
			bus->send = saved.send;
			driver->set_sample_bus_send(i, bus->send);
		}
		bus->solo = saved.solo;
		bus->mute = saved.mute;
		bus->bypass = saved.bypass;
		bus->volume_db = saved.volume_db;
		driver->set_sample_bus_solo(i, bus->solo);
		driver->set_sample_bus_mute(i, bus->mute);
		driver->set_sample_bus_volume_db(i, bus->volume_db);

		// An effect whose class is gone loads as null, and is left out.
		for (int j = 0; j < saved.effects.size(); j++) {
			if (saved.effects[j].effect.is_valid()) {
				Bus::Effect effect;
				effect.effect = saved.effects[j].effect;
				effect.enabled = saved.effects[j].enabled;
				bus->effects.push_back(effect);
			}
		}

		bus_map[bus->name] = bus;
		buses.write[i] = bus;
		_update_bus_effects(i);
	}
#ifdef TOOLS_ENABLED
	set_edited(false);
#endif
	unlock();
}

Ref<AudioBusLayout> AudioSystem::generate_bus_layout() const {
	Ref<AudioBusLayout> layout;
	layout.instantiate();
	layout->buses.resize(buses.size());

	for (int i = 0; i < buses.size(); i++) {
		const Bus *bus = buses[i];
		auto &saved = layout->buses.write[i];
		saved.name = bus->name;
		saved.send = bus->send;
		saved.mute = bus->mute;
		saved.solo = bus->solo;
		saved.bypass = bus->bypass;
		saved.volume_db = bus->volume_db;
		for (int j = 0; j < bus->effects.size(); j++) {
			AudioBusLayout::Bus::Effect effect;
			effect.effect = bus->effects[j].effect;
			effect.enabled = bus->effects[j].enabled;
			saved.effects.push_back(effect);
		}
	}
	return layout;
}

PackedStringArray AudioSystem::get_output_device_list() {
	return AudioDriver::get_singleton()->get_output_device_list();
}

String AudioSystem::get_output_device() {
	return AudioDriver::get_singleton()->get_output_device();
}

void AudioSystem::set_output_device(const String &in_name_arg) {
	AudioDriver::get_singleton()->set_output_device(in_name_arg);
}

PackedStringArray AudioSystem::get_input_device_list() {
	return AudioDriver::get_singleton()->get_input_device_list();
}

String AudioSystem::get_input_device() {
	return AudioDriver::get_singleton()->get_input_device();
}

void AudioSystem::set_input_device(const String &in_name_arg) {
	AudioDriver::get_singleton()->set_input_device(in_name_arg);
}

Error AudioSystem::set_input_device_active(bool in_is_active) {
	if (input_device_active == in_is_active) {
		return OK;
	}
	if (!in_is_active) {
		input_device_active = false;
		return AudioDriver::get_singleton()->input_stop();
	}
	if (!GET_PROJECT_SETTING("audio/driver/enable_input")) {
		PRINT_WARNING("You must enable the project setting \"audio/driver/enable_input\" to use audio capture.");
		return FAILED;
	}
	input_buffer_ofs = 0;
	input_device_active = true;
	return AudioDriver::get_singleton()->input_start();
}

// The driver's input buffer is a ring of stereo frames, so both counts are halved.
int AudioSystem::get_input_frames_available() {
	AudioDriver *driver = AudioDriver::get_singleton();
	driver->lock();
	int64_t input_position = driver->get_input_position();
	if (input_position < input_buffer_ofs) {
		input_position += driver->get_input_buffer().size();
	}
	driver->unlock();
	return (int)((input_position - input_buffer_ofs) / 2);
}

int AudioSystem::get_input_buffer_length_frames() {
	AudioDriver *driver = AudioDriver::get_singleton();
	driver->lock();
	const int samples = driver->get_input_buffer().size();
	driver->unlock();
	return samples / 2;
}

PackedVector2Array AudioSystem::get_input_frames(int in_frames) {
	PackedVector2Array frames;
	AudioDriver *driver = AudioDriver::get_singleton();
	driver->lock();
	int input_position = driver->get_input_position();
	const Vector<int32_t> buffer = driver->get_input_buffer();
	if (input_position < input_buffer_ofs) {
		input_position += buffer.size();
	}
	// All of the frames asked for, or none.
	if ((input_buffer_ofs + in_frames * 2 <= input_position) && (in_frames >= 0)) {
		frames.resize(in_frames);
		for (int i = 0; i < in_frames; i++) {
			const float left = _read_input_sample(buffer, input_buffer_ofs);
			const float right = _read_input_sample(buffer, input_buffer_ofs);
			frames.write[i] = Vector2(left, right);
		}
	}
	driver->unlock();
	return frames;
}

void AudioSystem::set_enable_tagging_used_audio_streams(bool in_enable) {
	tag_used_audio_streams = in_enable;
}

#ifdef TOOLS_ENABLED
void AudioSystem::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String function = in_function;
	const bool takes_bus_name = (in_idx_arg == 0 && function == "get_bus_index") || (in_idx_arg == 1 && function == "set_bus_send");
	if (takes_bus_name) {
		for (const Bus *bus : buses) {
			out_options->push_back(String(bus->name).quote());
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

AuSE::PlaybackType AudioSystem::get_default_playback_type() const {
	const int playback_type = GET_PROJECT_SETTING_CACHED(int, "audio/general/default_playback_type");
	RETURN_VALUE_IF_MSG(
			playback_type < 0 || playback_type >= AuSE::PlaybackType::PLAYBACK_TYPE_MAX,
			AuSE::PlaybackType::PLAYBACK_TYPE_STREAM,
			vformat(R"(Project settings value (%s) for "audio/general/default_playback_type" is not supported)", playback_type));

	// The setting counts from streams, without the "default" entry of the enum.
	return playback_type == 1 ? AuSE::PlaybackType::PLAYBACK_TYPE_SAMPLE : AuSE::PlaybackType::PLAYBACK_TYPE_STREAM;
}

bool AudioSystem::is_stream_registered_as_sample(const Ref<AudioStream> &in_stream) {
	RETURN_VALUE_IF_MSG(in_stream.is_null(), false, "Parameter p_stream is null.");
	return AudioDriver::get_singleton()->is_stream_registered_as_sample(in_stream);
}

void AudioSystem::register_stream_as_sample(const Ref<AudioStream> &in_stream) {
	RETURN_IF_MSG(in_stream.is_null(), "Parameter p_stream is null.");
	RETURN_IF_MSG(!(in_stream->can_be_sampled()), "Parameter p_stream cannot be sampled.");
	register_sample(in_stream->generate_sample());
}

void AudioSystem::unregister_stream_as_sample(const Ref<AudioStream> &in_stream) {
	RETURN_IF_MSG(in_stream.is_null(), "Parameter p_stream is null.");
	RETURN_IF_MSG(!(in_stream->can_be_sampled()), "Parameter p_stream cannot be sampled.");
	unregister_sample(in_stream->generate_sample());
}

void AudioSystem::register_sample(const Ref<AudioSample> &in_sample) {
	RETURN_IF_MSG(in_sample.is_null(), "Parameter p_sample is null.");
	RETURN_IF_MSG(in_sample->stream.is_null(), "Parameter p_sample->stream is null.");
	RETURN_IF_MSG(!(in_sample->stream->can_be_sampled()), "Parameter p_stream cannot be sampled.");
	AudioDriver::get_singleton()->register_sample(in_sample);
}

void AudioSystem::unregister_sample(const Ref<AudioSample> &in_sample) {
	RETURN_IF_MSG(in_sample.is_null(), "Parameter p_sample is null.");
	RETURN_IF_MSG(in_sample->stream.is_null(), "Parameter p_sample->stream is null.");
	AudioDriver::get_singleton()->unregister_sample(in_sample);
}

void AudioSystem::start_sample_playback(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	AudioDriver::get_singleton()->start_sample_playback(in_playback);
	sample_playback_list.ordered_insert(in_playback);
}

void AudioSystem::stop_sample_playback(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	if (!sample_playback_list.has(in_playback)) {
		return;
	}
	sample_playback_list.erase(in_playback);
	AudioDriver::get_singleton()->stop_sample_playback(in_playback);
	in_playback->stream_playback->set_sample_playback(nullptr);
	stop_playback_stream(in_playback->stream_playback);
}

void AudioSystem::set_sample_playback_pause(const Ref<AudioSamplePlayback> &in_playback, bool in_paused) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	AudioDriver::get_singleton()->set_sample_playback_pause(in_playback, in_paused);
}

bool AudioSystem::is_sample_playback_active(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_VALUE_IF_MSG(in_playback.is_null(), false, "Parameter p_playback is null.");
	return sample_playback_list.has(in_playback);
}

double AudioSystem::get_sample_playback_position(const Ref<AudioSamplePlayback> &in_playback) {
	RETURN_VALUE_IF_MSG(in_playback.is_null(), 0, "Parameter p_playback is null.");
	return AudioDriver::get_singleton()->get_sample_playback_position(in_playback);
}

void AudioSystem::update_sample_playback_pitch_scale(const Ref<AudioSamplePlayback> &in_playback, float in_pitch_scale) {
	RETURN_IF_MSG(in_playback.is_null(), "Parameter p_playback is null.");
	AudioDriver::get_singleton()->update_sample_playback_pitch_scale(in_playback, in_pitch_scale);
}

void AudioSystem::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_bus_count", "amount"), &AudioSystem::set_bus_count);
	ClassRegistry::bind_method(D_METHOD("get_bus_count"), &AudioSystem::get_bus_count);

	ClassRegistry::bind_method(D_METHOD("remove_bus", "index"), &AudioSystem::remove_bus);
	ClassRegistry::bind_method(D_METHOD("add_bus", "at_position"), &AudioSystem::add_bus, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("move_bus", "index", "to_index"), &AudioSystem::move_bus);

	ClassRegistry::bind_method(D_METHOD("set_bus_name", "bus_idx", "name"), &AudioSystem::set_bus_name);
	ClassRegistry::bind_method(D_METHOD("get_bus_name", "bus_idx"), &AudioSystem::get_bus_name);
	ClassRegistry::bind_method(D_METHOD("get_bus_index", "bus_name"), &AudioSystem::get_bus_index);

	ClassRegistry::bind_method(D_METHOD("get_bus_channels", "bus_idx"), &AudioSystem::get_bus_channels);

	ClassRegistry::bind_method(D_METHOD("set_bus_volume_db", "bus_idx", "volume_db"), &AudioSystem::set_bus_volume_db);
	ClassRegistry::bind_method(D_METHOD("get_bus_volume_db", "bus_idx"), &AudioSystem::get_bus_volume_db);

	ClassRegistry::bind_method(D_METHOD("set_bus_volume_linear", "bus_idx", "volume_linear"), &AudioSystem::set_bus_volume_linear);
	ClassRegistry::bind_method(D_METHOD("get_bus_volume_linear", "bus_idx"), &AudioSystem::get_bus_volume_linear);

	ClassRegistry::bind_method(D_METHOD("set_bus_send", "bus_idx", "send"), &AudioSystem::set_bus_send);
	ClassRegistry::bind_method(D_METHOD("get_bus_send", "bus_idx"), &AudioSystem::get_bus_send);

	ClassRegistry::bind_method(D_METHOD("set_bus_solo", "bus_idx", "enable"), &AudioSystem::set_bus_solo);
	ClassRegistry::bind_method(D_METHOD("is_bus_solo", "bus_idx"), &AudioSystem::is_bus_solo);

	ClassRegistry::bind_method(D_METHOD("set_bus_mute", "bus_idx", "enable"), &AudioSystem::set_bus_mute);
	ClassRegistry::bind_method(D_METHOD("is_bus_mute", "bus_idx"), &AudioSystem::is_bus_mute);

	ClassRegistry::bind_method(D_METHOD("set_bus_bypass_effects", "bus_idx", "enable"), &AudioSystem::set_bus_bypass_effects);
	ClassRegistry::bind_method(D_METHOD("is_bus_bypassing_effects", "bus_idx"), &AudioSystem::is_bus_bypassing_effects);

	ClassRegistry::bind_method(D_METHOD("add_bus_effect", "bus_idx", "effect", "at_position"), &AudioSystem::add_bus_effect, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("remove_bus_effect", "bus_idx", "effect_idx"), &AudioSystem::remove_bus_effect);

	ClassRegistry::bind_method(D_METHOD("get_bus_effect_count", "bus_idx"), &AudioSystem::get_bus_effect_count);
	ClassRegistry::bind_method(D_METHOD("get_bus_effect", "bus_idx", "effect_idx"), &AudioSystem::get_bus_effect);
	ClassRegistry::bind_method(D_METHOD("get_bus_effect_instance", "bus_idx", "effect_idx", "channel"), &AudioSystem::get_bus_effect_instance, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("swap_bus_effects", "bus_idx", "effect_idx", "by_effect_idx"), &AudioSystem::swap_bus_effects);

	ClassRegistry::bind_method(D_METHOD("set_bus_effect_enabled", "bus_idx", "effect_idx", "enabled"), &AudioSystem::set_bus_effect_enabled);
	ClassRegistry::bind_method(D_METHOD("is_bus_effect_enabled", "bus_idx", "effect_idx"), &AudioSystem::is_bus_effect_enabled);

	ClassRegistry::bind_method(D_METHOD("get_bus_peak_volume_left_db", "bus_idx", "channel"), &AudioSystem::get_bus_peak_volume_left_db);
	ClassRegistry::bind_method(D_METHOD("get_bus_peak_volume_right_db", "bus_idx", "channel"), &AudioSystem::get_bus_peak_volume_right_db);

	ClassRegistry::bind_method(D_METHOD("set_playback_speed_scale", "scale"), &AudioSystem::set_playback_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_playback_speed_scale"), &AudioSystem::get_playback_speed_scale);

	ClassRegistry::bind_method(D_METHOD("lock"), &AudioSystem::lock);
	ClassRegistry::bind_method(D_METHOD("unlock"), &AudioSystem::unlock);

	ClassRegistry::bind_method(D_METHOD("get_speaker_mode"), &AudioSystem::get_speaker_mode);
	ClassRegistry::bind_method(D_METHOD("get_mix_rate"), &AudioSystem::get_mix_rate);
	ClassRegistry::bind_method(D_METHOD("get_input_mix_rate"), &AudioSystem::get_input_mix_rate);

	ClassRegistry::bind_method(D_METHOD("get_driver_name"), &AudioSystem::get_driver_name);

	ClassRegistry::bind_method(D_METHOD("get_output_device_list"), &AudioSystem::get_output_device_list);
	ClassRegistry::bind_method(D_METHOD("get_output_device"), &AudioSystem::get_output_device);
	ClassRegistry::bind_method(D_METHOD("set_output_device", "name"), &AudioSystem::set_output_device);

	ClassRegistry::bind_method(D_METHOD("get_time_to_next_mix"), &AudioSystem::get_time_to_next_mix);
	ClassRegistry::bind_method(D_METHOD("get_time_since_last_mix"), &AudioSystem::get_time_since_last_mix);
	ClassRegistry::bind_method(D_METHOD("get_output_latency"), &AudioSystem::get_output_latency);

	ClassRegistry::bind_method(D_METHOD("get_input_device_list"), &AudioSystem::get_input_device_list);
	ClassRegistry::bind_method(D_METHOD("get_input_device"), &AudioSystem::get_input_device);
	ClassRegistry::bind_method(D_METHOD("set_input_device", "name"), &AudioSystem::set_input_device);
	ClassRegistry::bind_method(D_METHOD("set_input_device_active", "active"), &AudioSystem::set_input_device_active);
	ClassRegistry::bind_method(D_METHOD("get_input_frames_available"), &AudioSystem::get_input_frames_available);
	ClassRegistry::bind_method(D_METHOD("get_input_buffer_length_frames"), &AudioSystem::get_input_buffer_length_frames);
	ClassRegistry::bind_method(D_METHOD("get_input_frames", "frames"), &AudioSystem::get_input_frames);

	ClassRegistry::bind_method(D_METHOD("set_bus_layout", "bus_layout"), &AudioSystem::set_bus_layout);
	ClassRegistry::bind_method(D_METHOD("generate_bus_layout"), &AudioSystem::generate_bus_layout);

	ClassRegistry::bind_method(D_METHOD("set_enable_tagging_used_audio_streams", "enable"), &AudioSystem::set_enable_tagging_used_audio_streams);

	ClassRegistry::bind_method(D_METHOD("is_stream_registered_as_sample", "stream"), &AudioSystem::is_stream_registered_as_sample);
	ClassRegistry::bind_method(D_METHOD("register_stream_as_sample", "stream"), &AudioSystem::register_stream_as_sample);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "bus_count"), "set_bus_count", "get_bus_count");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "output_device"), "set_output_device", "get_output_device");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "input_device"), "set_input_device", "get_input_device");
	// The default value may be set to an empty string by the platform-specific audio driver.
	// Override for class reference generation purposes.
	ADD_PROPERTY_DEFAULT("input_device", "Default");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "playback_speed_scale"), "set_playback_speed_scale", "get_playback_speed_scale");

	ADD_SIGNAL(MethodInfo("bus_layout_changed"));
	ADD_SIGNAL(MethodInfo("bus_renamed", PropertyInfo(Variant::INT, "bus_index"), PropertyInfo(Variant::STRING_NAME, "old_name"), PropertyInfo(Variant::STRING_NAME, "new_name")));

	BIND_ENUM_VALUE(AuSE::SPEAKER_MODE_STEREO);
	BIND_ENUM_VALUE(AuSE::SPEAKER_SURROUND_31);
	BIND_ENUM_VALUE(AuSE::SPEAKER_SURROUND_51);
	BIND_ENUM_VALUE(AuSE::SPEAKER_SURROUND_71);

	BIND_ENUM_VALUE(AuSE::PLAYBACK_TYPE_DEFAULT);
	BIND_ENUM_VALUE(AuSE::PLAYBACK_TYPE_STREAM);
	BIND_ENUM_VALUE(AuSE::PLAYBACK_TYPE_SAMPLE);
	BIND_ENUM_VALUE(AuSE::PLAYBACK_TYPE_MAX);
}

AudioSystem::AudioSystem() {
	singleton = this;
}

AudioSystem::~AudioSystem() {
	// Freeing playbacks can call back into the singleton, so it is cleared after them.
	_cleanup_lists();

	singleton = nullptr;
}
