using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;

namespace Nomads {
internal static class SteamEntry {
    internal static bool IsGame(string dir) {
        return File.Exists(Path.Combine(dir,"Stalker-COP.exe")) &&
               File.Exists(Path.Combine(dir,"localization","xrussian.db"));
    }
    static string Digest(string path) {
        using(var stream=File.OpenRead(path)) return Install.Digest(stream);
    }
    static bool Original(string path) {
        if(!File.Exists(path)) return false;
        var info=FileVersionInfo.GetVersionInfo(path);
        return String.Equals(info.OriginalFilename,"xrEngine.exe",StringComparison.OrdinalIgnoreCase)
            && (info.ProductName??"").IndexOf("Call Of Pripyat",StringComparison.OrdinalIgnoreCase)>=0;
    }
    static bool LauncherFile(string path) {
        if(!File.Exists(path)) return false;
        var product=FileVersionInfo.GetVersionInfo(path).ProductName;
        return product=="Nomads" || product=="Anomaly Zone";
    }
    internal static string GameRoot(string dir) {
        return Path.Combine(dir,"Nomads");
    }
    internal static void Change(string dir,string installer) {
        string bin=Path.Combine(dir,"bin"), target=Path.Combine(bin,"xrEngine.exe");
        if(!IsGame(dir) || !LauncherFile(installer) || !File.Exists(target)
           || (File.GetAttributes(bin)&FileAttributes.ReparsePoint)!=0
           || (File.GetAttributes(target)&FileAttributes.ReparsePoint)!=0
           || !(LauncherFile(target) || Original(target)))
            throw new IOException("Check the installation of Call of Pripyat (classic) in Steam.");
        string tmp=Path.Combine(bin,Guid.NewGuid().ToString("N")+".tmp");
        try {
            File.Copy(installer,tmp);
            if(Digest(tmp)!=Digest(installer)) throw new IOException("Could not copy the launcher.");
            File.Replace(tmp,target,null);
        } finally { File.Delete(tmp); }
    }
    // Only the known Steam binary left by the 0.7.1/0.7.2 installer is disposable.
    internal static void RemoveLegacyCopy(string dir) {
        string bin=Path.Combine(dir,"bin"), old=Path.Combine(bin,"xrEngine.original.exe");
        try {
            if(File.Exists(old) && (File.GetAttributes(bin)&FileAttributes.ReparsePoint)==0
               && (File.GetAttributes(old)&FileAttributes.ReparsePoint)==0
               && LauncherFile(Path.Combine(bin,"xrEngine.exe")) && Original(old)
               && Digest(old)=="a2e6e3879cafa26784f9bf3b71f7083ad86fea30a6ce16126cec365ba03e6dd2")
                File.Delete(old);
        } catch(IOException) {} catch(UnauthorizedAccessException) {}
    }
    internal static string EngineFile(string root) {
        string path=Path.Combine(root,"bin","NomadsDX11AVX.exe");
        string legacy=Path.Combine(root,"bin","AnomalyDX11AVX.exe");
        return !File.Exists(path) && File.Exists(legacy) ? legacy : path;
    }
    internal static void Configure(string dir) {
        string exe=Path.Combine(dir,"bin","xrEngine.exe");
        bool installed=LauncherFile(exe);
        string root=GameRoot(dir);
        if(!installed && !Original(exe)) {
            throw new IOException("Verify the original Call of Pripyat files in Steam. Existing files have been preserved.");
        }
        Directory.CreateDirectory(root);
        if((File.GetAttributes(root)&FileAttributes.ReparsePoint)!=0)
            throw new IOException("The installation directory cannot be a symbolic link or junction.");
        if(!File.Exists(Path.Combine(root,"fsgame.ltx"))) {
            using(var setup=new Window(root,true,new[]{"--install",exe}))
                if(setup.ShowDialog()!=DialogResult.OK) return;
        }
        if(!File.Exists(EngineFile(root)) ||
           !File.Exists(Path.Combine(root,".anomaly-zone","installed.json")))
            throw new IOException("Check the Nomads files in "+root+".");
        if(!installed || Digest(exe)!=Digest(Application.ExecutablePath))
            Change(dir,Application.ExecutablePath);
        RemoveLegacyCopy(dir);
        if(installed) {
            using(var updates=new Window(root,true)) updates.ShowDialog();
            return;
        }
        MessageBox.Show("Установка завершена. Нажмите «Играть» в Steam.","Nomads");
    }
    internal static bool IsEntry(string exe) {
        if(!Path.IsPathRooted(exe) || !File.Exists(exe) ||
           !Path.GetFileName(exe).Equals("xrEngine.exe",StringComparison.OrdinalIgnoreCase)) return false;
        var bin=new FileInfo(exe).Directory;
        return bin.Parent!=null && bin.Name.Equals("bin",StringComparison.OrdinalIgnoreCase)
            && IsGame(bin.Parent.FullName);
    }
    internal static bool Route(string exe,ref string root,ref string[] args) {
        var bin=new FileInfo(exe).Directory;
        if(!Path.GetFileName(exe).Equals("xrEngine.exe",StringComparison.OrdinalIgnoreCase)
            || !bin.Name.Equals("bin",StringComparison.OrdinalIgnoreCase)) return false;
        if(!IsEntry(exe))
            throw new IOException("Verify the files for Call of Pripyat (classic) in Steam.");
        root=GameRoot(bin.Parent.FullName);
        var command=new string[args.Length+2];
        command[0]="--launch";
        command[1]=exe;
        args.CopyTo(command,2);
        args=command;
        return true;
    }
}
}
