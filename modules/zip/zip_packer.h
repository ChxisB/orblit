/**************************************************************************/
/*  zip_packer.h                                                          */

#pragma once

#include "core/io/file_access.h"
#include "core/object/ref_counted.h"

#include <plugins/minizip/zip.h>

class ZIPPacker : public RefCounted {
	ORBLIT_CLASS(ZIPPacker, RefCounted);

	Ref<FileAccess> fa;
	zipFile zf = nullptr;
	int compression_level = Z_DEFAULT_COMPRESSION;
	HashSet<String> directories;

protected:
	static void register_members();

public:
	enum ZipAppend {
		APPEND_CREATE = 0,
		APPEND_CREATEAFTER = 1,
		APPEND_ADDINZIP = 2,
	};

	enum CompressionLevel {
		COMPRESSION_DEFAULT = Z_DEFAULT_COMPRESSION,
		COMPRESSION_NONE = Z_NO_COMPRESSION,
		COMPRESSION_FAST = Z_BEST_SPEED,
		COMPRESSION_BEST = Z_BEST_COMPRESSION,
	};

	Error open(const String &in_path, ZipAppend in_append);
	Error close();

	void set_compression_level(int in_compression_level);
	int get_compression_level() const;

	Error start_file(const String &in_path, BitField<FileAccess::UnixPermissionFlags> in_permissions = 0644, uint64_t in_modified_time = 0);
	Error write_file(const Vector<uint8_t> &in_data_arg);
	Error close_file();

	Error add_directory(const String &in_path, BitField<FileAccess::UnixPermissionFlags> in_permissions = 0755, uint64_t in_modified_time = 0);

	ZIPPacker();
	~ZIPPacker();
};

DECLARE_VARIANT_ENUM(ZIPPacker::ZipAppend)
DECLARE_VARIANT_ENUM(ZIPPacker::CompressionLevel)
