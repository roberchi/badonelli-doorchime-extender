using System.Text.Json;
using Microsoft.Win32;

namespace Intercom;

/// <summary>
/// User settings, stored as JSON in %AppData%\Intercom\settings.json.
/// </summary>
public sealed class Settings
{
    // Name or IP address of the device; the .local name is resolved by Windows (mDNS).
    public string Host { get; set; } = "intercom.local";
    // Must match the TCP port set in the device portal. Not in the menu: edit settings.json.
    public int Port { get; set; } = 7777;
    // Play the embedded intercom recording instead of the standard notification sound.
    public bool PlayIntercomSound { get; set; }

    private static readonly string FilePath = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "Intercom",
        "settings.json");

    // Reads the settings; a missing or damaged file gives the defaults.
    public static Settings Load()
    {
        try { return JsonSerializer.Deserialize<Settings>(File.ReadAllText(FilePath)) ?? new(); }
        catch (Exception e) when (e is IOException or JsonException or UnauthorizedAccessException) { return new(); }
    }

    // Writes the settings, creating the folder if needed.
    public void Save()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(FilePath)!);
        File.WriteAllText(FilePath, JsonSerializer.Serialize(this));
    }

    // Automatic startup for the current user: administrator rights are not required.
    private const string StartupKey = @"Software\Microsoft\Windows\CurrentVersion\Run";

    // Start with Windows: a value in the current user's Run key (no administrator rights).
    public static bool StartWithWindows
    {
        get
        {
            using var key = Registry.CurrentUser.OpenSubKey(StartupKey);
            return key?.GetValue("Intercom") is not null;
        }
        set
        {
            using var key = Registry.CurrentUser.CreateSubKey(StartupKey);
            if (value) key.SetValue("Intercom", $"\"{Environment.ProcessPath}\"");
            else key.DeleteValue("Intercom", throwOnMissingValue: false);
        }
    }
}
