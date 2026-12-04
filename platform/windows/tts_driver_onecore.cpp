/**************************************************************************/
/*  tts_driver_onecore.cpp                                                */

#include "tts_driver_onecore.h"

#include "core/object/callable_mp.h"
#include "systems/display/display_system.h"

static const WCHAR *ROSpeechSynthesizerName = L"Windows.Media.SpeechSynthesis.SpeechSynthesizer";
static const WCHAR *ROMediaPlayerName = L"Windows.Media.Playback.MediaPlayer";
static const WCHAR *ROMediaSourceName = L"Windows.Media.Core.MediaSource";
static const WCHAR *ROMediaPlaybackItemName = L"Windows.Media.Playback.MediaPlaybackItem";
static const WCHAR *ROSpeechSynthesisStreamName = L"Windows.Media.SpeechSynthesis.SpeechSynthesisStream";

/**************************************************************************/
/* MediaPlayer events                                                     */
/**************************************************************************/

ORBLIT_GCC_WARNING_PUSH
ORBLIT_GCC_WARNING_IGNORE("-Wnon-virtual-dtor")
ORBLIT_GCC_WARNING_IGNORE("-Wctor-dtor-privacy")
ORBLIT_GCC_WARNING_IGNORE("-Wshadow")
ORBLIT_GCC_WARNING_IGNORE("-Wstrict-aliasing")
ORBLIT_CLANG_WARNING_PUSH
ORBLIT_CLANG_WARNING_IGNORE("-Wnon-virtual-dtor")

class OrblitMediaEndedEventHandler : public ROTypedEventHandler_MediaPlayer_IInspectable {
	TYPED_EVENT_HANDLER_CLASS(OrblitMediaEndedEventHandler, ROTypedEventHandler_MediaPlayer_IInspectable)

	HRESULT STDMETHODCALLTYPE Invoke(ROMediaPlayer *in_sender, IInspectable *in_args) {
		RETURN_VALUE_IF_NULL(TTSDriverOneCore::singleton, E_ABORT);
		TTSDriverOneCore::singleton->_dispose_current(false, false);
		return S_OK;
	}
};

class OrblitMediaFailedEventHandler : public ROTypedEventHandler_MediaPlayer_MediaPlayerFailedEventArgs {
	TYPED_EVENT_HANDLER_CLASS(OrblitMediaFailedEventHandler, ROTypedEventHandler_MediaPlayer_MediaPlayerFailedEventArgs)

	HRESULT STDMETHODCALLTYPE Invoke(ROMediaPlayer *in_sender, ROMediaPlayerFailedEventArgs *in_args) {
		RETURN_VALUE_IF_NULL(TTSDriverOneCore::singleton, E_ABORT);
		TTSDriverOneCore::singleton->_dispose_current(false, true);
		return S_OK;
	}
};

class OrblitMediaMarkerReachedEventHandler : public ROTypedEventHandler_MediaPlayer_PlaybackMediaMarkerReachedEventArgs {
	TYPED_EVENT_HANDLER_CLASS(OrblitMediaMarkerReachedEventHandler, ROTypedEventHandler_MediaPlayer_PlaybackMediaMarkerReachedEventArgs)

	HRESULT STDMETHODCALLTYPE Invoke(ROMediaPlayer *in_sender, ROPlaybackMediaMarkerReachedEventArgs *in_args) {
		RETURN_VALUE_IF_NULL(TTSDriverOneCore::singleton, E_ABORT);

		ComPtr<ROPlaybackMediaMarkerReachedEventArgs> args_marker = in_args;
		ComPtr<ROPlaybackMediaMarker> marker;
		RETURN_VALUE_IF(FAILED(args_marker->get_PlaybackMediaMarker((void **)marker.GetAddressOf())), E_ABORT);

		Ref<HStringWrapper> htext;
		htext.instantiate();
		RETURN_VALUE_IF(FAILED(marker->get_Text((void **)htext->get_ptrw())), E_ABORT);

		String text = htext->get_string();
		TTSDriverOneCore::singleton->offset += text.length() + 1;
		int pos = 0;
		for (int j = 0; j < MIN(TTSDriverOneCore::singleton->offset, TTSDriverOneCore::singleton->string.length()); j++) {
			char16_t c = TTSDriverOneCore::singleton->string[j];
			if ((c & 0xfffffc00) == 0xd800) {
				j++;
			}
			pos++;
		}
		member_callable(TTSDriverOneCore::singleton, &TTSDriverOneCore::_speech_index_mark).call_deferred(TTSDriverOneCore::singleton->id, pos);
		return S_OK;
	}
};

