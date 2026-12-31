using System;
using System.Collections.Generic;

namespace TrackerSetup {

/// <summary>Recognizes when the head goes in one direction and comes back.</summary>
class Swing {
    const double End = 0.4; // part of the way, because nobody comes back to exactly the same position
    const double PathStep = 1*Rot.Degree;

    readonly double start;
    readonly List<Vec> path = new List<Vec>(); // since the head was straight
    double lowest, highest; // before and during the movement
    bool active;

    /// <param name="start">rad, smaller movements don't count</param>
    public Swing(double start) { this.start = start; }

    public Vec Farthest { get; private set; }
    /// <summary>All positions of the last movement, from the start to the farthest one and back.</summary>
    public List<Vec> Path { get; private set; }

    public void Clear() {
        path.Clear();
        lowest = highest = 0;
        active = false;
    }

    /// <param name="amount">how far the head has gone in the direction, negative if it's on the other side</param>
    /// <returns>true when it comes back</returns>
    public bool Add(double amount, Vec position) {
        if (!active) {
            // It has to go away again from the closest point since the last time. The angle alone isn't enough, after a large
            // movement it's still large on the way back.
            if (amount <= Math.Max(lowest, 0)) path.Clear();
            lowest = Math.Min(lowest, amount);
        }
        // equal distances, otherwise the result would depend on where the head stopped
        if (path.Count == 0 || (position - path[path.Count - 1]).Length > PathStep) path.Add(position);
        if (!active) {
            if (amount < start || amount - lowest < start) return false;
            active = true;
            highest = 0;
        }
        if (amount > highest) {
            highest = amount;
            Farthest = position;
        }
        // going to the other side before doesn't mean that the head comes back to there
        double before = Math.Max(lowest, 0);
        if (amount - before > End*(highest - before)) return false;
        active = false;
        lowest = amount;
        Path = new List<Vec>(path);
        path.Clear();
        return true;
    }

}

/// <summary>Finds out how the tracker sits on the head, in any position: gravity shows what is up while the user looks straight
/// ahead. Nodding and tilting the head to the sides both show what is forward. They are measured independently, so the average is
/// more accurate, and a large difference shows that something went wrong.</summary>
/// Only the direction of gravity, seen from the tracker, is used. It doesn't change when the head turns, and nobody can nod or
/// tilt the head without turning it a bit.
class MountingRun {
    public const int NodsNeeded = 3, TiltsNeeded = 2; // to each side
    const double UpRatio = 1.3; // a nod goes at least this much further than a look up before it
    const double MaxDifference = 15*Rot.Degree; // between the directions

    readonly Settings settings;
    readonly StillWindow still = new StillWindow(1, 0.05, 8);
    readonly Swing nod = new Swing(15*Rot.Degree), tiltLeft = new Swing(12*Rot.Degree), tiltRight = new Swing(12*Rot.Degree);
    readonly List<List<Vec>> nods = new List<List<Vec>>(), leftTilts = new List<List<Vec>>(), rightTilts = new List<List<Vec>>();
    Rot upright; // attitude of the board while looking straight ahead, with the exact direction of gravity
    Vec firstNod;
    Vec forward; // from the nods
    double yaw;

    /// <param name="settings">the calibration that the tracker uses now</param>
    public MountingRun(Settings settings) { this.settings = settings; }

    public bool LookedAhead { get; private set; }
    public bool Nodded { get { return NodsLeft == 0; } }
    public bool Finished { get; private set; }
    public bool Failed { get; private set; }
    public int NodsLeft { get { return NodsNeeded - nods.Count; } }
    public int LeftTiltsLeft { get { return Math.Max(0, TiltsNeeded - leftTilts.Count); } }
    public int RightTiltsLeft { get { return Math.Max(0, TiltsNeeded - rightTilts.Count); } }
    public double Progress {
        get {
            const int all = NodsNeeded + 2*TiltsNeeded;
            return !LookedAhead ? still.Progress : (double)(all - NodsLeft - LeftTiltsLeft - RightTiltsLeft)/all;
        }
    }

    /// <summary>From the board's axes to the head's axes (x right, y forward, z up).</summary>
    public Rot Mounting { get; private set; }
    /// <summary>Between the result of the nods and the one of the tilts.</summary>
    public double Difference { get; private set; }

    public void Add(Status s) {
        if (Finished) return;
        if (!LookedAhead) {
            still.Add(s);
            if (still.Full) LookAhead();
            return;
        }

        // what is up now, seen from the head, in the axes of the start
        Vec up = upright*(s.Board.Inverse*new Vec(0, 0, 1));
        Vec position = new Vec(up.X, up.Y, 0);
        double angle = Math.Atan2(position.Length, up.Z);
        position = angle < 1e-6 ? new Vec(0, 0, 0) : angle*position.Unit;

        if (!Nodded) {
            AddNod(position);
            return;
        }
        // to the left, the head's upper end goes to the left. Seen from the head, that means that up goes to the right.
        double right = position.Dot(Right(forward));
        if (tiltLeft.Add(right, position)) leftTilts.Add(tiltLeft.Path);
        if (tiltRight.Add(-right, position)) rightTilts.Add(tiltRight.Path);
        if (LeftTiltsLeft == 0 && RightTiltsLeft == 0) Finish();
    }

