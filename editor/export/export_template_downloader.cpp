/**************************************************************************/
/*  export_template_downloader.cpp                                        */

#include "export_template_downloader.h"

#include "core/error/error_list.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/marshalls.h"
#include "core/io/zip_io.h"
#include "core/object/callable_mp.h"
#include "core/version.h"
#include "editor/file_system/editor_paths.h"

int TemplateDownloader::_find_sequence_backwards(const PackedByteArray &in_source, const PackedByteArray &in_target) const {
	const int64_t source_size = in_source.size();
	const int64_t target_size = in_target.size();

	if (target_size == 0) {
		return -1;
	}
	if (target_size > source_size) {
		return -1;
	}
	const uint8_t *src_ptr = in_source.ptr();
	const uint8_t *tgt_ptr = in_target.ptr();

	for (int64_t i = source_size - target_size; i >= 0; i--) {
		if (memcmp(&src_ptr[i], tgt_ptr, target_size) == 0) {
			return (int)i;
		}
	}
	return -1;
}

String TemplateDownloader::_get_download_error(int in_result, int in_response_code) const {
	switch (in_result) {
		case HTTPRequest::RESULT_CANT_RESOLVE:
			return TTR("Can't resolve the requested address");
		case HTTPRequest::RESULT_BODY_SIZE_LIMIT_EXCEEDED:
		case HTTPRequest::RESULT_CONNECTION_ERROR:
		case HTTPRequest::RESULT_CHUNKED_BODY_SIZE_MISMATCH:
		case HTTPRequest::RESULT_TLS_HANDSHAKE_ERROR:
		case HTTPRequest::RESULT_CANT_CONNECT:
			return TTR("Can't connect to the mirror");
		case HTTPRequest::RESULT_NO_RESPONSE:
			return TTR("No response from the mirror");
		case HTTPRequest::RESULT_TIMEOUT:
			return TTR("Request timed out");
		case HTTPRequest::RESULT_REQUEST_FAILED:
			return TTR("Request failed");
		case HTTPRequest::RESULT_REDIRECT_LIMIT_REACHED:
			return TTR("Request ended up in a redirect loop");
	}

	switch (in_response_code) {
		case HTTPClient::RESPONSE_FORBIDDEN:
			return TTR("Forbidden");
		case HTTPClient::RESPONSE_NOT_FOUND:
			return TTR("Not found");
		default: // Handle only common errors.
			return vformat(TTR("Response code: %d"), in_response_code);
	}
}

