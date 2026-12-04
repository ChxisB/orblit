/**************************************************************************/
/*  webrtc_peer_connection_js.cpp                                         */

#include "webrtc_peer_connection_js.h"

#ifdef WEB_ENABLED

#include "webrtc_data_channel_js.h"

#include <emscripten.h>

void WebRTCPeerConnectionJS::_on_ice_candidate(void *in_obj, const char *in_mid_name, int in_mline_idx, const char *in_candidate) {
	WebRTCPeerConnectionJS *peer = static_cast<WebRTCPeerConnectionJS *>(in_obj);
	peer->emit_signal(CACHED_NAME("ice_candidate_created"), String(in_mid_name), in_mline_idx, String(in_candidate));
}

void WebRTCPeerConnectionJS::_on_session_created(void *in_obj, const char *in_type_arg, const char *in_session_arg) {
	WebRTCPeerConnectionJS *peer = static_cast<WebRTCPeerConnectionJS *>(in_obj);
	peer->emit_signal(CACHED_NAME("session_description_created"), String(in_type_arg), String(in_session_arg));
}

void WebRTCPeerConnectionJS::_on_connection_state_changed(void *in_obj, int in_state_arg) {
	WebRTCPeerConnectionJS *peer = static_cast<WebRTCPeerConnectionJS *>(in_obj);
	peer->_conn_state = (ConnectionState)in_state_arg;
}

void WebRTCPeerConnectionJS::_on_gathering_state_changed(void *in_obj, int in_state_arg) {
	WebRTCPeerConnectionJS *peer = static_cast<WebRTCPeerConnectionJS *>(in_obj);
	peer->_gathering_state = (GatheringState)in_state_arg;
}

void WebRTCPeerConnectionJS::_on_signaling_state_changed(void *in_obj, int in_state_arg) {
	WebRTCPeerConnectionJS *peer = static_cast<WebRTCPeerConnectionJS *>(in_obj);
	peer->_signaling_state = (SignalingState)in_state_arg;
}

void WebRTCPeerConnectionJS::_on_error(void *in_obj) {
	PRINT_ERROR("RTCPeerConnection error!");
}

void WebRTCPeerConnectionJS::_on_data_channel(void *in_obj, int in_id_arg) {
	WebRTCPeerConnectionJS *peer = static_cast<WebRTCPeerConnectionJS *>(in_obj);
	peer->emit_signal(CACHED_NAME("data_channel_received"), Ref<WebRTCDataChannel>(heap_new(WebRTCDataChannelJS(in_id_arg))));
}

void WebRTCPeerConnectionJS::close() {
	orblit_js_rtc_pc_close(_js_id);
	_conn_state = STATE_CLOSED;
}

Error WebRTCPeerConnectionJS::create_offer() {
	RETURN_VALUE_IF(_conn_state != STATE_NEW, FAILED);

	_conn_state = STATE_CONNECTING;
	orblit_js_rtc_pc_offer_create(_js_id, this, &_on_session_created, &_on_error);
	return OK;
}

Error WebRTCPeerConnectionJS::set_local_description(const String &in_type_arg, const String &in_sdp) {
	orblit_js_rtc_pc_local_description_set(_js_id, in_type_arg.utf8().get_data(), in_sdp.utf8().get_data(), this, &_on_error);
	return OK;
}

Error WebRTCPeerConnectionJS::set_remote_description(const String &in_type_arg, const String &in_sdp) {
	if (in_type_arg == "offer") {
		RETURN_VALUE_IF(_conn_state != STATE_NEW, FAILED);
		_conn_state = STATE_CONNECTING;
	}
	orblit_js_rtc_pc_remote_description_set(_js_id, in_type_arg.utf8().get_data(), in_sdp.utf8().get_data(), this, &_on_session_created, &_on_error);
	return OK;
}

Error WebRTCPeerConnectionJS::add_ice_candidate(const String &in_sdp_mid_name, int in_sdp_mline_index_name, const String &in_sdp_name) {
	orblit_js_rtc_pc_ice_candidate_add(_js_id, in_sdp_mid_name.utf8().get_data(), in_sdp_mline_index_name, in_sdp_name.utf8().get_data());
	return OK;
}

Error WebRTCPeerConnectionJS::initialize(const Dictionary &in_config) {
	if (_js_id) {
		orblit_js_rtc_pc_destroy(_js_id);
		_js_id = 0;
	}
	_conn_state = STATE_NEW;

	String config = Variant(in_config).to_json_string();
	_js_id = orblit_js_rtc_pc_create(config.utf8().get_data(), this, &_on_connection_state_changed, &_on_gathering_state_changed, &_on_signaling_state_changed, &_on_ice_candidate, &_on_data_channel);
	return _js_id ? OK : FAILED;
}

Ref<WebRTCDataChannel> WebRTCPeerConnectionJS::create_data_channel(const String &in_channel, const Dictionary &in_channel_config) {
	RETURN_VALUE_IF(_conn_state != STATE_NEW, nullptr);

	String config = Variant(in_channel_config).to_json_string();
	int id = orblit_js_rtc_pc_datachannel_create(_js_id, in_channel.utf8().get_data(), config.utf8().get_data());
	RETURN_VALUE_IF(id == 0, nullptr);
	return heap_new(WebRTCDataChannelJS(id));
}

Error WebRTCPeerConnectionJS::poll() {
	return OK;
}

WebRTCPeerConnection::GatheringState WebRTCPeerConnectionJS::get_gathering_state() const {
	return _gathering_state;
}

WebRTCPeerConnection::SignalingState WebRTCPeerConnectionJS::get_signaling_state() const {
	return _signaling_state;
}

WebRTCPeerConnection::ConnectionState WebRTCPeerConnectionJS::get_connection_state() const {
	return _conn_state;
}

WebRTCPeerConnectionJS::WebRTCPeerConnectionJS() {
	Dictionary config;
	initialize(config);
}

WebRTCPeerConnectionJS::~WebRTCPeerConnectionJS() {
	close();
	if (_js_id) {
		orblit_js_rtc_pc_destroy(_js_id);
		_js_id = 0;
	}
}
#endif
