using System.Net.Sockets;
using System.Text;

namespace Intercom;

/// <summary>
/// Keeps a connection to the intercom device (D1 mini, ESP8266) and reconnects automatically
/// if the network fails.
/// Protocol: newline-delimited TCP text.
///   PING                every 5 seconds, to indicate that the link is alive
///   RING id secondsAgo  the intercom has rung
/// </summary>
public sealed class IntercomClient(string host, int port)
{
    // No line (not even PING) for this long means the link is dead.
    public TimeSpan SilenceTimeout { get; init; } = TimeSpan.FromSeconds(15);
    // Wait before trying to connect again.
    public TimeSpan RetryDelay { get; init; } = TimeSpan.FromSeconds(3);

    // Raised with the time of the ring. Not raised twice for the same ring.
    public event Action<DateTime>? RingReceived;
    // Raised with true when connected and false when the link is lost.
    public event Action<bool>? StatusChanged;

    // Id of the last ring seen; the device resends a recent ring after a reconnection.
    private string? _lastRingId;

    // Connects, listens and reconnects until `stop` is cancelled. Network errors are expected
    // (Wi-Fi down, device restarting) and only cause a new attempt.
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

    // One connection: reads lines until the link fails or stays silent for too long.
    private async Task ListenAsync(CancellationToken stop)
    {
        using var tcp = new TcpClient();
        using var limite = CancellationTokenSource.CreateLinkedTokenSource(stop);

        // `limite` is cancelled by `stop`, or when nothing arrives for SilenceTimeout.
        limite.CancelAfter(SilenceTimeout);
        await tcp.ConnectAsync(host, port, limite.Token);
        using var reader = new StreamReader(tcp.GetStream(), Encoding.ASCII);

        bool connected = false;
        while (true)
        {
            limite.CancelAfter(SilenceTimeout); // No PING in time: link is dead.
            string? line = await reader.ReadLineAsync(limite.Token);
            if (line is null) return;

            // The first line received (PING) proves the device is really there.
            if (!connected) { connected = true; StatusChanged?.Invoke(true); }

            // After reconnecting, the device repeats a recent ring. The ID prevents duplicates.
            // Format: "RING <id> <seconds ago>"; PING lines are ignored.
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