void TemplateDownloader::_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body) {
	switch (current_step) {
		case Step::WAITING: {
			_download_failed(String()); // Not really possible to happen, so just fail with empty message.
			RETURN_AFTER_ERROR_MSG("Request completed on wrong step.");
		} break;

		case Step::QUERYING: {
			if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_OK) {
				_download_failed(_get_download_error(in_result, in_response_code));
				return;
			}
			for (const String &header : in_headers) {
				if (header.to_lower().begins_with("content-length:")) {
					file_size = header.split(":")[1].to_int();
				}
			}

			current_step = Step::SCANNING;
			// Request the last 64 KB of the file to read the Central Directory.
			const String tail_range = vformat("Range: bytes=%d-%d", MAX(0, file_size - 0x10000), file_size - 1);

			Error err = request(url, PackedStringArray{ tail_range }, HTTPClient::METHOD_GET);
			if (err != OK) {
				_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
			}
		} break;

		case Step::SCANNING: {
			if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_PARTIAL_CONTENT) {
				_download_failed(_get_download_error(in_result, in_response_code));
				return;
			}
			PackedByteArray eocd_sig = { 0x50, 0x4b, 0x05, 0x06 };
			int eocd_pos = _find_sequence_backwards(in_body, eocd_sig);
			if (eocd_pos == -1) {
				_download_failed(TTR("Invalid template archive header."));
				return;
			}
			const uint8_t *tail_data = in_body.ptr();

			int total_entries = decode_uint16(tail_data + eocd_pos + 10);
			int cd_start_offset = decode_uint32(tail_data + eocd_pos + 16);
			int buffer_start_abs = file_size - in_body.size();
			int current_pos = cd_start_offset - buffer_start_abs;
			const String target_path = "templates/" + filename;

			for (int i = 0; i < total_entries; i++) {
				if (decode_uint32(tail_data + current_pos) != 0x02014b50) {
					break;
				}

				int comp_method = decode_uint16(tail_data + current_pos + 10); // 0 = Stored, 8 = Deflated
				int comp_size = decode_uint32(tail_data + current_pos + 20);
				int uncomp_size = decode_uint32(tail_data + current_pos + 24);
				int name_len = decode_uint16(tail_data + current_pos + 28);
				int extra_len = decode_uint16(tail_data + current_pos + 30);
				int comm_len = decode_uint16(tail_data + current_pos + 32);
				int local_offset = decode_uint32(tail_data + current_pos + 42);

				int full_record_len = 46 + name_len + extra_len + comm_len;
				const PackedByteArray raw_record = in_body.slice(current_pos, current_pos + full_record_len);
				const String file_name = String::utf8((const char *)in_body.slice(current_pos + 46, current_pos + 46 + name_len).ptr(), name_len);

				if (file_name == target_path) {
					file_info.offset = local_offset;
					file_info.compressed_size = comp_size;
					file_info.uncompressed_size = uncomp_size;
					file_info.raw_record = raw_record;
					file_info.method = comp_method;
					file_info.name = file_name;
					break;
				}
				current_pos += full_record_len;
			}

			if (file_info.name.is_empty()) {
				_download_failed(TTR("Requested template not found in the archive."));
				return;
			}

			fragment_start_byte = file_info.offset;
			fragment_end_byte = file_info.offset + file_info.compressed_size + file_info.raw_record.size();
			request_start_partial_size = 0;
			retry_count = 0;
			range_restart_attempted = false;
			_clear_partial_download();
			current_step = Step::DOWNLOADING;

			Error err = _request_file_fragment();
			if (err != OK) {
				_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
			}
		} break;

		case Step::DOWNLOADING: {
			if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_PARTIAL_CONTENT) {
				if (in_result == HTTPRequest::RESULT_SUCCESS && in_response_code == HTTPClient::RESPONSE_REQUESTED_RANGE_NOT_SATISFIABLE && !range_restart_attempted) {
					range_restart_attempted = true;
					retry_count = 0;
					request_start_partial_size = 0;
					_clear_partial_download();

					Error err = _request_file_fragment();
					if (err != OK) {
						_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
					}
					return;
				}

				if (_is_retryable_result(in_result, in_response_code)) {
					if (in_result == HTTPRequest::RESULT_SUCCESS) {
						request_start_partial_size = 0;
						_clear_partial_download();
					}
					_retry_file_fragment(_get_download_error(in_result, in_response_code));
					return;
				}

				_download_failed(_get_download_error(in_result, in_response_code));
				return;
			}
			_download_completed();
		} break;
	}
}

void TemplateDownloader::_download_failed(const String &in_reason) {
	const String failed_file = filename;
	cancel_download();
	emit_signal(CACHED_NAME("download_failed"), failed_file, in_reason);
}

bool TemplateDownloader::_is_retryable_result(int in_result, int in_response_code) const {
	switch (in_result) {
		case HTTPRequest::RESULT_CONNECTION_ERROR:
		case HTTPRequest::RESULT_CHUNKED_BODY_SIZE_MISMATCH:
		case HTTPRequest::RESULT_TLS_HANDSHAKE_ERROR:
		case HTTPRequest::RESULT_CANT_CONNECT:
		case HTTPRequest::RESULT_NO_RESPONSE:
		case HTTPRequest::RESULT_TIMEOUT:
			return true;
	}

	return in_result == HTTPRequest::RESULT_SUCCESS &&
			(in_response_code == HTTPClient::RESPONSE_REQUEST_TIMEOUT ||
					in_response_code == HTTPClient::RESPONSE_TOO_MANY_REQUESTS ||
					in_response_code == HTTPClient::RESPONSE_INTERNAL_SERVER_ERROR ||
					in_response_code == HTTPClient::RESPONSE_BAD_GATEWAY ||
					in_response_code == HTTPClient::RESPONSE_SERVICE_UNAVAILABLE ||
					in_response_code == HTTPClient::RESPONSE_GATEWAY_TIMEOUT);
}

int64_t TemplateDownloader::_get_fragment_download_size() const {
	if (fragment_end_byte < fragment_start_byte) {
		return 0;
	}
	return fragment_end_byte - fragment_start_byte + 1;
}

int64_t TemplateDownloader::_get_partial_download_size() const {
	if (partial_download_path.is_empty() || !FileAccess::exists(partial_download_path)) {
		return 0;
	}

	Ref<FileAccess> f = FileAccess::open(partial_download_path, FileAccess::READ);
	if (f.is_null()) {
		return 0;
	}
	return MIN((int64_t)f->get_length(), _get_fragment_download_size());
}

void TemplateDownloader::_clear_partial_download() {
	if (!partial_download_path.is_empty() && FileAccess::exists(partial_download_path)) {
		DirAccess::remove_absolute(partial_download_path);
	}
}

