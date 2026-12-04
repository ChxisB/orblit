/**************************************************************************/
/*  webrtc_peer_connection_js.h                                           */

#pragma once

#ifdef WEB_ENABLED

#include "webrtc_peer_connection.h"

extern "C" {
typedef void (*RTCOnIceConnectionStateChange)(void *in_obj, int in_state_arg);
typedef void (*RTCOnIceGatheringStateChange)(void *in_obj, int in_state_arg);
typedef void (*RTCOnSignalingStateChange)(void *in_obj, int in_state_arg);
typedef void (*RTCOnIceCandidate)(void *in_obj, const char *in_mid, int in_mline_idx, const char *in_candidate);
typedef void (*RTCOnDataChannel)(void *in_obj, int in_id_arg);
typedef void (*RTCOnSession)(void *in_obj, const char *in_type_arg, const char *in_sdp);
typedef void (*RTCOnError)(void *in_obj);
extern int orblit_js_rtc_pc_create(const char *in_config, void *in_obj, RTCOnIceConnectionStateChange in_on_connection_state_change, RTCOnIceGatheringStateChange in_on_gathering_state_change, RTCOnSignalingStateChange in_on_signaling_state_change, RTCOnIceCandidate in_on_candidate, RTCOnDataChannel in_on_datachannel);
extern void orblit_js_rtc_pc_close(int in_id_arg);
extern void orblit_js_rtc_pc_destroy(int in_id_arg);
extern void orblit_js_rtc_pc_offer_create(int in_id_arg, void *in_obj, RTCOnSession in_on_session, RTCOnError in_on_error);
extern void orblit_js_rtc_pc_local_description_set(int in_id_arg, const char *in_type_arg, const char *in_sdp, void *in_obj, RTCOnError in_on_error);
extern void orblit_js_rtc_pc_remote_description_set(int in_id_arg, const char *in_type_arg, const char *in_sdp, void *in_obj, RTCOnSession in_on_session, RTCOnError in_on_error);
extern void orblit_js_rtc_pc_ice_candidate_add(int in_id_arg, const char *in_mid_name, int in_mline_idx, const char *in_sdo);
extern int orblit_js_rtc_pc_datachannel_create(int in_id_arg, const char *in_label, const char *in_config);
}

class WebRTCPeerConnectionJS : public WebRTCPeerConnection {
	ORBLIT_CLASS(WebRTCPeerConnectionJS, WebRTCPeerConnection);

private:
	int _js_id = 0;
	ConnectionState _conn_state = STATE_NEW;
	GatheringState _gathering_state = GATHERING_STATE_NEW;
	SignalingState _signaling_state = SIGNALING_STATE_STABLE;

	static void _on_connection_state_changed(void *in_obj, int in_state_arg);
	static void _on_gathering_state_changed(void *in_obj, int in_state_arg);
	static void _on_signaling_state_changed(void *in_obj, int in_state_arg);
	static void _on_ice_candidate(void *in_obj, const char *in_mid_name, int in_mline_idx, const char *in_candidate);
	static void _on_data_channel(void *in_obj, int in_channel);
	static void _on_session_created(void *in_obj, const char *in_type_arg, const char *in_session_arg);
	static void _on_error(void *in_obj);

public:
	virtual ConnectionState get_connection_state() const override;
	virtual GatheringState get_gathering_state() const override;
	virtual SignalingState get_signaling_state() const override;

	virtual Error initialize(const Dictionary &in_config = Dictionary()) override;
	virtual Ref<WebRTCDataChannel> create_data_channel(const String &in_channel_name, const Dictionary &in_channel_config = Dictionary()) override;
	virtual Error create_offer() override;
	virtual Error set_remote_description(const String &in_type_arg, const String &in_sdp) override;
	virtual Error set_local_description(const String &in_type_arg, const String &in_sdp) override;
	virtual Error add_ice_candidate(const String &in_sdp_mid_name, int in_sdp_mline_index_name, const String &in_sdp_name) override;
	virtual Error poll() override;
	virtual void close() override;

	WebRTCPeerConnectionJS();
	~WebRTCPeerConnectionJS();
};

#endif
