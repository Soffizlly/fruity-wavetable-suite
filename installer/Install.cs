using System;
using System.Diagnostics;
using System.IO;
using System.Security.Principal;

internal static class Install
{
    public static int Main(string[] args)
    {
        try {
            if (args.Length == 1 && args[0] == "--detect") {
                Console.Write(Bundle.DefaultRoot());
                return 0;
            }
            if (args.Length < 2 || !Bundle.Compatible(args[1])) return 1;
            if (args[0] == "--check") return 0;
            int mask;
            if (args.Length != 3 || !Int32.TryParse(args[2], out mask) || mask < 1 || mask > 31) return 1;
            var root = Path.GetFullPath(args[1]).TrimEnd('\\');
            if (Process.GetProcessesByName("FL64").Length > 0) return 2;
            if (args[0] == "--copy") {
                Bundle.CopyPlugins(root, mask, delegate {});
                return 0;
            }
            if (args[0] != "--install") return 1;
            var admin = new WindowsPrincipal(WindowsIdentity.GetCurrent()).IsInRole(WindowsBuiltInRole.Administrator);
            if (admin) Bundle.CopyPlugins(root, mask, Console.WriteLine);
            else {
                var process = new ProcessStartInfo(typeof(Install).Assembly.Location, "--copy \"" + root + "\" " + mask)
                    { UseShellExecute = true, Verb = "runas" };
                using (var child = Process.Start(process)) {
                    child.WaitForExit();
                    if (child.ExitCode != 0) return child.ExitCode;
                }
                foreach (int index in Bundle.Chosen(mask)) {
                    var path = Path.Combine(root, Bundle.Relative(index));
                    Console.WriteLine(path);
                    Console.WriteLine(Path.Combine(Path.GetDirectoryName(path), "Plugin.nfo"));
                }
            }
            Bundle.Register(Bundle.Database(), mask, Console.WriteLine);
            return 0;
        } catch (Exception error) {
            Console.WriteLine(error.Message);
            return 1;
        }
    }
}
