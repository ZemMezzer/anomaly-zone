using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Windows.Forms;

namespace AnomalyZone {
internal static class Setup {
    internal static void Run(string root,string[] args,Action<string> report,Action<string> version,Action<int> percent) {
        if(!ResourceFeed.Available)throw new IOException("Для установки скачайте AnomalyZone.Update.exe из релиза.");
        if(args.Length<2 || !File.Exists(args[1]) || Environment.GetEnvironmentVariable("SteamAppId")!="41700"
           || !File.Exists(Path.Combine(Path.GetDirectoryName(Path.GetFullPath(args[1])),
                Path.GetFileName(args[1]).Equals("xrEngine.exe",StringComparison.OrdinalIgnoreCase) ? "../localization/xrussian.db":"localization/xrussian.db"))) {
            throw new IOException("Запустите классический «Зов Припяти» через Steam с установленной русской локализацией.");
        }
        foreach(string entry in Directory.GetFileSystemEntries(root))
            if(!entry.Equals(Application.ExecutablePath,StringComparison.OrdinalIgnoreCase))
                throw new IOException("Поместите установщик в отдельную пустую папку. Найден "+Path.GetFileName(entry));
        string stage=Path.Combine(root,".install-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(stage);
        try {
            var c=new Client(stage,true);
            report("Проверка выпуска Anomaly Zone и лицензии Steam…");
            var plan=c.Check();
            Install.VerifyLicense(c,plan,stage);
            version(plan.release.version);
            plan.bundles.UnionWith(plan.release.packs.Keys);
            c.Status=s=>{if(s.StartsWith("Загрузка"))report(s);};
            ResourceFeed.FetchBase(stage,report,percent);
            percent(-1);
            var initial=Install.Rules("online.json").ToDictionary(r=>r.path);
            foreach(var change in plan.changes)
                if(initial.ContainsKey(change.path)) change.before=initial[change.path].sha256;
            c.Apply(plan);
            File.Delete(Path.Combine(stage,".anomaly-zone/last"));
            Install.Prepare(stage);
            Publish(stage,root);
        } finally {
            var dir=new DirectoryInfo(stage);
            if(dir.Exists && dir.Parent.FullName.Equals(new DirectoryInfo(root).FullName.TrimEnd('\\'),StringComparison.OrdinalIgnoreCase)
               && (dir.Attributes&FileAttributes.ReparsePoint)==0) dir.Delete(true);
        }
    }
    internal static void Publish(string stage,string root) {
        var done=new Stack<Action>();
        try {
            foreach(var file in Directory.GetFileSystemEntries(stage).OrderBy(p=>Path.GetFileName(p)=="fsgame.ltx")) {
                string target=Path.Combine(root,Path.GetFileName(file));
                if(Directory.Exists(file)) { Directory.Move(file,target);done.Push(()=>Directory.Move(target,file)); }
                else { File.Move(file,target);done.Push(()=>File.Move(target,file)); }
            }
        } catch {while(done.Count>0)done.Pop()();throw;}
    }
}
}
