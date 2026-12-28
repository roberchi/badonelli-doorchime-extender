using System.Text.Json;
using Microsoft.Win32;

namespace Intercom;

public sealed class Settings
{
    public string Host { get; set; } = "intercom.local";
    public int Port { get; set; } = 7777;
    public bool PlayIntercomSound { get; set; }

    private static readonly string FilePath = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "Intercom",
        "settings.json");

    public static Settings Load()
    {
        try { return JsonSerializer.Deserialize<Settings>(File.ReadAllText(FilePath)) ?? new(); }
        catch (Exception e) when (e is IOException or JsonException or UnauthorizedAccessException) { return new(); }
    }

    public void Save()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(FilePath)!);
        File.WriteAllText(FilePath, JsonSerializer.Serialize(this));
    }

    // Automatic startup for the current user: administrator rights are not required.
    private const string StartupKey = @"Software\Microsoft\Windows\CurrentVersion\Run";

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
