using System.Diagnostics;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text.Json;

namespace Nhl3on3Launcher;

/// <summary>Installs a newer release from GitHub over this folder (Update now).
///
/// The release zip (tools/make_release.ps1) is downloaded into .update\ next to the launcher,
/// checked against the SHA-256 GitHub lists for it, and unpacked there. Then each top-level
/// file and folder the release ships (the launcher, buildkit\, roster\, server\, licenses\,
/// README.txt, recomplauncher.json) is swapped in: the old one is moved to .update\old\ and the
/// new one moved into place. Moves on one drive are renames, so this takes a moment and can be
/// undone if one fails; Windows lets a running program's file be renamed, which is how the
/// launcher replaces itself. The player's own portraits (roster\headshots-user\) move into the
/// new roster folder. Everything else stays: the game folder, nhl3on3.exe, nhl3on3.toml,
/// launcher.json, logs, reports, and the achievements in Documents. The new launcher starts,
/// deletes .update\ and offers to rebuild the game.</summary>
static class Updater
{
    public sealed record Asset(string Name, string Url, long Size, string? Sha256);

    /// <summary>What a release names the launcher (AssemblyName in Nhl3on3Launcher.csproj).</summary>
    const string LauncherExe = "NHL 3on3 Launcher.exe";

    static string Root => Path.Combine(AppPaths.BaseDir, ".update");
    static string OldDir => Path.Combine(Root, "old");
    static string NewDir => Path.Combine(Root, "new");
    static string DoneFile => Path.Combine(Root, "updated.json");
    static string KeepFile => Path.Combine(Root, "KEEP.txt");

    /// <summary>The player's, never replaced even if a release held one.</summary>
    static readonly HashSet<string> PlayerOwned = new(StringComparer.OrdinalIgnoreCase)
    {
        "game", "nhl3on3.exe", "nhl3on3.toml", "nhl3on3.build.json", "launcher.json", "video.pending",
        "logs", "reports", ".update",
    };

    /// <summary>The player's portraits, inside the roster folder a release replaces.</summary>
    const string RosterDir = "roster";
    const string UserHeadshots = "headshots-user";

    public sealed class UpdateException(string message) : Exception(message);

    public sealed record Done(string Version, string? Url);

    static Task _cleanup = Task.CompletedTask;

    /// <summary>Set when undoing a failed swap couldn't move everything back: then nothing in
    /// .update\ is deleted, since the player's portraits may be in .update\new.</summary>
    static bool _undoIncomplete;

    /// <summary>At startup: what the last update installed (null if none), and removes .update\
    /// in the background. The launcher that ran the update may still be closing, holding its
    /// old file, so this tries for a while.</summary>
    public static Done? FinishPending()
    {
        if (!Directory.Exists(Root) || File.Exists(KeepFile)) return null;
        Done? done = Json.Load<Done>(DoneFile);
        _cleanup = Task.Run(async () =>
        {
            for (int attempt = 0; attempt < 30; attempt++)
            {
                try
                {
                    if (!Directory.Exists(Root)) return;
                    foreach (var f in new DirectoryInfo(Root).EnumerateFiles("*", SearchOption.AllDirectories))
                        f.Attributes = FileAttributes.Normal;  // read-only files would stop the delete
                    Directory.Delete(Root, recursive: true);
                    return;
                }
                catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
                {
                    await Task.Delay(500);
                }
            }
        });
        return done;
    }

    /// <summary>The release's Windows zip from GitHub's answer (null when it has none). Only a
    /// download from this repository's own releases is accepted.</summary>
    public static Asset? FindZip(JsonElement release)
    {
        if (!release.TryGetProperty("assets", out var assets) || assets.ValueKind != JsonValueKind.Array) return null;
        string prefix = $"{Project.RepoUrl}/releases/download/";
        Asset? best = null;
        foreach (var a in assets.EnumerateArray())
        {
            string name = a.TryGetProperty("name", out var n) ? n.GetString() ?? "" : "";
            string url = a.TryGetProperty("browser_download_url", out var u) ? u.GetString() ?? "" : "";
            if (!name.EndsWith(".zip", StringComparison.OrdinalIgnoreCase) || !url.StartsWith(prefix, StringComparison.Ordinal)) continue;
            long size = a.TryGetProperty("size", out var s) && s.TryGetInt64(out long sz) ? sz : 0;
            string? sha = a.TryGetProperty("digest", out var d) && d.ValueKind == JsonValueKind.String && d.GetString() is { } digest
                          && digest.StartsWith("sha256:", StringComparison.OrdinalIgnoreCase) ? digest[7..].ToLowerInvariant() : null;
            var asset = new Asset(name, url, size, sha);
            if (name.EndsWith("-win-x64.zip", StringComparison.OrdinalIgnoreCase)) return asset;
            best ??= asset;
        }
        return best;
    }

