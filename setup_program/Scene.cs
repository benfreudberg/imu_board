using System;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Media3D;

namespace TrackerSetup {

/// <summary>Simple solid shapes.</summary>
static class Shape {
    public static readonly Color Accent = Color.FromRgb(0x25, 0x63, 0xEB), Good = Color.FromRgb(0x16, 0xA3, 0x4A);

    static GeometryModel3D Solid(MeshGeometry3D mesh, Color color) {
        DiffuseMaterial paint = new DiffuseMaterial(new SolidColorBrush(color));
        paint.Freeze();
        // both sides, because the front and the back are exchanged in a mirror
        return new GeometryModel3D(mesh, paint) { BackMaterial = paint };
    }

    static void Quad(MeshGeometry3D mesh, Point3D a, Point3D b, Point3D c, Point3D d) {
        int i = mesh.Positions.Count;
        foreach (Point3D p in new[] { a, b, c, d }) mesh.Positions.Add(p);
        foreach (int k in new[] { 0, 1, 2, 0, 2, 3 }) mesh.TriangleIndices.Add(i + k);
    }

    public static GeometryModel3D Box(double x, double y, double z, double sizeX, double sizeY, double sizeZ, Color color) {
        MeshGeometry3D mesh = new MeshGeometry3D();
        Point3D[] p = new Point3D[8];
        for (int i = 0; i < 8; i++) {
            p[i] = new Point3D(x + ((i & 1) - 0.5)*sizeX, y + ((i >> 1 & 1) - 0.5)*sizeY, z + ((i >> 2) - 0.5)*sizeZ);
        }
        Quad(mesh, p[4], p[5], p[7], p[6]);
        Quad(mesh, p[0], p[2], p[3], p[1]);
        Quad(mesh, p[0], p[1], p[5], p[4]);
        Quad(mesh, p[2], p[6], p[7], p[3]);
        Quad(mesh, p[0], p[4], p[6], p[2]);
        Quad(mesh, p[1], p[3], p[7], p[5]);
        return Solid(mesh, color);
    }

    /// <summary>A surface of circles around the y axis. Each entry of the profile is the position on the axis and the radius.</summary>
    static GeometryModel3D Turned(double[,] profile, Color color, Transform3D transform) {
        const int Parts = 32;
        MeshGeometry3D mesh = new MeshGeometry3D();
        int rings = profile.GetLength(0);
        for (int i = 0; i < rings; i++) {
            for (int k = 0; k <= Parts; k++) {
                double angle = 2*Math.PI*k/Parts;
                mesh.Positions.Add(new Point3D(profile[i, 1]*Math.Sin(angle), profile[i, 0], profile[i, 1]*Math.Cos(angle)));
            }
        }
        for (int i = 0; i + 1 < rings; i++) {
            for (int k = 0; k < Parts; k++) {
                int a = i*(Parts + 1) + k, b = a + Parts + 1;
                foreach (int n in new[] { a, a + 1, b + 1, a, b + 1, b }) mesh.TriangleIndices.Add(n);
            }
        }
        GeometryModel3D model = Solid(mesh, color);
        model.Transform = transform;
        return model;
    }

    public static GeometryModel3D Ball(double x, double y, double z, double sizeX, double sizeY, double sizeZ, Color color) {
        const int Rings = 20;
        double[,] profile = new double[Rings + 1, 2];
        for (int i = 0; i <= Rings; i++) {
            profile[i, 0] = -Math.Cos(Math.PI*i/Rings);
            profile[i, 1] = Math.Sin(Math.PI*i/Rings);
        }
        Transform3DGroup t = new Transform3DGroup();
        t.Children.Add(new ScaleTransform3D(sizeX/2, sizeY/2, sizeZ/2));
        t.Children.Add(new TranslateTransform3D(x, y, z));
        return Turned(profile, color, t);
    }

    /// <summary>Cylinder along the y axis, turned by an angle in degrees around the z axis.</summary>
    public static GeometryModel3D Rod(double x, double y, double z, double radius, double length, Color color, double angle = 0) {
        double h = length/2;
        Transform3DGroup t = new Transform3DGroup();
        t.Children.Add(new RotateTransform3D(new AxisAngleRotation3D(new Vector3D(0, 0, 1), angle)));
        t.Children.Add(new TranslateTransform3D(x, y, z));
        return Turned(new[,] { { -h, 0 }, { -h, radius }, { -h, radius }, { h, radius }, { h, radius }, { h, 0 } }, color, t);
    }

