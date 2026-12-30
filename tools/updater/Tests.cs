using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
using Nomads;

class Tests {
    static Entry Item(string name,string data) {
        byte[] bytes=Encoding.UTF8.GetBytes(data);
        using(var sha=SHA256.Create()) return new Entry {
            path="gamedata/"+name,pack="content-01.zip",source="client/gamedata/"+name,size=bytes.Length,
            sha256=BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","").ToLowerInvariant()
        };
    }
    static void Assert(bool ok) { if(!ok) throw new Exception("Assertion failed"); }
    static void Reject(Action action) {
        try { action(); }
        catch(IOException) { return; }
        catch(InvalidDataException) { return; }
        throw new Exception("Expected rejection");
    }
    static byte[] Fixture(bool original) {
        using(var stream=new MemoryStream())
        using(var w=new BinaryWriter(stream)) {
            w.Write(0); w.Write(original?2:1);
            if(original) w.Write((byte)42);
            w.Write((byte)7);
            w.Write(1); w.Write(original?57:19);
            foreach(char name in original?"abc":"c") {
                w.Write((ushort)17); w.Write(1); w.Write(1); w.Write(0);
                w.Write((byte)name); w.Write(original && name!='a'?9:8);
            }
            return stream.ToArray();
        }
    }
    [STAThread]
    static void Main(string[] args) {
        if(args.Length>0 && args[0]=="--launch-probe") {
            Assert(args.Length==2 && args[1]=="saved game");
            Assert(Environment.GetEnvironmentVariable("NOMADS_LAUNCH_TEST")=="inherited");
            Assert(Environment.CurrentDirectory==AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\'));
            Assert(!Launcher.HasFullToken());
            Environment.ExitCode=17;
            return;
        }
        Launcher.RequireStandardUser(false);
        bool blocked=false;
        try { Launcher.RequireStandardUser(true); }
        catch(InvalidOperationException e) { blocked=e.Message.Contains("administrator") && e.Message.Contains("Steam"); }
        Assert(blocked);
        Console.WriteLine("Launch privilege policy passed");
        Environment.SetEnvironmentVariable("NOMADS_LAUNCH_TEST","inherited");
        var probeInfo=new System.Diagnostics.ProcessStartInfo(
            typeof(Tests).Assembly.Location,"--launch-probe \"saved game\"") {
              WorkingDirectory=AppDomain.CurrentDomain.BaseDirectory,UseShellExecute=false,CreateNoWindow=true
        };
        if(!Launcher.HasFullToken()) using(var probe=Launcher.StartEngine(probeInfo)) {
            Assert(probe.WaitForExit(15000) && probe.ExitCode==17);
            Console.WriteLine("Launcher child process passed");
        }
        Assert(Launcher.GameArguments(new[]{"--launch","engine"},false)=="");
        Assert(Launcher.GameArguments(new[]{"--launch","engine","-dbg"},false)=="-dbg");
        Assert(Launcher.GameArguments(new[]{"--launch","engine","-debug","-load","saved game"},false)=="-dbg -load \"saved game\"");
        Assert(Launcher.GameArguments(new[]{"--launch","engine","-debug"},true)=="-skiplogo -nointro -dbg");
        var launchPlan=new Plan {release=new Manifest {steamAppId=41700,version="0.7.2",resourceVersion="1.0.1"},changes=new Change[0]};
        Assert(!Launcher.CanAutoStart(false,launchPlan,launchPlan.release.Display()));
        Assert(Launcher.CanAutoStart(true,launchPlan,launchPlan.release.Display()));
        Assert(!Launcher.CanAutoStart(true,launchPlan,"0.7.2 / DB 1.0.0"));
        launchPlan.changes=new[]{new Change()};
        Assert(!Launcher.CanAutoStart(true,launchPlan,launchPlan.release.Display()));
        string root=Path.Combine(Path.GetTempPath(),"az-test-"+Guid.NewGuid().ToString("N"));
        string game=root+@"\gamedata\", state=root+@"\.anomaly-zone\";
        Reject(()=>Client.DownloadPacket("https://example.invalid/base.azg",28,n=>{}));
        Reject(()=>Client.DownloadPacket(ResourceFeed.Url+"empty.azg",27,n=>{}));
        var rules=Install.Rules();
        Assert(rules.Length==75 && rules.Count(x=>x.path.StartsWith("db/"))==66);
        Assert(rules.All(x=>x.sha256.Length==64 && x.size>0 && !Path.IsPathRooted(x.path) && !x.path.Contains("..")));
        string cop=Path.Combine(root,"cop"), bin=Path.Combine(cop,"bin");
        Directory.CreateDirectory(bin);
        Directory.CreateDirectory(Path.Combine(cop,"localization"));
        File.WriteAllText(Path.Combine(cop,"Stalker-COP.exe"),"");
        File.WriteAllText(Path.Combine(cop,"localization","xrussian.db"),"");
        string steamExe=Path.Combine(bin,"xrEngine.exe"), old=Path.Combine(bin,"xrEngine.original.exe");
        string launcher=typeof(Tests).Assembly.Location;
        File.WriteAllText(steamExe,"unknown");
        Reject(()=>SteamEntry.Change(cop,launcher));
        Assert(File.ReadAllText(steamExe)=="unknown");
        File.Copy(launcher,steamExe,true);
        SteamEntry.Change(cop,launcher);
        Assert(!File.Exists(old));
        string routed=bin;
        string[] options={"-debug"};
        Assert(SteamEntry.Route(steamExe,ref routed,ref options));
        Assert(routed==Path.Combine(cop,"Nomads") && options[1]==steamExe && Launcher.GameArguments(options,false)=="-dbg");
        string previous=Path.Combine(cop,"AnomalyZone");
        Directory.CreateDirectory(previous);
        File.WriteAllText(Path.Combine(previous,"fsgame.ltx"),"");
        Assert(SteamEntry.GameRoot(cop)==routed && File.Exists(Path.Combine(previous,"fsgame.ltx")));
        Directory.CreateDirectory(routed);
        Assert(SteamEntry.GameRoot(cop)==routed);
        File.WriteAllText(old,"unrelated");
        SteamEntry.RemoveLegacyCopy(cop);
        Assert(File.ReadAllText(old)=="unrelated");
        string stage=Path.Combine(root,"stage");
        Directory.CreateDirectory(Path.Combine(stage,"db"));
        File.WriteAllText(Path.Combine(stage,"fsgame.ltx"),"new");
        File.WriteAllText(Path.Combine(root,"fsgame.ltx"),"old");
        Reject(()=>Setup.Publish(stage,root));
        Assert(Directory.Exists(Path.Combine(stage,"db")) && File.ReadAllText(Path.Combine(root,"fsgame.ltx"))=="old");
        Reject(()=>Setup.Run(root,new string[0],s=>{},s=>{},n=>{}));
        File.Delete(Path.Combine(root,"fsgame.ltx"));
        Setup.Publish(stage,root);
        Assert(Directory.Exists(Path.Combine(root,"db")) && File.ReadAllText(Path.Combine(root,"fsgame.ltx"))=="new");
        Directory.CreateDirectory(game+"scripts");
        Directory.CreateDirectory(root+@"\db\configs");
        Directory.CreateDirectory(root+@"\db\levels");
        File.WriteAllText(root+@"\db\configs\scripts.db0","");
        File.WriteAllText(root+@"\db\levels\level_l01_escape.db0","");
        Directory.CreateDirectory(root+@"\bin");
        File.WriteAllText(root+@"\fsgame.ltx","");
        File.WriteAllText(game+"scripts/xrr_core.script","");
        File.WriteAllText(game+"a","old");
        File.WriteAllText(game+"b","one");
        File.WriteAllText(game+"extra","local");
        var c=new Client(root);
        var m=new Manifest{format=2,packs=new System.Collections.Generic.Dictionary<string,int>{{"content-01.zip",500},{"runtime-01.zip",500}},commit=new string('a',40),version="0.1.0"};
        var core=Item("scripts/xrr_core.script","");
        var exe=Item("unused","");
        var dll=Item("unused","");
        exe.path=exe.source="bin/NomadsDX11AVX.exe";
        dll.path=dll.source="bin/GameNetworkingSockets.dll";
        exe.pack=dll.pack="runtime-01.zip";
        string legacyEngine=Path.Combine(root,"bin","AnomalyDX11AVX.exe");
        File.WriteAllText(legacyEngine,"");
        Assert(SteamEntry.EngineFile(root)==legacyEngine);
        File.WriteAllText(Path.Combine(root,exe.path),"");
        Assert(SteamEntry.EngineFile(root)==Path.Combine(root,"bin","NomadsDX11AVX.exe"));
        File.Delete(legacyEngine);
        File.WriteAllText(Path.Combine(root,dll.path),"");
        string data="one";
        int downloads=0;
        c.Fetch=(url,max)=>{
            if(url=="https://github.com/ZemMezzer/anomaly-zone/releases/latest/download/client.json")return Encoding.UTF8.GetBytes(new JavaScriptSerializer().Serialize(m));
            downloads++;
            return Encoding.UTF8.GetBytes(data);
        };
        var steam=Item("unused","");
        var app=Item("unused","");
        steam.path=steam.source="bin/steam_api64.dll";
        app.path=app.source="bin/steam_appid.txt";
        steam.pack=app.pack="runtime-01.zip";
        m.files=new[]{exe,dll,core,steam};
        exe.path=exe.source="bin/AnomalyDX11AVX.exe";
        Reject(()=>c.Check());
        exe.path=exe.source="bin/NomadsDX11AVX.exe";
        Assert(c.Check().changes.Length==1);
        var browser=Item("browser","dll");
        browser.path=browser.source="bin/Nomads.Editor.exe";
        browser.pack="runtime-01.zip";
        m.editor=browser;
        Assert(c.Check().changes.Length==2);
        browser.path=browser.source="bin/steam_api64.dll";
        Reject(()=>c.Check());
        browser.path=browser.source="bin/Nomads.Editor.exe";
        m.files=new[]{exe,dll,core,steam,browser};
        Reject(()=>c.Check());
        m.editor=null;
        Assert(c.Check().changes.Length==2);
        browser.path=browser.source="bin/NomadsXEditor.exe";
        Reject(()=>c.Check());
        browser.path=browser.source="bin/webui/libcef.dll";
        browser.size=275873792;
        browser.pack="runtime-02.zip";
        m.packs[browser.pack]=120000000;
        m.files=new[]{exe,dll,core,steam,browser};
        Assert(c.Check().changes.Length==2);
        browser.path=browser.source="bin/webui/NomadsWeb.dll";
        Reject(()=>c.Check());
        browser.size=3;
        m.packs[browser.pack]=500;
        Assert(c.Check().changes.Length==2);
        browser.path=browser.source="bin/webui/NomadsWeb.exe";
        Assert(c.Check().changes.Length==2);
        browser.path=browser.source="bin/webui/Other.exe";
        Reject(()=>c.Check());
        m.packs.Remove(browser.pack);
        m.files=new[]{exe,dll,core,steam};
        var scripts=Item("scripts","test");
        scripts.path=scripts.source="db/configs/zone_scripts.db0";
        var cfg=Item("cfg","test");
        cfg.path=cfg.source="db/configs/zone_configs.db0";
        var replacement=Item("base","updated");
        replacement.path=replacement.source="db/configs/scripts.db0";
        replacement.pack="content-02.zip";
        var originalFetch=c.Fetch;
        byte[] zipBytes;
        using(var ms=new MemoryStream()) {
            using(var z=new System.IO.Compression.ZipArchive(ms,System.IO.Compression.ZipArchiveMode.Create,true))
            using(var writer=new StreamWriter(z.CreateEntry(replacement.path).Open(),new UTF8Encoding(false))) writer.Write("updated");
            zipBytes=ms.ToArray();
        }
        Assert(!Directory.Exists(root+"/db/addons"));
        File.WriteAllText(root+"/"+scripts.path,"test");
        File.WriteAllText(root+"/"+cfg.path,"test");
        Reject(()=>Install.Prepare(stage));
        Install.Prepare(root);
        Assert(!Directory.Exists(Path.Combine(root,"gamedata","configs")));
        m.dbLayout=2;
        m.files=new[]{exe,dll,scripts,cfg,replacement};
        m.packs[replacement.pack]=zipBytes.Length;
        c.Fetch=(url,max)=>url.EndsWith(replacement.pack)?zipBytes:originalFetch(url,max);
        var updateDb=c.Check();
        Assert(updateDb.bundles.SetEquals(new[]{replacement.pack}));
        c.Apply(updateDb);
        Assert(File.ReadAllText(root+"/"+replacement.path)=="updated" && c.Check().changes.Length==0);
        c.Undo();
        Assert(File.ReadAllText(root+"/"+replacement.path)=="");
        // Separate latest feeds. First install, resource-only change, rollback and invalid versions.
        var channel=new Client(Path.Combine(root,"split"),true);
        string split=Path.Combine(root,"split");
        Directory.CreateDirectory(Path.Combine(split,"bin"));
        var binary=new Manifest {format=2,resourceFeed=1,steamAppId=41700,dbLayout=2,version="0.7.0",
            commit=new string('c',40),files=new[]{exe,dll,steam},packs=m.packs};
        foreach(var entry in binary.files) File.WriteAllBytes(Path.Combine(split,entry.path),new byte[0]);
        var codec=new JavaScriptSerializer();
        string dbVersion="1.0.0";
        byte[] manifestBytes=null;
        var mockRules=Install.Rules().Concat(new[]{
            new BaseRule{path=scripts.path},new BaseRule{path=cfg.path}}).ToArray();
        var changed=mockRules.Last();
        foreach(var dbRule in mockRules.Where(r=>r.path.StartsWith("db/"))) {
            dbRule.size=4;
            dbRule.sha256=scripts.sha256;
        }
        manifestBytes=Encoding.UTF8.GetBytes(codec.Serialize(mockRules));
        channel.Fetch=(url,max)=>{
            if(url.EndsWith("/latest/download/client.json")) return Encoding.UTF8.GetBytes(codec.Serialize(binary));
            Assert(url==ResourceFeed.Latest);

            return Encoding.UTF8.GetBytes(codec.Serialize(new {format=1,version=dbVersion,
                size=manifestBytes.Length,sha256=Install.Digest(new MemoryStream(manifestBytes))}));
        };
        channel.Resource=(r,progress)=>r.path=="@manifest"?manifestBytes:Encoding.UTF8.GetBytes(r.size==4?"test":"updated");
        var first=channel.Check();
        Assert(first.changes.Length==68 && first.bundles.Count==0);
        channel.Apply(first);
        Assert(channel.Check().changes.Length==0);
        // Exercise real runtime archives against a temporary installation and mock DB feed.
        string artifacts=Environment.GetEnvironmentVariable("AZ_TEST_CLIENT");
        if(!String.IsNullOrEmpty(artifacts)) {
            string temp=Path.Combine(root,"runtime");
            Directory.CreateDirectory(temp);
            var staged=new Client(temp,true);
            staged.Resource=channel.Resource;
            staged.Fetch=(url,max)=>{
                if(url==ResourceFeed.Latest) return channel.Fetch(url,max);
                return File.ReadAllBytes(Path.Combine(artifacts,Path.GetFileName(url)));
            };
            string previousRuntime=Environment.GetEnvironmentVariable("AZ_TEST_PREVIOUS_CLIENT");
            if(!String.IsNullOrEmpty(previousRuntime)) {
                string currentRuntime=artifacts;
                artifacts=previousRuntime;
                staged.Apply(staged.Check());
                Assert(File.Exists(Path.Combine(temp,"bin/webui/NomadsWeb.dll")));
                artifacts=currentRuntime;
            }
            staged.Apply(staged.Check());
            Assert(staged.Check().changes.Length==0);
            Assert(!File.Exists(Path.Combine(temp,"bin/webui/NomadsWeb.dll")));
            Assert(File.Exists(Path.Combine(temp,"bin/webui/libcef.dll")));
            Assert(File.Exists(Path.Combine(temp,"bin/webui/NomadsWeb.exe")));
            Assert(File.Exists(Path.Combine(temp,"bin/Nomads.Editor.exe")));
            staged.Undo();
            Assert(!File.Exists(Path.Combine(temp,"bin/webui/NomadsWeb.exe")));
            bool upgraded=!String.IsNullOrEmpty(previousRuntime);
            Assert(File.Exists(Path.Combine(temp,"bin/webui/libcef.dll"))==upgraded);
            Assert(File.Exists(Path.Combine(temp,"bin/webui/NomadsWeb.dll"))==upgraded);
            if(upgraded) Console.WriteLine("Legacy DLL migration and rollback passed");
            Console.WriteLine("Runtime install and rollback passed");
        }
        // Upgrade an existing combined client without reinstalling any matching DB.
        var combined=codec.Deserialize<Manifest>(first.json);
        combined.resourceFeed=0;
        combined.resourceVersion=combined.resourceDigest=null;
        combined.version="0.6.1";
        combined.files=combined.files.Where(f=>f.path.StartsWith("bin/") || f.path==cfg.path || f.path==scripts.path).ToArray();
        foreach(var item in combined.files.Where(f=>f.path.StartsWith("db/"))) item.pack="content-01.zip";
        File.WriteAllText(Path.Combine(split,".anomaly-zone/installed.json"),codec.Serialize(combined));
        var transition=channel.Check();
        Assert(transition.changes.Length==0 && transition.Transfer==0);
        channel.Apply(transition);
        Assert(channel.Installed=="0.7.0 / DB 1.0.0");
        dbVersion="1.0.1";
        changed.size=7;changed.sha256=replacement.sha256;
        manifestBytes=Encoding.UTF8.GetBytes(codec.Serialize(mockRules));
        var onlyOne=channel.Check();
        Assert(onlyOne.changes.Single().path==cfg.path && onlyOne.Transfer==35);
        channel.Apply(onlyOne);
        Assert(File.ReadAllText(Path.Combine(split,cfg.path))=="updated");
        dbVersion="1.0.0";
        Reject(()=>channel.Check());
        dbVersion="1.0.2";
        changed.path="bin/other.dll";manifestBytes=Encoding.UTF8.GetBytes(codec.Serialize(mockRules));
        Reject(()=>channel.Check());
        changed.path=cfg.path;
        channel.Undo();
        Assert(File.ReadAllText(Path.Combine(split,cfg.path))=="test");
        var addon=Item("addon","test");
        addon.path=addon.source="db/addons/az_scripts.db0";
        m.files=new[]{exe,dll,scripts,cfg,addon};
        Reject(()=>c.Check());
        m.files=new[]{exe,dll,scripts,cfg,core};
        Reject(()=>c.Check());
        m.dbLayout=0;
        m.packs.Remove(replacement.pack);
        c.Fetch=originalFetch;
        m.files=new[]{exe,dll,core,app};
        Reject(()=>c.Check());
        m.files=new[]{exe,dll,core,steam,app};
        Assert(c.Check().changes.Length==2);
        app.path=app.source="bin/other.dll";
        Reject(()=>c.Check());
        foreach(string bad in new[]{"../save","configs/localization.ltx","/bad","a:b","CON"}) {
            m.files=new[]{exe,dll,core,Item(bad,data)};
            Reject(()=>c.Check());
        }
        m.files=new[]{exe,dll,core,Item("a",data),Item("b",data),Item("c",data),Item("d",data)};
        c.Apply(c.Check());
        Assert(downloads==3 && c.Check().changes.Length==0);
        File.WriteAllText(game+"d","custom");
        m.version="0.1.1";
        m.files=new[]{exe,dll,core,Item("a","two"),Item("b","two")};
        var plan=c.Check();
        Assert(plan.preserved==1 && plan.changes.Length==3);
        Reject(()=>c.Apply(plan));
        Assert(File.ReadAllText(game+"a")=="one");
        data="two";
        using(File.Open(game+"b",FileMode.Open,FileAccess.Read,FileShare.Read))
            Reject(()=>c.Apply(plan));
        Assert(!c.Pending && c.CanUndo && c.Installed=="0.1.0" && File.ReadAllText(game+"a")=="one");
        c.Apply(plan);
        Assert(!File.Exists(game+"c") && File.ReadAllText(game+"d")=="custom");
        File.Copy(state+"last",state+"pending");
        Reject(()=>c.Check());
        new Client(root).Undo();
        Assert(File.ReadAllText(game+"c")=="one" && c.Installed=="0.1.0");
        Reject(()=>c.Undo());
        File.WriteAllText(game+"d","one");
        c.Undo();
        Assert(File.ReadAllText(game+"a")=="old" && File.ReadAllText(game+"extra")=="local" && !c.CanUndo);
        m.version="0.0.9";
        c.Apply(c.Check());
        m.version="0.0.8";
        Reject(()=>c.Check());
        m.version="0.1.0";
        m.files=new[]{exe,dll,core};
        var rule=new Archive{path="db/sounds/test.db0",remove=new[]{"sounds/a.ogg"},clean=new string[0],
            variants=new[]{new Variant{before=Item("","unknown").sha256,after=Item("","bad").sha256}}};
        m.archives=new[]{rule};
        Assert(c.Check().skippedArchives==1);
        Directory.CreateDirectory(root+@"/db/sounds");
        string db=root+"/"+rule.path;
        File.WriteAllText(db,"custom");
        Assert(c.Check().skippedArchives==1);
        rule.path="db/sounds/../save.db0";
        Reject(()=>c.Check());
        rule.path="db/sounds/test.db0";
        File.WriteAllText(db,"unknown");
        Reject(()=>c.Apply(c.Check()));
        Assert(!c.Pending && File.ReadAllText(db)=="unknown");
        // b and c share a payload. Removing a and b must relocate c.
        File.WriteAllBytes(db,Fixture(true));
        rule.remove=new[]{"already-removed","a","b"};
        rule.variants[0].remove=new[]{"unlisted"};
        Reject(()=>c.Check());
        rule.variants[0].remove=new[]{"a","b"};
        rule.incremental=new[]{new Variant{before=Item("",Encoding.ASCII.GetString(Fixture(true))).sha256,after=rule.variants[0].after,remove=rule.variants[0].remove}};
        Reject(()=>c.Apply(c.Check())); // wrong output digest
        Assert(File.ReadAllBytes(db).SequenceEqual(Fixture(true)) && !c.Pending);
        rule.incremental[0].after=Item("",Encoding.ASCII.GetString(Fixture(false))).sha256;
        c.Apply(c.Check());
        Assert(File.ReadAllBytes(db).SequenceEqual(Fixture(false)) && c.Check().changes.Length==0);
        c.Undo();
        Assert(File.ReadAllBytes(db).SequenceEqual(Fixture(true)));
        // Optional integration tests run only against copies of supplied archives.
        string sounds=Environment.GetEnvironmentVariable("AZ_TEST_SOUNDS");
        if(!String.IsNullOrEmpty(sounds)) {
            m.archives=new JavaScriptSerializer().Deserialize<Archive[]>(File.ReadAllText(
                Path.Combine(Environment.GetEnvironmentVariable("AZ_TEST_RULES"),"archives.json")));
            foreach(var a in m.archives) File.Copy(Path.Combine(sounds,Path.GetFileName(a.path)),Path.Combine(root,a.path));
            int start=downloads;
            var update=c.Check();
            Assert(update.changes.Count(v=>Archive.IsArchive(v.path))==2);
            c.Apply(update);
            Assert(c.Check().changes.Length==0 && c.Check().skippedArchives==0 && downloads==start);
            c.Undo();
            Assert(c.Check().changes.Count(v=>Archive.IsArchive(v.path))==2);
        }
        Directory.Delete(root,true);
        Console.WriteLine("Updater tests passed");
    }
}
