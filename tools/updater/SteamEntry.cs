using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;

namespace AnomalyZone {
internal static class SteamEntry {
    internal const string BackupName="xrEngine.original.exe";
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
        return File.Exists(path) && FileVersionInfo.GetVersionInfo(path).ProductName=="Anomaly Zone";
    }
    internal static string OriginalPath(string exe) {
        string backup=Path.Combine(Path.GetDirectoryName(exe),BackupName);
        return LauncherFile(exe) && Original(backup)?backup:exe;
    }
    internal static void Change(string dir,string installer,bool restore) {
        string bin=Path.Combine(dir,"bin"), target=Path.Combine(bin,"xrEngine.exe");
        string backup=Path.Combine(bin,BackupName);
        if(!IsGame(dir) || !LauncherFile(installer) || !File.Exists(target)
           || (File.GetAttributes(bin)&FileAttributes.ReparsePoint)!=0
           || (File.GetAttributes(target)&FileAttributes.ReparsePoint)!=0
           || (File.Exists(backup) && (File.GetAttributes(backup)&FileAttributes.ReparsePoint)!=0))
            throw new IOException("Проверьте установку классического «Зова Припяти» в Steam.");
        if(restore) {
            if(!LauncherFile(target) || !Original(backup)) throw new IOException("Не найдена оригинальная копия движка.");
            File.Replace(backup,target,null);
            return;
        }
        bool saved=File.Exists(backup);
        if(saved ? !Original(backup) || !(LauncherFile(target) || Digest(target)==Digest(backup)) : !Original(target))
            throw new IOException("Не удалось подтвердить оригинальный движок. Существующие файлы сохранены.");
        string tmp=Path.Combine(bin,Guid.NewGuid().ToString("N")+".tmp");
        try {
            File.Copy(installer,tmp);
            if(Digest(tmp)!=Digest(installer)) throw new IOException("Ошибка копирования лаунчера.");
            File.Replace(tmp,target,saved?null:backup);
        } finally { File.Delete(tmp); }
    }
    internal static void Configure(string dir) {
        string exe=Path.Combine(dir,"bin","xrEngine.exe");
        bool installed=LauncherFile(exe);
        string root=Path.Combine(dir,"AnomalyZone");
        string backup=Path.Combine(dir,"bin",BackupName);
        if(installed) {
            var choice=MessageBox.Show("Обновить лаунчер Anomaly Zone?\n\nДа — обновить.\nНет — вернуть оригинальный движок.\nОтмена — ничего не менять.",
                "Anomaly Zone",MessageBoxButtons.YesNoCancel,MessageBoxIcon.Question);
            if(choice==DialogResult.Cancel) return;
            if(choice==DialogResult.No) {
                Change(dir,Application.ExecutablePath,true);
                MessageBox.Show("Оригинальный движок восстановлен.","Anomaly Zone");
                return;
            }
        } else if(!Original(exe) || (File.Exists(backup) && Digest(backup)!=Digest(exe))) {
            throw new IOException("Проверьте оригинальные файлы ЗП в Steam. Существующие файлы сохранены.");
        }
        Directory.CreateDirectory(root);
        if((File.GetAttributes(root)&FileAttributes.ReparsePoint)!=0)
            throw new IOException("Папка установки не должна быть ссылкой.");
        if(!File.Exists(Path.Combine(root,"fsgame.ltx"))) {
            using(var setup=new Window(root,true,new[]{"--install",installed?backup:exe}))
                if(setup.ShowDialog()!=DialogResult.OK) return;
        }
        if(!File.Exists(Path.Combine(root,"bin","AnomalyDX11AVX.exe")) ||
           !File.Exists(Path.Combine(root,".anomaly-zone","installed.json")))
            throw new IOException("Проверьте содержимое папки AnomalyZone.");
        Change(dir,Application.ExecutablePath,false);
        MessageBox.Show("Установка завершена. Нажмите «Играть» в Steam.","Anomaly Zone");
    }
    internal static bool Route(string exe,ref string root,ref string[] args) {
        var bin=new FileInfo(exe).Directory;
        if(!Path.GetFileName(exe).Equals("xrEngine.exe",StringComparison.OrdinalIgnoreCase)
            || !bin.Name.Equals("bin",StringComparison.OrdinalIgnoreCase)) return false;
        if(bin.Parent==null || !IsGame(bin.Parent.FullName) || !Original(Path.Combine(bin.FullName,BackupName)))
            throw new IOException("Не найдена резервная копия xrEngine.original.exe. Проверьте файлы игры в Steam.");
        root=Path.Combine(bin.Parent.FullName,"AnomalyZone");
        var command=new string[args.Length+2];
        command[0]="--launch";
        command[1]=Path.Combine(bin.FullName,BackupName);
        args.CopyTo(command,2);
        args=command;
        return true;
    }
}
}