    /// <summary>Half a ring in the x-z plane, open at the bottom.</summary>
    public static GeometryModel3D Arch(double radiusX, double radiusZ, double centerZ, double width, double thickness, Color color) {
        const int Parts = 32;
        MeshGeometry3D mesh = new MeshGeometry3D();
        Func<int, double, double, Point3D> at = (k, r, y) => {
            double angle = Math.PI*k/Parts;
            return new Point3D((radiusX + r)*Math.Cos(angle), y, centerZ + (radiusZ + r)*Math.Sin(angle));
        };
        double w = width/2;
        for (int k = 0; k < Parts; k++) {
            Quad(mesh, at(k, thickness, -w), at(k, thickness, w), at(k + 1, thickness, w), at(k + 1, thickness, -w));
            Quad(mesh, at(k, 0, -w), at(k + 1, 0, -w), at(k + 1, 0, w), at(k, 0, w));
            Quad(mesh, at(k, 0, -w), at(k, thickness, -w), at(k + 1, thickness, -w), at(k + 1, 0, -w));
            Quad(mesh, at(k, 0, w), at(k + 1, 0, w), at(k + 1, thickness, w), at(k, thickness, w));
        }
        return Solid(mesh, color);
    }

    public static MatrixTransform3D Transform(Rot r) {
        // WPF multiplies with the vector on the left side
        return new MatrixTransform3D(new Matrix3D(r[0, 0], r[1, 0], r[2, 0], 0, r[0, 1], r[1, 1], r[2, 1], 0,
                                                  r[0, 2], r[1, 2], r[2, 2], 0, 0, 0, 0, 1));
    }

    static readonly Color Green = Color.FromRgb(0x1C, 0x7C, 0x45), Metal = Color.FromRgb(0xD0, 0xD3, 0xD8),
                          Black = Color.FromRgb(0x2B, 0x2E, 0x33), Gold = Color.FromRgb(0xE3, 0xC6, 0x6B);

    /// <summary>The tracker in mm. x: away from the buttons, y: away from the USB socket, z: up from the components.</summary>
    public static Model3DGroup Board() {
        Model3DGroup g = new Model3DGroup();
        g.Children.Add(Box(0, 0, 0, 25, 43, 1.6, Green));
        g.Children.Add(Box(-0.8, -19.5, 2.1, 7.5, 5.6, 2.7, Metal));   // USB socket
        g.Children.Add(Box(4.3, 2, 1.5, 7, 7, 1.4, Black));            // processor
        g.Children.Add(Box(-8, 8, 1.6, 4, 5, 1.6, Black));             // memory
        g.Children.Add(Box(-1, -9, 1.6, 6.5, 3.5, 1.7, Black));        // voltage regulator
        g.Children.Add(Box(-7.7, 17.4, 1.2, 3, 3, 0.8, Black));        // sensors
        g.Children.Add(Box(9, 18, 1.2, 3, 3, 0.8, Black));
        foreach (double y in new[] { -18.0, -8.6, -1.4 }) {            // buttons
            g.Children.Add(Box(-9.8, y, 2.2, 3.5, 6, 2.8, Black));
            g.Children.Add(Box(-9.8, y, 3.8, 1.5, 3, 0.6, Color.FromRgb(0x55, 0x5A, 0x62)));
        }
        for (int i = 0; i < 9; i++) g.Children.Add(Box(11.2, -15 + 2.54*i, 0.9, 1.5, 1.5, 0.1, Gold));
        AddCable(g, Black);
        // a label on the bottom
        g.Children.Add(Box(0, 4, -0.85, 14, 3, 0.1, Colors.White));
        g.Children.Add(Box(0, -2, -0.85, 18, 1.5, 0.1, Colors.White));
        return g;
    }

    static void AddCable(Model3DGroup g, Color color) {
        g.Children.Add(Box(-0.8, -29, 2.1, 10, 13, 6, color));
        g.Children.Add(Rod(-0.8, -43, 2.1, 1.8, 16, color));
    }

