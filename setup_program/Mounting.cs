using System;
using System.Collections.Generic;

namespace TrackerSetup {

/// <summary>Finds out how the tracker sits on the head, in any position: gravity shows what is up while the user looks straight
/// ahead, and nodding shows what is forward.</summary>
/// Only the direction of gravity, seen from the tracker, is used for the nods. It doesn't change when the head turns, and nobody
/// can nod without turning the head a bit. Tilting the head to the sides would show what is forward too, but in a test the
/// result was several degrees off: the eyes keep the head level while it goes down, but nothing does that during a tilt.
class MountingRun {
    const int NodsNeeded = 3;
    const double NodStart = 15*Rot.Degree;
    const double NodEnd = 0.4; // part of the nod, because nobody comes back to exactly the same position
    const double UpRatio = 1.3; // a nod goes at least this much further than a look up before it
    const double MaxDifference = 15*Rot.Degree; // between the nods
    const double PathStep = 1*Rot.Degree;

    readonly Settings settings;
    readonly StillWindow still = new StillWindow(1, 0.05, 8);
    readonly List<List<Vec>> nods = new List<List<Vec>>(); // the positions during each nod
    List<Vec> path = new List<Vec>(); // positions since the head was straight
    Rot upright; // attitude of the board while looking straight ahead, with the exact direction of gravity
    Vec lowest, firstNod; // lowest position of this nod and of the first one
    double highestAngle, lowestAngle; // how far down the head was before and during the nod
    bool nodding;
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

    public void Add(Status s) {
        if (Finished) return;
        if (!LookedAhead) {
            still.Add(s);
            if (still.Full) LookAhead();
            return;
        }

        // what is up now, seen from the head: the direction shows where the head is tilted to, the length is the angle
        Vec up = upright*(s.Board.Inverse*new Vec(0, 0, 1));
        Vec position = new Vec(up.X, up.Y, 0);
        double angle = Math.Atan2(position.Length, up.Z);
        position = angle < 1e-6 ? new Vec(0, 0, 0) : angle*position.Unit;

        // The first one was down, so it's up if it goes the other way. To the side counts too, that's a mistake that Finish finds.
        if (nods.Count > 0 && position.Dot(firstNod.Unit) < -0.7*angle) {
            if (nods.Count == 1 && angle > UpRatio*firstNod.Length) {
                // this one goes much further, so the first one was only a look up
                nods.Clear();
                path.Clear();
                highestAngle = 0;
                nodding = false;
            } else {
                angle = -angle;
            }
        }
        if (!nodding) {
            // It has to go down again from the highest point since the last nod. The angle alone isn't enough, after a deep
            // nod it's still large on the way back.
            if (angle <= Math.Max(highestAngle, 0)) path.Clear();
            highestAngle = Math.Min(highestAngle, angle);
        }
        // equal distances, otherwise the result would depend on where the head stopped
        if (path.Count == 0 || (position - path[path.Count - 1]).Length > PathStep) path.Add(position);
        if (!nodding) {
            if (angle < NodStart || angle - highestAngle < NodStart) return;
            nodding = true;
            lowestAngle = 0;
        }
        if (angle > lowestAngle) {
            lowestAngle = angle;
            lowest = position;
        }
        // looking up before the nod doesn't mean that the head comes back to there
        double before = Math.Max(highestAngle, 0);
        if (angle - before > NodEnd*(lowestAngle - before)) return;
        nodding = false;
        highestAngle = angle;
        if (nods.Count == 0) firstNod = lowest;
        nods.Add(path);
        path = new List<Vec>();
        if (nods.Count == NodsNeeded) Finish();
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

    void Finish() {
        Finished = true;
        // while the head goes down, up moves towards the back of the head
        Vec back = Line(nods);
        foreach (List<Vec> nod in nods) {
            if (Math.Acos(Math.Min(1, back.Dot(Line(new List<List<Vec>> { nod })))) > MaxDifference) Failed = true;
        }
        yaw = Math.Atan2(back.X, -back.Y);
        Mounting = Rot.AroundZ(-yaw)*upright;
    }

    // the direction of the line that fits all positions best
    Vec Line(List<List<Vec>> paths) {
        int count = 0;
        Vec sum = new Vec(0, 0, 0);
        foreach (List<Vec> p in paths) foreach (Vec v in p) {
            sum += v;
            count++;
        }
        double xx = 0, xy = 0, yy = 0;
        foreach (List<Vec> p in paths) foreach (Vec v in p) {
            Vec d = v - 1.0/count*sum;
            xx += d.X*d.X;
            xy += d.X*d.Y;
            yy += d.Y*d.Y;
        }
        double angle = 0.5*Math.Atan2(2*xy, xx - yy);
        Vec direction = new Vec(Math.Cos(angle), Math.Sin(angle), 0);
        return direction.Dot(firstNod) < 0 ? -1*direction : direction;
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
