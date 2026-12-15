using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace AnomalyZone {
public class Entry {
    public string path, source, sha256;
    public int size;
}
public class Manifest {
    public int format;
    public string version, commit;
    public Entry[] files;
}
public class Change {
    public string path, before, after;
    public int size;
}
public class Journal {
    public Change[] changes;
    public string previous, priorLast;
}
public class Plan {
    public string json, previous;
    public Manifest release;
    public Change[] changes;
    public int preserved;
    public long Bytes { get { return changes.Sum(f => (long)f.size); } }
}
public sealed class Client {
    const string Site="https://raw.githubusercontent.com/ZemMezzer/anomaly-zone/";
    const string State=".anomaly-zone";
    readonly string root;
    readonly JavaScriptSerializer codec=new JavaScriptSerializer { MaxJsonLength=8388608 };
    public Action<string> Status=delegate {};
    public Func<string,int,byte[]> Fetch=Download;
    public Client(string folder) {
        root=Path.GetFullPath(folder);
        if (!File.Exists(Path.Combine(root,"fsgame.ltx")) || !Directory.Exists(Path.Combine(root,"bin"))
            || !File.Exists(Path.Combine(root,"gamedata","scripts","xrr_core.script")))
            throw new IOException("Выберите папку Anomaly с установленным xrRazom.");
        Safe(root);
    }
    static void Safe(string file) {
        try {
            if ((File.GetAttributes(file)&FileAttributes.ReparsePoint)!=0)
                throw new IOException("Символическая ссылка в пути: "+file);
        } catch(FileNotFoundException) {} catch(DirectoryNotFoundException) {}
    }
    static void Validate(string relative) {
        if (String.IsNullOrEmpty(relative) || relative.Length>235) throw new InvalidDataException("Некорректный путь.");
        foreach(string piece in relative.Split('/')) {
            if (!Regex.IsMatch(piece,@"\A[a-zA-Z0-9_.() #+-]+\z") || piece.EndsWith(".") || piece.EndsWith(" ")
                || Regex.IsMatch(piece,@"^(CON|NUL|PRN|AUX|COM\d|LPT\d)(\.|$)",RegexOptions.IgnoreCase))
                throw new InvalidDataException("Недопустимый путь: "+relative);
        }
    }
    string Resolve(string relative) {
        Validate(relative);
        string p=root;
        foreach(string part in relative.Split('/')) { p=Path.Combine(p,part); Safe(p); }
        return p;
    }
    string Game(string p) { return Resolve("gamedata/"+p); }
    string Local(string p) { return Resolve(State+"/"+p); }
    static string Hash(Stream s) {
        using(var h=SHA256.Create()) return BitConverter.ToString(h.ComputeHash(s)).Replace("-","").ToLowerInvariant();
    }
    static string Digest(string p) {
        if(!File.Exists(p)) return null;
        using(var s=File.OpenRead(p)) return Hash(s);
    }
    static byte[] Download(string url,int limit) {
        ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
        for(int i=0;;i++) {
            try {
                var req=(HttpWebRequest)WebRequest.Create(url);
                req.AllowAutoRedirect=false;
                req.UserAgent="AnomalyZone-Updater/1.0";
                req.Timeout=30000; req.ReadWriteTimeout=60000;
                using(var res=(HttpWebResponse)req.GetResponse())
                using(var stream=res.GetResponseStream())
                using(var buffer=new MemoryStream()) {
                    if(res.StatusCode!=HttpStatusCode.OK || res.ContentLength>limit) throw new InvalidDataException(url);
                    byte[] block=new byte[65536];
                    int n;
                    while((n=stream.Read(block,0,block.Length))>0) {
                        if(buffer.Length+n>limit) throw new InvalidDataException(url);
                        buffer.Write(block,0,n);
                    }
                    return buffer.ToArray();
                }
            } catch(WebException e) {
                if(i>=2 || (e.Response is HttpWebResponse && (int)((HttpWebResponse)e.Response).StatusCode==404)) throw;
                System.Threading.Thread.Sleep(700*(i+1));
            }
        }
    }
    static string Read(string p) { return File.Exists(p)?File.ReadAllText(p):null; }
    static void Write(string p,string data) {
        Directory.CreateDirectory(Path.GetDirectoryName(p));
        string tmp=p+"."+Guid.NewGuid().ToString("N");
        try {
            using(var f=new FileStream(tmp,FileMode.CreateNew,FileAccess.Write)) {
                byte[] bytes=Encoding.UTF8.GetBytes(data);
                f.Write(bytes,0,bytes.Length); f.Flush(true);
            }
            Replace(tmp,p);
        } finally { File.Delete(tmp); }
    }
    static void Replace(string tmp,string p) {
        if(File.Exists(p)) File.Replace(tmp,p,null); else File.Move(tmp,p);
    }
    Manifest Parse(string json) {
        var m=codec.Deserialize<Manifest>(json);
        var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        if(m==null || m.format!=1 || !Regex.IsMatch(m.commit??"",@"\A[0-9a-f]{40}\z")
            || !Regex.IsMatch(m.version??"",@"\A\d+\.\d+\.\d+\z") || m.files==null || m.files.Length==0)
            throw new InvalidDataException("Неизвестный формат обновления.");
        foreach(var f in m.files) {
            Validate(f.path); Validate(f.source);
            if(!seen.Add(f.path) || !Regex.IsMatch(f.sha256??"",@"\A[0-9a-f]{64}\z")
                || f.size<0 || f.size>104857600 || !Regex.IsMatch(f.source,@"^((client|xrRazom)/)?gamedata/"))
                throw new InvalidDataException(f.path);
            string path=f.source.Substring(f.source.IndexOf("gamedata/",StringComparison.Ordinal)+9);
            if(f.source.StartsWith("xrRazom/gamedata/scripts/")) path="scripts/"+Path.GetFileName(path);
            if(path!=f.path || path.Equals("configs/localization.ltx",StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException(f.path);
        }
        return m;
    }
    public bool Pending { get { return File.Exists(Local("pending")); } }
    public bool CanUndo { get { return Pending || File.Exists(Local("last")); } }
    public string Installed {
        get { string s=Read(Local("installed.json"));return s==null?"—":Parse(s).version; }
    }
    public Plan Check() {
        if(Pending) throw new IOException("Сначала восстановите прерванное обновление.");
        Status("Получение списка файлов…");
        var p=new Plan();
        p.previous=Read(Local("installed.json"));
        p.json=Encoding.UTF8.GetString(Fetch(Site+"main/updates/stable.json",4194304));
        p.release=Parse(p.json);
        var old=p.previous==null?null:Parse(p.previous);
        if(old!=null && new Version(old.version)>new Version(p.release.version))
            throw new IOException("Установленная версия новее опубликованной.");
        var changes=new List<Change>();
        var paths=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        int i=0;
        foreach(var f in p.release.files) {
            if(i++%20==0) Status("Проверка файлов   "+i+" / "+p.release.files.Length);
            paths.Add(f.path);
            string before=Digest(Game(f.path));
            if(before!=f.sha256) changes.Add(new Change{path=f.path,before=before,after=f.sha256,size=f.size});
        }
        if(old!=null) foreach(var f in old.files) {
            if(paths.Contains(f.path)) continue;
            string hash=Digest(Game(f.path));
            if(hash==null) continue;
            if(hash==f.sha256) changes.Add(new Change{path=f.path,before=hash});
            else p.preserved++;
        }
        p.changes=changes.ToArray();
        return p;
    }
    IDisposable Lock() {
        foreach(var process in Process.GetProcesses()) using(process) {
            if(process.ProcessName.StartsWith("AnomalyDX",StringComparison.OrdinalIgnoreCase)
               || process.ProcessName=="VerifiedDX11") throw new IOException("Сначала закройте игру.");
        }
        Directory.CreateDirectory(Resolve(State));
        return new FileStream(Local("lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None);
    }
    static void Expect(string path,string hash) {
        if(Digest(path)!=hash) throw new IOException("Файл изменился: "+path);
    }
    void Stage(Entry f,string commit,string dest) {
        if(Digest(dest)==f.sha256) return;
        string url=Site+commit+"/"+String.Join("/",f.source.Split('/').Select(Uri.EscapeDataString));
        byte[] data=Fetch(url,f.size);
        if(data.Length!=f.size || Hash(new MemoryStream(data))!=f.sha256) throw new InvalidDataException("Ошибка SHA-256: "+f.path);
        Directory.CreateDirectory(Path.GetDirectoryName(dest));
        File.WriteAllBytes(dest,data);
    }
    public void Apply(Plan plan) {
        using(Lock()) {
            if(Pending || Read(Local("installed.json"))!=plan.previous) throw new IOException("Повторите проверку.");
            string id=Guid.NewGuid().ToString("N");
            var files=plan.release.files.ToDictionary(f=>f.path);
            var journal=new Journal{changes=plan.changes,previous=plan.previous,priorLast=Read(Local("last"))};
            int n=0;
            foreach(var c in plan.changes) {
                Status("Подготовка   "+(++n)+" / "+plan.changes.Length+"   "+Path.GetFileName(c.path));
                if(c.after!=null) Stage(files[c.path],plan.release.commit,Local("cache/"+c.path));
            }
            foreach(var c in plan.changes) {
                string path=Game(c.path);
                Expect(path,c.before);
                if(c.before==null) continue;
                string saved=Local(id+"/old/"+c.path);
                Directory.CreateDirectory(Path.GetDirectoryName(saved));
                File.Copy(path,saved);
                Expect(saved,c.before);
            }
            Write(Local(id+"/journal.json"),codec.Serialize(journal));
            Write(Local("pending"),id);
            try {
                Status("Установка…");
                foreach(var c in plan.changes) {
                    string path=Game(c.path);
                    Expect(path,c.before);
                    if(c.after==null) File.Delete(path);
                    else {
                        Directory.CreateDirectory(Path.GetDirectoryName(path));
                        string ready=Local("cache/"+c.path);
                        Expect(ready,c.after);
                        Replace(ready,path);
                        Expect(path,c.after);
                    }
                }
                Write(Local("installed.json"),plan.json);
                Write(Local("last"),id);
                File.Delete(Local("pending"));
            } catch {
                Restore(id);
                throw;
            }
        }
    }
    void Restore(string id) {
        if(!Regex.IsMatch(id??"",@"\A[0-9a-f]{32}\z")) throw new IOException("Нет копии для отката.");
        var j=codec.Deserialize<Journal>(File.ReadAllText(Local(id+"/journal.json")));
        if(j.previous!=null) Parse(j.previous);
        foreach(var c in j.changes) {
            string path=Game(c.path);
            if(Digest(path)==c.before) continue;
            Expect(path,c.after);
            if(c.before!=null) Expect(Local(id+"/old/"+c.path),c.before);
        }
        Write(Local("pending"),id);
        foreach(var c in j.changes.Reverse()) {
            string path=Game(c.path);
            if(Digest(path)==c.before) continue;
            Expect(path,c.after);
            if(c.before==null) File.Delete(path);
            else {
                string tmp=Local(id+"/restore-"+Guid.NewGuid().ToString("N"));
                File.Copy(Local(id+"/old/"+c.path),tmp);
                Replace(tmp,path);
                Expect(path,c.before);
            }
        }
        if(j.previous==null) File.Delete(Local("installed.json")); else Write(Local("installed.json"),j.previous);
        if(j.priorLast==null) File.Delete(Local("last")); else Write(Local("last"),j.priorLast);
        File.Delete(Local("pending"));
    }
    public void Undo() { using(Lock()) Restore(Read(Local("pending"))??Read(Local("last"))); }
}
}