    /// <summary>The same tracker in one color.</summary>
    public static Model3DGroup Ghost(Color color) {
        // darker, so that it's visible which side has the components
        Color parts = Color.FromRgb((byte)(color.R*0.45), (byte)(color.G*0.45), (byte)(color.B*0.6));
        Model3DGroup g = new Model3DGroup();
        g.Children.Add(Box(0, 0, 0, 25, 43, 1.6, color));
        g.Children.Add(Box(-0.8, -19.5, 2.1, 7.5, 5.6, 2.7, parts));
        g.Children.Add(Box(4.3, 2, 1.5, 7, 7, 1.4, parts));
        g.Children.Add(Box(-8, 8, 1.6, 4, 5, 1.6, parts));
        g.Children.Add(Box(-1, -9, 1.6, 6.5, 3.5, 1.7, parts));
        foreach (double y in new[] { -18.0, -8.6, -1.4 }) g.Children.Add(Box(-9.8, y, 2.2, 3.5, 6, 2.8, parts));
        AddCable(g, color);
        g.Children.Add(Box(0, 4, -0.85, 14, 3, 0.1, Colors.White));
        g.Children.Add(Box(0, -2, -0.85, 18, 1.5, 0.1, Colors.White));
        return g;
    }

    /// <summary>A head with headphones, about 200 mm high. x: right, y: forward, z: up.</summary>
    public static Model3DGroup Head() {
        Color skin = Color.FromRgb(0xE8, 0xC4, 0xA2), dark = Color.FromRgb(0x3B, 0x41, 0x4B);
        Model3DGroup g = new Model3DGroup();
        g.Children.Add(Ball(0, 0, 8, 150, 185, 215, skin));
        g.Children.Add(Ball(0, 92, 0, 26, 40, 44, Color.FromRgb(0xDD, 0xB0, 0x8B)));          // nose
        foreach (int side in new[] { -1, 1 }) {
            g.Children.Add(Ball(side*30, 80, 32, 24, 14, 18, Colors.White));                  // eyes
            g.Children.Add(Ball(side*30, 87, 32, 11, 6, 11, Color.FromRgb(0x2F, 0x5D, 0x8C)));
            g.Children.Add(Rod(side*82, 0, 5, 38, 26, dark, 90));                             // headphones
        }
        g.Children.Add(Ball(0, 80, -48, 50, 12, 9, Color.FromRgb(0xC7, 0x6B, 0x62)));         // mouth
        g.Children.Add(Arch(84, 116, 10, 26, 8, dark));
        return g;
    }

    public static Model3DGroup Neck() {
        GeometryModel3D neck = Rod(0, 0, 0, 40, 90, Color.FromRgb(0xE0, 0xBB, 0x98));
        Transform3DGroup t = new Transform3DGroup();
        t.Children.Add(new RotateTransform3D(new AxisAngleRotation3D(new Vector3D(1, 0, 0), 90)));
        t.Children.Add(new TranslateTransform3D(0, -12, -100));
        neck.Transform = t;
        Model3DGroup g = new Model3DGroup();
        g.Children.Add(neck);
        return g;
    }
}

/// <summary>A picture of the tracker or of a head, seen from -y.</summary>
class Scene {
    const double Angle = 32; // degrees, what is inside of it is always visible

    readonly PerspectiveCamera camera = new PerspectiveCamera { UpDirection = new Vector3D(0, 0, 1), FieldOfView = Angle };
    readonly ModelVisual3D thing = new ModelVisual3D(), ghost = new ModelVisual3D();

    public Scene(Decorator place) {
        Grid layers = new Grid { ClipToBounds = true };
        // the ghost is always completely visible, even if it is at the same place as the real thing
        layers.Children.Add(Layer(thing, 1));
        layers.Children.Add(Layer(ghost, 0.5));
        place.Child = layers;
        // the angle of the camera is the horizontal one, without this the top and the bottom are cut off in a wide window
        layers.SizeChanged += (sender, e) => {
            double wide = Math.Max(1, e.NewSize.Width/Math.Max(1, e.NewSize.Height));
            camera.FieldOfView = 2*Math.Atan(wide*Math.Tan(Angle/2*Rot.Degree))/Rot.Degree;
        };
    }

    Viewport3D Layer(ModelVisual3D content, double opacity) {
        Model3DGroup lights = new Model3DGroup();
        lights.Children.Add(new AmbientLight(Color.FromRgb(0x80, 0x80, 0x80)));
        lights.Children.Add(new DirectionalLight(Color.FromRgb(0x88, 0x88, 0x88), new Vector3D(0.4, 0.7, -1)));
        lights.Children.Add(new DirectionalLight(Color.FromRgb(0x30, 0x30, 0x30), new Vector3D(-1, 0.6, -0.2)));
        Viewport3D viewport = new Viewport3D { Camera = camera, Opacity = opacity };
        viewport.Children.Add(new ModelVisual3D { Content = lights });
        viewport.Children.Add(content);
        return viewport;
    }

