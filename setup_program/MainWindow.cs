using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Media;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Shapes;
using System.Windows.Threading;
using Microsoft.Win32;

namespace TrackerSetup {

/// <summary>Everything the user sees. The layout is in Window.xaml.</summary>
class MainWindow {
    static readonly string[] SideNames = { "Flat", "Cable down", "Cable left", "Cable right", "Cable up", "Upside down" };
    static readonly string[] SideTitles = {
        "Lay it flat on the table", "Turn the cable down", "Turn the cable to the left", "Turn the cable to the right",
        "Hold it upright", "Turn it upside down"
    };
    static readonly string[] SideTexts = {
        "The components point up and the cable points away from you.",
        "The components still face you. Turn the tracker like a steering wheel until the cable points down.",
        "The components still face you. Turn the tracker like a steering wheel until the cable points to the left.",
        "The components still face you. Turn the tracker like a steering wheel until the cable points to the right.",
        "The components face you and the cable points up.",
        "The components point down to the floor. You can hold it against the bottom of the table."
    };
    static readonly string[] SideDescriptions = {
        "the components", "the end opposite the cable", "side 3 (buttons)", "side 4 (opposite the buttons)", "the cable", "the bottom"
    };
    static readonly Brush Gray = new SolidColorBrush(Color.FromRgb(0x9C, 0xA3, 0xAF)), Green = new SolidColorBrush(Shape.Good),
                          Orange = new SolidColorBrush(Color.FromRgb(0xD9, 0x77, 0x06)), Blue = new SolidColorBrush(Shape.Accent);

    enum Page { Home, Calibration, Mounting, Update, More }

    public readonly Window Window;
    readonly Tracker tracker;
    readonly HeadScene head;
    readonly BoardScene board;
    readonly DispatcherTimer timer;
    readonly Border[] sideMarks = new Border[7];

    Page page;
    TrackerState shownState = (TrackerState)(-1);
    Info shownInfo;
    Settings shownSettings;
    Status last;
    CalibrationRun calibration;
    MountingRun mounting;
    bool saving, updating;
    int sidesDone;
    double progressBefore;
    DateTime progressTime; // since when nothing has happened
    DateTime centered;

    public MainWindow(IPortFinder finder) {
        using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream("Window.xaml")) Window = (Window)XamlReader.Load(s);
        head = new HeadScene(Get<Border>("HeadPlace"));
        board = new BoardScene(Get<Border>("BoardPlace"));
        AddSideMarks();

        OnClick("CalibrateButton", () => Open(Page.Calibration));
        OnClick("MountButton", () => Open(Page.Mounting));
        OnClick("CenterButton", Center);
        OnClick("UpdateButton", () => Open(Page.Update));
        OnClick("MoreButton", () => Open(Page.More));
        OnClick("CalibrationStart", StartCalibration);
        OnClick("CalibrationBack", () => Open(Page.Home));
        OnClick("MountingStart", StartMounting);
        OnClick("MountingAgain", BeginMounting);
        OnClick("MountingBack", () => Open(Page.Home));
        OnClick("UpdateLatest", () => Install(null));
        OnClick("UpdateFile", InstallFile);
        OnClick("UpdateBack", () => Open(Page.Home));
        OnClick("MoreBack", () => Open(Page.Home));
        OnClick("ResetButton", Reset);
        OnClick("DfuButton", StartDfu);
        Window.Closing += Closing;

        tracker = new Tracker(finder);
        Open(Page.Home);
        timer = new DispatcherTimer(DispatcherPriority.Render) { Interval = TimeSpan.FromMilliseconds(20) };
        timer.Tick += (sender, e) => Update();
        timer.Start();
    }

    T Get<T>(string name) where T : FrameworkElement { return (T)Window.FindName(name); }
    void SetText(string name, string text) { Get<TextBlock>(name).Text = text; }
    void SetVisible(string name, bool visible) { Get<FrameworkElement>(name).Visibility = visible ? Visibility.Visible : Visibility.Collapsed; }
    void SetEnabled(string name, bool enabled) { Get<Button>(name).IsEnabled = enabled; }
    void OnClick(string name, Action action) { Get<Button>(name).Click += (sender, e) => action(); }