    void LookAhead() {
        Rot start = Average(still.Reports);
        upright = start;
        // the accelerometer shows directly what is up, the attitude can still be a bit off after a movement
        Vec up = start*settings.Correct(1/Status.AccScale*still.Acc).Unit;
        Vec axis = up.Cross(new Vec(0, 0, 1));
        if (axis.Length > 1e-6) upright = Rot.FromVector(Math.Atan2(axis.Length, up.Z)*axis.Unit)*start;
        LookedAhead = true;
    }

    void AddNod(Vec position) {
        // The first one was down, so it's up if it goes the other way. To the side counts too, that's a mistake that is found
        // at the end.
        double amount = position.Length;
        if (nods.Count > 0 && position.Dot(firstNod.Unit) < -0.7*amount) {
            if (nods.Count == 1 && amount > UpRatio*firstNod.Length) {
                // this one goes much further, so the first one was only a look up
                nods.Clear();
                nod.Clear();
            } else {
                amount = -amount;
            }
        }
        if (!nod.Add(amount, position)) return;
        if (nods.Count == 0) firstNod = nod.Farthest;
        nods.Add(nod.Path);
        if (!Nodded) return;

        // looking down moves up towards the back, seen from the head
        forward = -1*Line(nods, firstNod);
        foreach (List<Vec> path in nods) {
            if (Angle(forward, -1*Line(new List<List<Vec>> { path }, firstNod)) > MaxDifference) Failed = true;
        }
        Finished = Failed;
    }

    void Finish() {
        Finished = true;
        // The chin usually goes down a bit during a tilt, the same on both sides: forward = a + b*right + c*|right|, and only b
        // shows the direction.
        Vec right = Right(forward);
        double[,] sums = new double[3, 4];
        foreach (List<List<Vec>> tilts in new[] { leftTilts, rightTilts }) foreach (List<Vec> path in tilts) foreach (Vec v in path) {
            double[] row = { 1, v.Dot(right), Math.Abs(v.Dot(right)), v.Dot(forward) };
            for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) sums[i, j] += row[i]*row[j];
        }
        double slope = AccelerometerFit.Solve(sums)[1];
        Vec forward2 = new Vec(0, 0, 1).Cross(right + slope*forward).Unit;
        Difference = Angle(forward, forward2);
        if (Difference > MaxDifference) {
            Failed = true;
            return;
        }
        Vec average = (forward + forward2).Unit;
        yaw = Math.Atan2(-average.X, average.Y);
        Mounting = Rot.AroundZ(-yaw)*upright;
    }

    /// <summary>Attitude of the head with the new mounting.</summary>
    public Rot HeadAttitude(Status s) {
        return Rot.AroundZ(-yaw)*s.Board*Mounting.Inverse;
    }

    /// <summary>Data of the command that saves the result.</summary>
    public byte[] Settings {
        get {
            double[] q = Mounting.ToQuaternion();
            return Protocol.Floats(q[0], q[1], q[2], q[3], yaw);
        }
    }

    static Vec Right(Vec forward) { return forward.Cross(new Vec(0, 0, 1)); }

    static double Angle(Vec a, Vec b) { return Math.Acos(Math.Max(-1, Math.Min(1, a.Unit.Dot(b.Unit)))); }

    // the direction of the line that fits all paths best
    static Vec Line(List<List<Vec>> paths, Vec roughly) {
        int count = 0;
        Vec sum = new Vec(0, 0, 0);
        foreach (List<Vec> path in paths) foreach (Vec v in path) {
            sum += v;
            count++;
        }
        double xx = 0, xy = 0, yy = 0;
        foreach (List<Vec> path in paths) foreach (Vec v in path) {
            Vec d = v - 1.0/count*sum;
            xx += d.X*d.X;
            xy += d.X*d.Y;
            yy += d.Y*d.Y;
        }
        double angle = 0.5*Math.Atan2(2*xy, xx - yy);
        Vec direction = new Vec(Math.Cos(angle), Math.Sin(angle), 0);
        return direction.Dot(roughly) < 0 ? -1*direction : direction;
    }

    static Rot Average(List<Status> reports) {
        Rot first = reports[0].Board;
        Vec sum = new Vec(0, 0, 0);
        foreach (Status s in reports) sum += (s.Board*first.Inverse).ToVector();
        return Rot.FromVector(1.0/reports.Count*sum)*first;
    }
}

}
