using System.IO.Compression;

namespace Orblit.Editor.App.Tests;

public sealed class ExportArchiveTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit-zip").FullName;

    public void Dispose() => Directory.Delete(_root, true);

    string Build()
    {
        var folder = Path.Combine(_root, "macOS");
        Directory.CreateDirectory(Path.Combine(folder, "Game.app", "Contents"));
        File.WriteAllText(Path.Combine(folder, "Game.app", "Contents", "Info.plist"), "plist");
        File.WriteAllText(Path.Combine(folder, "readme.txt"), "hello");
        return folder;
    }

    [Fact]
    public void A_folder_packs_into_a_zip_beside_it_that_unpacks_to_the_same_tree()
    {
        var folder = Build();

        var zip = ExportArchive.Pack(folder);

        Assert.Equal(Path.Combine(_root, "macOS.zip"), zip);
        var unpacked = Path.Combine(_root, "unpacked");
        ZipFile.ExtractToDirectory(zip, unpacked);
        Assert.Equal("plist", File.ReadAllText(Path.Combine(unpacked, "Game.app", "Contents", "Info.plist")));
        Assert.Equal("hello", File.ReadAllText(Path.Combine(unpacked, "readme.txt")));
        Assert.Equal(2, Directory.GetFiles(unpacked, "*", SearchOption.AllDirectories).Length);
    }

    [Fact]
    public void A_program_keeps_its_execute_bit_through_the_zip()
    {
        // Windows has no execute bit to keep.
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var folder = Build();
        var program = Path.Combine(folder, "Game.x86_64");
        File.WriteAllText(program, "#!/bin/sh\n");
        File.SetUnixFileMode(program, UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute | UnixFileMode.GroupRead | UnixFileMode.OtherRead);

        var zip = ExportArchive.Pack(folder);

        var unpacked = Path.Combine(_root, "unpacked");
        ZipFile.ExtractToDirectory(zip, unpacked);
        Assert.True(File.GetUnixFileMode(Path.Combine(unpacked, "Game.x86_64")).HasFlag(UnixFileMode.UserExecute));
        Assert.False(File.GetUnixFileMode(Path.Combine(unpacked, "readme.txt")).HasFlag(UnixFileMode.UserExecute));
    }

    [Fact]
    public void A_symbolic_link_is_packed_as_a_link_and_not_as_a_second_copy()
    {
        // The Mac exporter links the files of a framework, and Windows needs a privilege to make a link.
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var folder = Build();
        var frameworks = Path.Combine(folder, "Game.app", "Contents", "Frameworks");
        Directory.CreateDirectory(Path.Combine(frameworks, "A"));
        File.WriteAllText(Path.Combine(frameworks, "A", "lib.dylib"), "code");
        File.CreateSymbolicLink(Path.Combine(frameworks, "Current"), "A");
        File.CreateSymbolicLink(Path.Combine(frameworks, "lib.dylib"), "A/lib.dylib");

        var zip = ExportArchive.Pack(folder);

        using var archive = ZipFile.OpenRead(zip);
        var current = archive.GetEntry("Game.app/Contents/Frameworks/Current")!;
        Assert.Equal(0xA000, (current.ExternalAttributes >>> 16) & 0xF000);
        using (var reader = new StreamReader(current.Open()))
        {
            Assert.Equal("A", reader.ReadToEnd());
        }

        var file = archive.GetEntry("Game.app/Contents/Frameworks/lib.dylib")!;
        Assert.Equal(0xA000, (file.ExternalAttributes >>> 16) & 0xF000);
        Assert.DoesNotContain(archive.Entries, entry => entry.FullName.StartsWith("Game.app/Contents/Frameworks/Current/", StringComparison.Ordinal));
        Assert.Equal(4, archive.GetEntry("Game.app/Contents/Frameworks/A/lib.dylib")!.Length);
    }

    [Fact]
    public void An_empty_folder_is_kept()
    {
        var folder = Build();
        Directory.CreateDirectory(Path.Combine(folder, "empty"));

        var zip = ExportArchive.Pack(folder);

        using var archive = ZipFile.OpenRead(zip);
        Assert.Contains(archive.Entries, entry => entry.FullName == "empty/");
    }

    [Fact]
    public void An_old_zip_is_replaced_and_no_part_file_is_left()
    {
        var folder = Build();
        File.WriteAllText(Path.Combine(_root, "macOS.zip"), "not a zip");

        var zip = ExportArchive.Pack(folder);

        using (var archive = ZipFile.OpenRead(zip))
        {
            Assert.Contains(archive.Entries, entry => entry.FullName == "readme.txt");
        }

        Assert.Equal(["macOS", "macOS.zip"], Directory.GetFileSystemEntries(_root).Select(Path.GetFileName).Order());
    }

    [Fact]
    public void A_missing_folder_throws_and_leaves_an_old_zip_alone()
    {
        File.WriteAllText(Path.Combine(_root, "gone.zip"), "old");

        Assert.Throws<DirectoryNotFoundException>(() => ExportArchive.Pack(Path.Combine(_root, "gone")));

        Assert.Equal("old", File.ReadAllText(Path.Combine(_root, "gone.zip")));
        Assert.False(File.Exists(Path.Combine(_root, "gone.zip.tmp")));
    }
}
