using System;

namespace TrackerSetup {

/// <summary>What the program and the tracker say to each other, see docs/setup_protocol.md.
/// The same as headtracker_firmware/USB_Device/App/setup_protocol.h</summary>
static class Protocol {
    public const int Version = 1;
    public const int ReportSize = 64;

    public const byte StatusReport = 1, ReplyReport = 2;

    public const byte GetInfo = 0x01, Stream = 0x02, GetSettings = 0x03, SetCalibration = 0x04, SetMounting = 0x05,
                      Center = 0x06, ResetSettings = 0x07, StartBootloader = 0x10, StartDfu = 0x11,
                      UpdateBegin = 0x20, UpdateWrite = 0x21, UpdateFinish = 0x22, Restart = 0x23;

    public const int UpdatePartSize = 56;

    public static byte[] Floats(params double[] values) {
        byte[] data = new byte[4*values.Length];
        for (int i = 0; i < values.Length; i++) BitConverter.GetBytes((float)values[i]).CopyTo(data, 4*i);
        return data;
    }

    public static Vec ReadVec(byte[] report, int position) {
        return new Vec(BitConverter.ToSingle(report, position), BitConverter.ToSingle(report, position + 4),
                       BitConverter.ToSingle(report, position + 8));
    }
}

/// <summary>The tracker didn't answer or refused something. The message is meant for the user.</summary>
class TrackerException : Exception {
    public TrackerException(string message) : base(message) { }
}

class Reply {
    public readonly byte Command, Number, Result;
    public readonly byte[] Data = new byte[Protocol.ReportSize - 4];

    public Reply(byte[] report) {
        Command = report[1];
        Number = report[2];
        Result = report[3];
        Array.Copy(report, 4, Data, 0, Data.Length);
    }
}

class Info {
    public readonly int Protocol;
    public readonly bool IsBootloader, Calibrated, MountingSet;
    public readonly Version Version; // 0.0.0: there's no complete firmware
    public readonly int MaxSize;

    public Info(byte[] data) {
        Protocol = data[0];
        IsBootloader = data[1] == 2;
        Version = new Version(data[2], data[3], data[4]);
        Calibrated = data[5] != 0;
        MountingSet = data[6] != 0;
        MaxSize = BitConverter.ToInt32(data, 12);
    }

    public bool HasFirmware { get { return Version.Major + Version.Minor + Version.Build > 0; } }
}

class Settings {
    public readonly Vec AccOffset; // raw readings
    public readonly Vec AccScale;  // g per raw reading
    public readonly Vec GyroOffset; // rad/s
    public readonly Rot Mounting;  // from the board's axes to the head's axes

    public Settings(byte[] data) {
        AccOffset = TrackerSetup.Protocol.ReadVec(data, 0);
        AccScale = TrackerSetup.Protocol.ReadVec(data, 12);
        GyroOffset = TrackerSetup.Protocol.ReadVec(data, 24);
        Vec v = TrackerSetup.Protocol.ReadVec(data, 40);
        Mounting = Rot.FromQuaternion(BitConverter.ToSingle(data, 36), v.X, v.Y, v.Z);
    }

    /// <summary>Acceleration in g from raw readings.</summary>
    public Vec Correct(Vec raw) {
        Vec v = raw - AccOffset;
        return new Vec(v.X*AccScale.X, v.Y*AccScale.Y, v.Z*AccScale.Z);
    }
}

/// <summary>What the tracker measured in the last 20 ms.</summary>
class Status {
    public const double GyroScale = 1000/32768.0; // deg/s per raw reading
    public const double AccScale = 1/4096.0;      // g per raw reading
    public const double Interval = 0.02;          // s

    public readonly Rot Board; // attitude of the board. World axes: z up, y to magnetic north
    public readonly Rot Head;  // attitude of the head as the game gets it
    public readonly Vec Acc;   // raw readings
    public readonly Vec Gyro;  // raw readings

    public Status(byte[] report) {
        Board = ReadRot(report, 4);
        Head = ReadRot(report, 12);
        Acc = Protocol.ReadVec(report, 20);
        Gyro = Protocol.ReadVec(report, 38);
    }

    static Rot ReadRot(byte[] report, int position) {
        double[] q = new double[4];
        for (int i = 0; i < 4; i++) q[i] = BitConverter.ToInt16(report, position + 2*i);
        return Rot.FromQuaternion(q[0], q[1], q[2], q[3]);
    }
}

}
