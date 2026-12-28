using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Media;
using System.Windows.Forms;
using Microsoft.Toolkit.Uwp.Notifications;

namespace Intercom;

internal static class Program
{
    [STAThread]
    private static void Main()
    {
        using var singleInstance = new Mutex(true, @"Local\IntercomWindows", out bool isFirst);
        if (!isFirst) return;

        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new TrayIcon());
    }
}

internal sealed class TrayIcon : ApplicationContext
{
    private readonly SynchronizationContext _ui =
        new WindowsFormsSynchronizationContext();
    private readonly Settings _settings = Settings.Load();
    private readonly Stream _ringtone = typeof(TrayIcon).Assembly
        .GetManifestResourceStream("Intercom.Ringtone.wav")
        ?? throw new InvalidOperationException("The intercom ringtone resource is missing.");
    private readonly SoundPlayer _ringtonePlayer;
    private readonly Icon _green = CreateDot(Color.LimeGreen);
    private readonly Icon _gray = CreateDot(Color.Gray);
    private readonly NotifyIcon _notifyIcon;
    private readonly ToolStripMenuItem _status =
        new("Not connected") { Enabled = false };
    private readonly ToolStripMenuItem _lastRing =
        new("No ring received") { Enabled = false };
    private CancellationTokenSource _stop = new();

    public TrayIcon()
    {
        _ringtonePlayer = new SoundPlayer(_ringtone);
        var startWithWindows = new ToolStripMenuItem("Start with Windows")
        {
            Checked = Settings.StartWithWindows
        };
        startWithWindows.Click += (_, _) =>
            startWithWindows.Checked =
                Settings.StartWithWindows = !startWithWindows.Checked;

        var playIntercomSound = new ToolStripMenuItem("Play intercom ringtone")
        {
            Checked = _settings.PlayIntercomSound
        };
        playIntercomSound.Click += (_, _) =>
        {
            _settings.PlayIntercomSound = !playIntercomSound.Checked;
            _settings.Save();
            playIntercomSound.Checked = _settings.PlayIntercomSound;
        };

        var menu = new ContextMenuStrip();
        menu.Items.Add(_status);
        menu.Items.Add(_lastRing);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("Test notification", null,
            (_, _) => ShowToast(DateTime.Now));
        menu.Items.Add("ESP32 address...", null,
            (_, _) => ChangeAddress());
        menu.Items.Add(playIntercomSound);
        menu.Items.Add(startWithWindows);
        menu.Items.Add("Exit", null, (_, _) => Exit());

        _notifyIcon = new NotifyIcon
        {
            Icon = _gray,
            Text = "Intercom",
            ContextMenuStrip = menu,
            Visible = true
        };
        Connect();
    }

    private void Connect()
    {
        _stop.Cancel();
        _stop = new CancellationTokenSource();
        CancellationToken stop = _stop.Token;

        var client = new IntercomClient(_settings.Host, _settings.Port);
        // Network events arrive on another thread; return to the UI thread.
        client.StatusChanged += connected =>
            _ui.Post(_ =>
            {
                if (!stop.IsCancellationRequested)
                    UpdateStatus(connected);
            }, null);
        client.RingReceived += time =>
            _ui.Post(_ =>
            {
                if (stop.IsCancellationRequested) return;
                _lastRing.Text =
                    $"Last ring: {time:MM/dd HH:mm}";
                ShowToast(time);
            }, null);

        UpdateStatus(false);
        _ = Task.Run(() => client.RunAsync(stop));
    }

    private void UpdateStatus(bool connected)
    {
        _status.Text = connected ?
            $"Connected to {_settings.Host}" :
            $"Searching for {_settings.Host}...";
        _notifyIcon.Icon = connected ? _green : _gray;
        _notifyIcon.Text = connected ?
            "Intercom: connected" :
            "Intercom: not connected";
    }