/**************************************************************************/
/* TimedMetadataTrack events                                              */
/**************************************************************************/

class OrblitMediaCueEventHandler : public ROTypedEventHandler_TimedMetadataTrack_MediaCueEventArgs {
	TYPED_EVENT_HANDLER_CLASS(OrblitMediaCueEventHandler, ROTypedEventHandler_TimedMetadataTrack_MediaCueEventArgs)

	HRESULT STDMETHODCALLTYPE Invoke(ROTimedMetadataTrack *in_sender, ROMediaCueEventArgs *in_args) {
		RETURN_VALUE_IF_NULL(TTSDriverOneCore::singleton, E_ABORT);

		ComPtr<ROMediaCueEventArgs> args_cue = in_args;
		ComPtr<ROMediaCue> media_cue;
		RETURN_VALUE_IF(FAILED(args_cue->get_Cue((void **)media_cue.GetAddressOf())), E_ABORT);
		ComPtr<ROSpeechCue> sp_cue;
		RETURN_VALUE_IF(FAILED(media_cue.As(&sp_cue)), E_ABORT);

		ComPtr<IInspectable> start_ref_ii;
		RETURN_VALUE_IF(FAILED(sp_cue->get_StartPositionInInput((void **)start_ref_ii.GetAddressOf())), E_ABORT);
		ComPtr<ROReference_1_Int32> start_ref;
		RETURN_VALUE_IF(FAILED(start_ref_ii.As(&start_ref)), E_ABORT);

		int32_t pos16 = 0;
		RETURN_VALUE_IF(FAILED(start_ref->get_Value(&pos16)), E_ABORT);

		int pos = 0;
		for (int j = 0; j < MIN(pos16, TTSDriverOneCore::singleton->string.length()); j++) {
			char16_t c = TTSDriverOneCore::singleton->string[j];
			if ((c & 0xfffffc00) == 0xd800) {
				j++;
			}
			pos++;
		}
		member_callable(TTSDriverOneCore::singleton, &TTSDriverOneCore::_speech_index_mark).call_deferred(TTSDriverOneCore::singleton->id, pos);
		return S_OK;
	}
};

ORBLIT_GCC_WARNING_POP
ORBLIT_CLANG_WARNING_POP

/**************************************************************************/
/* TTSDriverOneCore                                                       */
/**************************************************************************/

TTSDriverOneCore *TTSDriverOneCore::singleton = nullptr;

void TTSDriverOneCore::_speech_index_mark(int in_msg_id, int in_index_mark) {
	DisplaySystem::get_singleton()->tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_BOUNDARY, in_msg_id, in_index_mark);
}

void TTSDriverOneCore::_speech_cancel(int in_msg_id) {
	DisplaySystem::get_singleton()->tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_CANCELED, in_msg_id);
}

void TTSDriverOneCore::_speech_end(int in_msg_id) {
	DisplaySystem::get_singleton()->tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_ENDED, in_msg_id);
}

void TTSDriverOneCore::_dispose_current(bool in_silent, bool in_canceled) {
	if (media) {
		for (const TrackData &T : tracks) {
			T.track->remove_CueEntered(T.token_c);
		}
		tracks.clear();
		media->remove_MediaFailed(token_f);
		media->remove_MediaEnded(token_e);
		if (token_s) {
			media->remove_PlaybackMediaMarkerReached(token_s);
		}
		media.Reset();
		token_e.reset();
		token_f.reset();
		token_s.reset();

		if (!in_silent) {
			if (in_canceled) {
				member_callable(this, &TTSDriverOneCore::_speech_cancel).call_deferred(id);
			} else {
				member_callable(this, &TTSDriverOneCore::_speech_end).call_deferred(id);
			}
		}
		id = -1;
		string = Char16String();
		playing = false;
		paused = false;
		offset = 0;
	}
}

