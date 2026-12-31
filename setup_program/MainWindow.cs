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
    static readonly string[] SideNames = { "Face up", "Cable down", "Cable left", "Cable right", "Cable up", "Face down" };
    static readonly string[] SideTexts = {
        "Components up, cable to the left. Hold it against the table so that it is perfectly still.",
        "Turn it like a steering wheel until the cable points down. The components still face you.",
        "Turn it like a steering wheel until the cable points to the left. The components still face you.",
        "Turn it like a steering wheel until the cable points to the right. The components still face you.",
        "Hold it upright in front of you. The components face you and the cable points up.",
        "Turn it over, so that its components point down. The solid picture shows how you hold it now, the blue one shows how you should hold it."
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
    int movementsLeft;
    DateTime movementTime, demonstrationStart;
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
        head.ShowMirror();
        head.SetAttitude(Rot.None);
        ShowSavedMounting();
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
                                                      : "Not done yet. Attach the tracker to your headgear and put it on.");
                Get<Button>("CalibrateButton").Content = info.Calibrated ? "Repeat" : "Start";
                Get<Button>("MountButton").Content = info.MountingSet ? "Repeat" : "Start";
                Get<Button>("CalibrateButton").Style = (Style)Window.Resources[info.Calibrated ? typeof(Button) : (object)"Primary"];
                Get<Button>("MountButton").Style = (Style)Window.Resources[info.Calibrated && !info.MountingSet ? (object)"Primary" : typeof(Button)];
                SetText("UpdateNote", "Version " + info.Version + " is installed.");
                SetText("UpdateText", "Version " + info.Version + " is on the tracker. An update takes a few seconds, your calibration and the mounting are kept.");
                SetText("SettingsText", Describe(info, settings));
                if (page == Page.Home || page == Page.More) ShowSavedMounting();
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

    /// <summary>The tracker on the head, if it's known how it sits there.</summary>
    void ShowSavedMounting() {
        head.SetMounting(tracker.State == TrackerState.Ready && tracker.Info.MountingSet ? tracker.Settings.Mounting : null);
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
        return text + string.Format("Mounting: up is {0:0}\u00B0 away from {1}, forward is {2:0}\u00B0 away from {3}",
                                    tilt/Rot.Degree, SideDescriptions[up - 1], difference/Rot.Degree, SideDescriptions[forward - 1]);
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
        foreach (int side in CalibrationRun.Order) {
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
        SetText("CalibrationText", "Lay the tracker flat on the table like in the picture: components up, cable to the left. Hold it still and click Start.\n\n" +
                                   "After that, the program shows you five more positions.");
        SetText("CalibrationHint", "");
        ShowCalibrationButtons("Start", "Cancel");
        SetVisible("CalibrationProgress", false);
        SetVisible("CalibrationSides", false);
    }

    void ShowCalibrationButtons(string start, string back) {
        SetVisible("CalibrationStart", start != null);
        Get<Button>("CalibrationStart").Content = start;
        Get<Button>("CalibrationBack").Content = back;
    }

    void StartCalibration() {
        calibration = new CalibrationRun();
        sidesDone = 0;
        progressTime = DateTime.Now;
        ShowCalibrationButtons(null, "Cancel");
        SetVisible("CalibrationProgress", true);
        SetVisible("CalibrationSides", true);
    }

    void UpdateCalibration(List<Status> reports) {
        CalibrationRun run = calibration;
        if (run == null) {
            board.ShowGoal(CalibrationRun.Start);
            return;
        }
        if (reports.Count == 0) return;
        foreach (Status s in reports) run.Add(s);
        if (saving) {
            board.Show(run.Attitude);
            return;
        }

        if (run.DoneCount != sidesDone) {
            sidesDone = run.DoneCount;
            progressTime = DateTime.Now;
            SystemSounds.Asterisk.Play(); // the user looks at the tracker, not at the screen
        }
        if (run.Finished) {
            FinishCalibration(run);
            return;
        }

        int target = run.Target;
        // it isn't known where the user is before the first position is done, so the picture of the tracker would be wrong
        if (run.RestDone) board.Show(run.Attitude, run.Goal, target, run.Reached);
        else board.ShowGoal(run.Goal);
        SetText("CalibrationTitle", SideNames[target - 1]);
        SetText("CalibrationText", SideTexts[target - 1]);
        ShowProgress("CalibrationProgress", run.Progress);
        bool slow = DateTime.Now - progressTime > TimeSpan.FromSeconds(10);
        SetText("CalibrationHint",
            run.TurnedAway ? "Turn the components towards you, like in the blue picture." :
            !run.Reached ? (run.RestDone ? "Turn it to the blue position." : "Lay it flat on the table, like in the picture.") :
            !slow ? "Hold it still\u2026" :
            !run.RestDone ? "It still moves a bit. Press it firmly against the table, or let go of it."
                          : "It moves too much. Hold it against something, for example the edge of the table.");
        foreach (int side in CalibrationRun.Order) {
            bool done = run.IsDone(side), now = side == target;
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
        board.Show(run.Attitude);
        if (run.Failed) {
            SetText("CalibrationTitle", "That didn't work");
            SetText("CalibrationText", "The measurements don't fit together, probably because the tracker moved. Nothing was changed. " +
                                       "Lay the tracker on the table like in the picture again and click Try again.");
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
        head.ShowSide();
        head.SetMounting(null);
        head.SetAttitude(Rot.None);
        SetText("MountingTitle", "Set up the mounting");
        SetText("MountingText", "Attach the tracker firmly to whatever you wear on your head, in any position, and put it on. The program finds out how the tracker sits.\n\n" +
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
        demonstrationStart = DateTime.Now;
        movementsLeft = 0;
        SetText("MountingTitle", "Look straight ahead");
        SetText("MountingText", "Keep your head still for a second.");
        SetVisible("MountingProgress", true);
        ShowMountingButtons(null, false, "Cancel");
    }

    void UpdateMounting(List<Status> reports) {
        MountingRun run = mounting;
        if (run == null) return;
        bool finished = run.Finished, nodded = run.Nodded;
        foreach (Status s in reports) run.Add(s);

        if (!run.LookedAhead) {
            ShowProgress("MountingProgress", run.Progress);
            return;
        }
        if (!run.Finished) {
            int movements = run.NodsLeft + run.LeftTiltsLeft + run.RightTiltsLeft;
            if (movements != movementsLeft) {
                movementsLeft = movements;
                movementTime = DateTime.Now;
            }
            bool slow = DateTime.Now - movementTime > TimeSpan.FromSeconds(8);
            double t = (DateTime.Now - demonstrationStart).TotalSeconds;
            if (!run.Nodded) {
                SetText("MountingTitle", "Nod three times");
                SetText("MountingText", "Look down at your chest and then straight ahead again. Move your head straight down and up, like in the picture.");
                SetText("MountingHint", slow ? "Look further down, until you see your chest, and then straight ahead again." :
                                        run.NodsLeft == 1 ? "Once more" : run.NodsLeft + " more times");
                head.SetAttitude(Rot.FromVector(new Vec(-30*Rot.Degree*Bump(t%2.4/1.8), 0, 0)));
            } else {
                if (!nodded) {
                    head.ShowMirror();
                    demonstrationStart = DateTime.Now;
                    t = 0;
                }
                SetText("MountingTitle", "Tilt your head to both sides");
                SetText("MountingText", "Move your left ear towards your left shoulder, come back, and then do the same on the right. Keep looking ahead, " +
                                        "like the head in the picture. It moves like in a mirror.");
                SetText("MountingHint", slow ? "Tilt your head a bit further, and then hold it straight again." : TiltsLeft(run.LeftTiltsLeft, run.RightTiltsLeft));
                double left = Bump(t%4.8/1.8), right = Bump((t%4.8 - 2.4)/1.8);
                head.SetAttitude(Rot.FromVector(new Vec(0, 25*Rot.Degree*(right - left), 0)));
            }
            ShowProgress("MountingProgress", run.Progress);
            return;
        }
        if (!finished) {
            SetVisible("MountingProgress", false);
            SetText("MountingHint", "");
            head.ShowMirror();
            if (run.Failed) {
                SetText("MountingTitle", "That didn't work");
                SetText("MountingText", "Your movements don't fit together, so the program can't tell where forward is. Nothing was changed. Try again, " +
                                        "nod straight down and tilt your head straight to the side.");
                head.SetAttitude(Rot.None);
                ShowMountingButtons(null, true, "Cancel");
                return;
            }
            SetText("MountingTitle", "Check the result");
            SetText("MountingText", "Turn and tilt your head. The head in the picture should move like yours in a mirror, and the tracker should sit on it like the real one.");
            head.SetMounting(run.Mounting);
            ShowMountingButtons("Save", true, "Cancel");
        }
        if (!run.Failed && last != null) head.SetAttitude(run.HeadAttitude(last));
    }

    /// <summary>How far the demonstration has gone: from 0 to 1 and back while the time goes from 0 to 1.</summary>
    static double Bump(double time) { return time > 0 && time < 1 ? 0.5*(1 - Math.Cos(2*Math.PI*time)) : 0; }

    static string TiltsLeft(int left, int right) {
        string l = (left == 1 ? "once" : "twice") + " to the left", r = (right == 1 ? "once" : "twice") + " to the right";
        string text = left > 0 && right > 0 ? l + " and " + r : left > 0 ? l : r;
        return char.ToUpper(text[0]) + text.Substring(1);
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
