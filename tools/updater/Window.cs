using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;
using System.Reflection;
[assembly:AssemblyProduct("Anomaly Zone")]
[assembly:AssemblyTitle("Anomaly Zone")]
[assembly:AssemblyVersion("2.0.0.0")]
namespace AnomalyZone {
class Window : Form {
    static readonly Color PanelColor=Color.FromArgb(37,43,40), Gold=Color.FromArgb(238,183,95);
    Label current,latest,summary,status;
    TextBox folder;
    ListBox changes;
    Button choose,check,apply,undo;
    ProgressBar progress;
    Client client;
    Plan plan;
    bool busy;
    T Put<T>(T c,int x,int y,int w,int h) where T:Control {
        c.SetBounds(x,y,w,h); Controls.Add(c); return c;
    }
    Label Caption(string s,int x,int y,int w,int h,float size,Color color) {
        return Put(new Label {Text=s,Font=new Font("Segoe UI",size),ForeColor=color,
            TextAlign=ContentAlignment.MiddleLeft,AutoEllipsis=true,UseMnemonic=false},x,y,w,h);
    }
    Button ActionButton(string s,int x,int y,int w,Action handler,bool primary=false) {
        var b=Put(new Button {Text=s,FlatStyle=FlatStyle.Flat,BackColor=primary?Gold:PanelColor,
            ForeColor=primary?BackColor:ForeColor,Cursor=Cursors.Hand},x,y,w,38);
        b.FlatAppearance.BorderSize=0; b.Click+=(a,e)=>handler();return b;
    }
    readonly bool embedded;
    public Window(string path,bool fromLauncher=false,string[] setupArgs=null) {
        embedded=fromLauncher;
        Font=new Font("Segoe UI",10);AutoScaleMode=AutoScaleMode.Dpi;
        AutoScaleDimensions=new SizeF(96,96);
        Text=Application.ProductName;
        Icon=System.Drawing.Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        BackColor=Color.FromArgb(20,24,22);ForeColor=Color.FromArgb(237,238,228);
        ClientSize=new Size(674,507);StartPosition=FormStartPosition.CenterScreen;
        FormBorderStyle=FormBorderStyle.FixedSingle; MaximizeBox=false;
        Put(new Panel {BackColor=Gold},0,0,138,4);
        Caption(Application.ProductName,22,13,320,45,21,ForeColor);
        Caption("ОБНОВЛЕНИЕ КЛИЕНТА",418,22,236,30,10,Gold).TextAlign=ContentAlignment.MiddleRight;
        folder=Put(new TextBox{ReadOnly=true,BackColor=PanelColor,ForeColor=ForeColor,BorderStyle=BorderStyle.FixedSingle},26,76,490,28);
        choose=ActionButton("Папка игры…",526,69,122,Choose);
        current=Caption("",24,119,300,30,11,ForeColor);
        latest=Caption("",332,119,314,30,11,Gold);
        summary=Caption("",24,158,624,33,11,ForeColor);
        changes=Put(new ListBox {BackColor=PanelColor,ForeColor=ForeColor,BorderStyle=BorderStyle.None,
            IntegralHeight=false,HorizontalScrollbar=true,Font=new Font("Consolas",9)},26,198,622,158);
        status=Caption("",24,364,624,32,9,Color.Silver);
        progress=Put(new ProgressBar {Style=ProgressBarStyle.Marquee,Visible=false},26,402,622,5);
        undo=ActionButton("Откатить",26,436,146,Undo);
        check=ActionButton("Проверить",308,436,150,Check);
        apply=ActionButton("Установить",470,436,178,Apply,true);
        FormClosing+=(s,e)=>{if(busy)e.Cancel=true;};
        if(setupArgs==null) Shown+=(s,e)=>SelectFolder(path);
        else FirstRun(path,setupArgs);
    }
    void FirstRun(string root,string[] args) {
        choose.Visible=undo.Visible=check.Visible=apply.Visible=false;
        folder.Width=622;
        folder.Text=root;
        current.Text="Первая установка";
        retryButton=ActionButton("Повторить",470,436,178,()=>DownloadBase(root,args),true);
        retryButton.Visible=false;
        Shown+=(s,e)=>DownloadBase(root,args);
    }
    Button retryButton;
    async void DownloadBase(string root,string[] args) {
        if(busy)return;
        busy=true;
        progress.Style=ProgressBarStyle.Marquee;
        retryButton.Visible=false;
        progress.Visible=true;
        changes.Items.Clear();
        summary.Text="Проверка Steam…";
        status.Text="";
        try {
            IProgress<string> log=new Progress<string>(line=>{
                if(!busy || IsDisposed)return;
                status.Text=line;
                changes.Items.Add(line);
                changes.TopIndex=changes.Items.Count-1;
            });
            IProgress<string> version=new Progress<string>(v=>{
                latest.Text="Версия   "+v;
                summary.Text="Загрузка файлов игры";
            });
            IProgress<int> percent=new Progress<int>(n=>{
                if(!busy || IsDisposed)return;
                progress.Style=n<0 ? ProgressBarStyle.Marquee : ProgressBarStyle.Continuous;
                if(n>=0)progress.Value=n;
            });
            await Task.Run(()=>Setup.Run(root,args,log.Report,version.Report,percent.Report));
            busy=false;
            DialogResult=DialogResult.OK;
        } catch(Exception e) {
            summary.Text="Установка прервана";
            status.Text=e.Message;
            retryButton.Visible=true;
            MessageBox.Show(this,e.Message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning);
        } finally {busy=false;progress.Visible=false;}
    }
    void Choose() {
        using(var d=new FolderBrowserDialog{Description="Выберите папку с AnomalyLauncher.exe или fsgame.ltx",ShowNewFolderButton=false}) {
            if(d.ShowDialog()==DialogResult.OK) SelectFolder(d.SelectedPath);
        }
    }
    void SelectFolder(string dir) {
        folder.Text=dir;client=null;plan=null;latest.Text="";changes.Items.Clear();
        try {
            client=new Client(dir);
            client.Status=s=>BeginInvoke(new Action(()=>status.Text=s));
            RefreshState();
            if(!client.Pending)Check();
        } catch(Exception e) {client=null;status.Text=e.Message;RefreshState();}
    }
    void RefreshState() {
        bool ok=client!=null,pending=ok&&client.Pending;
        current.Text=ok?"Установлено   "+client.Installed:"Папка игры не выбрана";
        choose.Enabled=!busy&&!embedded; check.Enabled=!busy&&ok&&!pending;
        undo.Enabled=!busy&&ok&&client.CanUndo; undo.Text=pending?"Восстановить":"Откатить";
        apply.Enabled=!busy&&ok&&!pending&&plan!=null&&(plan.changes.Length>0||client.Installed!=plan.release.Display());
        apply.Text=plan!=null&&plan.changes.Length==0?"Записать версию":"Установить";
        progress.Visible=busy;
        if(pending) summary.Text="Предыдущая установка прервалась. Нажмите «Восстановить».";
        else if(!ok) summary.Text="Укажите корневую папку игры.";
    }
    async void Run(Action task,Action done) {
        busy=true;RefreshState();
        try {await Task.Run(task);done();}
        catch(Exception e) {
            plan=null;summary.Text="Операция не завершена";status.Text=e.Message;
            MessageBox.Show(this,e.Message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning);
        } finally {busy=false;RefreshState();}
    }
    string Transport() {
        return plan.release.files.Any(f=>f.path=="bin/steam_api64.dll") ? "Steam / IP" : "IP";
    }
    void Check() {
        plan=null;latest.Text="";changes.Items.Clear();summary.Text="Поиск обновлений…";
        Plan result=null;
        Run(()=>result=client.Check(),()=>{
            if(embedded && result.release.steamAppId!=41700) {
                summary.Text="Для версии «Зов Припяти» пока нет совместимого обновления.";
                status.Text="Текущие файлы сохранены.";
                return;
            }
            plan=result;latest.Text="Доступно   "+plan.release.Display();
            int count=plan.changes.Length;
            summary.Text=count==0?"Файлы соответствуют версии "+plan.release.Display():
                String.Format("Изменений   {0}      Загрузка   {1:N1} МБ",count,plan.Transfer/1048576.0);
            changes.BeginUpdate();
            foreach(var c in plan.changes) changes.Items.Add(plan.release.dbLayout==0 && Archive.IsArchive(c.path)?"Очистка   "+c.path:(c.before==null?"+  ":c.after==null?"−  ":"↻  ")+c.path);
            changes.EndUpdate();
            status.Text=plan.skippedArchives>0?"Пропущено неизвестных или отсутствующих архивов: "+plan.skippedArchives:
                plan.preserved>0?"Оставлено изменённых устаревших файлов: "+plan.preserved:
                count>0?"Клиент DX11 AVX · "+Transport()+". Закройте игру перед установкой.":"Проверка завершена.";
        });
    }
    bool Confirm(string s) {
        return MessageBox.Show(this,s,Text,MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes;
    }
    void Apply() {
        if(plan==null||!Confirm("Установить версию "+plan.release.Display()+" для Anomaly Zone?\n\nDX11 AVX · "+Transport()+".\n\nФайлы в списке будут заменены. Резервная копия останется в папке .anomaly-zone."))return;
        var p=plan;plan=null;
        Run(()=>client.Apply(p),()=>{changes.Items.Clear();summary.Text="Установлена версия "+p.release.Display();status.Text="Запускайте игру через Steam. При первом запуске очистите кэш шейдеров.";});
    }
    void Undo() {
        if(!Confirm("Вернуть файлы к состоянию до последнего обновления?"))return;
        plan=null;status.Text="Восстановление…";
        Run(client.Undo,()=>{changes.Items.Clear();summary.Text="Файлы восстановлены";status.Text="Для повторной установки нажмите «Проверить».";});
    }
    [STAThread] static void Main(string[] args) {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        string root=AppDomain.CurrentDomain.BaseDirectory;
        try {
            if(SteamEntry.Route(Application.ExecutablePath,ref root,ref args)) {
                if(Environment.GetEnvironmentVariable("SteamAppId")!="41700")
                    throw new IOException("Нажмите «Играть» в Steam для классического «Зова Припяти».");
                Directory.CreateDirectory(root);
            } else if(args.Length==1 && args[0]=="--restore" && SteamEntry.IsGame(root)) {
                if(MessageBox.Show("Вернуть оригинальный движок «Зова Припяти»?",Application.ProductName,
                    MessageBoxButtons.YesNo,MessageBoxIcon.Question,MessageBoxDefaultButton.Button2)==DialogResult.Yes)
                    SteamEntry.Change(root,Application.ExecutablePath,true);
                return;
            } else if(args.Length==0 && SteamEntry.IsGame(root)) {
                if(!ResourceFeed.Available) throw new IOException("Для установки нужен релизный Updater.");
                SteamEntry.Configure(root);
                return;
            }
            bool launch=args.Length>0 && args[0]=="--launch";
            if((args.Length==0 || launch) && !File.Exists(Path.Combine(root,"fsgame.ltx"))) {
                if(!launch) throw new IOException("Поместите AnomalyZone.Update.exe в папку классического «Зова Припяти» рядом со Stalker-COP.exe.");
                using(var setup=new Window(root,true,args)) if(setup.ShowDialog()!=DialogResult.OK)return;
            }
            if(launch) {Launcher.Run(args,root);return;}
            Application.Run(new Window(args.Length==0?root:args[0]));
        } catch(Exception e) { MessageBox.Show(e.Message,"Anomaly Zone",MessageBoxButtons.OK,MessageBoxIcon.Warning); }
    }
}
}
