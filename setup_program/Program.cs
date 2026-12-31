using System;
using System.Reflection;
using System.Threading;
using System.Windows;

[assembly: AssemblyTitle("Head tracker setup")]
[assembly: AssemblyProduct("imu_board")]
[assembly: AssemblyVersion("1.0.0.0")]

namespace TrackerSetup {

static class Program {
    [STAThread]
    static void Main() {
        bool first;
        using (new Mutex(true, "imu_board_setup", out first)) {
            if (!first) {
                MessageBox.Show("The program is already running.", "Head tracker setup");
                return;
            }
            new Application().Run(new MainWindow(new HidPort.Finder()).Window);
        }
    }
}

}
