/**************************************************************************/
/*  test_dir_access_unix.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_dir_access_unix)

#ifdef UNIX_ENABLED

#include "backends/unix/dir_access_unix_drives.h"
#include "backends/unix/dir_access_unix_fstype.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "tests/test_utils.h"

namespace TestDirAccessUnix {

TEST_CASE("[DirAccessUnix] File system names") {
	CHECK(String(unix_filesystem_name(0x01021994)) == "TMPFS");
	CHECK(String(unix_filesystem_name(0x00006969)) == "NFS");
	CHECK(String(unix_filesystem_name(0x0000ef53)) == "EXTFS");
	CHECK(String(unix_filesystem_name(0x58465342)) == "XFS");
	CHECK(String(unix_filesystem_name(0x5a3c69f0)) == "AAFS");
	CHECK(String(unix_filesystem_name(0x50494446)) == "PID_FS");

	// A file system with two numbers answers to both.
	CHECK(String(unix_filesystem_name(0x9123683e)) == "BTRFS");
	CHECK(String(unix_filesystem_name(0x73727279)) == "BTRFS");
	CHECK(String(unix_filesystem_name(0x28cd3d45)) == "CRAMFS");
	CHECK(String(unix_filesystem_name(0x453dcd28)) == "CRAMFS");

	CHECK(String(unix_filesystem_name(0)).is_empty());
	CHECK(String(unix_filesystem_name(0xdeadbeef)).is_empty());
}

TEST_CASE("[DirAccessUnix] Mounts that count as drives") {
	CHECK(unix_is_user_mount("/dev/sdb1", "/media/user/disk"));
	CHECK(unix_is_user_mount("/dev/sdb1", "/mnt/data"));
	CHECK(unix_is_user_mount("/dev/nvme0n1p3", "/home"));
	CHECK(unix_is_user_mount("/dev/sdb1", "/run/media/user/disk"));

	CHECK_FALSE(unix_is_user_mount("/dev/sda1", "/"));
	CHECK_FALSE(unix_is_user_mount("/dev/sda1", "/boot"));
	// Only real devices count, wherever they are mounted.
	CHECK_FALSE(unix_is_user_mount("tmpfs", "/media/ram"));
	CHECK_FALSE(unix_is_user_mount("//server/share", "/mnt/share"));
}

TEST_CASE("[DirAccessUnix] Folders from bookmark lines") {
	CHECK(unix_bookmark_path("file:///home/user/Documents\n") == "/home/user/Documents");
	CHECK(unix_bookmark_path("file:///home/user/Documents") == "/home/user/Documents");
	// The label after the space is not part of the path, and escapes are decoded.
	CHECK(unix_bookmark_path("file:///home/user/My%20Folder My Folder\n") == "/home/user/My Folder");

	CHECK(unix_bookmark_path("http://example.com\n").is_empty());
	CHECK(unix_bookmark_path("\n").is_empty());
	CHECK(unix_bookmark_path("").is_empty());

	// Lines with nothing after the scheme used to read past the end of an empty list.
	CHECK(unix_bookmark_path("file://\n").is_empty());
	CHECK(unix_bookmark_path("file://   \n").is_empty());
}

TEST_CASE("[DirAccessUnix] The drive list is sorted and has the root") {
	List<String> drives;
	unix_collect_drives(drives);
	REQUIRE(drives.size() >= 1);
	CHECK(drives.front()->get() == "/");

	String previous;
	for (const String &drive : drives) {
		CHECK(previous <= drive);
		previous = drive;
	}
}

#if defined(MACOS_ENABLED) || defined(LINUXBSD_ENABLED)

// A folder under the test cache that is emptied when the test ends.
class ScratchFolder {
	String path;

public:
	explicit ScratchFolder(const String &in_name) :
			path(TestUtils::get_temp_path(in_name)) {
		clear();
		DirAccess::make_dir_recursive_absolute(path);
	}

	~ScratchFolder() { clear(); }

	const String &get_path() const { return path; }

	void write(const String &in_relative, const String &in_text) const {
		Ref<FileAccess> file = FileAccess::open(path.path_join(in_relative), FileAccess::WRITE);
		REQUIRE(file.is_valid());
		file->store_string(in_text);
	}

private:
	void clear() const {
		Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		if (access->change_dir(path) == OK) {
			access->erase_contents_recursive();
			access->change_dir("..");
			access->remove(path);
		}
	}
};

static Vector<String> names_in(const Ref<DirAccess> &in_access) {
	Vector<String> names;
	REQUIRE(in_access->list_dir_begin() == OK);
	for (String name = in_access->get_next(); !name.is_empty(); name = in_access->get_next()) {
		if (name != "." && name != "..") {
			names.push_back(name);
		}
	}
	names.sort();
	return names;
}

TEST_CASE("[DirAccessUnix] Folders and files") {
	const ScratchFolder scratch("dir_access_unix_basic");
	Ref<DirAccess> access = DirAccess::open(scratch.get_path());
	REQUIRE(access.is_valid());

	CHECK(access->make_dir("one") == OK);
	CHECK(access->make_dir("one") == ERR_ALREADY_EXISTS);
	CHECK(access->make_dir("missing/child") == ERR_CANT_CREATE);
	CHECK(access->make_dir_recursive("deep/er/still") == OK);

	scratch.write("one/note.txt", "text");
	CHECK(access->file_exists("one/note.txt"));
	CHECK_FALSE(access->file_exists("one"));
	CHECK_FALSE(access->file_exists("one/other.txt"));
	CHECK(access->dir_exists("one"));
	CHECK(access->dir_exists(scratch.get_path().path_join("one")));
	CHECK_FALSE(access->dir_exists("one/note.txt"));
	CHECK(access->is_readable("one"));
	CHECK(access->is_writable("one"));
	CHECK(access->get_space_left() > 0);
}

TEST_CASE("[DirAccessUnix] Changing folders") {
	const ScratchFolder scratch("dir_access_unix_change");
	Ref<DirAccess> access = DirAccess::open(scratch.get_path());
	REQUIRE(access.is_valid());
	REQUIRE(access->make_dir_recursive("a/b") == OK);
	scratch.write("a/b/inner.txt", "x");

	const String start = access->get_current_dir();
	CHECK(access->change_dir("a") == OK);
	CHECK(access->get_current_dir() == start.path_join("a"));
	CHECK(access->change_dir("b") == OK);
	CHECK(access->file_exists("inner.txt"));
	CHECK(access->change_dir("../..") == OK);
	CHECK(access->get_current_dir() == start);

	const String working_directory = OS::get_singleton()->get_cwd();
	CHECK(access->change_dir("missing") == ERR_INVALID_PARAMETER);
	CHECK(access->get_current_dir() == start);
	// The probe change of the process folder is undone.
	CHECK(OS::get_singleton()->get_cwd() == working_directory);
}

TEST_CASE("[DirAccessUnix] Listing a folder") {
	const ScratchFolder scratch("dir_access_unix_list");
	Ref<DirAccess> access = DirAccess::open(scratch.get_path());
	REQUIRE(access.is_valid());
	REQUIRE(access->make_dir("sub") == OK);
	scratch.write("file.txt", "x");
	scratch.write(".hidden", "x");
	REQUIRE(access->create_link("sub", "to_sub") == OK);

	CHECK(names_in(access) == Vector<String>({ ".hidden", "file.txt", "sub", "to_sub" }));

	HashMap<String, bool> is_directory;
	HashMap<String, bool> is_hidden;
	REQUIRE(access->list_dir_begin() == OK);
	for (String name = access->get_next(); !name.is_empty(); name = access->get_next()) {
		is_directory[name] = access->current_is_dir();
		is_hidden[name] = access->current_is_hidden();
	}
	CHECK_FALSE(is_directory[".hidden"]);
	CHECK_FALSE(is_directory["file.txt"]);
	CHECK(is_directory["sub"]);
	// A link to a folder counts as a folder.
	CHECK(is_directory["to_sub"]);
	CHECK(is_hidden[".hidden"]);
	CHECK_FALSE(is_hidden["file.txt"]);
	CHECK_FALSE(is_hidden[".."]);

	// After the last entry the listing is closed.
	CHECK(access->get_next().is_empty());
}

TEST_CASE("[DirAccessUnix] Renaming") {
	const ScratchFolder scratch("dir_access_unix_rename");
	Ref<DirAccess> access = DirAccess::open(scratch.get_path());
	REQUIRE(access.is_valid());
	REQUIRE(access->make_dir_recursive("target/sub") == OK);
	scratch.write("from.txt", "text");

	CHECK(access->rename("from.txt", "target/to.txt") == OK);
	CHECK_FALSE(access->file_exists("from.txt"));
	CHECK(access->file_exists("target/to.txt"));

	CHECK(access->rename("missing.txt", "other.txt") == FAILED);
	// A slash at the end of a folder name is ignored.
	CHECK(access->rename("target/sub/", "target/moved/") == OK);
	CHECK(access->dir_exists("target/moved"));
}

TEST_CASE("[DirAccessUnix] Links") {
	const ScratchFolder scratch("dir_access_unix_links");
	Ref<DirAccess> access = DirAccess::open(scratch.get_path());
	REQUIRE(access.is_valid());
	REQUIRE(access->make_dir("folder") == OK);
	scratch.write("folder/file.txt", "text");

	CHECK(access->create_link("file.txt", "folder/file_link") == OK);
	CHECK(access->create_link("folder", "folder_link") == OK);
	CHECK(access->create_link("file.txt", "folder/file_link") == FAILED);

	CHECK(access->is_link("folder/file_link"));
	CHECK(access->is_link("folder_link/"));
	CHECK_FALSE(access->is_link("folder/file.txt"));
	CHECK_FALSE(access->is_link("folder"));
	CHECK_FALSE(access->is_link("missing"));

	CHECK(access->read_link("folder/file_link") == "file.txt");
	CHECK(access->read_link("folder/file.txt").is_empty());

	const String folder = scratch.get_path().path_join("folder");
	CHECK(access->is_equivalent(folder, scratch.get_path().path_join("folder_link")));
	CHECK_FALSE(access->is_equivalent(folder, scratch.get_path()));
}

TEST_CASE("[DirAccessUnix] Removing") {
	const ScratchFolder scratch("dir_access_unix_remove");
	Ref<DirAccess> access = DirAccess::open(scratch.get_path());
	REQUIRE(access.is_valid());
	REQUIRE(access->make_dir_recursive("full/inner") == OK);
	scratch.write("full/file.txt", "text");
	REQUIRE(access->create_link("full", "link") == OK);

	CHECK(access->remove("missing") == FAILED);
	// A folder with content stays.
	CHECK(access->remove("full") == FAILED);
	CHECK(access->remove("full/file.txt") == OK);
	CHECK_FALSE(access->file_exists("full/file.txt"));

	// Removing the link leaves the folder it points to.
	CHECK(access->remove("link") == OK);
	CHECK_FALSE(access->is_link("link"));
	CHECK(access->dir_exists("full"));

	CHECK(access->remove("full/inner") == OK);
	CHECK(access->remove("full/") == OK);
	CHECK_FALSE(access->dir_exists("full"));
}

#endif // MACOS_ENABLED || LINUXBSD_ENABLED

} // namespace TestDirAccessUnix

#endif // UNIX_ENABLED
