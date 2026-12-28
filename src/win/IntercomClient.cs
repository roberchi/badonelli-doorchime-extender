using System.Net.Sockets;
using System.Text;

namespace Intercom;

/// <summary>
/// Keeps a connection to the ESP32 and reconnects automatically if the network fails.
/// Protocol: newline-delimited TCP text.
///   PING                every 5 seconds, to indicate that the link is alive
///   RING id secondsAgo  the intercom has rung
/// </summary>
public sealed class IntercomClient(string host, int port)
{
    public TimeSpan SilenceTimeout { get; init; } = TimeSpan.FromSeconds(15);
    public TimeSpan RetryDelay { get; init; } = TimeSpan.FromSeconds(3);

    public event Action<DateTime>? RingReceived;
    public event Action<bool>? StatusChanged;

    private string? _lastRingId;

    public async Task RunAsync(CancellationToken stop)
    {
        while (!stop.IsCancellationRequested)
        {
            try { await ListenAsync(stop); }
            catch (Exception e) when (e is SocketException or IOException or OperationCanceledException) { }

            StatusChanged?.Invoke(false);
            try { await Task.Delay(RetryDelay, stop); }
            catch (OperationCanceledException) { }
        }
    }

    private async Task ListenAsync(CancellationToken stop)
    {
        using var tcp = new TcpClient();
        using var limite = CancellationTokenSource.CreateLinkedTokenSource(stop);

        limite.CancelAfter(SilenceTimeout);
        await tcp.ConnectAsync(host, port, limite.Token);
        using var reader = new StreamReader(tcp.GetStream(), Encoding.ASCII);

        bool connected = false;
        while (true)
        {
            limite.CancelAfter(SilenceTimeout); // No PING in time: link is dead.
            string? line = await reader.ReadLineAsync(limite.Token);
            if (line is null) return;

            if (!connected) { connected = true; StatusChanged?.Invoke(true); }

            // After reconnecting, the ESP32 repeats a recent ring. The ID prevents duplicates.
            string[] parts = line.Split(' ');
            if (parts is ["RING", var id, var age] &&
                int.TryParse(age, out int seconds) &&
                id != _lastRingId)
            {
                _lastRingId = id;
                RingReceived?.Invoke(DateTime.Now.AddSeconds(-seconds));
            }
        }
    }
}
