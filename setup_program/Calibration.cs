using System;
using System.Collections.Generic;

namespace TrackerSetup {

/// <summary>Offset and scale of the accelerometer from readings at rest in different orientations.</summary>
class AccelerometerFit {
    // What the sensor's datasheet allows, more or less. Without that information, small mistakes in the readings would
    // have a much larger influence on the result.
    const double OffsetTolerance = 0.025; // g
    const double ScaleTolerance = 0.01;
    const double Noise = 0.002; // g
    // the tracker doesn't accept more than that
    const double MaxOffset = 0.0975, MaxScaleError = 0.03;

    public readonly Vec Offset; // g
    public readonly Vec Scale;  // 1 if the sensor is perfect
    public readonly double Error; // g, largest difference to 1 g that is left

    /// <param name="readings">in g</param>
    public AccelerometerFit(IList<Vec> readings) {
        double[] p = new double[6]; // offset and scale error, relative to the tolerances
        for (int iteration = 0; iteration < 10; iteration++) {
            double[,] a = new double[6, 7];
            for (int i = 0; i < 6; i++) {
                a[i, i] = 1;
                a[i, 6] = -p[i];
            }
            foreach (Vec reading in readings) {
                Vec v = Correct(reading, p);
                double length = v.Length;
                double[] slope = new double[6];
                for (int i = 0; i < 3; i++) {
                    double scale = 1 + p[3 + i]*ScaleTolerance;
                    slope[i] = -v[i]/length*scale*OffsetTolerance/Noise;
                    slope[3 + i] = v[i]/length*v[i]/scale*ScaleTolerance/Noise;
                }
                for (int i = 0; i < 6; i++) {
                    for (int j = 0; j < 6; j++) a[i, j] += slope[i]*slope[j];
                    a[i, 6] -= slope[i]*(length - 1)/Noise;
                }
            }
            double[] step = Solve(a);
            for (int i = 0; i < 6; i++) p[i] += step[i];
        }
        Offset = OffsetTolerance*new Vec(p[0], p[1], p[2]);
        Scale = new Vec(1, 1, 1) + ScaleTolerance*new Vec(p[3], p[4], p[5]);
        foreach (Vec reading in readings) Error = Math.Max(Error, Math.Abs(Correct(reading, p).Length - 1));
    }

    public bool Plausible {
        get {
            for (int i = 0; i < 3; i++) {
                if (Math.Abs(Offset[i]) > MaxOffset || Math.Abs(Scale[i] - 1) > MaxScaleError) return false;
            }
            return Error < 0.01;
        }
    }

    static Vec Correct(Vec reading, double[] p) {
        return new Vec((reading.X - p[0]*OffsetTolerance)*(1 + p[3]*ScaleTolerance),
                       (reading.Y - p[1]*OffsetTolerance)*(1 + p[4]*ScaleTolerance),
                       (reading.Z - p[2]*OffsetTolerance)*(1 + p[5]*ScaleTolerance));
    }

    // the matrix is symmetric and positive definite, so it works without exchanging rows
    public static double[] Solve(double[,] a) {
        int n = a.GetLength(0);
        for (int i = 0; i < n; i++) {
            for (int j = i + 1; j < n; j++) {
                double f = a[j, i]/a[i, i];
                for (int k = i; k <= n; k++) a[j, k] -= f*a[i, k];
            }
        }
        double[] x = new double[n];
        for (int i = n - 1; i >= 0; i--) {
            x[i] = a[i, n];
            for (int k = i + 1; k < n; k++) x[i] -= a[i, k]*x[k];
            x[i] /= a[i, i];
        }
        return x;
    }
}

/// <summary>Collects reports for as long as the tracker is held still.</summary>
class StillWindow {
    readonly int length;
    readonly double maxAcc, maxGyro;
    readonly List<Status> reports = new List<Status>();
    Vec accSum, gyroSum;

