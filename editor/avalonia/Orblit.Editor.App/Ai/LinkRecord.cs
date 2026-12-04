using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// How a program outside the editor finds the live link: the port it listens on and the token it asks for. The file
/// sits in the per-user folder, not in the project, so a token never lands in version control. Only its owner can read it.
/// </summary>
internal sealed record LinkRecord(int Port, string Token)
{
    /// <summary>A token an attacker on the same machine cannot guess.</summary>
    // Randomness is not injected here, because no test needs a fixed token and a fixable token is a guessable one.
    public static string NewToken() => Convert.ToHexString(RandomNumberGenerator.GetBytes(32));

    /// <summary>One file for each project, named by a hash of its full path, so two open editors never share one.</summary>
    public static string PathFor(string folder, string project)
    {
        var full = Path.TrimEndingDirectorySeparator(Path.GetFullPath(project));
        var name = Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(full)))[..16];
        return Path.Combine(folder, "link", $"{name}.json");
    }

    public void Write(string file)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(file)!); // a full path always has a parent folder
        var options = new FileStreamOptions { Mode = FileMode.Create, Access = FileAccess.Write };
        if (!OperatingSystem.IsWindows())
        {
            // The mode is set at creation, so the file is never readable by anyone else, not even for a moment.
            options.UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite;
        }
        using var stream = new FileStream(file, options);
        JsonSerializer.Serialize(stream, this);
    }

    /// <summary>The record, or null when there is no editor listening for the project.</summary>
    public static LinkRecord? Read(string file)
    {
        try
        {
            using var stream = File.OpenRead(file);
            return JsonSerializer.Deserialize<LinkRecord>(stream);
        }
        catch (Exception e) when (e is IOException or JsonException or UnauthorizedAccessException)
        {
            return null;
        }
    }
}
