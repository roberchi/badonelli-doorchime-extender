using System.Drawing;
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
        var startWithWindows = new ToolStripMenuItem("Start with Windows")
        {
            Checked = Settings.StartWithWindows
        };
        startWithWindows.Click += (_, _) =>
            startWithWindows.Checked =
                Settings.StartWithWindows = !startWithWindows.Checked;

        var menu = new ContextMenuStrip();
        menu.Items.Add(_status);
        menu.Items.Add(_lastRing);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("Test notification", null,
            (_, _) => ShowToast(DateTime.Now));
        menu.Items.Add("ESP32 address...", null,
            (_, _) => ChangeAddress());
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

    private static void ShowToast(DateTime time) =>
        new ToastContentBuilder()
            .SetToastScenario(ToastScenario.Reminder)
            .AddText("Someone is at the intercom")
            .AddText($"At {time:HH:mm:ss}")
            .AddAudio(
                new Uri("ms-winsoundevent:Notification.Looping.Call"),
                loop: false)
            .AddButton(new ToastButtonDismiss("Dismiss"))
            .Show();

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
