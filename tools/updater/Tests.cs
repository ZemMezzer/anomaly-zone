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
            path=name,source="client/gamedata/"+name,size=bytes.Length,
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
        Directory.CreateDirectory(root+@"\bin");
        File.WriteAllText(root+@"\fsgame.ltx","");
        File.WriteAllText(game+"scripts/xrr_core.script","");
        File.WriteAllText(game+"a","old");
        File.WriteAllText(game+"b","one");
        File.WriteAllText(game+"extra","local");
        var c=new Client(root);
        var m=new Manifest{format=1,commit=new string('a',40),version="0.1.0"};
        string data="one";
        int downloads=0;
        c.Fetch=(url,max)=>{
            if(url.EndsWith("/stable.json"))return Encoding.UTF8.GetBytes(new JavaScriptSerializer().Serialize(m));
            downloads++;
            return Encoding.UTF8.GetBytes(data);
        };
        foreach(string bad in new[]{"../save","configs/localization.ltx","/bad","a:b","CON"}) {
            m.files=new[]{Item(bad,data)};
            Reject(()=>c.Check());
        }
        m.files=new[]{Item("a",data),Item("b",data),Item("c",data),Item("d",data)};
        c.Apply(c.Check());
        Assert(downloads==3 && c.Check().changes.Length==0);
        File.WriteAllText(game+"d","custom");
        m.version="0.2.0";
        m.files=new[]{Item("a","two"),Item("b","two")};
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
        Directory.Delete(root,true);
        Console.WriteLine("Updater tests passed");
    }
}