void TTSDriverOneCore::process_events() {
	if (update_requested && !paused && queue.size() > 0 && !is_speaking()) {
		TTSUtterance &message = queue.front()->get();
		_dispose_current(true);
		playing = true;

		ComPtr<IActivationFactory> synth_fact;
		RETURN_IF(FAILED(WinRTUtils::activation_factory(ROSpeechSynthesizerName, IID_PPV_ARGS(&synth_fact))));

		ComPtr<ROSpeechSynthesizer> synth;
		RETURN_IF(FAILED(synth_fact->ActivateInstance((IInspectable **)synth.GetAddressOf())));

		if (WinRTUtils::is_api_contract_present(L"Windows.Foundation.UniversalApiContract", 4)) {
			ComPtr<ROSpeechSynthesizer2> synth2;
			HRESULT res = synth.As(&synth2);
			if (SUCCEEDED(res)) {
				ComPtr<ROSpeechSynthesizerOptions> opts;
				res = synth2->get_Options((void **)opts.GetAddressOf());
				if (SUCCEEDED(res)) {
					opts->put_IncludeWordBoundaryMetadata(true);
					if (WinRTUtils::is_api_contract_present(L"Windows.Foundation.UniversalApiContract", 5)) {
						ComPtr<ROSpeechSynthesizerOptions2> opts2;
						res = opts.As(&opts2);
						if (SUCCEEDED(res)) {
							opts2->put_AudioVolume(CLAMP((double)message.volume / 100.0, 0.0, 1.0));
							opts2->put_SpeakingRate(CLAMP(message.rate, 0.5, 6.0));
							opts2->put_AudioPitch(CLAMP(message.pitch, 0.0, 2.0));
						}
					}
				}
			}
		}

		ComPtr<ROInstalledVoicesStatic> synth_static;
		RETURN_IF(FAILED(WinRTUtils::activation_factory(ROSpeechSynthesizerName, IID_PPV_ARGS(&synth_static))));

		ComPtr<ROVectorView_IInspectable> voices;
		RETURN_IF(FAILED(synth_static->get_AllVoices((void **)voices.GetAddressOf())));

		uint32_t size = 0;
		RETURN_IF(FAILED(voices->get_Size(&size)));

		for (uint32_t i = 0; i < size; i++) {
			ComPtr<ROVoiceInformation> voice;
			CONTINUE_IF(FAILED(voices->GetAt(i, (IInspectable **)voice.GetAddressOf())));

			Ref<HStringWrapper> vid;
			vid.instantiate();
			CONTINUE_IF(FAILED(voice->get_Id((void **)vid->get_ptrw())));

			if (vid->get_string() == message.voice) {
				synth->put_Voice((void **)voice.Get());
			}
		}

		Ref<HStringWrapper> text;
		text.instantiate();
		text->set_string(message.text);
		string = message.text.utf16();

		ComPtr<ROAsyncOperation> stream_op;
		RETURN_IF(FAILED(synth->SynthesizeTextToStreamAsync(text->get_ptr(), (void **)stream_op.GetAddressOf())));

		ComPtr<ROAsyncInfo> stream_op_info;
		RETURN_IF(FAILED(stream_op.As(&stream_op_info)));

		ROAsyncStatus stream_op_status = ROAsyncStatus::Started;
		while (stream_op_status == ROAsyncStatus::Started) {
			Sleep(1);
			stream_op_info->get_Status((int32_t *)&stream_op_status);
		}
		RETURN_IF_MSG(stream_op_status != ROAsyncStatus::Completed, "AsyncOperation<SpeechSynthesisStream> failed.");

		ComPtr<IInspectable> stream_ii;
		RETURN_IF(FAILED(stream_op->GetResults((void **)stream_ii.GetAddressOf())));
		ComPtr<ROSpeechSynthesisStream> stream;
		RETURN_IF(FAILED(stream_ii.As(&stream)));
		ComPtr<ROContentTypeProvider> stream_ct;
		RETURN_IF(FAILED(stream.As(&stream_ct)));

		ComPtr<IActivationFactory> media_fact;
		RETURN_IF(FAILED(WinRTUtils::activation_factory(ROMediaPlayerName, IID_PPV_ARGS(&media_fact))));

		ComPtr<IInspectable> media_ii;
		RETURN_IF(FAILED(media_fact->ActivateInstance((IInspectable **)media_ii.GetAddressOf())));
		RETURN_IF(FAILED(media_ii.As(&media)));

		OrblitMediaEndedEventHandler *handler_end = new OrblitMediaEndedEventHandler();
		RETURN_IF(FAILED(handler_end->QueryInterface(IID_PPV_ARGS(&handler_e))));
		RETURN_IF(FAILED(media->add_MediaEnded(handler_e.Get(), &token_e)));
		OrblitMediaFailedEventHandler *handler_fail = new OrblitMediaFailedEventHandler();
		RETURN_IF(FAILED(handler_fail->QueryInterface(IID_PPV_ARGS(&handler_f))));
		RETURN_IF(FAILED(media->add_MediaFailed(handler_f.Get(), &token_f)));

		ComPtr<ROMediaSourceStatics> source_static;
		RETURN_IF(FAILED(WinRTUtils::activation_factory(ROMediaSourceName, IID_PPV_ARGS(&source_static))));

		Ref<HStringWrapper> ctype;
		ctype.instantiate();
		RETURN_IF(FAILED(stream_ct->get_ContentType((void **)ctype->get_ptrw())));

		ComPtr<RORandomAccessStream> stream_ra;
		RETURN_IF(FAILED(stream.As(&stream_ra)));

		ComPtr<ROMediaSource> source;
		RETURN_IF(FAILED(source_static->CreateFromStream(stream_ra.Get(), ctype->get_ptr(), (void **)source.GetAddressOf())));

		ComPtr<ROMediaPlayerSource2> player_source;
		RETURN_IF(FAILED(media.As(&player_source)));

		if (WinRTUtils::is_api_contract_present(L"Windows.Foundation.UniversalApiContract", 4) && WinRTUtils::is_type_present(ROMediaPlaybackItemName)) {
			ComPtr<ROMediaPlaybackItemFactory> mitem_fact;
			RETURN_IF(FAILED(WinRTUtils::activation_factory(ROMediaPlaybackItemName, IID_PPV_ARGS(&mitem_fact))));

			ComPtr<ROMediaPlaybackItem> mitem;
			RETURN_IF(FAILED(mitem_fact->Create(source.Get(), (void **)mitem.GetAddressOf())));
			RETURN_IF(FAILED(player_source->put_Source(mitem.Get())));

			ComPtr<IInspectable> list_ii;
			RETURN_IF(FAILED(mitem->get_TimedMetadataTracks((void **)list_ii.GetAddressOf())));
			ComPtr<ROMediaPlaybackTimedMetadataTrackList> list;
			ComPtr<ROVectorView_TimedMetadataTrack> list_items;
			RETURN_IF(FAILED(list_ii.As(&list)));
			RETURN_IF(FAILED(list_ii.As(&list_items)));

			uint32_t list_size = 0;
			RETURN_IF(FAILED(list_items->get_Size(&list_size)));
			for (uint32_t i = 0; i < list_size; i++) {
				ComPtr<ROTimedMetadataTrack> track;
				CONTINUE_IF(FAILED(list_items->GetAt(i, track.GetAddressOf())));

				int32_t track_kind = 0;
				CONTINUE_IF(FAILED(track->get_TimedMetadataKind(&track_kind)));
				if ((ROTimedMetadataKind)track_kind == ROTimedMetadataKind::Speech) {
					ROEventToken token_c;
					ComPtr<ROTypedEventHandler_TimedMetadataTrack_MediaCueEventArgs> handler_c;
					OrblitMediaCueEventHandler *handler_cue = new OrblitMediaCueEventHandler();
					CONTINUE_IF(FAILED(handler_cue->QueryInterface(IID_PPV_ARGS(&handler_c))));
					CONTINUE_IF(FAILED(track->add_CueEntered(handler_c.Get(), &token_c)));
					CONTINUE_IF(FAILED(list->SetPresentationMode(i, (int32_t)RoTimedMetadataTrackPresentationMode::ApplicationPresented)));

					tracks.push_back({ token_c, handler_c, track });
				}
			}
		} else {
			RETURN_IF(FAILED(player_source->put_Source(source.Get())));

			OrblitMediaMarkerReachedEventHandler *handler_marker = new OrblitMediaMarkerReachedEventHandler();
			RETURN_IF(FAILED(handler_marker->QueryInterface(IID_PPV_ARGS(&handler_s))));
			RETURN_IF(FAILED(media->add_PlaybackMediaMarkerReached(handler_s.Get(), &token_s)));
		}

		RETURN_IF(FAILED(media->put_AutoPlay(true)));

		id = message.id;
		update_requested = false;
		paused = false;

		RETURN_IF(FAILED(media->Play()));

		DisplaySystem::get_singleton()->tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_STARTED, message.id);
		queue.pop_front();
	}
}

