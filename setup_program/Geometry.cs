using System;

namespace TrackerSetup {

struct Vec {
    public readonly double X, Y, Z;
    public Vec(double x, double y, double z) { X = x; Y = y; Z = z; }
    public double this[int i] { get { return i == 0 ? X : i == 1 ? Y : Z; } }
    public static Vec operator +(Vec a, Vec b) { return new Vec(a.X + b.X, a.Y + b.Y, a.Z + b.Z); }
    public static Vec operator -(Vec a, Vec b) { return new Vec(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }
    public static Vec operator *(double k, Vec a) { return new Vec(k*a.X, k*a.Y, k*a.Z); }
    public double Dot(Vec b) { return X*b.X + Y*b.Y + Z*b.Z; }
    public Vec Cross(Vec b) { return new Vec(Y*b.Z - Z*b.Y, Z*b.X - X*b.Z, X*b.Y - Y*b.X); }
    public double Length { get { return Math.Sqrt(Dot(this)); } }
    public Vec Unit { get { return (1/Length)*this; } }
}

/// <summary>A rotation: turns a vector given in one set of axes into another one.</summary>
class Rot {
    public const double Degree = Math.PI/180;
    readonly double[] m; // row by row

    Rot(double[] m) { this.m = m; }

    public static readonly Rot None = Columns(new Vec(1, 0, 0), new Vec(0, 1, 0), new Vec(0, 0, 1));

    public double this[int row, int column] { get { return m[3*row + column]; } }

    /// <summary>The columns are where the axes end up.</summary>
    public static Rot Columns(Vec x, Vec y, Vec z) {
        return new Rot(new[] { x.X, y.X, z.X, x.Y, y.Y, z.Y, x.Z, y.Z, z.Z });
    }

    public Vec Column(int i) { return new Vec(m[i], m[3 + i], m[6 + i]); }

    public static Rot operator *(Rot a, Rot b) {
        return Columns(a*b.Column(0), a*b.Column(1), a*b.Column(2));
    }

    public static Vec operator *(Rot a, Vec v) {
        return new Vec(a.m[0]*v.X + a.m[1]*v.Y + a.m[2]*v.Z,
                       a.m[3]*v.X + a.m[4]*v.Y + a.m[5]*v.Z,
                       a.m[6]*v.X + a.m[7]*v.Y + a.m[8]*v.Z);
    }

    public Rot Inverse {
        get { return new Rot(new[] { m[0], m[3], m[6], m[1], m[4], m[7], m[2], m[5], m[8] }); }
    }

    /// <summary>Rotation around the direction of the vector, by its length in radians.</summary>
    public static Rot FromVector(Vec v) {
        double angle = v.Length;
        if (angle < 1e-9) return None;
        Vec axis = (1/angle)*v;
        double s = Math.Sin(angle/2);
        return FromQuaternion(Math.Cos(angle/2), s*axis.X, s*axis.Y, s*axis.Z);
    }

    public static Rot AroundZ(double angle) { return FromVector(new Vec(0, 0, angle)); }

    public Vec ToVector() {
        double[] q = ToQuaternion();
        Vec v = new Vec(q[1], q[2], q[3]);
        double s = v.Length;
        return s < 1e-9 ? new Vec(0, 0, 0) : (2*Math.Atan2(s, q[0])/s)*v;
    }

    public static Rot FromQuaternion(double w, double x, double y, double z) {
        double n = Math.Sqrt(w*w + x*x + y*y + z*z);
        w /= n; x /= n; y /= n; z /= n;
        return new Rot(new[] {
            1 - 2*(y*y + z*z), 2*(x*y - w*z), 2*(x*z + w*y),
            2*(x*y + w*z), 1 - 2*(x*x + z*z), 2*(y*z - w*x),
            2*(x*z - w*y), 2*(y*z + w*x), 1 - 2*(x*x + y*y) });
    }

    /// <summary>w, x, y, z with w &gt;= 0.</summary>
    public double[] ToQuaternion() {
        // start with the largest one, the others follow from the products
        double[] square = { 1 + m[0] + m[4] + m[8], 1 + m[0] - m[4] - m[8], 1 - m[0] + m[4] - m[8], 1 - m[0] - m[4] + m[8] };
        int largest = 0;
        for (int i = 1; i < 4; i++) if (square[i] > square[largest]) largest = i;
        double wx = m[7] - m[5], wy = m[2] - m[6], wz = m[3] - m[1];
        double xy = m[1] + m[3], xz = m[2] + m[6], yz = m[5] + m[7];
        double[] q;
        switch (largest) {
            case 0: q = new[] { square[0], wx, wy, wz }; break;
            case 1: q = new[] { wx, square[1], xy, xz }; break;
            case 2: q = new[] { wy, xy, square[2], yz }; break;
            default: q = new[] { wz, xz, yz, square[3] }; break;
        }
        double k = 0.5/Math.Sqrt(square[largest]);
        if (q[0] < 0) k = -k;
        for (int i = 0; i < 4; i++) q[i] *= k;
        return q;
    }

    /// <summary>The rotation around the vertical that brings this one as close as possible to the other one.</summary>
    /// <param name="certainty">0 if any angle is equally good, 2 if it fits perfectly.</param>
    public double TurnToward(Rot other, out double certainty) {
        Rot d = other*Inverse;
        double c = d[0, 0] + d[1, 1], s = d[1, 0] - d[0, 1];
        certainty = Math.Sqrt(c*c + s*s);
        return Math.Atan2(s, c);
    }

    /// <summary>Part of the way to another rotation.</summary>
    public Rot Toward(Rot other, double fraction) {
        return FromVector(fraction*(other*Inverse).ToVector())*this;
    }

    /// <summary>Yaw (left is positive), pitch (up is positive) and roll (right is positive) of a head, in degrees.</summary>
    public Vec YawPitchRoll {
        get {
            return new Vec(Math.Atan2(-m[1], m[4])/Degree,
                           Math.Asin(Math.Max(-1, Math.Min(1, m[7])))/Degree,
                           Math.Atan2(-m[6], m[8])/Degree);
        }
    }
}

/// <summary>The six sides of the tracker, numbered like the faces of a die (docs/mounting.md).</summary>
static class Sides {
    static readonly Vec[] directions = {
        new Vec(0, 0, 1), new Vec(0, 1, 0), new Vec(-1, 0, 0), new Vec(1, 0, 0), new Vec(0, -1, 0), new Vec(0, 0, -1)
    };

    /// <summary>Direction in the axes of the board.</summary>
    public static Vec Direction(int side) { return directions[side - 1]; }

    /// <summary>The side that is closest to a direction.</summary>
    public static int Closest(Vec direction, out double angle) {
        int side = 1;
        for (int i = 2; i <= 6; i++) if (Direction(i).Dot(direction) > Direction(side).Dot(direction)) side = i;
        angle = Math.Acos(Math.Max(-1, Math.Min(1, Direction(side).Dot(direction.Unit))));
        return side;
    }
}

}
