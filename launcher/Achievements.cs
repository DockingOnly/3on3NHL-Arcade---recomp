using System.Globalization;
using System.Text.Json;
using System.Text.RegularExpressions;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace Nhl3on3Launcher;

/// <summary>The achievements page: the list the game writes at every start
/// (Documents\nhl3on3\achievements\58410975.list.json, with icons\*.png) and the unlocks the
/// runtime saves beside it (58410975.toml, one [unlocked.&lt;id&gt;] table with a filetime each).</summary>
static partial class Achievements
{
    const string TitleId = "58410975";

    public sealed class Entry
    {
        public string Name { get; init; } = "";
        public string Description { get; init; } = "";
        public int Gamerscore { get; init; }
        public ImageSource? Icon { get; init; }
        public DateTime? UnlockedAt { get; init; }

        public bool Unlocked => UnlockedAt != null;
        public string Points => $"{Gamerscore}G";
        public string Status => UnlockedAt is not { } at ? "Locked"
            : at == DateTime.MinValue ? "Unlocked" : $"Unlocked {at:d MMM yyyy}";
        public double IconOpacity => Unlocked ? 1.0 : 0.35;
    }

    public sealed record Summary(List<Entry> Entries, int Earned, int Total, int EarnedPoints, int TotalPoints);

    sealed class ListFile
    {
        public List<Item> Achievements { get; set; } = new();

        public sealed class Item
        {
            public uint Id { get; set; }
            public string Name { get; set; } = "";
            public string Description { get; set; } = "";
            public string Locked_Description { get; set; } = "";
            public int Gamerscore { get; set; }
            public string Icon { get; set; } = "";
        }
    }

    static string Dir => Path.Combine(AppPaths.UserDataDir, "achievements");

    /// <summary>Null until the game has run once with this version (it writes the list).</summary>
    public static Summary? Load()
    {
        string listPath = Path.Combine(Dir, $"{TitleId}.list.json");
        ListFile? list;
        try
        {
            if (!File.Exists(listPath)) return null;
            list = JsonSerializer.Deserialize<ListFile>(File.ReadAllText(listPath), Json.Options);
        }
        catch (Exception ex) when (ex is IOException or JsonException or UnauthorizedAccessException) { return null; }
        if (list == null || list.Achievements.Count == 0) return null;

        var unlocked = LoadUnlocks();
        var entries = list.Achievements
            .Select(a => new Entry
            {
                Name = a.Name,
                Description = a.Description,
                Gamerscore = a.Gamerscore,
                Icon = LoadIcon(a.Icon),
                UnlockedAt = unlocked.TryGetValue(a.Id, out var at) ? at : null,
            })
            // Earned first (newest first), then the rest in the game's order.
            .OrderByDescending(e => e.UnlockedAt ?? DateTime.MinValue)
            .ToList();
        return new Summary(entries, entries.Count(e => e.Unlocked), entries.Count,
            entries.Where(e => e.Unlocked).Sum(e => e.Gamerscore), entries.Sum(e => e.Gamerscore));
    }

    [GeneratedRegex(@"^\s*\[unlocked\.(\d+)\]\s*$")]
    private static partial Regex TableLine();

    [GeneratedRegex(@"^\s*filetime\s*=\s*(\d+)\s*$")]
    private static partial Regex FiletimeLine();

    static Dictionary<uint, DateTime> LoadUnlocks()
    {
        var result = new Dictionary<uint, DateTime>();
        string path = Path.Combine(Dir, $"{TitleId}.toml");
        try
        {
            if (!File.Exists(path)) return result;
            uint? current = null;
            foreach (string line in File.ReadAllLines(path))
            {
                if (TableLine().Match(line) is { Success: true } table)
                {
                    current = uint.Parse(table.Groups[1].Value, CultureInfo.InvariantCulture);
                    result[current.Value] = DateTime.MinValue;
                }
                else if (current is { } id && FiletimeLine().Match(line) is { Success: true } time &&
                         long.TryParse(time.Groups[1].Value, NumberStyles.None, CultureInfo.InvariantCulture, out long ft))
                {
                    try { result[id] = DateTime.FromFileTimeUtc(ft).ToLocalTime(); }
                    catch (ArgumentOutOfRangeException) { }
                }
                else if (line.TrimStart().StartsWith('[')) current = null;
            }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { }
        return result;
    }

    static ImageSource? LoadIcon(string relative)
    {
        if (string.IsNullOrEmpty(relative)) return null;
        string path = Path.Combine(Dir, relative.Replace('/', Path.DirectorySeparatorChar));
        if (!File.Exists(path)) return null;
        try
        {
            var image = new BitmapImage();
            image.BeginInit();
            image.CacheOption = BitmapCacheOption.OnLoad; // don't keep the file open
            image.UriSource = new Uri(path);
            image.EndInit();
            image.Freeze();
            return image;
        }
        catch (Exception ex) when (ex is IOException or NotSupportedException or UnauthorizedAccessException) { return null; }
    }
}