Error TemplateDownloader::_request_file_fragment() {
	const int64_t fragment_size = _get_fragment_download_size();
	if (fragment_size <= 0) {
		return ERR_INVALID_DATA;
	}

	int64_t partial_size = _get_partial_download_size();
	if (partial_size >= fragment_size) {
		_download_completed();
		return OK;
	}

	request_start_partial_size = partial_size;
	const int64_t request_start_byte = fragment_start_byte + partial_size;
	const String data_range = vformat("Range: bytes=%d-%d", request_start_byte, fragment_end_byte);

	set_download_file(partial_download_path);
	set_keep_partial_download(true);
	set_append_to_download_file(partial_size > 0);
	return request(url, PackedStringArray{ data_range }, HTTPClient::METHOD_GET);
}

bool TemplateDownloader::_retry_file_fragment(const String &in_reason) {
	if (retry_count >= MAX_DOWNLOAD_RETRIES) {
		_download_failed(vformat(TTR("%s. Download failed after %d retries."), in_reason, MAX_DOWNLOAD_RETRIES));
		return false;
	}

	retry_count++;
	Error err = _request_file_fragment();
	if (err != OK) {
		_download_failed(vformat(TTR("Download request failed: %s."), TTR(error_names[err])));
		return false;
	}
	return true;
}

void TemplateDownloader::_download_completed() {
	Ref<FileAccess> fragment_file = FileAccess::open(partial_download_path, FileAccess::READ);
	if (fragment_file.is_null()) {
		_download_failed(TTR("Failed to open downloaded template fragment."));
		return;
	}

	const int64_t fragment_size = fragment_file->get_length();
	PackedByteArray fragment_data;
	fragment_data.resize(fragment_size);
	const uint64_t bytes_read = fragment_file->get_buffer(fragment_data.ptrw(), fragment_data.size());
	fragment_file.unref();
	if (bytes_read != (uint64_t)fragment_size) {
		_download_failed(TTR("Failed to read downloaded template fragment."));
		return;
	}

	const String mini_zip_path = EditorPaths::get_singleton()->get_temp_dir().path_join(filename + ".zip");
	const uint8_t *fragment = fragment_data.ptr();

	const int local_file_header_size = 30;
	if (fragment_data.size() < local_file_header_size) {
		_download_failed(vformat(TTR("Archive fragment too small. Loaded: %d, required: %d."), fragment_data.size(), local_file_header_size));
		return;
	}

	int local_name_len = decode_uint16(fragment + 26);
	int local_extra_len = decode_uint16(fragment + 28);
	int full_file_chunk_size = local_file_header_size + local_name_len + local_extra_len + file_info.compressed_size;

	if (fragment_data.size() < full_file_chunk_size) {
		_download_failed(vformat(TTR("Archive fragment too small. Loaded: %d, required: %d."), fragment_data.size(), full_file_chunk_size));
		return;
	}

	const PackedByteArray clean_fragment = fragment_data.slice(0, full_file_chunk_size);

	PackedByteArray cd_record = file_info.raw_record.duplicate();
	uint8_t *record_write = cd_record.ptrw();
	encode_uint32(0, record_write + 42); // IMPORTANT: Set the offset to 0, as the file is at the very beginning of the mini-ZIP.

	// EOCD (End of Central Directory)
	PackedByteArray eocd;
	eocd.resize_initialized(22);

	uint8_t *eocd_write = eocd.ptrw();
	encode_uint32(0x06054b50, eocd_write); // Signature (4 bytes).
	// Offsets 4-7 remain 0 (disk numbers).
	encode_uint16(1, eocd_write + 8); // Number of entries on this disk (2 bytes).
	encode_uint16(1, eocd_write + 10); // Total number of entries (2 bytes).
	encode_uint32(cd_record.size(), eocd_write + 12); // Central Directory size (4 bytes).
	encode_uint32(clean_fragment.size(), eocd_write + 16); // CD start offset (after file data) (4 bytes).

	// Write Mini-Zip to a file.
	Ref<FileAccess> f = FileAccess::open(mini_zip_path, FileAccess::WRITE);
	if (f.is_null()) {
		_download_failed(TTR("Failed to open mini-ZIP for writing."));
		return;
	}
	f->store_buffer(clean_fragment);
	f->store_buffer(cd_record);
	f->store_buffer(eocd);
	f.unref();

	PackedByteArray extracted_data;
	{
		// Read back the mini-ZIP.
		Ref<FileAccess> zip_access;
		zlib_filefunc_def io = zipio_create_io(&zip_access);
		unzFile uzf = unzOpen2(mini_zip_path.utf8().get_data(), &io);
		if (!uzf) {
			_download_failed(TTR("ZIP reader could not open mini-ZIP."));
			return;
		}

		// IMPORTANT: The path in the ZIP reader must exactly match the one in the CD.

		int err = UNZ_OK;

		// Locate and open the file.
		err = orblit_unzip_locate_file(uzf, file_info.name, true);
		if (err != UNZ_OK) {
			unzClose(uzf);
			_download_failed(TTR("File does not exist in ZIP archive."));
			return;
		}

		err = unzOpenCurrentFile(uzf);
		if (err != UNZ_OK) {
			unzClose(uzf);
			_download_failed(TTR("Could not open file within ZIP archive."));
			return;
		}

		// Read the file info.
		unz_file_info info;
		err = unzGetCurrentFileInfo(uzf, &info, nullptr, 0, nullptr, 0, nullptr, 0);
		if (err != UNZ_OK) {
			unzCloseCurrentFile(uzf);
			unzClose(uzf);
			_download_failed(TTR("Unable to read file information from ZIP archive."));
			return;
		}

		// Read the file data.
		extracted_data.resize(info.uncompressed_size);
		uint8_t *buffer = extracted_data.ptrw();
		int to_read = extracted_data.size();
		while (to_read > 0) {
			int bytes_read_current = unzReadCurrentFile(uzf, buffer, to_read);
			if (bytes_read_current < 0 || (bytes_read_current == UNZ_EOF && to_read != 0)) {
				unzCloseCurrentFile(uzf);
				unzClose(uzf);
				_download_failed(TTR("IO/zlib error reading file from ZIP archive."));
				return;
			}
			buffer += bytes_read_current;
			to_read -= bytes_read_current;
		}

		// Verify the data and return.
		err = unzCloseCurrentFile(uzf);
		if (err != UNZ_OK) {
			unzClose(uzf);
			_download_failed(TTR("CRC error reading file from ZIP archive."));
			return;
		}
		unzClose(uzf);
	}

	if (extracted_data.is_empty()) {
		_download_failed(TTR("Mini-ZIP data was empty."));
		// The mini-ZIP is not deleted for inspection.
		return;
	}

	DirAccess::remove_absolute(mini_zip_path);

	f = FileAccess::open(target_directory.path_join(filename), FileAccess::WRITE);
	if (f.is_null()) {
		_download_failed(TTR("Failed to open template file for writing."));
		return;
	}
	f->store_buffer(extracted_data);
	f.unref();

	const String completed_file = filename;
	_clear_partial_download();
	set_download_file(String());
	set_keep_partial_download(false);
	set_append_to_download_file(false);

	current_step = Step::WAITING;
	filename = String();
	url = String();
	file_size = 0;
	file_info = FileInfo();
	fragment_start_byte = 0;
	fragment_end_byte = 0;
	request_start_partial_size = 0;
	retry_count = 0;
	range_restart_attempted = false;
	partial_download_path = String();

	emit_signal(CACHED_NAME("download_completed"), completed_file);
}