    /// <param name="azimuth">degrees, 0 is from -y and 90 from +x</param>
    /// <param name="elevation">degrees</param>
    public void LookFrom(double azimuth, double elevation, double distance) {
        double a = azimuth*Rot.Degree, e = elevation*Rot.Degree;
        Vector3D v = new Vector3D(Math.Sin(a)*Math.Cos(e), -Math.Cos(a)*Math.Cos(e), Math.Sin(e));
        camera.Position = new Point3D() + distance*v;
        camera.LookDirection = -v;
    }

    public void Show(Model3DGroup model, Model3DGroup ghostModel = null) {
        if (thing.Content != model) thing.Content = model;
        if (ghost.Content != ghostModel) ghost.Content = ghostModel;
    }
}

/// <summary>A head that moves like the user's, with the tracker on it.</summary>
class HeadScene {
    readonly Scene scene;
    readonly Model3DGroup head = Shape.Head(), all = new Model3DGroup(), scenery = new Model3DGroup();
    readonly Model3DGroup board = Shape.Board();

    public HeadScene(Decorator place) {
        scene = new Scene(place);
        all.Children.Add(head);
        scenery.Children.Add(all);
        scenery.Children.Add(Shape.Neck());
        scene.Show(scenery);
    }

    /// <summary>The user's own head as in a mirror, the same as in OpenTrack.</summary>
    public void ShowMirror() {
        scenery.Transform = new ScaleTransform3D(1, -1, 1);
        scene.LookFrom(0, 8, 760);
    }

    /// <summary>Somebody else's head from the side.</summary>
    public void ShowSide() {
        scenery.Transform = Transform3D.Identity;
        scene.LookFrom(118, 10, 760);
    }

    /// <param name="mounting">null: no tracker on the head</param>
    public void SetMounting(Rot mounting) {
        all.Children.Remove(board);
        if (mounting == null) return;
        Transform3DGroup t = new Transform3DGroup();
        t.Children.Add(Shape.Transform(mounting));
        // on the headband, high enough for every orientation
        double height = 0;
        for (int i = 0; i < 3; i++) height += Math.Abs(mounting[2, i])*new[] { 12.5, 21.5, 2 }[i];
        t.Children.Add(new TranslateTransform3D(0, 0, 135 + height));
        board.Transform = t;
        all.Children.Add(board);
    }

    public void SetAttitude(Rot attitude) {
        all.Transform = Shape.Transform(attitude);
    }
}

/// <summary>The tracker as it is held now, and how it should be held. Axes: x right, y away from the user, z up.</summary>
class BoardScene {
    readonly Scene scene;
    readonly Model3DGroup board = Shape.Board(), ghost = Shape.Ghost(Shape.Accent), goodGhost = Shape.Ghost(Shape.Good);
    Rot goal, shown;
    int step;

    public BoardScene(Decorator place) {
        scene = new Scene(place);
        scene.LookFrom(0, 28, 190);
    }

    /// <summary>Only how it should be held.</summary>
    public void ShowGoal(Rot newGoal) {
        ghost.Transform = Place(newGoal);
        step = 0;
        scene.Show(null, ghost);
    }

    public void Show(Rot attitude) {
        board.Transform = Place(attitude);
        step = 0;
        scene.Show(board);
    }

    /// <param name="newStep">changes when it's time for the next position, not 0</param>
    /// <param name="reached">the tracker itself becomes green then</param>
    public void Show(Rot attitude, Rot newGoal, int newStep, bool reached) {
        board.Transform = goodGhost.Transform = Place(attitude);
        if (step != newStep) {
            // the ghost moves to its new place once, that shows how to turn the tracker
            step = newStep;
            shown = attitude;
        } else {
            Rot change = newGoal*goal.Inverse;
            if (change.ToVector().Length < 0.5) shown = change*shown;
        }
        goal = newGoal;
        shown = shown.Toward(goal, 0.08);
        ghost.Transform = Place(shown);
        scene.Show(board, reached ? goodGhost : ghost);
    }

    // it turns around the middle of the board and its cable
    static Transform3D Place(Rot attitude) {
        Transform3DGroup t = new Transform3DGroup();
        t.Children.Add(new TranslateTransform3D(0, 9, 0));
        t.Children.Add(Shape.Transform(attitude));
        return t;
    }
}

}
