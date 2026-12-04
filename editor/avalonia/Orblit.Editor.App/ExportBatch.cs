using System.ComponentModel;

namespace Orblit.Editor.App;

/// <summary>One export to run: the preset's name and the path it writes to. A development job is a debug build.</summary>
internal sealed record ExportJob(string Preset, string Path)
{
    public bool Development { get; init; }
}

/// <summary>How a job ended. The failure is the reason, or null when the export worked.</summary>
internal sealed record ExportResult(ExportJob Job, string? Failure);

/// <summary>Exports several presets into one folder, a subfolder each, and carries on past one that fails.</summary>
internal static class ExportBatch
{
    /// <summary>
    /// One job per preset, writing to the folder, then a subfolder named for the preset, then the file name of the
    /// preset's own path, or the preset's name and its platform's extension when it has none. Throws <see cref="InvalidOperationException"/>
    /// when two presets would share a subfolder, because the second export would overwrite the first.
    /// </summary>
    public static IReadOnlyList<ExportJob> Plan(IReadOnlyList<ExportPreset> presets, string folder)
    {
        // Case is ignored because a build folder is often unpacked on a Mac or a Windows computer, which do not tell them apart.
        var clash = presets
            .GroupBy(preset => FolderName(preset.Name), StringComparer.OrdinalIgnoreCase)
            .FirstOrDefault(group => group.Count() > 1);
        if (clash is not null)
        {
            throw new InvalidOperationException($"{string.Join(" and ", clash.Select(preset => preset.Name))} would export to the same folder.");
        }

        return [.. presets.Select(preset => new ExportJob(preset.Name, System.IO.Path.Combine(folder, FolderName(preset.Name), FolderName(FileName(preset)))))];
    }

    /// <summary>
    /// Runs the jobs one after another with the export that does one, and reports each. An export failure is
    /// recorded and the next job still runs. A fault the exports do not expect is recorded with its type, so one
    /// bad preset does not lose the rest of the batch. A cancel goes on up.
    /// </summary>
    public static async Task<IReadOnlyList<ExportResult>> Run(IReadOnlyList<ExportJob> jobs, Func<ExportJob, Task> export, Action<ExportJob>? started = null)
    {
        List<ExportResult> results = [];
        foreach (var job in jobs)
        {
            started?.Invoke(job);
            try
            {
                await export(job);
                results.Add(new ExportResult(job, null));
            }
            catch (Exception error) when (error is not OperationCanceledException)
            {
                results.Add(new ExportResult(job, Reason(error)));
            }
        }

        return results;
    }

    // The type is said for a fault the exports do not expect, because its message alone, such as a null reference, does not say where to look.
    static string Reason(Exception error) =>
        error is InvalidOperationException or IOException or UnauthorizedAccessException or Win32Exception ? error.Message : $"{error.GetType().Name}: {error.Message}";

    // The engine wants an extension on the file, so a preset with no path takes its platform's.
    static string FileName(ExportPreset preset)
    {
        var name = System.IO.Path.GetFileName(preset.Path);
        var platform = ExportPlatform.All.FirstOrDefault(known => known.Name == preset.Platform);
        return name.Length > 0 ? name : preset.Name + System.IO.Path.GetExtension(platform?.Path ?? "");
    }

    /// <summary>
    /// A preset's name as a folder name. A name from a hand-edited export_presets.cfg must not climb out of the
    /// folder or hold what a file name cannot.
    /// </summary>
    public static string FolderName(string name)
    {
        var cleaned = string.Concat(name.Select(c => c is '/' or '\\' || System.IO.Path.GetInvalidFileNameChars().Contains(c) ? '_' : c));
        return cleaned is "" or "." or ".." ? "_" : cleaned;
    }
}