bool TTSDriverOneCore::is_speaking() const {
	return playing;
}

bool TTSDriverOneCore::is_paused() const {
	return paused;
}

Array TTSDriverOneCore::get_voices() const {
	Array list;

	ComPtr<ROInstalledVoicesStatic> synth_static;
	RETURN_VALUE_IF(FAILED(WinRTUtils::activation_factory(ROSpeechSynthesizerName, IID_PPV_ARGS(&synth_static))), list);

	ComPtr<ROVectorView_IInspectable> voices;
	RETURN_VALUE_IF(FAILED(synth_static->get_AllVoices((void **)voices.GetAddressOf())), list);

	uint32_t size = 0;
	RETURN_VALUE_IF(FAILED(voices->get_Size(&size)), list);

	for (uint32_t i = 0; i < size; i++) {
		ComPtr<ROVoiceInformation> voice;
		CONTINUE_IF(FAILED(voices->GetAt(i, (IInspectable **)voice.GetAddressOf())));

		Ref<HStringWrapper> vname;
		vname.instantiate();
		CONTINUE_IF(FAILED(voice->get_DisplayName((void **)vname->get_ptrw())));

		Ref<HStringWrapper> vid;
		vid.instantiate();
		CONTINUE_IF(FAILED(voice->get_Id((void **)vid->get_ptrw())));

		Ref<HStringWrapper> vlang;
		vlang.instantiate();
		CONTINUE_IF(FAILED(voice->get_Language((void **)vlang->get_ptrw())));

		Dictionary voice_d;
		voice_d["id"] = vid->get_string();
		voice_d["name"] = vname->get_string();
		voice_d["language"] = vlang->get_string().replace_char('-', '_');
		list.push_back(voice_d);
	}
	return list;
}

