/**************************************************************************/
/*  export_template_downloader.h                                          */

#pragma once

#include "scene/stage/http_request.h"

class TemplateDownloader : public HTTPRequest {
	ORBLIT_CLASS(TemplateDownloader, HTTPRequest);

	struct FileInfo {
		int offset = 0;
		int compressed_size = 0;
		int uncompressed_size = 0;
		int method = 0;
		PackedByteArray raw_record;
		String name;
	};

	enum class Step {
		WAITING,
		QUERYING,
		SCANNING,
		DOWNLOADING,
	};

	String url;
	String filename;
	String target_directory;
	String partial_download_path;

	Step current_step = Step::WAITING;
	int file_size = 0;
	FileInfo file_info;
	int64_t fragment_start_byte = 0;
	int64_t fragment_end_byte = 0;
	int64_t request_start_partial_size = 0;
	int retry_count = 0;
	bool range_restart_attempted = false;

	int _find_sequence_backwards(const PackedByteArray &in_source, const PackedByteArray &in_target) const;
	String _get_download_error(int in_result, int in_response_code) const;

	void _request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body);
	void _download_failed(const String &in_reason);
	bool _is_retryable_result(int in_result, int in_response_code) const;
	int64_t _get_fragment_download_size() const;
	int64_t _get_partial_download_size() const;
	void _clear_partial_download();
	Error _request_file_fragment();
	bool _retry_file_fragment(const String &in_reason);
	void _download_completed();

	static constexpr int MAX_DOWNLOAD_RETRIES = 3;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	Error download_template(const String &in_file_name, const String &in_source);
	void cancel_download();

	bool is_downloading() const { return current_step != Step::WAITING; }
	float get_download_progress() const;

	TemplateDownloader(const String &in_template_directory) :
			target_directory(in_template_directory) {}
};

// Downloads the template files of one export platform, one file at a time,
// from the first mirror the website lists for this version.
class PlatformTemplateDownload final : public Entity {
	ORBLIT_CLASS(PlatformTemplateDownload, Entity);

	HTTPRequest *mirror_request = nullptr;
	TemplateDownloader *downloader = nullptr;
	PackedStringArray files;
	int next_file = 0;
	String mirror_url;

	void _mirror_request_completed(int in_result, int in_response_code, const PackedStringArray &in_headers, const PackedByteArray &in_body);
	void _download_next();
	void _file_downloaded();
	void _file_failed(const String &in_file, const String &in_reason);
	void _fail(const String &in_reason);

protected:
	static void register_members();

public:
	static String find_first_mirror(const PackedByteArray &in_mirror_list);

	void start(const PackedStringArray &in_files_arg);
	void cancel();
	bool is_downloading() const { return !files.is_empty(); }
	float get_progress() const;

	PlatformTemplateDownload();
};
