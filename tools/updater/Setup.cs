using System;
using System.IO;
using System.Linq;
using System.Drawing;
using System.Collections.Generic;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace AnomalyZone {
internal sealed class Setup:Form {
    readonly string root=AppDomain.CurrentDomain.BaseDirectory;
    readonly Label status=new Label {AutoEllipsis=true};
    readonly TextBox path=new TextBox {ReadOnly=true};
    readonly Panel actions=new Panel();
    bool busy;
    Button Add(string caption,int left,int width,Action click) {
        var b=new Button {Text=caption,Left=left,Width=width,Height=40,FlatStyle=FlatStyle.Flat,
            BackColor=Color.FromArgb(38,45,43),ForeColor=Color.FromArgb(232,184,99)};
        b.Click+=delegate {try { click(); } catch(Exception e){MessageBox.Show(this,e.Message,Text);}};
        actions.Controls.Add(b);
        return b;
    }
    internal Setup(string[] args) {
        Text="Anomaly Zone  /  Первая установка";
        Font=new Font("Segoe UI",10);
        AutoScaleMode=AutoScaleMode.Dpi; AutoScaleDimensions=new SizeF(96,96);
        ClientSize=new Size(640,258);
        BackColor=Color.FromArgb(19,24,23); ForeColor=Color.WhiteSmoke;
        StartPosition=FormStartPosition.CenterScreen;
        FormBorderStyle=FormBorderStyle.FixedDialog; MaximizeBox=false;
        var title=new Label {Text="ANOMALY ZONE    /    УСТАНОВКА",ForeColor=Color.FromArgb(232,184,99)};
        title.SetBounds(24,20,590,28); status.SetBounds(24,55,590,90);
        path.SetBounds(24,151,590,28); actions.SetBounds(24,194,590,44);
        Controls.AddRange(new Control[]{title,status,path,actions});
        if(args.Length==0) {
            status.Text="Оставьте установщик в отдельной пустой папке. В Steam откройте свойства классической игры «Зов Припяти», сохраните старые параметры запуска и вставьте строку ниже. Затем нажмите «Играть» в Steam.";
            path.Text=Launcher.Quote(Application.ExecutablePath)+" --launch %command%";
            Add("Скопировать параметры запуска",0,300,()=>Clipboard.SetText(path.Text));
            Add("Закрыть",445,145,Close);
            return;
        }
        if(args.Length<2 || !File.Exists(args[1]) || Environment.GetEnvironmentVariable("SteamAppId")!="41700"
           || !File.Exists(Path.Combine(Path.GetDirectoryName(Path.GetFullPath(args[1])),
                Path.GetFileName(args[1]).Equals("xrEngine.exe",StringComparison.OrdinalIgnoreCase) ? "../localization/xrussian.db":"localization/xrussian.db"))) {
            status.Text="Запустите классический «Зов Припяти» из Steam с установленной русской локализацией. Для настройки откройте установщик отдельно.";
            path.Visible=false; Add("Закрыть",445,145,Close); return;
        }
        status.Text="Выберите "+Install.ArchiveName+". После проверки лицензии Steam установщик распакует базу, проверит файлы и добавит актуальные архивы мода и движок. Папка «Зова Припяти» останется без изменений.";
        Add("Выбрать архив…",0,185,()=>{
            using(var d=new OpenFileDialog {Filter="Anomaly Zone Base|*.zip"})
                if(d.ShowDialog(this)==DialogResult.OK) path.Text=d.FileName;
        });
        var start=Add("Установить",405,185,BeginInstall);
        if(ResourceFeed.Available) {
            status.Text="После проверки лицензии Steam установщик скачает базу и файлы игры. Можно выбрать локальный архив вместо загрузки.";
            path.Text="Загрузить из Anomaly Zone Releases";
            FormClosing+=delegate(object sender,FormClosingEventArgs e){if(busy)e.Cancel=true;};
            return;
        }
        start.Enabled=false;
        path.TextChanged+=delegate {start.Enabled=File.Exists(path.Text);};
        var timer=new Timer {Interval=2000};
        Action find=()=>{
            if(File.Exists(path.Text)) return;
            foreach(var folder in new[]{root,Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),"Downloads")}) {
                var file=new FileInfo(Path.Combine(folder,Install.ArchiveName));
                if(file.Exists) {path.Text=file.FullName;break;}
            }
        };
        timer.Tick+=delegate {if(!busy)find();};
        Shown+=delegate {find();timer.Start();};
        Disposed+=delegate {timer.Dispose();};
        FormClosing+=delegate(object sender,FormClosingEventArgs e){if(busy)e.Cancel=true;};
    }
    async void BeginInstall() {
        string archive=ResourceFeed.Available && !File.Exists(path.Text) ? null : path.Text;
        busy=true;actions.Enabled=false;
        try {
            var progress=new Progress<string>(s=>{if(busy) status.Text=s;});
            await Task.Run(()=>Run(root,archive,((IProgress<string>)progress).Report));
            busy=false;
            DialogResult=DialogResult.OK;
        } catch(Exception e) {status.Text=e.Message;MessageBox.Show(this,e.Message,Text);}
        finally {busy=false;actions.Enabled=true;}
    }
    static void Run(string root,string source,Action<string> report) {
        foreach(string entry in Directory.GetFileSystemEntries(root))
            if(!entry.Equals(Application.ExecutablePath,StringComparison.OrdinalIgnoreCase) &&
               !(File.Exists(entry) && Path.GetFileName(entry).Equals(Install.ArchiveName,StringComparison.OrdinalIgnoreCase)))
                throw new IOException("Поместите установщик в отдельную пустую папку. Найден "+Path.GetFileName(entry));
        string stage=Path.Combine(root,".install-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(stage);
        try {
            var c=new Client(stage,true);
            report("Проверка выпуска Anomaly Zone и лицензии Steam…");
            var plan=c.Check();
            Install.VerifyLicense(c,plan,stage);
            plan.bundles.UnionWith(plan.release.packs.Keys);
            c.Status=s=>{if(s.StartsWith("Загрузка"))report(s);};
            if(source==null) ResourceFeed.FetchBase(c,stage,report);
            else Install.ExtractBase(source,stage,report);
            var initial=Install.Rules(source==null ? "online.json" : "base.json").ToDictionary(r=>r.path);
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