    /// <summary>Does something slow and then calls done with an error message or null.</summary>
    void InBackground(Action work, Action<string> done) {
        Task.Factory.StartNew(() => {
            string error = null;
            try {
                work();
            } catch (TrackerException e) {
                error = e.Message;
            }
            Window.Dispatcher.BeginInvoke(new Action(() => done(error)));
        });
    }

    void ShowError(string error) {
        if (error != null) MessageBox.Show(Window, error, Window.Title, MessageBoxButton.OK, MessageBoxImage.Warning);
    }

    void Closing(object sender, CancelEventArgs e) {
        if (updating) {
            ShowError("Please wait until the update is finished.");
            e.Cancel = true;
            return;
        }
        timer.Stop();
        tracker.Dispose();
    }

    void Open(Page newPage) {
        page = newPage;
        foreach (Page p in Enum.GetValues(typeof(Page))) SetVisible(p + "Page", p == page);
        SetVisible("BoardPlace", page == Page.Calibration);
        SetVisible("HeadPlace", page != Page.Calibration);
        SetVisible("Angles", page == Page.Home || page == Page.More);
        calibration = null;
        mounting = null;
        shownState = (TrackerState)(-1); // show everything again
        head.Scene.LookFrom(-18, 22, 760);
        head.SetAttitude(Rot.None);
        head.SetMounting(tracker.State == TrackerState.Ready ? tracker.Settings.Mounting : null);
        if (page == Page.Calibration) OpenCalibration();
        if (page == Page.Mounting) BeginMounting();
        if (page == Page.Update) {
            SetText("UpdateHint", "");
            SetVisible("UpdateProgress", false);
        }
    }

    void Update() {
        tracker.Streaming = Window.WindowState != WindowState.Minimized;
        List<Status> reports = tracker.TakeReports();
        if (reports.Count > 0) last = reports[reports.Count - 1];
        ShowState();
        if (tracker.State != TrackerState.Ready) {
            if (page == Page.Calibration || page == Page.Mounting || page == Page.More) Open(Page.Home);
            return;
        }
        switch (page) {
            case Page.Home:
            case Page.More:
                if (reports.Count == 0) break;
                head.SetAttitude(last.Head);
                Vec angles = last.Head.YawPitchRoll;
                SetText("Angles", string.Format("Yaw {0:0}\u00B0     Pitch {1:0}\u00B0     Roll {2:0}\u00B0", angles.X, angles.Y, angles.Z));
                if (centered != default(DateTime) && DateTime.Now - centered > TimeSpan.FromSeconds(2)) ShowCenterNote(false);
                break;
            case Page.Calibration:
                UpdateCalibration(reports);
                break;
            case Page.Mounting:
                UpdateMounting(reports);
                break;
        }
    }

    // ---------------------------------------------------------------- Home