    /// <summary>Downloads, checks and installs release. progress gets 0..1 and what is happening.
    /// Returns the new launcher's path, to start in place of this one. Throws UpdateException
    /// with a message for the player when it can't; then nothing in the folder has changed.
    /// Cancelling works until the files start moving.</summary>
    public static async Task<string> InstallAsync(Project.Release release, Action<double, string> progress, CancellationToken ct)
    {
        if (release.Zip is not { } zip)
            throw new UpdateException("This release has no Windows download on GitHub.");
        await _cleanup;
        if (File.Exists(KeepFile))
            throw new UpdateException($"An earlier update left files to put back in {Root} (KEEP.txt says how). Sort that out first.");
        try
        {
            if (Directory.Exists(Root)) Directory.Delete(Root, recursive: true);
            Directory.CreateDirectory(Root);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            throw new UpdateException($"Couldn't clear the .update folder: {ex.Message}");
        }
        File.SetAttributes(Root, File.GetAttributes(Root) | FileAttributes.Hidden);
        _undoIncomplete = false;

        string zipPath = Path.Combine(Root, zip.Name);
        try
        {
            await DownloadAsync(zip, zipPath, release.Version, progress, ct);
            progress(1, "Unpacking");
            string root = await Task.Run(() => Unpack(zipPath, ct), ct);
            CheckRelease(root, release.Version);
            File.Delete(zipPath);
            ct.ThrowIfCancellationRequested();
            progress(1, "Installing");
            await Task.Run(() => Swap(root));
            Json.Save(DoneFile, new Done(release.Version.ToString(), release.Url));
            return Path.Combine(AppPaths.BaseDir, LauncherExe);
        }
        catch (Exception ex) when (ex is not UpdateException)
        {
            CleanUpFailed();
            if (ex is OperationCanceledException) throw;
            throw new UpdateException(ex switch
            {
                HttpRequestException or TaskCanceledException => "The download stopped: " + ex.Message,
                InvalidDataException => "The download isn't a readable zip file.",
                _ => ex.Message,
            });
        }
        catch (UpdateException)
        {
            CleanUpFailed();
            throw;
        }
    }

    static async Task DownloadAsync(Asset zip, string path, Version version, Action<double, string> progress, CancellationToken ct)
    {
        using var http = new HttpClient { Timeout = Timeout.InfiniteTimeSpan };
        http.DefaultRequestHeaders.UserAgent.ParseAdd("nhl3on3-launcher");
        using var response = await http.GetAsync(zip.Url, HttpCompletionOption.ResponseHeadersRead, ct);
        response.EnsureSuccessStatusCode();
        long total = response.Content.Headers.ContentLength ?? zip.Size;
        using var sha = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        await using (var input = await response.Content.ReadAsStreamAsync(ct))
        await using (var output = File.Create(path))
        {
            var buffer = new byte[1 << 17];
            long done = 0;
            var clock = Stopwatch.StartNew();
            int read;
            // A stalled connection never ends on its own: give up after a minute without data.
            using var stall = CancellationTokenSource.CreateLinkedTokenSource(ct);
            while (true)
            {
                stall.CancelAfter(TimeSpan.FromSeconds(60));
                try { read = await input.ReadAsync(buffer, stall.Token); }
                catch (OperationCanceledException) when (!ct.IsCancellationRequested)
                {
                    throw new UpdateException("The download stopped: GitHub sent nothing for a minute.");
                }
                if (read == 0) break;
                await output.WriteAsync(buffer.AsMemory(0, read), ct);
                sha.AppendData(buffer, 0, read);
                done += read;
                if (clock.ElapsedMilliseconds > 100 || done == total)
                {
                    clock.Restart();
                    progress(total > 0 ? (double)done / total : 0,
                        total > 0 ? $"Downloading {version} · {done / 1048576.0:N0} of {total / 1048576.0:N0} MB" : $"Downloading {version}");
                }
            }
            if (zip.Size > 0 && done != zip.Size)
                throw new UpdateException($"The download ended early ({done / 1048576.0:N0} of {zip.Size / 1048576.0:N0} MB).");
        }
        string hash = Convert.ToHexString(sha.GetHashAndReset()).ToLowerInvariant();
        if (zip.Sha256 != null && hash != zip.Sha256)
            throw new UpdateException("The download doesn't match the checksum GitHub lists for it, so it wasn't installed.");
    }

    /// <summary>Unpacks into .update\new and returns the folder holding the launcher (the zip's
    /// root, or its one top folder if someone repacked it that way).</summary>
    static string Unpack(string zipPath, CancellationToken ct)
    {
        string dest = Path.GetFullPath(NewDir) + Path.DirectorySeparatorChar;
        using (var archive = ZipFile.OpenRead(zipPath))
        {
            foreach (var entry in archive.Entries)
            {
                ct.ThrowIfCancellationRequested();
                string target = Path.GetFullPath(Path.Combine(dest, entry.FullName));
                if (!target.StartsWith(dest, StringComparison.OrdinalIgnoreCase))
                    throw new UpdateException($"The download holds a file outside its folder ({entry.FullName}), so it wasn't installed.");
                if (entry.FullName.EndsWith('/') || entry.FullName.EndsWith('\\'))
                {
                    Directory.CreateDirectory(target);
                    continue;
                }
                Directory.CreateDirectory(Path.GetDirectoryName(target)!);
                entry.ExtractToFile(target, overwrite: true);
            }
        }
        if (File.Exists(Path.Combine(NewDir, LauncherExe))) return NewDir;
        var dirs = Directory.GetDirectories(NewDir);
        if (dirs.Length == 1 && Directory.GetFiles(NewDir).Length == 0 && File.Exists(Path.Combine(dirs[0], LauncherExe))) return dirs[0];
        throw new UpdateException($"The download has no {LauncherExe}, so it wasn't installed.");
    }

