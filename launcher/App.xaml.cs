using System.Windows;
using System.Windows.Media;
using System.Windows.Threading;

namespace Nhl3on3Launcher;

public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        DispatcherUnhandledException += OnUnhandled;
        base.OnStartup(e);
        // RecompLauncher's setup step and Play run without a window (LauncherCli.cs).
        if (LauncherCli.Handles(e.Args))
        {
            Shutdown(LauncherCli.Run(e.Args));
            return;
        }
        // Dock UI's glass in 3 on 3 NHL's colour, the ice blue (App.xaml).
        DockUi.DockTheme.SetAccent(Color.FromRgb(0x4D, 0xB8, 0xFF), animate: false);
        new MainWindow().Show();
    }

    static void OnUnhandled(object sender, DispatcherUnhandledExceptionEventArgs e)
    {
        try
        {
            Directory.CreateDirectory(AppPaths.LogsDir);
            File.AppendAllText(Path.Combine(AppPaths.LogsDir, "launcher-error.log"), $"{DateTime.Now:u} {e.Exception}\n\n");
        }
        catch (Exception) { }
        MessageBox.Show(e.Exception.Message, "3 on 3 NHL Arcade launcher", MessageBoxButton.OK, MessageBoxImage.Error);
        e.Handled = true;
    }
}
