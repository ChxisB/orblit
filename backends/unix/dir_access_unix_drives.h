/**************************************************************************/
/*  dir_access_unix_drives.h                                              */

#pragma once

#ifdef UNIX_ENABLED

#include "core/containers/list.h"
#include "core/string/ustring.h"

// Lists the places a file dialog offers as drives, sorted and without
// repeats: the root folder, user mounts, the home folder, the GTK bookmarks
// and the desktop folder.
void unix_collect_drives(List<String> &out_drives);

// Mounts of real devices at the usual places for removable and extra disks.
bool unix_is_user_mount(const char *in_device, const char *in_mount_dir);

// The folder named by one line of a GTK bookmarks file, or an empty string
// when the line is not a "file://" link.
String unix_bookmark_path(const char *in_line);

#endif // UNIX_ENABLED
