using System.IO.Compression;

namespace Orblit.Editor.App;

/// <summary>Packs a finished build into one file a tester can be sent.</summary>
internal static class ExportArchive
{
    // The mode a zip keeps for a symbolic link: the link type in the top bits and rwx for everyone.
    const int LinkMode = unchecked((int)(0xA1FFu << 16));

    /// <summary>
    /// Packs a folder into a zip beside it, named for the folder, and returns the zip's path. The zip holds what
    /// is in the folder, so a Mac app is the first thing in it. An old zip of that name goes only once the new one
    /// is whole. A program keeps its execute bit, which the zip carries on Mac and Linux. A symbolic link stays a
    /// link, because a Mac app links the files of its frameworks and a copy of each breaks the app's signature.
    /// </summary>
    public static string Pack(string folder)
    {
        var zip = folder.TrimEnd(Path.DirectorySeparatorChar) + ".zip";
        var part = zip + ".tmp";
        File.Delete(part);
        try
        {
            using (var archive = ZipFile.Open(part, ZipArchiveMode.Create))
            {
                Add(archive, folder, folder);
            }

            File.Move(part, zip, true);
        }
        finally
        {
            File.Delete(part);
        }

        return zip;
    }

    static void Add(ZipArchive archive, string root, string folder)
    {
        foreach (var item in new DirectoryInfo(folder).EnumerateFileSystemInfos())
        {
            var name = Path.GetRelativePath(root, item.FullName).Replace('\\', '/');
            if (item.LinkTarget is { } target)
            {
                var link = archive.CreateEntry(name);
                link.ExternalAttributes = LinkMode;
                using var writer = new StreamWriter(link.Open());
                writer.Write(target);
            }
            else if (item is DirectoryInfo)
            {
                archive.CreateEntry(name + "/");
                Add(archive, root, item.FullName);
            }
            else
            {
                archive.CreateEntryFromFile(item.FullName, name);
            }
        }
    }
}
