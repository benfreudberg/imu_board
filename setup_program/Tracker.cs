using System;
using System.Collections.Generic;
using System.IO;
using System.Threading;

namespace TrackerSetup {

enum TrackerState {
    NotFound,
    OldFirmware,
    DfuMode,
    WrongProtocol,
    Bootloader,
    Ready
}

/// <summary>Finds the tracker, keeps the connection and talks to it. Everything can be used from any thread.</summary>
class Tracker : IDisposable {
    readonly IPortFinder finder;
    readonly Thread thread;
    readonly object commandLock = new object(), dataLock = new object();
    readonly AutoResetEvent replyReady = new AutoResetEvent(false);
    volatile bool stop;
    volatile IPort port;
    List<Status> reports = new List<Status>();
    Reply reply;
    byte number = (byte)Environment.TickCount;

    volatile TrackerState state = TrackerState.NotFound;
    volatile Info info;
    volatile Settings settings;

    /// <summary>Whether the tracker should send what it measures.</summary>
    public volatile bool Streaming = true;

    public Tracker(IPortFinder finder) {
        this.finder = finder;
        thread = new Thread(Run) { IsBackground = true, Name = "tracker" };
        thread.Start();
    }

    public TrackerState State { get { return state; } }
    public Info Info { get { return info; } }
    public Settings Settings { get { return settings; } }

    /// <summary>What the tracker measured since the last call.</summary>
    public List<Status> TakeReports() {
        lock (dataLock) {
            List<Status> taken = reports;
            reports = new List<Status>();
            return taken;
        }
    }

    /// <summary>Sends a command and waits for the reply.</summary>
    public Reply Send(byte command, byte[] data = null, int timeout = 1000) {
        lock (commandLock) {
            IPort p = port;
            if (p == null) throw new TrackerException("The tracker isn't connected.");
            byte[] report = new byte[Protocol.ReportSize];
            report[0] = command;
            report[1] = ++number;
            if (data != null) data.CopyTo(report, 2);
            lock (dataLock) reply = null;
            replyReady.Reset();
            try {
                p.Write(report);
            } catch (IOException) {
                Disconnect(p);
                throw new TrackerException("The connection to the tracker was lost.");
            }
            int end = Environment.TickCount + timeout;
            while (true) {
                int left = end - Environment.TickCount;
                if (left <= 0 || !replyReady.WaitOne(left)) throw new TrackerException("The tracker doesn't answer.");
                Reply r;
                lock (dataLock) r = reply;
                if (r == null || r.Command != command || r.Number != number) { // an old one
                    if (port != p) throw new TrackerException("The connection to the tracker was lost.");
                    continue;
                }
                if (r.Result != 0) throw new TrackerException("The tracker didn't accept that (error " + r.Result + ").");
                return r;
            }
        }
    }

    /// <summary>Sends a command that changes the settings, and reads them again.</summary>
    public void Change(byte command, byte[] data = null) {
        Send(command, data);
        ReadSettings();
    }

    /// <summary>Restarts the tracker and waits until it is back.</summary>
    public void Restart(byte command, TrackerState expected, int timeout = 30000) {
        IPort before = port;
        try {
            Send(command);
        } catch (TrackerException) {
            if (port == before) throw; // otherwise it was so fast that the reply got lost
        }
        int end = Environment.TickCount + timeout;
        while (port == before || state != expected) {
            if (end - Environment.TickCount <= 0) throw new TrackerException("The tracker didn't come back after a restart. Unplug it and plug it in again.");
            Thread.Sleep(50);
        }
    }

    void ReadSettings() {
        settings = new Settings(Send(Protocol.GetSettings).Data);
        info = new Info(Send(Protocol.GetInfo).Data);
    }

    void Run() {
        int lastRequest = 0;
        while (!stop) {
            try {
                if (port == null) {
                    Connect();
                    lastRequest = Environment.TickCount - 1000;
                } else if (Streaming && state == TrackerState.Ready && Environment.TickCount - lastRequest >= 1000) {
                    lastRequest = Environment.TickCount;
                    Send(Protocol.Stream);
                }
            } catch (TrackerException) {
                // it was unplugged or it hangs, look for it again
                Disconnect(port);
            }
            Thread.Sleep(port == null ? 250 : 50);
        }
    }

    void Connect() {
        Found found;
        IPort p = finder.Open(out found);
        if (p == null) {
            state = found == Found.OldFirmware ? TrackerState.OldFirmware : found == Found.DfuMode ? TrackerState.DfuMode : TrackerState.NotFound;
            return;
        }
        port = p;
        new Thread(() => ReadReports(p)) { IsBackground = true, Name = "reports" }.Start();
        Info i = new Info(Send(Protocol.GetInfo).Data);
        info = i;
        if (i.Protocol != Protocol.Version) state = TrackerState.WrongProtocol;
        else if (i.IsBootloader) state = TrackerState.Bootloader;
        else {
            ReadSettings();
            state = TrackerState.Ready;
        }
    }

    void ReadReports(IPort p) {
        try {
            while (true) {
                byte[] report = p.Read();
                if (report[0] == Protocol.StatusReport) {
                    lock (dataLock) {
                        reports.Add(new Status(report));
                        if (reports.Count > 500) reports.RemoveAt(0); // nobody takes them
                    }
                } else if (report[0] == Protocol.ReplyReport) {
                    lock (dataLock) reply = new Reply(report);
                    replyReady.Set();
                }
            }
        } catch (IOException) {
            Disconnect(p);
        }
    }

    void Disconnect(IPort p) {
        lock (dataLock) {
            if (p == null || port != p) return;
            port = null;
            state = TrackerState.NotFound;
            reports.Clear();
        }
        p.Dispose();
        replyReady.Set();
    }

    public void Dispose() {
        stop = true;
        thread.Join(2000);
        Disconnect(port);
    }
}

}
