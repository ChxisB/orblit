/**************************************************************************/
/*  dir_access_unix_fstype.cpp                                            */

#include "dir_access_unix_fstype.h"

#ifdef UNIX_ENABLED

namespace {

struct FilesystemName {
	uint32_t magic;
	const char *name;
};

// The magic numbers that statfs reports on Linux, ordered by name.
// A name appears twice when its file system has two numbers.
const FilesystemName filesystem_names[] = {
	{ 0x5a3c69f0, "AAFS" },
	{ 0x0000adf5, "ADFS" },
	{ 0x0000adff, "AFFS" },
	{ 0x5346414f, "AFS" },
	{ 0x6b414653, "AFS" },
	{ 0x09041934, "ANON_INODE" },
	{ 0x00000187, "AUTOFS" },
	{ 0xca451a4e, "BCACHEFS" },
	{ 0x62646576, "BDEVFS" },
	{ 0x6c6f6f70, "BINDERFS" },
	{ 0x42494e4d, "BINFMTFS" },
	{ 0xcafe4a11, "BPF_FS" },
	{ 0x73727279, "BTRFS" },
	{ 0x9123683e, "BTRFS" },
	{ 0x00c36400, "CEPH" },
	{ 0x0027e0eb, "CGROUP" },
	{ 0x63677270, "CGROUP2" },
	{ 0xff534d42, "CIFS" },
	{ 0x73757245, "CODA" },
	{ 0x28cd3d45, "CRAMFS" },
	{ 0x453dcd28, "CRAMFS" },
	{ 0x64646178, "DAXFS" },
	{ 0x64626720, "DEBUGFS" },
	{ 0x454d444d, "DEVMEM" },
	{ 0x00001cd1, "DEVPTS" },
	{ 0x444d4142, "DMA_BUF" },
	{ 0x0000f15f, "ECRYPTFS" },
	{ 0xde5e81e4, "EFIVARFS" },
	{ 0x00414a53, "EFS" },
	{ 0xe0f5e1e2, "EROFS" },
	{ 0x2011bab0, "EXFAT" },
	{ 0x0000ef53, "EXTFS" },
	{ 0xf2f52010, "F2FS" },
	{ 0x00004d44, "FAT32" },
	{ 0x65735546, "FUSE" },
	{ 0x0bad1dea, "FUTEXFS" },
	{ 0x00c0ffee, "HOSTFS" },
	{ 0xf995e849, "HPFS" },
	{ 0x958458f6, "HUGETLBFS" },
	{ 0x00009660, "ISOFS" },
	{ 0x000072b6, "JFFS2" },
	{ 0x11307854, "MTD_INODE" },
	{ 0x0000564c, "NCP" },
	{ 0x00006969, "NFS" },
	{ 0x00003434, "NILFS" },
	{ 0x6e736673, "NSFS" },
	{ 0x7461636f, "OCFS2" },
	{ 0x00009fa1, "OPENPROM" },
	{ 0x794c7630, "OVERLAYFS" },
	{ 0x50494446, "PID_FS" },
	{ 0x50495045, "PIPEFS" },
	{ 0x00009fa0, "PROC" },
	{ 0x6165676c, "PSTOREFS" },
	{ 0x0000002f, "QNX4" },
	{ 0x68191122, "QNX6" },
	{ 0x858458f6, "RAMFS" },
	{ 0x07655821, "RDTGROUP" },
	{ 0x52654973, "REISERFS" },
	{ 0x5345434d, "SECRETMEM" },
	{ 0x73636673, "SECURITYFS" },
	{ 0xf97cff8c, "SELINUX" },
	{ 0x43415d53, "SMACK" },
	{ 0x0000517b, "SMB" },
	{ 0x534f434b, "SOCKFS" },
	{ 0x73717368, "SQUASHFS" },
	{ 0x62656572, "SYSFS" },
	{ 0x01021994, "TMPFS" },
	{ 0x74726163, "TRACEFS" },
	{ 0x15013346, "UDF" },
	{ 0x00009fa2, "USBDEVICE" },
	{ 0x01021997, "V9FS" },
	{ 0xabba1974, "XENFS" },
	{ 0x58465342, "XFS" },
	{ 0x5a4f4653, "ZONEFS" },
};

} // namespace

const char *unix_filesystem_name(uint32_t in_magic) {
	for (const FilesystemName &entry : filesystem_names) {
		if (entry.magic == in_magic) {
			return entry.name;
		}
	}
	return "";
}

#endif // UNIX_ENABLED