    void ShowState() {
        TrackerState state = tracker.State;
        Info info = tracker.Info;
        Settings settings = tracker.Settings;
        if (state == shownState && info == shownInfo && settings == shownSettings) return;
        shownState = state;
        shownInfo = info;
        shownSettings = settings;

        bool ready = state == TrackerState.Ready, bootloader = state == TrackerState.Bootloader;
        Get<Ellipse>("StateDot").Fill = ready ? Green : state == TrackerState.NotFound ? Gray : Orange;
        SetVisible("ReadyCards", ready);
        SetVisible("MoreButton", ready);
        SetVisible("UpdateCard", ready || bootloader);
        SetVisible("ProblemCard", !ready);
        SetEnabled("UpdateLatest", (ready || bootloader) && !updating);
        SetEnabled("UpdateFile", (ready || bootloader) && !updating);
        SetEnabled("UpdateBack", !updating);
        Get<Button>("UpdateButton").Style = (Style)Window.Resources[bootloader ? (object)"Primary" : typeof(Button)];
        if (!ready) {
            SetText("Angles", "");
            head.SetAttitude(Rot.None);
            head.SetMounting(null);
        }

        switch (state) {
            case TrackerState.Ready:
                SetText("StateText", "Tracker connected, firmware " + info.Version);
                SetText("CalibrateNote", info.Calibrated ? "Done. You don't have to do it again." : "Not done yet. It takes about a minute.");
                SetText("MountNote", info.MountingSet ? "Done. Do it again if you attach the tracker in a different way."
                                                      : "Not done yet. The tracker has to lie flat, with its cable to the left.");
                Get<Button>("CalibrateButton").Content = info.Calibrated ? "Repeat" : "Start";
                Get<Button>("MountButton").Content = info.MountingSet ? "Repeat" : "Start";
                Get<Button>("CalibrateButton").Style = (Style)Window.Resources[info.Calibrated ? typeof(Button) : (object)"Primary"];
                Get<Button>("MountButton").Style = (Style)Window.Resources[info.Calibrated && !info.MountingSet ? (object)"Primary" : typeof(Button)];
                SetText("UpdateNote", "Version " + info.Version + " is installed.");
                SetText("UpdateText", "Version " + info.Version + " is on the tracker. An update takes a few seconds, your calibration and the mounting are kept.");
                SetText("SettingsText", Describe(info, settings));
                if (page == Page.Home || page == Page.More) head.SetMounting(settings.Mounting);
                break;
            case TrackerState.Bootloader:
                SetText("StateText", "Tracker connected, waiting for firmware");
                SetText("UpdateNote", info.HasFirmware ? "Version " + info.Version + " is installed." : "There's no complete firmware on the tracker.");
                SetText("UpdateText", "The tracker is ready for an update.");
                ShowProblem("The tracker waits for firmware",
                    info.HasFirmware ? "Install an update, or unplug the tracker and plug it in again to use the firmware that it has."
                                     : "An update was interrupted. That's no problem, just install the firmware again.");
                break;
            case TrackerState.OldFirmware:
                SetText("StateText", "Tracker with old firmware");
                ShowProblem("This tracker has old firmware",
                    "This program needs version 2.0.0 or newer. The tracker has to be flashed with STM32CubeProgrammer once, after that updates work with this program. " +
                    "The instructions are in docs/flashing.md.");
                break;
            case TrackerState.DfuMode:
                SetText("StateText", "Tracker in DFU mode");
                ShowProblem("The tracker is in DFU mode",
                    "It can be flashed with STM32CubeProgrammer now. Unplug it and plug it in again to use it normally.");
                break;
            case TrackerState.WrongProtocol:
                SetText("StateText", "Tracker with unknown firmware");
                ShowProblem("This program doesn't fit the tracker's firmware", "Please download the latest version of this program.");
                break;
            default:
                SetText("StateText", "No tracker found");
                SetText("UpdateText", "Plug in the tracker.");
                ShowProblem("Plug in the tracker", "Connect the tracker to a USB port. It is found automatically.");
                break;
        }
    }

    void ShowProblem(string title, string text) {
        SetText("ProblemTitle", title);
        SetText("ProblemText", text);
    }

    static string Describe(Info info, Settings s) {
        double tilt, difference;
        int up = Sides.Closest(s.Mounting.Inverse*new Vec(0, 0, 1), out tilt);
        int forward = Sides.Closest(s.Mounting.Inverse*new Vec(0, 1, 0), out difference);
        string text = info.Calibrated ? "" : "Not calibrated, these are the default values.\n";
        text += string.Format("Accelerometer offset: {0:0}, {1:0}, {2:0} mg\n", 1000*Status.AccScale*s.AccOffset.X, 1000*Status.AccScale*s.AccOffset.Y, 1000*Status.AccScale*s.AccOffset.Z);
        text += string.Format("Accelerometer scale: {0:+0.0;-0.0;0.0}, {1:+0.0;-0.0;0.0}, {2:+0.0;-0.0;0.0} %\n",
                              100*(s.AccScale.X/Status.AccScale - 1), 100*(s.AccScale.Y/Status.AccScale - 1), 100*(s.AccScale.Z/Status.AccScale - 1));
        text += string.Format("Gyroscope offset: {0:0.0}, {1:0.0}, {2:0.0} \u00B0/s\n", s.GyroOffset.X/Rot.Degree, s.GyroOffset.Y/Rot.Degree, s.GyroOffset.Z/Rot.Degree);
        text += "Mounting: " + SideDescriptions[up - 1] + " up, " + SideDescriptions[forward - 1] + " forward";
        double crooked = Math.Max(tilt, difference)/Rot.Degree;
        return crooked >= 2 ? text + string.Format(", crooked by {0:0}\u00B0", crooked) : text;
    }

