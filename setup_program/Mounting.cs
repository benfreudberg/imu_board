using System;
using System.Collections.Generic;

namespace TrackerSetup {

/// <summary>Finds out how the tracker sits on the head: gravity shows what is up while the user looks straight ahead,
/// and nodding shows what is left and right.</summary>
class MountingRun {
    const int NodsNeeded = 3;
    const double NodStart = 15*Rot.Degree, MinTilt = 5*Rot.Degree;
    const double NodEnd = 0.4; // part of the nod, because nobody comes back to exactly the same position
    const double UpRatio = 1.3; // a nod goes at least this much further than a look up before it
    const double MaxDifference = 15*Rot.Degree; // between the nods
    // Nobody nods perfectly straight, the measured direction can be off by a few degrees. If one side of the tracker points
    // almost forward, it's more likely that it points exactly forward.
    const double SnapAngle = 8*Rot.Degree;

    readonly Settings settings;
    readonly StillWindow still = new StillWindow(1, 0.05, 8);
    readonly List<Vec> nods = new List<Vec>(); // tilt at the lowest point of each nod
    Rot start;   // attitude of the board while looking straight ahead
    Rot upright; // the same with the exact direction of gravity
    Vec lowest;
    double highestAngle, lowestAngle; // how far down the head was tilted before and during the nod
    bool nodding;
    double sumXX, sumXY, sumYY;
    double yaw;

    /// <param name="settings">the calibration that the tracker uses now</param>
    public MountingRun(Settings settings) { this.settings = settings; }

    public bool LookedAhead { get; private set; }
    public bool Finished { get; private set; }
    public bool Failed { get; private set; }
    public int NodsLeft { get { return NodsNeeded - nods.Count; } }
    public double Progress { get { return !LookedAhead ? still.Progress : (double)nods.Count/NodsNeeded; } }

    /// <summary>From the board's axes to the head's axes (x right, y forward, z up).</summary>
    public Rot Mounting { get; private set; }
    /// <summary>How far the side that is closest to forward was away from it.</summary>
    public double Difference { get; private set; }

    public void Add(Status s) {
        if (Finished) return;
        if (!LookedAhead) {
            still.Add(s);
            if (!still.Full) return;
            start = Average(still.Reports);
            upright = start;
            // the accelerometer shows directly what is up, the attitude can still be a bit off after a movement
            Vec up = start*settings.Correct(1/Status.AccScale*still.Acc).Unit;
            Vec axis = up.Cross(new Vec(0, 0, 1));
            if (axis.Length > 1e-6) upright = Rot.FromVector(Math.Atan2(axis.Length, up.Z)*axis.Unit)*start;
            LookedAhead = true;
            return;
        }

        // how the head is tilted now compared with the start, as a rotation around a horizontal axis
        Vec tilt = (s.Board*start.Inverse).ToVector();
        tilt = new Vec(tilt.X, tilt.Y, 0);
        double angle = tilt.Length;
        if (angle > MinTilt) {
            sumXX += tilt.X*tilt.X;
            sumXY += tilt.X*tilt.Y;
            sumYY += tilt.Y*tilt.Y;
        }
        // The first one was down, so it's up if it goes the other way. To the side counts too, that's a mistake that Finish finds.
        if (nods.Count > 0 && tilt.Dot(nods[0].Unit) < -0.7*angle) {
            if (nods.Count == 1 && angle > UpRatio*nods[0].Length) {
                // this one goes much further, so the first one was only a look up
                nods.Clear();
                highestAngle = 0;
                nodding = false;
            } else {
                angle = -angle;
            }
        }
        if (!nodding) {
            // It has to go down again from the highest point since the last nod. The angle alone isn't enough, after a deep
            // nod it's still large on the way back.
            highestAngle = Math.Min(highestAngle, angle);
            if (angle < NodStart || angle - highestAngle < NodStart) return;
            nodding = true;
            lowestAngle = 0;
        }
        if (angle > lowestAngle) {
            lowestAngle = angle;
            lowest = tilt;
        }
        // looking up before the nod doesn't mean that the head comes back to there
        double before = Math.Max(highestAngle, 0);
        if (angle - before > NodEnd*(lowestAngle - before)) return;
        nodding = false;
        highestAngle = angle;
        nods.Add(lowest);
        if (nods.Count == NodsNeeded) Finish();
    }

    void Finish() {
        Finished = true;
        // the axis that fits all of it best. Looking down is a rotation to the left, seen from the axis that points right.
        double direction = 0.5*Math.Atan2(2*sumXY, sumXX - sumYY);
        Vec right = new Vec(Math.Cos(direction), Math.Sin(direction), 0);
        if (right.Dot(nods[0]) > 0) right = -1*right;
        foreach (Vec nod in nods) {
            if (Math.Acos(Math.Min(1, Math.Abs(right.Dot(nod.Unit)))) > MaxDifference) Failed = true;
        }
        Vec forward = new Vec(0, 0, 1).Cross(right);
        yaw = Math.Atan2(-forward.X, forward.Y);
        Mounting = Rot.AroundZ(-yaw)*upright;

        // which side points forward, seen from above?
        double smallest = Math.PI;
        for (int side = 1; side <= 6; side++) {
            Vec v = Mounting*Sides.Direction(side);
            if (Math.Sqrt(v.X*v.X + v.Y*v.Y) < 0.5) continue; // points up or down
            double difference = Math.Atan2(v.X, v.Y);
            if (Math.Abs(difference) < Math.Abs(smallest)) smallest = difference;
        }
        Difference = Math.Abs(smallest);
        if (Difference <= SnapAngle) {
            Mounting = Rot.AroundZ(smallest)*Mounting;
            yaw -= smallest;
        }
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

    static Rot Average(List<Status> reports) {
        Rot first = reports[0].Board;
        Vec sum = new Vec(0, 0, 0);
        foreach (Status s in reports) sum += (s.Board*first.Inverse).ToVector();
        return Rot.FromVector(1.0/reports.Count*sum)*first;
    }
}

}