void TemplateDownloader::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			connect(CACHED_NAME("request_completed"), member_callable(this, &TemplateDownloader::_request_completed), CONNECT_DEFERRED);
		} break;
	}
}

void TemplateDownloader::register_members() {
	ADD_SIGNAL(MethodInfo("download_completed"));
	ADD_SIGNAL(MethodInfo("download_failed"));
}

Error TemplateDownloader::download_template(const String &in_file_name, const String &in_source) {
	url = in_source;
	filename = in_file_name;
	partial_download_path = EditorPaths::get_singleton()->get_temp_dir().path_join((filename + "-" + url).md5_text() + "-" + filename.validate_filename() + ".part");
	_clear_partial_download();

	set_download_file(String());
	set_keep_partial_download(false);
	set_append_to_download_file(false);
	request_start_partial_size = 0;
	retry_count = 0;
	range_restart_attempted = false;
	current_step = Step::QUERYING;
	return request(in_source, PackedStringArray(), HTTPClient::METHOD_HEAD);
}

void TemplateDownloader::cancel_download() {
	cancel_request();
	_clear_partial_download();

	current_step = Step::WAITING;
	filename = String();
	url = String();
	partial_download_path = String();
	file_size = 0;
	file_info = FileInfo();
	fragment_start_byte = 0;
	fragment_end_byte = 0;
	request_start_partial_size = 0;
	retry_count = 0;
	range_restart_attempted = false;
}