    void Center() {
        InBackground(() => tracker.Send(Protocol.Center), error => {
            ShowError(error);
            if (error == null) ShowCenterNote(true);
        });
    }

    void ShowCenterNote(bool done) {
        centered = done ? DateTime.Now : default(DateTime);
        SetText("CenterNote", done ? "Centered." : "Look straight ahead and click. Do this each time before you start OpenTrack.");
    }

    // ---------------------------------------------------------------- Calibration

    void AddSideMarks() {
        WrapPanel panel = new WrapPanel();
        foreach (int side in new[] { 1, 5, 3, 2, 4, 6 }) {
            sideMarks[side] = new Border {
                CornerRadius = new CornerRadius(12), Padding = new Thickness(10, 3, 10, 4), Margin = new Thickness(0, 0, 6, 8),
                BorderThickness = new Thickness(1), Child = new TextBlock { FontSize = 13 }
            };
            panel.Children.Add(sideMarks[side]);
        }
        Get<StackPanel>("CalibrationSides").Children.Add(panel);
    }

    void OpenCalibration() {
        saving = false;
        SetText("CalibrationTitle", "Calibrate the sensors");
        SetText("CalibrationText", "You will turn the tracker so that each of its six sides points up once. The solid picture shows how you hold it now, " +
                                   "the blue one shows how you should hold it. It only has to be roughly right.\n\n" +
                                   "Lay it on the table now, with its cable pointing away from you, and click Start.");
        SetText("CalibrationHint", "");
        ShowCalibrationButtons("Start", "Cancel");
        SetVisible("CalibrationProgress", false);
        SetVisible("CalibrationSides", false);
        board.ShowGhost(false);
    }

    void ShowCalibrationButtons(string start, string back) {
        SetVisible("CalibrationStart", start != null);
        Get<Button>("CalibrationStart").Content = start;
        Get<Button>("CalibrationBack").Content = back;
    }

    void StartCalibration() {
        if (last == null) return;
        calibration = new CalibrationRun();
        sidesDone = 0;
        progressTime = DateTime.Now;
        board.SetFront(last.Board);
        board.ShowGhost(true);
        ShowCalibrationButtons(null, "Cancel");
        SetVisible("CalibrationProgress", true);
        SetVisible("CalibrationSides", true);
    }

    void UpdateCalibration(List<Status> reports) {
        if (last == null) return;
        CalibrationRun run = calibration;
        if (run == null || saving) {
            if (run == null) board.SetFront(last.Board);
            board.Update(last.Board, 1, false);
            return;
        }
        foreach (Status s in reports) run.Add(s);

        if (run.DoneCount != sidesDone) {
            sidesDone = run.DoneCount;
            progressTime = DateTime.Now;
            SystemSounds.Asterisk.Play(); // the user looks at the tracker, not at the screen
            if (sidesDone == 1 && run.CurrentSide == 1) board.SetFront(last.Board);
        }
        if (run.Finished) {
            FinishCalibration(run);
            return;
        }

        // any order is fine, but the picture only follows when the user really holds another side up
        bool wanted = run.CurrentSide != 0 && !run.IsDone(run.CurrentSide);
        int goal = wanted && run.Progress > 0.3 ? run.CurrentSide : run.Target;
        bool holding = wanted && goal == run.CurrentSide;
        board.Update(last.Board, goal, holding);

        SetText("CalibrationTitle", SideTitles[goal - 1]);
        SetText("CalibrationText", SideTexts[goal - 1] + (run.RestDone ? "" : " Hold it against the table so that it is perfectly still."));
        ShowProgress("CalibrationProgress", run.Progress);
        bool slow = DateTime.Now - progressTime > TimeSpan.FromSeconds(10);
        SetText("CalibrationHint",
            !run.RestDone ? (slow ? "It still moves a bit. Press it firmly against the table, or let go of it." : "") :
            holding ? (slow ? "It moves too much. Hold it against something, for example the edge of the table." : "Hold it still\u2026") :
            run.CurrentSide != 0 && run.IsDone(run.CurrentSide) ? "Got it. Now turn it to the blue position." : "Turn it to the blue position.");
        foreach (int side in new[] { 1, 2, 3, 4, 5, 6 }) {
            bool done = run.IsDone(side), now = side == goal;
            sideMarks[side].Background = done ? Green : Brushes.White;
            sideMarks[side].BorderBrush = done ? Green : now ? Blue : Gray;
            TextBlock text = (TextBlock)sideMarks[side].Child;
            text.Text = (done ? "\u2713 " : "") + SideNames[side - 1];
            text.Foreground = done ? Brushes.White : now ? Blue : Gray;
        }
    }