    /// <param name="time">s</param>
    /// <param name="maxAcc">largest difference to the average, g</param>
    /// <param name="maxGyro">deg/s</param>
    public StillWindow(double time, double maxAcc, double maxGyro) {
        length = (int)Math.Round(time/Status.Interval);
        this.maxAcc = maxAcc/Status.AccScale;
        this.maxGyro = maxGyro/Status.GyroScale;
    }

    public double Progress { get { return (double)reports.Count/length; } }
    public bool Full { get { return reports.Count >= length; } }
    public Vec Acc { get { return Status.AccScale/reports.Count*accSum; } }     // g
    public Vec Gyro { get { return Status.GyroScale/reports.Count*gyroSum; } }  // deg/s
    public List<Status> Reports { get { return reports; } }

    public void Clear() {
        reports.Clear();
        accSum = gyroSum = new Vec(0, 0, 0);
    }

    public void Add(Status s) {
        if (Full) RemoveFirst(1);
        if (reports.Count > 0 && ((s.Acc - 1.0/reports.Count*accSum).Length > maxAcc ||
                                  (s.Gyro - 1.0/reports.Count*gyroSum).Length > maxGyro)) Clear();
        reports.Add(s);
        accSum += s.Acc;
        gyroSum += s.Gyro;
    }

    public void RemoveFirst(int count) {
        for (int i = 0; i < count; i++) {
            accSum -= reports[i].Acc;
            gyroSum -= reports[i].Gyro;
        }
        reports.RemoveRange(0, count);
    }

    /// <summary>Differences between the averages of the first and the second half: g and deg/s.</summary>
    public void Drift(out double acc, out double gyro) {
        Vec a = new Vec(0, 0, 0), g = new Vec(0, 0, 0);
        int half = reports.Count/2;
        for (int i = 0; i < half; i++) {
            a += reports[i].Acc - reports[reports.Count - 1 - i].Acc;
            g += reports[i].Gyro - reports[reports.Count - 1 - i].Gyro;
        }
        acc = Status.AccScale/half*a.Length;
        gyro = Status.GyroScale/half*g.Length;
    }
}

/// <summary>The calibration: gyroscope while the tracker lies still, accelerometer with each side up once.</summary>
/// Which way the tracker faces doesn't matter for the result. But it would be confusing if the picture didn't match the
/// real tracker. So the cable points to the left at the start, that shows where the user is. And the last positions have to be
/// held like in the picture, with the components towards the user.
class CalibrationRun {
    /// <summary>The sides in the order in which they have to point up.</summary>
    public static readonly int[] Order = { 1, 6, 5, 3, 2, 4 };
    const double MaxTilt = 30*Rot.Degree, MaxTurn = 50*Rot.Degree;

    readonly Dictionary<int, Vec> readings = new Dictionary<int, Vec>();
    readonly StillWindow rest = new StillWindow(1.5, 0.02, 0.4), hold = new StillWindow(1.5, 0.15, 40);
    Vec gyroOffset; // deg/s
    double yaw; // turns the attitude so that it's seen from where the user is
    Vec level = Left; // where the cable points while the tracker is flat

    public CalibrationRun() {
        Goal = Start;
    }

    /// <summary>How the tracker is held now, and how it should be held. Axes: x right, y away from the user, z up.
    /// The attitude is only known after the first position (RestDone).</summary>
    public Rot Attitude { get; private set; }
    public Rot Goal { get; private set; }
    /// <summary>It's held like that, only not long enough yet.</summary>
    public bool Reached { get; private set; }
    /// <summary>The right side is up, but the tracker is turned away from the user.</summary>
    public bool TurnedAway { get; private set; }

    public bool RestDone { get; private set; }
    public bool Finished { get; private set; }
    public bool Failed { get; private set; }
    public AccelerometerFit Result { get; private set; }

    public bool IsDone(int side) { return readings.ContainsKey(side); }
    public int DoneCount { get { return readings.Count; } }

