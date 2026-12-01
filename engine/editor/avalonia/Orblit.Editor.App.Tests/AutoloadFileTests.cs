namespace Orblit.Editor.App.Tests;

public sealed class AutoloadFileTests : IDisposable
{
    const string Others = "; Engine settings\nconfig_version=5\n\n[application]\n\nconfig/name=\"Cube\"\n";

    readonly string _folder = Path.Combine(Path.GetTempPath(), $"orblit_autoload_{Guid.NewGuid():N}");

    public AutoloadFileTests() => Directory.CreateDirectory(_folder);

    public void Dispose() => Directory.Delete(_folder, true);

    void Write(string text) => File.WriteAllText(Path.Combine(_folder, "project.orblit"), text);

    string Text() => File.ReadAllText(Path.Combine(_folder, "project.orblit"));

    [Fact]
    public void The_entries_of_globals_are_read_in_file_order()
    {
        Write(Others + "\n[globals]\n\nSound=\"*res://sound.cs\"\nHud=\"uid://abc\"\n\n[rendering]\n\nx=\"y\"\n");

        Assert.Equal([("Sound", "*res://sound.cs"), ("Hud", "uid://abc")], AutoloadFile.Read(_folder));
    }

    [Fact]
    public void A_project_with_no_globals_has_no_entries()
    {
        Write(Others);

        Assert.Empty(AutoloadFile.Read(_folder));
    }

    [Fact]
    public void A_write_replaces_the_entries_and_keeps_every_other_line()
    {
        Write(Others + "\n[globals]\n\n; loads first\nSound=\"*res://sound.cs\"\nHud=\"uid://abc\"\n\n[rendering]\n\nx=\"y\"\n");

        AutoloadFile.Write(_folder, [("Hud", "uid://abc"), ("Sound", "*res://sound.cs")]);

        Assert.Equal(Others + "\n[globals]\n\n; loads first\nHud=\"uid://abc\"\nSound=\"*res://sound.cs\"\n\n[rendering]\n\nx=\"y\"\n", Text());
    }

    [Fact]
    public void The_first_entry_adds_the_section_and_the_last_one_out_takes_it_away()
    {
        Write(Others);

        AutoloadFile.Write(_folder, [("Sound", "*res://sound.cs")]);

        Assert.Equal(Others + "\n[globals]\n\nSound=\"*res://sound.cs\"\n", Text());

        AutoloadFile.Write(_folder, []);

        Assert.Equal(Others, Text());
    }

    [Fact]
    public void A_file_with_Windows_line_ends_keeps_them_when_it_is_written()
    {
        const string File = "; Engine settings\nconfig_version=5\n\n[globals]\n\nSound=\"*res://sound.cs\"\n\n[rendering]\n\nx=\"y\"\n";
        Write(File.Replace("\n", "\r\n"));

        AutoloadFile.Write(_folder, [("Sound", "*res://sound.cs"), ("Hud", "uid://abc")]);

        Assert.Equal(File.Replace("Sound=\"*res://sound.cs\"\n", "Sound=\"*res://sound.cs\"\nHud=\"uid://abc\"\n").Replace("\n", "\r\n"), Text());
        Assert.Equal([("Sound", "*res://sound.cs"), ("Hud", "uid://abc")], AutoloadFile.Read(_folder));
    }
}
