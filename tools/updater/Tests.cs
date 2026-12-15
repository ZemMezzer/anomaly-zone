using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
using AnomalyZone;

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
    static void Main() {
        string root=Path.Combine(Path.GetTempPath(),"az-test-"+Guid.NewGuid().ToString("N"));
        string game=root+@"\gamedata\", state=root+@"\.anomaly-zone\";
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
        exe.path=exe.source="bin/AnomalyDX11AVX.exe";
        dll.path=dll.source="bin/GameNetworkingSockets.dll";
        exe.pack=dll.pack="runtime-01.zip";
        File.WriteAllText(Path.Combine(root,exe.path),"");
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
        Directory.Delete(root,true);
        Console.WriteLine("Updater tests passed");
    }
}