void TTSDriverOneCore::speak(const String &in_text, const String &in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, bool in_interrupt) {
	if (in_interrupt) {
		stop();
	}

	if (in_text.is_empty()) {
		DisplaySystem::get_singleton()->tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_CANCELED, in_utterance_id);
		return;
	}

	TTSUtterance message;
	message.text = in_text;
	message.voice = in_voice;
	message.volume = CLAMP(in_volume, 0, 100);
	message.pitch = CLAMP(in_pitch, 0.f, 2.f);
	message.rate = CLAMP(in_rate, 0.1f, 10.f);
	message.id = in_utterance_id;
	queue.push_back(message);

	if (is_paused()) {
		resume();
	} else {
		update_requested = true;
	}
}

void TTSDriverOneCore::pause() {
	if (!paused && playing) {
		media->Pause();
		paused = true;
	}
}

void TTSDriverOneCore::resume() {
	if (paused && playing) {
		media->Play();
		paused = false;
	}
}

void TTSDriverOneCore::stop() {
	for (TTSUtterance &message : queue) {
		DisplaySystem::get_singleton()->tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_CANCELED, message.id);
	}
	queue.clear();
	_dispose_current(false, true);
}

bool TTSDriverOneCore::init() {
	if (!WinRTUtils::is_initialized()) {
		print_verbose("Text-to-Speech: Cannot initialize OneCore driver, WinRT API not supported!");
		return false;
	}
	if (!WinRTUtils::is_api_contract_present(L"Windows.Foundation.UniversalApiContract", 1) || !WinRTUtils::is_type_present(ROSpeechSynthesizerName) || !WinRTUtils::is_type_present(ROSpeechSynthesisStreamName) || !WinRTUtils::is_type_present(ROMediaPlayerName)) {
		print_verbose("Text-to-Speech: Cannot initialize OneCore driver, API contract or type not present!");
	}
	ComPtr<ROInstalledVoicesStatic> synth_static;
	if (FAILED(WinRTUtils::activation_factory(ROSpeechSynthesizerName, IID_PPV_ARGS(&synth_static)))) {
		print_verbose("Text-to-Speech: Cannot initialize OneCore driver, interface not supported!");
		return false;
	}

	ComPtr<ROVectorView_IInspectable> voices;
	RETURN_VALUE_IF(FAILED(synth_static->get_AllVoices((void **)voices.GetAddressOf())), false);

	uint32_t size = 0;
	RETURN_VALUE_IF(FAILED(voices->get_Size(&size)), false);
	if (size == 0) {
		print_verbose("Text-to-Speech: Cannot initialize OneCore driver, no voices found!");
		return false;
	}

	print_verbose("Text-to-Speech: OneCore initialized.");
	return true;
}

TTSDriverOneCore::TTSDriverOneCore() {
	singleton = this;
}

TTSDriverOneCore::~TTSDriverOneCore() {
	_dispose_current(false, true);
	singleton = nullptr;
}