    private void ShowToast(DateTime time)
    {
        var toast = new ToastContentBuilder()
            .AddAppLogoOverride(
                GetNotificationLogoUri(),
                ToastGenericAppLogoCrop.Circle,
                "Intercom bell")
            .AddText("Someone is at the intercom", AdaptiveTextStyle.Title)
            .AddText($"At {time:HH:mm:ss}", AdaptiveTextStyle.Caption);

        if (_settings.PlayIntercomSound)
            toast.AddAudio(new ToastAudio { Silent = true });
        else
            toast.AddAudio(new Uri("ms-winsoundevent:Notification.Looping.Call"), loop: false);

        toast.Show();

        if (_settings.PlayIntercomSound)
        {
            try
            {
                if (!_ringtonePlayer.IsLoadCompleted)
                    _ringtonePlayer.Load();
                _ringtonePlayer.Play();
            }
            catch (Exception e) when (e is IOException or InvalidOperationException or TimeoutException)
            {
                MessageBox.Show($"Could not play the intercom ringtone: {e.Message}",
                    "Intercom", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }

    private static Uri GetNotificationLogoUri()
    {
        var directory = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "Intercom");
        Directory.CreateDirectory(directory);
        var iconPath = Path.Combine(directory, "notification-logo.png");
        if (!File.Exists(iconPath))
        {
            using var bitmap = new Bitmap(128, 128);
            using var graphics = Graphics.FromImage(bitmap);
            graphics.SmoothingMode = SmoothingMode.AntiAlias;
            graphics.Clear(Color.Transparent);

            using var background = new SolidBrush(Color.FromArgb(22, 38, 64));
            graphics.FillEllipse(background, 3, 3, 122, 122);

            using var bellBrush = new SolidBrush(Color.FromArgb(246, 249, 255));
            using var bell = new GraphicsPath();
            bell.AddBezier(
                new Point(64, 29), new Point(59, 29), new Point(55, 33), new Point(55, 39));
            bell.AddBezier(
                new Point(55, 39), new Point(44, 44), new Point(39, 53), new Point(39, 64));
            bell.AddLine(39, 64, 39, 73);
            bell.AddBezier(
                new Point(39, 73), new Point(39, 79), new Point(34, 84), new Point(29, 87));
            bell.AddLine(29, 87, 99, 87);
            bell.AddBezier(
                new Point(99, 87), new Point(94, 84), new Point(89, 79), new Point(89, 73));
            bell.AddLine(89, 73, 89, 64);
            bell.AddBezier(
                new Point(89, 64), new Point(89, 53), new Point(84, 44), new Point(73, 39));
            bell.AddBezier(
                new Point(73, 39), new Point(73, 33), new Point(69, 29), new Point(64, 29));
            bell.CloseFigure();
            graphics.FillPath(bellBrush, bell);

            using var clapperBrush = new SolidBrush(Color.FromArgb(62, 210, 190));
            graphics.FillEllipse(clapperBrush, 57, 89, 14, 14);
            bitmap.Save(iconPath, ImageFormat.Png);
        }

        return new Uri(iconPath);
    }

    private void ChangeAddress()
    {
        using var form = new Form
        {
            Text = "ESP32 address",
            ClientSize = new Size(320, 90),
            StartPosition = FormStartPosition.CenterScreen,
            FormBorderStyle = FormBorderStyle.FixedDialog,
            MaximizeBox = false,
            MinimizeBox = false
        };
        var text = new TextBox
        {
            Text = _settings.Host,
            Location = new Point(12, 12),
            Width = 296
        };
        var save = new Button
        {
            Text = "Save",
            DialogResult = DialogResult.OK,
            Location = new Point(228, 48),
            Size = new Size(80, 28)
        };
        form.Controls.Add(text);
        form.Controls.Add(save);
        form.AcceptButton = save;

        if (form.ShowDialog() != DialogResult.OK ||
            string.IsNullOrWhiteSpace(text.Text)) return;
        _settings.Host = text.Text.Trim();
        _settings.Save();
        Connect();
    }

    private void Exit()
    {
        _stop.Cancel();
        _notifyIcon.Visible = false;
        _ringtonePlayer.Dispose();
        _ringtone.Dispose();
        ExitThread();
    }

    private static Icon CreateDot(Color color)
    {
        using var bitmap = new Bitmap(32, 32);
        using (var graphics = Graphics.FromImage(bitmap))
        using (var brush = new SolidBrush(color))
        {
            graphics.SmoothingMode =
                System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            graphics.FillEllipse(brush, 3, 3, 26, 26);
        }
        return Icon.FromHandle(bitmap.GetHicon());
    }
}