    void FinishCalibration(CalibrationRun run) {
        saving = true;
        SetVisible("CalibrationProgress", false);
        SetVisible("CalibrationSides", false);
        SetText("CalibrationHint", "");
        board.ShowGhost(false);
        if (run.Failed) {
            SetText("CalibrationTitle", "That didn't work");
            SetText("CalibrationText", "The measurements don't fit together, probably because the tracker moved. Nothing was changed. " +
                                       "Lay it on the table again, with its cable pointing away from you, and click Try again.");
            ShowCalibrationButtons("Try again", "Close");
            saving = false;
            calibration = null;
            return;
        }
        SetText("CalibrationTitle", "Saving\u2026");
        SetText("CalibrationText", "");
        InBackground(() => tracker.Change(Protocol.SetCalibration, run.Settings), error => {
            if (page != Page.Calibration || calibration != run) return;
            SetText("CalibrationTitle", error == null ? "Calibration finished" : "That didn't work");
            SetText("CalibrationText", error ?? "The calibration is saved on the tracker. You don't have to do it again.");
            ShowCalibrationButtons(null, "Close");
        });
    }

    void ShowProgress(string name, double progress) {
        if (progress > progressBefore && progress == 1) progressTime = DateTime.Now;
        progressBefore = progress;
        Get<ProgressBar>(name).Value = progress;
    }

    // ---------------------------------------------------------------- Mounting

    void BeginMounting() {
        mounting = null;
        saving = false;
        head.Scene.LookFrom(118, 10, 760);
        head.SetMounting(null);
        head.SetAttitude(Rot.None);
        SetText("MountingTitle", "Set up the mounting");
        SetText("MountingText", "Attach the tracker firmly to your headphones or your hat, in any position, and put them on. The program finds out how the tracker sits.\n\n" +
                                "Sit the way you do when you play, look straight ahead and click Start.");
        SetText("MountingHint", "");
        SetVisible("MountingProgress", false);
        ShowMountingButtons("Start", false, "Cancel");
    }

    void ShowMountingButtons(string start, bool again, string back) {
        SetVisible("MountingStart", start != null);
        Get<Button>("MountingStart").Content = start;
        SetVisible("MountingAgain", again);
        Get<Button>("MountingBack").Content = back;
    }

    void StartMounting() {
        if (mounting != null && mounting.Finished) {
            SaveMounting();
            return;
        }
        mounting = new MountingRun(tracker.Settings);
        progressTime = DateTime.Now;
        SetText("MountingTitle", "Look straight ahead");
        SetText("MountingText", "Keep your head still for a second.");
        SetVisible("MountingProgress", true);
        ShowMountingButtons(null, false, "Cancel");
    }