    /// <summary>The side that should be up now.</summary>
    public int Target { get { return Order[Math.Min(readings.Count, Order.Length - 1)]; } }

    /// <summary>How much of the time to hold still has passed.</summary>
    public double Progress { get { return !Reached ? 0 : RestDone ? hold.Progress : rest.Progress; } }

    static readonly Vec Up = new Vec(0, 0, 1), Left = new Vec(-1, 0, 0), User = new Vec(0, -1, 0);

    /// <summary>The first position: flat on the table, components up, cable to the left.</summary>
    public static readonly Rot Start = Pose(Left, Up);

    /// <param name="cable">where the cable points</param>
    /// <param name="components">where the components point</param>
    static Rot Pose(Vec cable, Vec components) {
        Vec y = -1*cable;
        return Rot.Columns(y.Cross(components), y, components);
    }

    void SetGoal() {
        switch (Target) {
            case 1: Goal = Start; break;
            case 5: Goal = Pose(Up, User); break;
            case 3: Goal = Pose(Left, User); break;
            case 2: Goal = Pose(-1*Up, User); break;
            case 4: Goal = Pose(-1*Left, User); break;
            default:
                // Face down: the direction of the cable doesn't matter, so the goal always has the same one as the tracker.
                // If the cable points up or down now, it stays as it was.
                Vec cable = Attitude*Sides.Direction(5);
                cable = new Vec(cable.X, cable.Y, 0);
                if (cable.Length > 0.5) level = cable.Unit;
                Goal = Pose(level, -1*Up);
                break;
        }
    }

    public void Add(Status s) {
        Attitude = Rot.AroundZ(yaw)*s.Board;
        if (Finished) return;
        SetGoal();

        double tilt, certainty;
        bool up = Sides.Closest(s.Acc, out tilt) == Target && tilt < MaxTilt;
        bool anyDirection = Target == 1 || Target == 6;
        TurnedAway = up && !anyDirection && Math.Abs(Attitude.TurnToward(Goal, out certainty)) > MaxTurn;
        Reached = up && !TurnedAway;
        if (!Reached) {
            rest.Clear();
            hold.Clear();
            return;
        }

        double acc, gyro;
        if (!RestDone) {
            rest.Add(s);
            if (!rest.Full) return;
            rest.Drift(out acc, out gyro);
            // 5.7 deg/s is the most that the tracker accepts and more than the sensor can have
            if (gyro > 0.05 || rest.Gyro.Length > 5.5) return;
            gyroOffset = rest.Gyro;
            // the cable points to the left now
            yaw = s.Board.TurnToward(Start, out certainty);
            Attitude = Rot.AroundZ(yaw)*s.Board;
            RestDone = true;
            readings[Target] = rest.Acc;
        } else {
            hold.Add(s);
            if (!hold.Full) return;
            hold.Drift(out acc, out gyro);
            if (acc > 0.03) {
                hold.RemoveFirst(hold.Reports.Count/2);
                return;
            }
            readings[Target] = hold.Acc;
            hold.Clear();
        }
        Reached = false;
        if (readings.Count < Order.Length) {
            SetGoal();
            return; // the next position
        }
        Result = new AccelerometerFit(new List<Vec>(readings.Values));
        Finished = true;
        Failed = !Result.Plausible;
    }

    /// <summary>Data of the command that saves the result.</summary>
    public byte[] Settings {
        get {
            double raw = 1/Status.AccScale, scale = Status.AccScale;
            return Protocol.Floats(raw*Result.Offset.X, raw*Result.Offset.Y, raw*Result.Offset.Z,
                                   scale*Result.Scale.X, scale*Result.Scale.Y, scale*Result.Scale.Z,
                                   gyroOffset.X*Rot.Degree, gyroOffset.Y*Rot.Degree, gyroOffset.Z*Rot.Degree);
        }
    }
}

}
