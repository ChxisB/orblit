/**************************************************************************/
/*  webrtc_data_channel_js.cpp                                            */

#include "webrtc_data_channel_js.h"

#ifdef WEB_ENABLED

#include <emscripten.h>

extern "C" {
typedef void (*RTCChOnOpen)(void *in_obj);
typedef void (*RTCChOnMessage)(void *in_obj, const uint8_t *in_buffer_arg, int in_size_arg, int in_is_string);
typedef void (*RTCChOnClose)(void *in_obj);
typedef void (*RTCChOnError)(void *in_obj);

extern int orblit_js_rtc_datachannel_ready_state_get(int in_id_arg);
extern int orblit_js_rtc_datachannel_send(int in_id_arg, const uint8_t *in_buffer_arg, int in_length_arg, int in_raw);
extern int orblit_js_rtc_datachannel_is_ordered(int in_id_arg);
extern int orblit_js_rtc_datachannel_id_get(int in_id_arg);
extern int orblit_js_rtc_datachannel_max_packet_lifetime_get(int in_id_arg);
extern int orblit_js_rtc_datachannel_max_retransmits_get(int in_id_arg);
extern int orblit_js_rtc_datachannel_is_negotiated(int in_id_arg);
extern int orblit_js_rtc_datachannel_get_buffered_amount(int in_id_arg);
extern char *orblit_js_rtc_datachannel_label_get(int in_id_arg); // Must free the returned string.
extern char *orblit_js_rtc_datachannel_protocol_get(int in_id_arg); // Must free the returned string.
extern void orblit_js_rtc_datachannel_destroy(int in_id_arg);
extern void orblit_js_rtc_datachannel_connect(int in_id_arg, void *in_obj, RTCChOnOpen in_on_open, RTCChOnMessage in_on_message, RTCChOnError in_on_error, RTCChOnClose in_on_close);
extern void orblit_js_rtc_datachannel_close(int in_id_arg);
}

void WebRTCDataChannelJS::_on_open(void *in_obj) {
	WebRTCDataChannelJS *peer = static_cast<WebRTCDataChannelJS *>(in_obj);
	peer->in_buffer.resize(peer->_in_buffer_shift);
}

void WebRTCDataChannelJS::_on_close(void *in_obj) {
	WebRTCDataChannelJS *peer = static_cast<WebRTCDataChannelJS *>(in_obj);
	peer->close();
}

void WebRTCDataChannelJS::_on_error(void *in_obj) {
	WebRTCDataChannelJS *peer = static_cast<WebRTCDataChannelJS *>(in_obj);
	peer->close();
}

void WebRTCDataChannelJS::_on_message(void *in_obj, const uint8_t *in_data_arg, int in_size_arg, int in_is_string) {
	WebRTCDataChannelJS *peer = static_cast<WebRTCDataChannelJS *>(in_obj);
	RingBuffer<uint8_t> &in_buffer = peer->in_buffer;

	RETURN_IF_MSG(in_buffer.space_left() < (int)(in_size_arg + 5), "Buffer full! Dropping data.");

	uint8_t is_string = in_is_string ? 1 : 0;
	in_buffer.write((uint8_t *)&in_size_arg, 4);
	in_buffer.write((uint8_t *)&is_string, 1);
	in_buffer.write(in_data_arg, in_size_arg);
	peer->queue_count++;
}

void WebRTCDataChannelJS::close() {
	in_buffer.resize(0);
	queue_count = 0;
	_was_string = false;
	orblit_js_rtc_datachannel_close(_js_id);
}

Error WebRTCDataChannelJS::poll() {
	return OK;
}

WebRTCDataChannelJS::ChannelState WebRTCDataChannelJS::get_ready_state() const {
	return (ChannelState)orblit_js_rtc_datachannel_ready_state_get(_js_id);
}

int WebRTCDataChannelJS::get_available_packet_count() const {
	return queue_count;
}

Error WebRTCDataChannelJS::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	RETURN_VALUE_IF(get_ready_state() != STATE_OPEN, ERR_UNCONFIGURED);

	if (queue_count == 0) {
		return ERR_UNAVAILABLE;
	}

	uint32_t to_read = 0;
	uint32_t left = 0;
	uint8_t is_string = 0;
	out_buffer_size = 0;

	in_buffer.read((uint8_t *)&to_read, 4);
	--queue_count;
	left = in_buffer.data_left();

	if (left < to_read + 1) {
		in_buffer.advance_read(left);
		return FAILED;
	}

	in_buffer.read(&is_string, 1);
	_was_string = is_string == 1;
	in_buffer.read(packet_buffer, to_read);
	*out_buffer_arg = packet_buffer;
	out_buffer_size = to_read;

	return OK;
}

Error WebRTCDataChannelJS::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	RETURN_VALUE_IF(get_ready_state() != STATE_OPEN, ERR_UNCONFIGURED);

	int is_bin = _write_mode == WebRTCDataChannel::WRITE_MODE_BINARY ? 1 : 0;
	orblit_js_rtc_datachannel_send(_js_id, in_buffer_arg, in_buffer_size, is_bin);
	return OK;
}

int WebRTCDataChannelJS::get_max_packet_size() const {
	return 1200;
}

void WebRTCDataChannelJS::set_write_mode(WriteMode in_mode) {
	_write_mode = in_mode;
}

WebRTCDataChannel::WriteMode WebRTCDataChannelJS::get_write_mode() const {
	return _write_mode;
}

bool WebRTCDataChannelJS::was_string_packet() const {
	return _was_string;
}

String WebRTCDataChannelJS::get_label() const {
	return _label;
}

bool WebRTCDataChannelJS::is_ordered() const {
	return orblit_js_rtc_datachannel_is_ordered(_js_id);
}

int WebRTCDataChannelJS::get_id() const {
	return orblit_js_rtc_datachannel_id_get(_js_id);
}

int WebRTCDataChannelJS::get_max_packet_life_time() const {
	return orblit_js_rtc_datachannel_max_packet_lifetime_get(_js_id);
}

int WebRTCDataChannelJS::get_max_retransmits() const {
	return orblit_js_rtc_datachannel_max_retransmits_get(_js_id);
}

String WebRTCDataChannelJS::get_protocol() const {
	return _protocol;
}

bool WebRTCDataChannelJS::is_negotiated() const {
	return orblit_js_rtc_datachannel_is_negotiated(_js_id);
}

int WebRTCDataChannelJS::get_buffered_amount() const {
	return orblit_js_rtc_datachannel_get_buffered_amount(_js_id);
}

WebRTCDataChannelJS::WebRTCDataChannelJS() {
}

WebRTCDataChannelJS::WebRTCDataChannelJS(int js_id) {
	_js_id = js_id;

	orblit_js_rtc_datachannel_connect(js_id, this, &_on_open, &_on_message, &_on_error, &_on_close);
	// Parse label
	char *label = orblit_js_rtc_datachannel_label_get(js_id);
	if (label) {
		_label.clear();
		_label.append_utf8(label);
		free(label);
	}
	char *protocol = orblit_js_rtc_datachannel_protocol_get(js_id);
	if (protocol) {
		_protocol.clear();
		_protocol.append_utf8(protocol);
		free(protocol);
	}
}

WebRTCDataChannelJS::~WebRTCDataChannelJS() {
	close();
	orblit_js_rtc_datachannel_destroy(_js_id);
}
#endif