    void UpdateMounting(List<Status> reports) {
        MountingRun run = mounting;
        if (run == null) return;
        bool finished = run.Finished, looked = run.LookedAhead;
        int nods = run.NodsLeft;
        foreach (Status s in reports) run.Add(s);

        if (!run.LookedAhead) {
            ShowProgress("MountingProgress", run.Progress);
            return;
        }
        if (!run.Finished) {
            if (!looked || run.NodsLeft != nods) progressTime = DateTime.Now;
            SetText("MountingTitle", "Nod three times");
            SetText("MountingText", "Look down at your chest and then straight ahead again. Move your head straight down and up, like in the picture.");
            SetText("MountingHint", run.NodsLeft == 1 ? "Once more" : run.NodsLeft + " more times");
            if (DateTime.Now - progressTime > TimeSpan.FromSeconds(8)) SetText("MountingHint", "Look further down, until you see your chest, and then straight ahead again.");
            ShowProgress("MountingProgress", run.Progress);
            double t = (DateTime.Now.Ticks/1e7)%2.4;
            double pitch = t < 1.8 ? -30*0.5*(1 - Math.Cos(2*Math.PI*t/1.8)) : 0;
            head.SetAttitude(Rot.FromVector(new Vec(pitch*Rot.Degree, 0, 0)));
            return;
        }
        if (!finished) {
            SetVisible("MountingProgress", false);
            SetText("MountingHint", "");
            head.Scene.LookFrom(-18, 22, 760);
            if (run.Failed) {
                SetText("MountingTitle", "That didn't work");
                SetText("MountingText", "Your nods went in different directions, so the program can't tell where forward is. Nothing was changed. Try again and look straight down each time.");
                head.SetAttitude(Rot.None);
                ShowMountingButtons(null, true, "Cancel");
                return;
            }
            SetText("MountingTitle", "Check the result");
            SetText("MountingText", "Turn and tilt your head. The head in the picture should move like yours, seen from behind, and the tracker should sit on it like the real one.");
            head.SetMounting(run.Mounting);
            ShowMountingButtons("Save", true, "Cancel");
        }
        if (!run.Failed && last != null) head.SetAttitude(run.HeadAttitude(last));
    }

    void SaveMounting() {
        if (saving) return;
        saving = true;
        byte[] data = mounting.Settings;
        InBackground(() => tracker.Change(Protocol.SetMounting, data), error => {
            saving = false;
            ShowError(error);
            if (error == null && page == Page.Mounting) Open(Page.Home);
        });
    }

    // ---------------------------------------------------------------- Update

    void InstallFile() {
        OpenFileDialog dialog = new OpenFileDialog { Filter = "Firmware (*.bin)|*.bin", Title = "Install firmware" };
        if (dialog.ShowDialog(Window) == true) Install(dialog.FileName);
    }

    /// <param name="fileName">null: download the latest version</param>
    public void Install(string fileName) {
        if (updating) return;
        updating = true;
        shownState = (TrackerState)(-1);
        SetVisible("UpdateProgress", true);
        ProgressBar bar = Get<ProgressBar>("UpdateProgress");
        bar.Value = 0;
        SetText("UpdateHint", fileName == null ? "Downloading\u2026" : "Reading the file\u2026");
        FirmwareFile file = null;
        InBackground(() => {
            try {
                file = fileName == null ? FirmwareFile.Download() : new FirmwareFile(File.ReadAllBytes(fileName));
            } catch (IOException e) {
                throw new TrackerException(e.Message);
            } catch (UnauthorizedAccessException e) {
                throw new TrackerException(e.Message);
            }
            Window.Dispatcher.BeginInvoke(new Action(() => SetText("UpdateHint", "Installing version " + file.Version + "\u2026 Please don't unplug the tracker.")));
            file.Install(tracker, progress => Window.Dispatcher.BeginInvoke(new Action(() => bar.Value = progress)));
        }, error => {
            updating = false;
            shownState = (TrackerState)(-1);
            SetVisible("UpdateProgress", error == null);
            SetText("UpdateHint", error == null ? "Version " + file.Version + " is installed. You can use the tracker again."
                                                : error + (file == null ? " Nothing was changed." : " You can simply try it again."));
        });
    }

    // ---------------------------------------------------------------- More

    void Reset() {
        if (MessageBox.Show(Window, "This deletes the calibration and the mounting. Do you want to go back to the default settings?", Window.Title,
                            MessageBoxButton.YesNo, MessageBoxImage.Question, MessageBoxResult.No) != MessageBoxResult.Yes) return;
        InBackground(() => tracker.Change(Protocol.ResetSettings), ShowError);
    }

    void StartDfu() {
        InBackground(() => tracker.Send(Protocol.StartDfu), ShowError);
    }
}

}
