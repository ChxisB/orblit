/**************************************************************************/
/*  file_access_compressed.h                                              */

#pragma once

#include "core/io/compression.h"
#include "core/io/file_access.h"

class FileAccessCompressed : public FileAccess {
	ORBLIT_SOFTCLASS(FileAccessCompressed, FileAccess);
	Compression::Mode cmode = Compression::MODE_ZSTD;
	bool writing = false;
	uint64_t write_pos = 0;
	uint8_t *write_ptr = nullptr;
	uint64_t write_buffer_size = 0;
	uint64_t write_max = 0;
	uint32_t block_size = 0;
	mutable bool read_eof = false;
	mutable bool at_end = false;

	struct ReadBlock {
		uint32_t csize;
		uint64_t offset;
	};

	mutable Vector<uint8_t> comp_buffer;
	uint8_t *read_ptr = nullptr;
	mutable uint32_t read_block = 0;
	uint32_t read_block_count = 0;
	mutable uint32_t read_block_size = 0;
	mutable uint64_t read_pos = 0;
	Vector<ReadBlock> read_blocks;
	uint64_t read_total = 0;

	String magic = "GCMP";
	mutable Vector<uint8_t> buffer;
	Ref<FileAccess> f;

	void _close();
	[[nodiscard]] bool _try_load_block(uint32_t in_index) const;

public:
	void configure(const String &in_magic, Compression::Mode in_mode = Compression::MODE_ZSTD, uint32_t in_block_size = 4096);

	Error open_after_magic(Ref<FileAccess> in_base);

	virtual Error open_internal(const String &in_path, int in_mode_flags) override; ///< open a file
	virtual bool is_open() const override; ///< true when file is open

	virtual String get_path() const override; /// returns the path for the current open file
	virtual String get_path_absolute() const override; /// returns the absolute path for the current open file

	virtual void seek(uint64_t in_position) override; ///< seek to a given position
	virtual void seek_end(int64_t in_position = 0) override; ///< seek from the end of file
	virtual uint64_t get_position() const override; ///< get position in the file
	virtual uint64_t get_length() const override; ///< get size of the file

	virtual bool eof_reached() const override; ///< reading passed EOF

	virtual uint64_t get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const override;

	virtual Error get_error() const override; ///< get last error

	virtual Error resize(int64_t in_length_arg) override { return ERR_UNAVAILABLE; }
	virtual void flush() override;
	virtual bool store_buffer(const uint8_t *in_src, uint64_t in_length_arg) override;

	virtual bool file_exists(const String &in_name_arg) override; ///< return true if a file exists

	virtual uint64_t _get_modified_time(const String &in_file) override;
	virtual uint64_t _get_access_time(const String &in_file) override;
	virtual int64_t _get_size(const String &in_file) override;
	virtual BitField<FileAccess::UnixPermissionFlags> _get_unix_permissions(const String &in_file) override;
	virtual Error _set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) override;

	virtual bool _get_hidden_attribute(const String &in_file) override;
	virtual Error _set_hidden_attribute(const String &in_file, bool in_hidden) override;
	virtual bool _get_read_only_attribute(const String &in_file) override;
	virtual Error _set_read_only_attribute(const String &in_file, bool in_ro) override;

	virtual void close() override;

	virtual ~FileAccessCompressed();
};
