using System;
using System.Net;

namespace TrackerSetup {

/// <summary>A firmware file: everything (bootloader and firmware, as it is in the chip) or only the firmware.</summary>
class FirmwareFile {
    public const string LatestVersion =
        "https://raw.githubusercontent.com/benfreudberg/imu_board/master/latest_binaries/headtracker_firmware.bin";

    const int BootloaderSize = 0x4000;
    const int InfoOffset = 0x1E0;
    const uint Magic = 0x48554D49;

    public readonly byte[] Data; // the part behind the bootloader
    public readonly Version Version;

    public FirmwareFile(byte[] file) {
        int start = IsFirmware(file, BootloaderSize) ? BootloaderSize : IsFirmware(file, 0) ? 0 : -1;
        if (start < 0) throw new TrackerException("This isn't firmware for the tracker, or it is from before version 2.0.0.");
        Version = new Version(file[start + InfoOffset + 4], file[start + InfoOffset + 5], file[start + InfoOffset + 6]);
        Data = new byte[(file.Length - start + 7)/8*8];
        for (int i = 0; i < Data.Length; i++) Data[i] = start + i < file.Length ? file[start + i] : (byte)0xFF;
    }

    static bool IsFirmware(byte[] file, int start) {
        return file.Length > start + 0x1000 && BitConverter.ToUInt32(file, start + InfoOffset) == Magic;
    }

    public static FirmwareFile Download() {
        ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        try {
            using (WebClient client = new WebClient()) return new FirmwareFile(client.DownloadData(LatestVersion));
        } catch (WebException e) {
            throw new TrackerException("The download didn't work: " + e.Message);
        }
    }

    public static uint Crc32(byte[] data) {
        uint crc = 0xFFFFFFFF;
        foreach (byte b in data) {
            crc ^= b;
            for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320 & (uint)-(int)(crc & 1));
        }
        return ~crc;
    }

    /// <summary>Puts the firmware on the tracker. If it is interrupted, the tracker waits for the next try.</summary>
    /// <param name="progress">is called with values from 0 to 1</param>
    public void Install(Tracker tracker, Action<double> progress) {
        progress(0);
        if (tracker.State == TrackerState.Ready) tracker.Restart(Protocol.StartBootloader, TrackerState.Bootloader);
        if (tracker.State != TrackerState.Bootloader) throw new TrackerException("The tracker isn't connected.");
        if (Data.Length > tracker.Info.MaxSize) throw new TrackerException("The firmware is too large for the tracker.");

        byte[] begin = new byte[8];
        BitConverter.GetBytes(Data.Length).CopyTo(begin, 0);
        BitConverter.GetBytes(Crc32(Data)).CopyTo(begin, 4);
        tracker.Send(Protocol.UpdateBegin, begin, 10000);
        for (int offset = 0; offset < Data.Length; offset += Protocol.UpdatePartSize) {
            int size = Math.Min(Protocol.UpdatePartSize, Data.Length - offset);
            byte[] part = new byte[6 + Protocol.UpdatePartSize];
            BitConverter.GetBytes(offset).CopyTo(part, 0);
            part[4] = (byte)size;
            Array.Copy(Data, offset, part, 6, size);
            tracker.Send(Protocol.UpdateWrite, part);
            progress((double)(offset + size)/Data.Length);
        }
        tracker.Send(Protocol.UpdateFinish, null, 5000);
        tracker.Restart(Protocol.Restart, TrackerState.Ready);
        if (!tracker.Info.Version.Equals(Version)) throw new TrackerException("The tracker runs version " + tracker.Info.Version + " instead of " + Version + ".");
    }
}

}
