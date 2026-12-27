using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace Nomads {
sealed class Launcher : Form {
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);
    static readonly Color Gold=Color.FromArgb(232,184,99), Slate=Color.FromArgb(38,45,43);
    readonly string root;
    readonly string prefs;
    readonly string[] args;
    readonly CheckBox auto, skip;
    readonly Panel main, settings;
    readonly Label status;
    readonly Button update;
    GameProcess child;

    public Launcher(string[] command,string directory) {
        root=directory;
        args=command;
        prefs=Path.Combine(root,"appdata","launcher.ini");
        Text="Nomads";
        Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        Font=new Font("Segoe UI",10);
        AutoScaleMode=AutoScaleMode.Dpi;
        AutoScaleDimensions=new SizeF(96,96);
        BackColor=Color.FromArgb(19,24,23);
        ForeColor=Color.FromArgb(235,236,225);
        FormBorderStyle=FormBorderStyle.FixedSingle;
        StartPosition=FormStartPosition.CenterScreen;
        MaximizeBox=false;
        ClientSize=new Size(550,425);
        DoubleBuffered=true;
        main=Page(); settings=Page(); settings.Visible=false;
        ButtonAt(main,"Играть в Nomads",0,0,494,48,()=>StartGame(),true);
        update=ButtonAt(main,"Проверить обновления",0,60,237,40,()=>{
            using(var window=new Window(root,true)) window.ShowDialog(this);
            CheckUpdates(false);
        });
        ButtonAt(main,"Настройки",247,60,137,40,()=>ShowSettings(true));
        ButtonAt(main,"Выход",394,60,100,40,Close);
        auto=Option(main,"Запускать игру автоматически после проверки",118);
        main.Controls.Add(status=new Label {Text="Проверка обновлений…",
            ForeColor=Color.FromArgb(166,175,168),Font=new Font("Segoe UI",9),Bounds=new Rectangle(0,151,494,38)});
        settings.Controls.Add(new Label {Text="Настройки запуска",Font=new Font("Segoe UI",15,FontStyle.Bold),
            Bounds=new Rectangle(0,0,490,38)});
        skip=Option(settings,"Пропускать заставки Nomads",47);
        ButtonAt(settings,"Открыть сохранения",0,96,238,40,()=>OpenFolder("savedgames"));
        ButtonAt(settings,"Открыть журналы",248,96,246,40,()=>OpenFolder("logs"));
        ButtonAt(settings,"Назад",0,158,494,43,()=>ShowSettings(false),true);
        try {
            if(File.Exists(prefs)) foreach(var line in File.ReadAllLines(prefs)) {
                if(line=="auto=1" || line=="auto=0") auto.Checked=line=="auto=1";
                if(line=="skip=1") skip.Checked=true;
            }
        } catch(Exception e) { Warn(e.Message); }
        auto.CheckedChanged+=Save;
        skip.CheckedChanged+=Save;
        KeyPreview=true;
        KeyDown+=(s,e)=>{if(e.KeyCode==Keys.Escape) { if(settings.Visible) ShowSettings(false); else Close(); }};
    }
    void ShowSettings(bool show) {main.Visible=!show;settings.Visible=show;}
    void OpenFolder(string folder) {
        var path=Path.Combine(root,"appdata",folder);
        Directory.CreateDirectory(path);
        Process.Start(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe"),"\""+path+"\"");
    }
    void Warn(string message) {MessageBox.Show(message,Text,MessageBoxButtons.OK,MessageBoxIcon.Warning);}
    void Save(object sender,EventArgs args) {
        try {
            Directory.CreateDirectory(Path.GetDirectoryName(prefs));
            File.WriteAllLines(prefs,new[]{"auto="+(auto.Checked?"1":"0"),"skip="+(skip.Checked?"1":"0")});
        } catch(Exception e) {
            var option=(CheckBox)sender;
            option.CheckedChanged-=Save; option.Checked=!option.Checked;option.CheckedChanged+=Save;
            Warn(e.Message);
        }
    }
    Panel Page() {
        var page=new Panel {Bounds=new Rectangle(28,207,494,212)};
        Controls.Add(page);return page;
    }
    CheckBox Option(Panel page,string text,int y) {
        var option=new CheckBox {Text=text,Bounds=new Rectangle(0,y,490,29),Cursor=Cursors.Hand};
        page.Controls.Add(option);return option;
    }
    Button ButtonAt(Panel page,string text,int x,int y,int w,int h,Action action,bool primary=false) {
        var b=new Button { Text=text,FlatStyle=FlatStyle.Flat,Cursor=Cursors.Hand,
            Font=new Font("Segoe UI",primary?12:10,primary?FontStyle.Bold:FontStyle.Regular),
            Bounds=new Rectangle(x,y,w,h),BackColor=primary?Gold:Slate,ForeColor=primary?BackColor:ForeColor };
        b.FlatAppearance.BorderSize=0;
        b.Click+=(s,e)=>{try {action();}catch(Exception err){Warn(err.Message);}};
        page.Controls.Add(b);return b;
    }
    protected override void OnPaint(PaintEventArgs e) {
        base.OnPaint(e);
        var g=e.Graphics;
        g.ScaleTransform(ClientSize.Width/550f,ClientSize.Height/474f);
        g.SmoothingMode=SmoothingMode.AntiAlias;
        using(var sky=new LinearGradientBrush(new Point(0,0),new Point(540,165),Color.FromArgb(28,37,37),Color.FromArgb(156,122,73)))
            g.FillRectangle(sky,0,0,550,186);
        using(var sun=new SolidBrush(Color.FromArgb(233,189,115))) g.FillEllipse(sun,389,42,77,77);
        var r=new Random(41700);
        for(int layer=0;layer<3;layer++) {
            using(var wood=new SolidBrush(layer==2?BackColor:Color.FromArgb(90+layer*65,14,24,23))) {
                for(int x=-20;x<580;x+=3) {
                    int y=124+layer*21+(int)(10*Math.Sin(x*.019+layer))+r.Next(15);
                    int h=r.Next(8,38);
                    g.FillPolygon(wood,new[]{new Point(x,y-h),new Point(x-7,y+6),new Point(x+7,y+6)});
                    g.FillRectangle(wood,x,y,4,188-y);
                }
            }
        }
        using(var p=new Pen(BackColor,1.6f)) {
            for(int j=0;j<2;j++) {
                int x=445+j*86,y=22+j*46;
                g.DrawLines(p,new[]{new Point(x-16,164),new Point(x-3,y),new Point(x+3,y),new Point(x+16,164)});
                for(int i=0;i<7-j*2;i++) {
                    int a=y+18*i,w=3+i*2;
                    g.DrawLine(p,x-w,a,x+w+2,a+18);g.DrawLine(p,x+w,a,x-w-2,a+18);
                    if(i<3) {
                        g.DrawLine(p,x-25,a+7,x+25,a+7);g.DrawLine(p,x-25,a+7,x,a);g.DrawLine(p,x+25,a+7,x,a);
                        if(j==0) g.DrawBezier(p,x+25,a+7,x+50,a+52,x+67,a+58,x+86,a+53);
                    }
                }
            }
        }
        using(var title=new Font("Segoe UI",29,FontStyle.Bold,GraphicsUnit.Pixel))
        using(var label=new Font("Segoe UI",12,FontStyle.Bold,GraphicsUnit.Pixel))
        using(var accent=new SolidBrush(Gold)) {
            g.DrawString("S . T . A . L . K . E . R .",label,accent,26,45);
            g.DrawString("NOMADS",title,Brushes.WhiteSmoke,24,65);
            g.FillRectangle(accent,29,119,60,3);
        }
    }
    internal static string Quote(string s) {
        var b=new StringBuilder("\""); int slashes=0;
        foreach(char c in s) {
            if(c=='\\') {slashes++;continue;}
            b.Append('\\',c=='"'?2*slashes+1:slashes); b.Append(c);slashes=0;
        }
        return b.Append('\\',2*slashes).Append('"').ToString();
    }
    internal static string GameArguments(string[] args,bool skipIntro) {
        var line=new StringBuilder(skipIntro?"-skiplogo -nointro ":"");
        for(int i=2;i<args.Length;i++) {
            string value=args[i];
            if(value.Equals("-debug",StringComparison.OrdinalIgnoreCase)) value="-dbg";
            line.Append(value.Length>0 && value.IndexOfAny(new[]{' ','\t','"'})<0 ? value : Quote(value)).Append(' ');
        }
        return line.ToString().TrimEnd();
    }
    // CEF exits with 38 and relaunches itself if it inherits an elevated
    // token. Keep the engine and the named WebUI mapping at the same normal
    // integrity as the browser. Leave installation and patching unchanged.
    const int TokenElevationType=18, FullToken=2;
    [StructLayout(LayoutKind.Sequential)]
    struct Startup {
        public int size;
        public IntPtr reserved,desktop,title;
        public int x,y,width,height,cols,rows,fill,flags;
        public short show,reservedSize;
        public IntPtr reservedBytes,input,output,error,attributes;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct Started {
        public IntPtr process,thread;
        public int pid,tid;
    }
    [DllImport("advapi32.dll",SetLastError=true)]
    static extern bool GetTokenInformation(IntPtr token,int kind,out int value,int size,out int length);
    [DllImport("user32.dll")] static extern IntPtr GetShellWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
    [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr OpenProcess(int access,bool inherit,uint pid);
    [DllImport("advapi32.dll",SetLastError=true)] static extern bool OpenProcessToken(IntPtr process,int access,out IntPtr token);
    [DllImport("kernel32.dll",SetLastError=true)]
    static extern bool InitializeProcThreadAttributeList(IntPtr list,int count,int flags,ref IntPtr size);
    [DllImport("kernel32.dll",SetLastError=true)]
    static extern bool UpdateProcThreadAttribute(IntPtr list,int flags,IntPtr key,IntPtr value,IntPtr size,IntPtr prev,IntPtr length);
    [DllImport("kernel32.dll")] static extern void DeleteProcThreadAttributeList(IntPtr list);
    [DllImport("kernel32.dll",SetLastError=true,CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern bool CreateProcessW(string exe,StringBuilder command,
        IntPtr processAttrs,IntPtr threadAttrs,bool inheritHandles,int flags,IntPtr environment,
        string cwd,ref Startup startup,out Started started);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

    static IOException LaunchError() {
        int code=Marshal.GetLastWin32Error();
        return new IOException("Could not start the game with standard user privileges (Windows error "+code+
            "). Exit Steam, then restart Steam and the game without administrator privileges.");
    }
    internal static bool HasFullToken() {
        using(var user=System.Security.Principal.WindowsIdentity.GetCurrent()) return HasFullToken(user.Token);
    }
    static bool HasFullToken(IntPtr token) {
        int kind,length;
        if(!GetTokenInformation(token,TokenElevationType,out kind,sizeof(int),out length)) throw LaunchError();
        return kind==FullToken;
    }
    // Retain the actual creation handle, even if the game exits before
    // the launcher gets to wait for it. A reopened PID can already be gone.
    internal sealed class GameProcess : IDisposable {
        [DllImport("kernel32.dll",SetLastError=true)]
        static extern uint WaitForSingleObject(Microsoft.Win32.SafeHandles.SafeProcessHandle handle,int timeout);
        [DllImport("kernel32.dll",SetLastError=true)]
        static extern bool GetExitCodeProcess(Microsoft.Win32.SafeHandles.SafeProcessHandle handle,out int code);
        readonly Process managed;
        readonly Microsoft.Win32.SafeHandles.SafeProcessHandle handle;
        internal GameProcess(Process process) {
            if(process==null) throw new IOException("Could not start the game.");
            managed=process;
        }
        internal GameProcess(IntPtr process) {
            handle=new Microsoft.Win32.SafeHandles.SafeProcessHandle(process,true);
        }
        internal bool WaitForExit(int timeout=-1) {
            if(managed!=null) return managed.WaitForExit(timeout);
            uint result=WaitForSingleObject(handle,timeout);
            if(result==258) return false;
            if(result!=0) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
            return true;
        }
        internal int ExitCode {
            get {
                if(managed!=null) return managed.ExitCode;
                int code;
                if(!GetExitCodeProcess(handle,out code))
                    throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
                return code;
            }
        }
        public void Dispose() {
            if(managed!=null) managed.Dispose();
            if(handle!=null) handle.Dispose();
        }
    }
    internal static GameProcess StartEngine(ProcessStartInfo info) {
        if(!HasFullToken()) return new GameProcess(Process.Start(info));
        return StartFromDesktop(info);
    }

    // Use the desktop shell's ordinary privileges, keeping the launcher's Steam
    // environment and a waitable child. TokenLinkedToken may be identification-only.
    // https://devblogs.microsoft.com/oldnewthing/20190425-00/?p=102443
    internal static GameProcess StartFromDesktop(ProcessStartInfo info) {
        const int CreateProcessAccess=0x80, QueryLimitedInformation=0x1000, QueryToken=8;
        const int ExtendedStartupInfoPresent=0x80000, CreateNoWindow=0x8000000;
        var hwnd=GetShellWindow();
        uint pid;
        if(hwnd==IntPtr.Zero || GetWindowThreadProcessId(hwnd,out pid)==0)
            throw new IOException("Open Windows Explorer before starting the game.");
        IntPtr shell=OpenProcess(CreateProcessAccess|QueryLimitedInformation,false,pid);
        if(shell==IntPtr.Zero) throw LaunchError();
        IntPtr list=IntPtr.Zero,value=IntPtr.Zero,bytes=IntPtr.Zero;
        bool initialized=false;
        try {
            IntPtr token;
            if(!OpenProcessToken(shell,QueryToken,out token)) throw LaunchError();
            try {
                using(var desktop=new System.Security.Principal.WindowsIdentity(token))
                using(var current=System.Security.Principal.WindowsIdentity.GetCurrent()) {
                    if(!current.User.Equals(desktop.User) || HasFullToken(token))
                        throw new IOException("Run Steam and the game as the current Windows user without administrator privileges.");
                }
            } finally { CloseHandle(token); }
            InitializeProcThreadAttributeList(IntPtr.Zero,1,0,ref bytes);
            if(bytes==IntPtr.Zero) throw LaunchError();
            list=Marshal.AllocHGlobal(bytes);
            initialized=InitializeProcThreadAttributeList(list,1,0,ref bytes);
            if(!initialized) throw LaunchError();
            value=Marshal.AllocHGlobal(IntPtr.Size);
            Marshal.WriteIntPtr(value,shell);
            var parentProcess=new IntPtr(0x20000);
            if(!UpdateProcThreadAttribute(list,0,parentProcess,value,new IntPtr(IntPtr.Size),IntPtr.Zero,IntPtr.Zero))
                throw LaunchError();
            var startup=new Startup {size=Marshal.SizeOf(typeof(Startup)),attributes=list};
            Started started;
            var command=new StringBuilder(Quote(info.FileName)+" "+info.Arguments);
            int flags=ExtendedStartupInfoPresent | (info.CreateNoWindow ? CreateNoWindow : 0);
            if(!CreateProcessW(info.FileName,command,IntPtr.Zero,IntPtr.Zero,false,flags,
                               IntPtr.Zero,info.WorkingDirectory,ref startup,out started)) throw LaunchError();
            CloseHandle(started.thread);
            return new GameProcess(started.process);
        } finally {
            if(initialized) DeleteProcThreadAttributeList(list);
            Marshal.FreeHGlobal(value);
            Marshal.FreeHGlobal(list);
            CloseHandle(shell);
        }
    }
    bool StartGame() {
        if(child!=null) return false;
        try {
            if(Environment.GetEnvironmentVariable("SteamAppId")!="41700" || args.Length<2 || !SteamEntry.IsEntry(args[1]))
                throw new IOException("Launch S.T.A.L.K.E.R.: Call of Pripyat (classic) from your Steam library.");
            string exe=SteamEntry.EngineFile(root);
            if(!File.Exists(exe)) throw new IOException("Game executable not found. Check for updates.");
            var info=new ProcessStartInfo(exe,GameArguments(args,skip.Checked)) {
                WorkingDirectory=root,UseShellExecute=false
            };
            child=StartEngine(info);
            if(child==null) throw new IOException("Could not start the game.");
            if(Visible) Close();
            return true;
        } catch(Exception e) {Warn(e.Message);return false;}
    }
    internal static bool CanAutoStart(bool enabled,Plan plan,string installed) {
        return enabled && plan.release.steamAppId==41700 &&
            plan.changes.Length==0 && installed==plan.release.Display();
    }
    async void CheckUpdates(bool startup) {
        bool launch=startup && auto.Checked;
        update.Enabled=false;
        status.Text="Проверка обновлений…";
        try {
            var client=new Client(root);
            if(client.Pending) {
                status.Text="Installation interrupted. Check for updates to resume.";
                return;
            }
            var plan=await Task.Run(()=>client.Check());
            if(IsDisposed || Disposing || child!=null) return;
            var installed=client.Installed;
            bool current=plan.changes.Length==0 && installed==plan.release.Display();
            status.Text=current ? "Установлена актуальная версия "+installed :
                "Доступно обновление "+plan.release.Display();
            if(current && auto.Checked) status.Text+="   ·   Shift для меню";
            if(CanAutoStart(launch && auto.Checked && main.Visible,plan,installed))
                StartGame();
        } catch(Exception) {
            if(!IsDisposed) status.Text="Could not check for updates. Try again manually.";
        } finally {
            if(!IsDisposed) update.Enabled=true;
        }
    }
    public static void Run(string[] command,string directory) {
        bool shift=(GetAsyncKeyState(0x10)&0x8000)!=0;
        using(var form=new Launcher(command,directory)) {
            form.Shown+=(s,e)=>form.CheckUpdates(!shift);
            Application.Run(form);
            // Keep the Steam launch process alive for the entire game session.
            if(form.child!=null) using(form.child) {
                form.child.WaitForExit();
                Environment.ExitCode=form.child.ExitCode;
            }
        }
    }
}
}
