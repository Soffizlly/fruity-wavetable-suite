using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
using System.Windows.Forms;

internal static class Online
{
    const string Repo = "Soffizlly/fruity-wavetable-suite";
    const string Asset = "FruityWavetableBundle-Windows-x64.exe";
    const string Caption = "Fruity Wavetable Bundle";
    const string Credit = "Made by Soffizlly. No affiliation with Image-Line.";

    public sealed class Release {
        public string tag_name { get; set; }
        public List<Artifact> assets { get; set; }
    }

    public sealed class Artifact {
        public string name { get; set; }
        public string digest { get; set; }
        public string browser_download_url { get; set; }
    }

    [STAThread]
    static int Main(string[] args)
    {
        bool check = args.Length == 1 && args[0] == "--check";
        string folder = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        try {
            ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
            using (var client = new WebClient()) {
                client.Headers[HttpRequestHeader.UserAgent] = "FruityWavetableBundle";
                var response = client.DownloadString("https://api.github.com/repos/" + Repo + "/releases/latest");
                var release = new JavaScriptSerializer().Deserialize<Release>(response);
                var download = release.assets.Find(item => item.name == Asset);
                string url = "https://github.com/" + Repo + "/releases/download/" + release.tag_name + "/" + Asset;
                if (download == null || download.browser_download_url != url ||
                    String.IsNullOrEmpty(download.digest)) throw new InvalidDataException("Missing installer or checksum.");
                if (!check && MessageBox.Show("Download and open " + release.tag_name + " for FL Studio 2026?\n\n" +
                    "Close FL Studio before continuing.\n\n" + Credit, Caption, MessageBoxButtons.OKCancel,
                    MessageBoxIcon.Information) != DialogResult.OK) return 0;
                Directory.CreateDirectory(folder);
                string file = Path.Combine(folder, Asset);
                client.DownloadFile(url, file);
                using (var hash = SHA256.Create())
                using (var stream = File.OpenRead(file)) {
                    string actual = "sha256:" + BitConverter.ToString(hash.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
                    if (actual != download.digest) throw new InvalidDataException("Installer checksum mismatch.");
                }
                if (check) return 0;
                using (var setup = Process.Start(new ProcessStartInfo(file) { UseShellExecute = false })) {
                    setup.WaitForExit();
                    return setup.ExitCode;
                }
            }
        } catch (Exception error) {
            if (!check) MessageBox.Show(error.Message + "\n\n" + Credit, Caption, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        } finally {
            if (Directory.Exists(folder)) Directory.Delete(folder, true);
        }
    }
}
