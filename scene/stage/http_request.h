/**************************************************************************/
/*  http_request.h                                                        */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/io/http_client.h"
#include "scene/stage/entity.h"

class Thread;
class Timer;
class StreamPeerGZIP;

class HTTPRequest : public Entity {
	ORBLIT_CLASS(HTTPRequest, Entity);

public:
	enum Result {
		RESULT_SUCCESS,
		RESULT_CHUNKED_BODY_SIZE_MISMATCH,
		RESULT_CANT_CONNECT,
		RESULT_CANT_RESOLVE,
		RESULT_CONNECTION_ERROR,
		RESULT_TLS_HANDSHAKE_ERROR,
		RESULT_NO_RESPONSE,
		RESULT_BODY_SIZE_LIMIT_EXCEEDED,
		RESULT_BODY_DECOMPRESS_FAILED,
		RESULT_REQUEST_FAILED,
		RESULT_DOWNLOAD_FILE_CANT_OPEN,
		RESULT_DOWNLOAD_FILE_WRITE_ERROR,
		RESULT_REDIRECT_LIMIT_REACHED,
		RESULT_TIMEOUT

	};

private:
	bool requesting = false;
	bool download_complete = false;

	String request_string;
	String url;
	int port = 80;
	Vector<String> headers;
	bool use_tls = false;
	Ref<TLSOptions> tls_options;
	HTTPClient::Method method;
	Vector<uint8_t> request_data;

	bool request_sent = false;
	Ref<HTTPClient> client;
	PackedByteArray body;
	SafeFlag use_threads;
	bool accept_gzip = true;

	bool got_response = false;
	int response_code = 0;
	Vector<String> response_headers;

	String download_to_file;
	bool keep_partial_download = false;
	bool append_to_download_file = false;

	Ref<StreamPeerGZIP> decompressor;
	Ref<FileAccess> file;

	int body_len = -1;
	SafeNumeric<int> downloaded;
	SafeNumeric<int> final_body_size;
	int body_size_limit = -1;

	int redirections = 0;

	bool _update_connection();

	int max_redirects = 8;

	double timeout = 0;

	void _redirect_request(const String &in_new_url);

	bool _is_content_header(const String &in_header) const;
	bool _is_method_safe() const;
	Error _get_redirect_headers(Vector<String> *out_headers);
	bool _is_automatic_redirect() const;

	bool _handle_response(bool *ret_value);

	Error _parse_url(const String &in_url);
	Error _request();

	bool has_header(const PackedStringArray &in_headers, const String &in_header_name);
	String get_header_value(const PackedStringArray &in_headers, const String &header_name);

	SafeFlag thread_done;
	SafeFlag thread_request_quit;

	Thread thread;

	void _defer_done(int in_status, int in_code_arg, const PackedStringArray &in_headers, const PackedByteArray &in_data_arg);
	void _request_done(int in_status, int in_code_arg, const PackedStringArray &in_headers, const PackedByteArray &in_data_arg);
	static void _thread_func(void *in_userdata);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	Error request(const String &in_url, const Vector<String> &in_custom_headers = Vector<String>(), HTTPClient::Method in_method = HTTPClient::METHOD_GET, const String &in_request_data = ""); //connects to a full url and perform request
	Error request_raw(const String &in_url, const Vector<String> &in_custom_headers = Vector<String>(), HTTPClient::Method in_method = HTTPClient::METHOD_GET, const Vector<uint8_t> &in_request_data_raw = Vector<uint8_t>()); //connects to a full url and perform request
	void cancel_request();
	HTTPClient::Status get_http_client_status() const;

	void set_use_threads(bool in_use_arg);
	bool is_using_threads() const;

	void set_accept_gzip(bool in_gzip);
	bool is_accepting_gzip() const;

	void set_download_file(const String &in_file);
	String get_download_file() const;

	void set_keep_partial_download(bool in_keep);
	bool is_keeping_partial_download() const;

	void set_append_to_download_file(bool in_append);
	bool is_appending_to_download_file() const;

	void set_download_chunk_size(int in_chunk_size);
	int get_download_chunk_size() const;

	void set_body_size_limit(int in_bytes_arg);
	int get_body_size_limit() const;

	void set_max_redirects(int in_max);
	int get_max_redirects() const;

	Timer *timer = nullptr;

	void set_timeout(double in_timeout);
	double get_timeout();

	void _timeout();

	int get_downloaded_bytes() const;
	int get_body_size() const;

	void set_http_proxy(const String &in_host, int in_port_arg);
	void set_https_proxy(const String &in_host, int in_port_arg);

	void set_tls_options(const Ref<TLSOptions> &in_options);

	HTTPRequest();
};

DECLARE_VARIANT_ENUM(HTTPRequest::Result);
