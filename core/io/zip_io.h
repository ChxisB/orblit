/**************************************************************************/
/*  zip_io.h                                                              */

#pragma once

#include "core/io/file_access.h"

// This file serves as the Orblit interface to minizip.
#include <plugins/minizip/unzip.h> // IWYU pragma: export
#include <plugins/minizip/zip.h> // IWYU pragma: export

// Get the current file info and safely convert the full filepath to a String.
int orblit_unzip_get_current_file_info(unzFile in_zip_file, unz_file_info64 &out_file_info, String &out_filepath);
// Try to locate the file in the archive specified by the filepath (works with large paths and Unicode).
int orblit_unzip_locate_file(unzFile in_zip_file, const String &in_filepath, bool in_case_sensitive = true);
// True when unpacking a name from an archive could write outside the target folder.
[[nodiscard]] bool orblit_unzip_name_escapes(const String &in_name);

//

void *zipio_open(voidpf in_opaque, const char *in_fname, int in_mode);
uLong zipio_read(voidpf in_opaque, voidpf in_stream, void *in_buf_arg, uLong in_size_arg);
uLong zipio_write(voidpf in_opaque, voidpf in_stream, const void *in_buf_arg, uLong in_size_arg);

long zipio_tell(voidpf in_opaque, voidpf in_stream);
long zipio_seek(voidpf in_opaque, voidpf in_stream, uLong in_offset_arg, int in_origin);

int zipio_close(voidpf in_opaque, voidpf in_stream);

int zipio_testerror(voidpf in_opaque, voidpf in_stream);

voidpf zipio_alloc(voidpf in_opaque, uInt in_items, uInt in_size_arg);
void zipio_free(voidpf in_opaque, voidpf in_address);

zlib_filefunc_def zipio_create_io(Ref<FileAccess> *in_data_arg);
