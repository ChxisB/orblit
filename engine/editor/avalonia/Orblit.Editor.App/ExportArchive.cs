using System.IO.Compression;

namespace Orblit.Editor.App;

/// <summary>Packs a finished build into one file a tester can be sent.</summary>
internal static class ExportArchive
{
    /// <summary>
    /// Packs a folder into a zip beside it, named for the folder, and returns the zip's path. The zip holds what
    /// is in the folder, so a Mac app is the first thing in it. An old zip of that name goes only once the new one
    /// is whole. A program keeps its execute bit, which a zip from this .NET carries on Mac and Linux.
    /// shortcut: a symbolic link inside the folder is packed as the file it points to, so an app that links its
    /// frameworks grows in the zip. Pack with the link kept when an export needs it.
    /// </summary>
    public static string Pack(string folder)
    {
        var zip = folder.TrimEnd(Path.DirectorySeparatorChar) + ".zip";
        var part = zip + ".tmp";
        File.Delete(part);
        try
        {
            ZipFile.CreateFromDirectory(folder, part);
            File.Move(part, zip, true);
        }
        finally
        {
            File.Delete(part);
        }

        return zip;
    }
}