float TemplateDownloader::get_download_progress() const {
	if (current_step == Step::DOWNLOADING) {
		const int64_t fragment_size = _get_fragment_download_size();
		if (fragment_size <= 0) {
			return 0.0f;
		}
		const int64_t downloaded_size = MIN(request_start_partial_size + get_downloaded_bytes(), fragment_size);
		return (float)downloaded_size / (float)fragment_size;
	}
	return 0.0f;
}

String PlatformTemplateDownload::find_first_mirror(const PackedByteArray &in_mirror_list) {
	JSON json;
	if (json.parse(String::utf8((const char *)in_mirror_list.ptr(), in_mirror_list.size())) != OK) {
		return String();
	}

	const Dictionary data = json.get_data();
	const Array mirrors = data.get("mirrors", Array());
	for (const Variant &mirror : mirrors) {
		const Variant url = Dictionary(mirror).get("url", Variant());
		if (url.get_type() == Variant::STRING && !String(url).is_empty()) {
			return url;
		}
	}
	return String();
}

void PlatformTemplateDownload::start(const PackedStringArray &in_files_arg) {
	RETURN_IF(is_downloading());
	RETURN_IF(in_files_arg.is_empty());

	files = in_files_arg;
	next_file = 0;
	const Error err = mirror_request->request(vformat(ORBLIT_VERSION_WEBSITE "/mirrorlist/%s.json", ORBLIT_VERSION_FULL_CONFIG));
	if (err != OK) {
		_fail(vformat(TTR("Mirror list request failed: %s."), TTR(error_names[err])));
	}
}

void PlatformTemplateDownload::cancel() {
	mirror_request->cancel_request();
	downloader->cancel_download();
	files.clear();
}

float PlatformTemplateDownload::get_progress() const {
	if (files.is_empty()) {
		return 0.0f;
	}
	return (next_file + downloader->get_download_progress()) / files.size();
}

// The parameters follow the request_completed signal, so the headers stay unread.
void PlatformTemplateDownload::_mirror_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body) {
	if (in_result == HTTPRequest::RESULT_SUCCESS && in_response_code == HTTPClient::RESPONSE_NOT_FOUND) {
		_fail(TTR("This editor version has no templates online. Install them from a TPZ file in Manage Export Templates."));
		return;
	}
	if (in_result != HTTPRequest::RESULT_SUCCESS || in_response_code != HTTPClient::RESPONSE_OK) {
		_fail(vformat(TTR("Could not get the list of mirrors. Result: %d. Response code: %d."), in_result, in_response_code));
		return;
	}

	mirror_url = find_first_mirror(in_body);
	if (mirror_url.is_empty()) {
		_fail(TTR("The list of mirrors has no download for this version."));
		return;
	}
	DirAccess::make_dir_recursive_absolute(EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG));
	_download_next();
}

void PlatformTemplateDownload::_download_next() {
	// A cancel can land while this call waits a frame.
	if (!is_downloading()) {
		return;
	}
	if (next_file == files.size()) {
		files.clear();
		emit_signal(CACHED_NAME("finished"));
		return;
	}

	const Error err = downloader->download_template(files[next_file], mirror_url);
	if (err != OK) {
		_fail(vformat(TTR("%s: download request failed: %s."), files[next_file], TTR(error_names[err])));
	}
}

void PlatformTemplateDownload::_file_downloaded() {
	next_file++;
	// The downloader emits from inside its own request handler, so the next request waits a frame.
	member_callable(this, &PlatformTemplateDownload::_download_next).call_deferred();
}

void PlatformTemplateDownload::_file_failed(const String &in_file, const String &in_reason) {
	// The downloader's thread can still report a request that a cancel cut short.
	if (!is_downloading()) {
		return;
	}
	_fail(vformat("%s: %s", in_file, in_reason));
}

void PlatformTemplateDownload::_fail(const String &in_reason) {
	files.clear();
	emit_signal(CACHED_NAME("failed"), in_reason);
}

void PlatformTemplateDownload::register_members() {
	ADD_SIGNAL(MethodInfo("finished"));
	ADD_SIGNAL(MethodInfo("failed", PropertyInfo(Variant::STRING, "reason")));
}

PlatformTemplateDownload::PlatformTemplateDownload() {
	mirror_request = heap_new(HTTPRequest);
	add_child(mirror_request);
	mirror_request->connect("request_completed", member_callable(this, &PlatformTemplateDownload::_mirror_request_completed));

	downloader = heap_new(TemplateDownloader(EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG)));
	downloader->set_use_threads(true);
	add_child(downloader);
	downloader->connect("download_completed", member_callable(this, &PlatformTemplateDownload::_file_downloaded).unbind(1));
	downloader->connect("download_failed", member_callable(this, &PlatformTemplateDownload::_file_failed));
}
