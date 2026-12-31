using System;
using System.IO;
using System.IO.Compression;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Reflection;
using System.Text;
using Microsoft.Win32;

internal static class Bundle
{
    public static readonly string[] Names = {
        "VFX Wavetable", "VFX Warp Distortion", "VFX Unison",
        "Multiband Dynamics", "Fruity Unison (Legacy)"
    };

    public static Stream Resource(string name)
    {
        var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name);
        if (stream == null) throw new FileNotFoundException(name);
        return stream;
    }

    public static string DefaultRoot()
    {
        var path = Environment.GetEnvironmentVariable("FL_STUDIO_PATH");
        if (Compatible(path)) return path;
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
                            "Image-Line", "FL Studio 2026");
    }

    public static bool Compatible(string root)
    {
        if (String.IsNullOrWhiteSpace(root)) return false;
        try {
            var exe = Path.Combine(root, "FL64.exe");
            return File.Exists(exe) && Directory.Exists(Path.Combine(root, "Plugins", "Fruity")) &&
                   FileVersionInfo.GetVersionInfo(exe).ProductMajorPart == 26;
        } catch (ArgumentException) { return false; }
        catch (IOException) { return false; }
        catch (NotSupportedException) { return false; }
    }

    public static string Database()
    {
        var root = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Image-Line\Shared\Paths",
                                     "Shared data", null) as string;
        if (String.IsNullOrWhiteSpace(root))
            root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Image-Line");
        return Path.Combine(root, "FL Studio", "Presets", "Plugin database");
    }

    public static string Relative(int index)
    {
        return Path.Combine("Plugins", "Fruity", index == 0 ? "Generators" : "Effects",
                            Names[index], Names[index] + "_x64.dll");
    }

    public static int[] Chosen(int mask)
    {
        if (mask < 1 || mask > 31) throw new ArgumentException("Invalid selection");
        return Enumerable.Range(0, Names.Length).Where(i => (mask & (1 << i)) != 0).ToArray();
    }

    public static void CopyPlugins(string root, int mask, Action<string> log)
    {
        var originals = new Dictionary<string, byte[]>();
        try {
            using (var zip = new ZipArchive(Resource("bundle.zip"), ZipArchiveMode.Read)) {
                foreach (int i in Chosen(mask)) {
                    var path = Path.Combine(root, Relative(i));
                    var entry = zip.GetEntry(Path.GetFileName(path));
                    if (entry == null) throw new FileNotFoundException(path);
                    byte[] bytes;
                    using (var data = new MemoryStream()) {
                        using (var input = entry.Open()) input.CopyTo(data);
                        bytes = data.ToArray();
                    }
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    Write(path, bytes, originals);
                    log(path);
                    var nfo = Path.Combine(Path.GetDirectoryName(path), "Plugin.nfo");
                    Write(nfo, Encoding.ASCII.GetBytes("ps_vendorname=Image-Line\r\nps_name=" + Names[i] + "\r\n"), originals);
                    log(nfo);
                }
            }
        } catch {
            Rollback(originals);
            throw;
        }
    }

    static void Write(string path, byte[] bytes, Dictionary<string, byte[]> originals)
    {
        var exists = File.Exists(path);
        var old = exists ? File.ReadAllBytes(path) : null;
        var temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try {
            File.WriteAllBytes(temp, bytes);
            if (exists) File.Replace(temp, path, null);
            else File.Move(temp, path);
            originals.Add(path, old);
            if (!File.ReadAllBytes(path).SequenceEqual(bytes)) throw new IOException(path);
        } finally {
            if (File.Exists(temp)) File.Delete(temp);
        }
    }

    static void Rollback(Dictionary<string, byte[]> originals)
    {
        foreach (var item in originals.Reverse()) {
            if (item.Value == null) File.Delete(item.Key);
            else File.WriteAllBytes(item.Key, item.Value);
        }
    }

    // Native FL preset header and routing data, matching the suite's Windows installer.
    static byte[] Preset(int i)
    {
        var name = Encoding.Unicode.GetBytes(Names[i] + "\0");
        var routing = new byte[52];
        routing[8] = 2;
        if (i == 0) routing[16] = 16;
        using (var output = new MemoryStream())
        using (var writer = new BinaryWriter(output)) {
            writer.Write(new byte[] {70,76,104,100,6,0,0,0,48,0,2,0,48,0,70,76,100,116});
            writer.Write(12 + 1 + name.Length + 2 + routing.Length);
            writer.Write(new byte[] {199,7,49,49,46,53,46,53,0,28,1,201});
            writer.Write((byte)name.Length);
            writer.Write(name);
            writer.Write(new byte[] {212,52});
            writer.Write(routing);
            return output.ToArray();
        }
    }

    public static void Register(string db, int mask, Action<string> log)
    {
        var originals = new Dictionary<string, byte[]>();
        try {
            foreach (int i in Chosen(mask)) {
                string cat = i == 0 ? "Generators" : "Effects";
                string name = Names[i];
                string installed = Path.Combine(db, "Installed", cat, "Fruity");
                string favorites = Path.Combine(db, cat);
                if (i < 3) favorites = Path.Combine(favorites, "Patcher");
                else if (Directory.Exists(favorites)) {
                    var existing = Directory.EnumerateFiles(favorites, name + ".fst", SearchOption.AllDirectories).FirstOrDefault();
                    if (existing != null) favorites = Path.GetDirectoryName(existing);
                }
                var metadata = String.Join("\r\n", new[] {
                    "fileversion=2", "ps_name=" + name,
                    @"ps_presetfilename=%FLPluginDBPath%\Installed\" + cat + @"\Fruity\" + name + ".fst",
                    "ps_files=1", "ps_file_name_0=" + name, @"ps_file_filename_0=%FLPath%\" + Relative(i),
                    "ps_file_plugclass_0=" + (i == 0 ? 3 : 2), "ps_file_type_0=" + (i == 0 ? 2 : 1),
                    "ps_file_bitsize_0=64", "ps_file_arch_0=Intel", "ps_file_scanflags_0=1",
                    "ps_file_vendorname_0=Image-Line", ""
                });
                foreach (var folder in new[] {installed, favorites}) {
                    Directory.CreateDirectory(folder);
                    var path = Path.Combine(folder, name);
                    Write(path + ".fst", Preset(i), originals);
                    Write(path + ".nfo", Encoding.ASCII.GetBytes(metadata), originals);
                    log(path + ".fst");
                    log(path + ".nfo");
                }
            }
        } catch {
            Rollback(originals);
            throw;
        }
    }
}