    static void CheckRelease(string root, Version version)
    {
        var kit = Json.Load<KitInfo>(Path.Combine(root, "buildkit", "kit.json"));
        if (kit == null || !Project.TryParse(kit.Version, out var v))
            throw new UpdateException("The download has no buildkit, so it wasn't installed.");
        if (v != version)
            throw new UpdateException($"The download holds version {kit.Version}, not {version}, so it wasn't installed.");
    }

    /// <summary>Moves the release's files into place, keeping the old ones in .update\old.
    /// If any move fails, the ones already made are undone.</summary>
    static void Swap(string root)
    {
        Directory.CreateDirectory(OldDir);
        var moves = new List<(string From, string To)>();
        string? headshotsReadme = null;
        try
        {
            foreach (string entry in Directory.EnumerateFileSystemEntries(root).ToList())
            {
                string name = Path.GetFileName(entry);
                if (PlayerOwned.Contains(name)) continue;
                string target = Path.Combine(AppPaths.BaseDir, name);
                if (name.Equals(RosterDir, StringComparison.OrdinalIgnoreCase) && Directory.Exists(entry))
                    headshotsReadme = KeepUserHeadshots(entry, target, moves);
                if (File.Exists(target) || Directory.Exists(target)) Move(target, Path.Combine(OldDir, name), moves);
                Move(entry, target, moves);
            }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            for (int i = moves.Count - 1; i >= 0; i--)
            {
                try { MoveOnce(moves[i].To, moves[i].From); }
                catch (Exception) { _undoIncomplete = true; }  // best effort; the rest still goes back
            }
            throw new UpdateException(
                $"A file in the launcher's folder is in use ({ex.Message}). Close the game and anything else using that folder, then try again.");
        }
        // The release's README for the portraits folder, over the player's copy of the old one.
        if (headshotsReadme != null)
        {
            try { File.WriteAllText(Path.Combine(AppPaths.BaseDir, RosterDir, UserHeadshots, "README.txt"), headshotsReadme); }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { }  // only a readme
        }
    }

    /// <summary>Moves the player's roster\headshots-user\ into the new roster folder in place of
    /// the release's empty one, so it travels with the swap (and back, on an undo). Returns the
    /// release's README for that folder, to write once the swap is done.</summary>
    static string? KeepUserHeadshots(string newRoster, string liveRoster, List<(string, string)> moves)
    {
        string live = Path.Combine(liveRoster, UserHeadshots);
        if (!Directory.Exists(live)) return null;
        string shipped = Path.Combine(newRoster, UserHeadshots);
        string? readme = null;
        if (Directory.Exists(shipped))
        {
            string readmePath = Path.Combine(shipped, "README.txt");
            if (File.Exists(readmePath)) readme = File.ReadAllText(readmePath);
            Directory.Delete(shipped, recursive: true);  // in .update\new: only the release's copy
        }
        Move(live, shipped, moves);
        return readme;
    }

    /// <summary>A virus scanner looking at a new file can hold it for a moment: tries for about two seconds.</summary>
    static void Move(string from, string to, List<(string, string)> moves)
    {
        for (int attempt = 1; ; attempt++)
        {
            try
            {
                MoveOnce(from, to);
                moves.Add((from, to));
                return;
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException && attempt < 10)
            {
                Thread.Sleep(200);
            }
        }
    }

    static void MoveOnce(string from, string to)
    {
        if (Directory.Exists(from)) Directory.Move(from, to);
        else File.Move(from, to);
    }

    /// <summary>After a failed update: removes the download, but keeps .update\old if an undo
    /// left anything there, marked with KEEP.txt so no clean-up deletes it.</summary>
    static void CleanUpFailed()
    {
        try
        {
            if (_undoIncomplete)
            {
                File.WriteAllText(KeepFile,
                    "An update couldn't be undone completely. The files in the \"old\" folder belong next to the launcher: " +
                    "move them back. If roster\\headshots-user is missing next to the launcher, your portraits are in " +
                    "new\\roster\\headshots-user: move that folder back too. Then delete this .update folder.\r\n");
                return;
            }
            bool oldLeft = Directory.Exists(OldDir) && Directory.EnumerateFileSystemEntries(OldDir).Any();
            if (!oldLeft) { if (Directory.Exists(Root)) Directory.Delete(Root, recursive: true); }
            else
            {
                if (Directory.Exists(NewDir)) Directory.Delete(NewDir, recursive: true);
                File.WriteAllText(KeepFile,
                    "An update couldn't be undone completely. The files in the \"old\" folder belong next to the launcher: " +
                    "move them back, then delete this .update folder.\r\n");
            }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { }
    }
}
