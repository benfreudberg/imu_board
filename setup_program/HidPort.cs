using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace TrackerSetup {

/// <summary>Connection to the setup interface of a tracker. Every report has 64 bytes.</summary>
interface IPort : IDisposable {
    /// <summary>Waits for the next report. Throws an IOException when the tracker is gone.</summary>
    byte[] Read();
    void Write(byte[] report);
}

enum Found {
    Nothing,
    Tracker,
    OldFirmware, // a gamepad without the setup interface
    DfuMode      // the bootloader in the chip's ROM
}

interface IPortFinder {
    IPort Open(out Found found);
}

class HidPort : IPort {
    readonly SafeFileHandle handle;
    readonly FileStream stream;

    HidPort(SafeFileHandle handle) {
        this.handle = handle;
        stream = new FileStream(handle, FileAccess.ReadWrite, 1, true);
    }

    public byte[] Read() {
        // Windows puts the report id in front, it's always 0 here
        byte[] buffer = new byte[Protocol.ReportSize + 1];
        try {
            if (stream.Read(buffer, 0, buffer.Length) != buffer.Length) throw new IOException("incomplete report");
        } catch (ObjectDisposedException) {
            throw new IOException("closed");
        } catch (OperationCanceledException) {
            throw new IOException("closed");
        }
        byte[] report = new byte[Protocol.ReportSize];
        Array.Copy(buffer, 1, report, 0, report.Length);
        return report;
    }

    public void Write(byte[] report) {
        byte[] buffer = new byte[Protocol.ReportSize + 1];
        report.CopyTo(buffer, 1);
        try {
            IAsyncResult result = stream.BeginWrite(buffer, 0, buffer.Length, null, null);
            if (!result.AsyncWaitHandle.WaitOne(1000)) throw new IOException("the tracker doesn't take any data");
            stream.EndWrite(result);
        } catch (ObjectDisposedException) {
            throw new IOException("closed");
        } catch (OperationCanceledException) {
            throw new IOException("closed");
        }
    }

    public void Dispose() {
        if (!handle.IsClosed) CancelIoEx(handle, IntPtr.Zero);
        try { stream.Dispose(); } catch (IOException) { }
    }

    public class Finder : IPortFinder {
        const string TrackerId = "vid_0483&pid_5750", DfuId = "vid_0483&pid_df11";
        static readonly Guid UsbDevices = new Guid("A5DCBF10-6530-11D2-901F-00C04FB951ED");

        public IPort Open(out Found found) {
            Guid hid;
            HidD_GetHidGuid(out hid);
            found = Found.Nothing;
            foreach (string path in DevicePaths(hid)) {
                if (path.IndexOf(TrackerId, StringComparison.OrdinalIgnoreCase) < 0) continue;
                found = Found.OldFirmware;
                if (!IsSetupInterface(path)) continue;
                SafeFileHandle handle = CreateFile(path, 0xC0000000 /* read and write */, 3 /* shared */, IntPtr.Zero, 3 /* existing */,
                                                   0x40000000 /* overlapped */, IntPtr.Zero);
                if (handle.IsInvalid) continue;
                found = Found.Tracker;
                return new HidPort(handle);
            }
            if (found == Found.Nothing) {
                foreach (string path in DevicePaths(UsbDevices)) {
                    if (path.IndexOf(DfuId, StringComparison.OrdinalIgnoreCase) >= 0) found = Found.DfuMode;
                }
            }
            return null;
        }

        static bool IsSetupInterface(string path) {
            using (SafeFileHandle handle = CreateFile(path, 0, 3, IntPtr.Zero, 3, 0, IntPtr.Zero)) {
                IntPtr data;
                if (handle.IsInvalid || !HidD_GetPreparsedData(handle, out data)) return false;
                short[] caps = new short[32]; // usage, usage page, ...
                HidP_GetCaps(data, caps);
                HidD_FreePreparsedData(data);
                return (ushort)caps[1] == 0xFF00;
            }
        }

        static IEnumerable<string> DevicePaths(Guid kind) {
            int length;
            if (CM_Get_Device_Interface_List_Size(out length, ref kind, null, 0) != 0) return new string[0];
            char[] list = new char[length];
            if (CM_Get_Device_Interface_List(ref kind, null, list, length, 0) != 0) return new string[0];
            return new string(list).Split(new[] { '\0' }, StringSplitOptions.RemoveEmptyEntries);
        }
    }

    [DllImport("hid.dll")] static extern void HidD_GetHidGuid(out Guid guid);
    [DllImport("hid.dll")] static extern bool HidD_GetPreparsedData(SafeFileHandle handle, out IntPtr data);
    [DllImport("hid.dll")] static extern bool HidD_FreePreparsedData(IntPtr data);
    [DllImport("hid.dll")] static extern int HidP_GetCaps(IntPtr data, [Out] short[] caps);
    [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode, EntryPoint = "CM_Get_Device_Interface_List_SizeW")]
    static extern int CM_Get_Device_Interface_List_Size(out int length, ref Guid kind, string device, int flags);
    [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode, EntryPoint = "CM_Get_Device_Interface_ListW")]
    static extern int CM_Get_Device_Interface_List(ref Guid kind, string device, [Out] char[] list, int length, int flags);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, EntryPoint = "CreateFileW")]
    static extern SafeFileHandle CreateFile(string path, uint access, int share, IntPtr security, int disposition, int flags, IntPtr template);
    [DllImport("kernel32.dll")] static extern bool CancelIoEx(SafeFileHandle handle, IntPtr overlapped);
}

}
