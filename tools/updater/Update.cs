using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace Nomads {
public class Entry {
    public string path, source, sha256, pack;
    public int size;
}
public class Manifest {
    public int format;
    public int steamAppId, dbLayout, resourceFeed;
    public string resourceVersion, resourceDigest;
    public string version, commit;
    public string Display() { return version+(resourceVersion==null?"":" / DB "+resourceVersion); }
    public Entry[] files;
    public Entry editor;
    public Archive[] archives;
    public Dictionary<string,int> packs;
}
public class Change {
    public string path, before, after;
    public int size;
}
public class Journal {
    public Change[] changes;
    public string previous, priorLast;
    public int format;
}
public class Plan {
    public string json, previous;
    public Manifest release;
    public Change[] changes;
    public int preserved, skippedArchives;
    public long Transfer;
    public HashSet<string> bundles=new HashSet<string>();
    public long Bytes { get { return changes.Sum(f => (long)f.size); } }
}
public sealed class Client {
    const string Releases="https://github.com/ZemMezzer/anomaly-zone/releases/";
    const string Latest=Releases+"latest/download/client.json";
    const string Site="https://raw.githubusercontent.com/ZemMezzer/anomaly-zone/";
    const string State=".anomaly-zone";
    readonly string root;
    readonly JavaScriptSerializer codec=new JavaScriptSerializer { MaxJsonLength=8388608 };
    public Action<string> Status=delegate {};
    public Func<string,int,byte[]> Fetch=Download;
    internal Action<int> Progress=delegate {};
    internal Func<BaseRule,Action<int>,byte[]> Resource=ResourceFeed.Fetch;
    public Client(string folder):this(folder,false) {}
    internal Client(string folder,bool fresh) {
        root=Path.GetFullPath(folder);
        if (!fresh && (!File.Exists(Path.Combine(root,"fsgame.ltx")) || !Directory.Exists(Path.Combine(root,"bin"))
            || !File.Exists(Path.Combine(root,"db","configs","scripts.db0"))
            || !File.Exists(Path.Combine(root,"db","levels","level_l01_escape.db0"))))
            throw new IOException("Select the Nomads root folder containing the db archives.");
        Safe(root);
    }
    static void Safe(string file) {
        try {
            if ((File.GetAttributes(file)&FileAttributes.ReparsePoint)!=0)
                throw new IOException("Symbolic link in path: "+file);
        } catch(FileNotFoundException) {} catch(DirectoryNotFoundException) {}
    }
    static void Validate(string relative) {
        if (String.IsNullOrEmpty(relative) || relative.Length>235) throw new InvalidDataException("Invalid path.");
        foreach(string piece in relative.Split('/')) {
            if (!Regex.IsMatch(piece,@"\A[a-zA-Z0-9_.() #+-]+\z") || piece.EndsWith(".") || piece.EndsWith(" ")
                || Regex.IsMatch(piece,@"^(CON|NUL|PRN|AUX|COM\d|LPT\d)(\.|$)",RegexOptions.IgnoreCase))
                throw new InvalidDataException("Path not allowed: "+relative);
        }
    }
    string Resolve(string relative) {
        Validate(relative);
        string p=root;
        foreach(string part in relative.Split('/')) { p=Path.Combine(p,part); Safe(p); }
        return p;
    }
    static readonly Dictionary<string,BaseRule> BaseFiles=Install.Rules()
        .Where(r=>r.path.StartsWith("db/")).ToDictionary(r=>r.path);
    static bool Database(string p) {
        return BaseFiles.ContainsKey(p) || Regex.IsMatch(p,
            @"\Adb/(?:configs/zone_(?:configs|scripts)|meshes/zone_(?:anims|meshes_[0-9a-f]+)|" +
            @"textures/zone_textures_[0-9a-f]+|sounds/zone_sounds|levels/zone_levels|zone_(?:misc|shaders))\.db0\z");
    }
    // Layout 1 is accepted only for installed manifests and rollback journals.
    static bool LegacyDatabase(string p) {
        return Regex.IsMatch(p,@"\Adb/addons/az_[a-z0-9_]+\.db0\z");
    }
    static bool WebRuntime(string p) {
        return Regex.IsMatch(p,@"\Abin/webui/(?:NomadsWeb\.exe|(?:NomadsWeb|libcef|chrome_elf|d3dcompiler_47|dxcompiler|dxil|libEGL|libGLESv2|vk_swiftshader|vulkan-1)\.dll|vk_swiftshader_icd\.json|v8_context_snapshot\.bin|icudtl\.dat|LICENSE\.txt|(?:resources|chrome_100_percent|chrome_200_percent|locales/(?:en-US|ru)(?:_FEMININE|_MASCULINE|_NEUTER)?)\.pak)\z");
    }
    static void Target(string p) {
        Validate(p);
        if(Database(p) || LegacyDatabase(p) || WebRuntime(p)) return;
        if(p.StartsWith("gamedata/",StringComparison.Ordinal)) {
            if(p.Equals("gamedata/configs/localization.ltx",StringComparison.OrdinalIgnoreCase)
                || p.Equals("gamedata/configs/axr_options.ltx",StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException(p);
        } else if(!Regex.IsMatch(p,@"\Abin/((?:Nomads|Anomaly)DX11AVX\.exe|Nomads\.Editor\.exe|GameNetworkingSockets\.dll|steam_api64\.dll|steam_appid\.txt|licenses/[A-Za-z0-9_.-]+\.txt)\z"))
            throw new InvalidDataException(p);
    }
    string Game(string p) { Target(p); return Resolve(p); }
    string Managed(Change c) {
        if(Database(c.path) || !Archive.IsArchive(c.path)) return Game(c.path);
        if(c.before==null || c.after==null) throw new InvalidDataException(c.path);
        return Resolve(c.path);
    }
    string Local(string p) { return Resolve(State+"/"+p); }
    static string Hash(Stream s) {
        using(var h=new SHA256Cng()) return BitConverter.ToString(h.ComputeHash(s)).Replace("-","").ToLowerInvariant();
    }
    static string Digest(string p) {
        if(!File.Exists(p)) return null;
        using(var s=File.OpenRead(p)) return Hash(s);
    }
    const int PartSize=8*1024*1024;
    internal static byte[] DownloadPacket(string url,int size,Action<int> progress) {
        if(!url.StartsWith(ResourceFeed.Url,StringComparison.Ordinal) || size<28 || size>600000028)
            throw new InvalidDataException("Unexpected resource");
        return Download(url,size,progress);
    }
    static byte[] Download(string url,int limit) { return Download(url,limit,null); }
    static byte[] Download(string url,int limit,Action<int> progress) {
        ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
        for(int i=0;;i++) {
            try {
                var req=(HttpWebRequest)WebRequest.Create(url);
                req.AllowAutoRedirect=false;
                req.UserAgent="Nomads-Updater/2.0";
                req.Timeout=30000; req.ReadWriteTimeout=60000;
                using(var res=(HttpWebResponse)req.GetResponse())
                if((int)res.StatusCode==302) {
                    var redirect=new Uri(new Uri(url),res.Headers["Location"]);
                    if(redirect.Scheme!="https" || !redirect.IsDefaultPort || redirect.UserInfo.Length!=0)
                        throw new InvalidDataException("Unexpected release redirect");
                    if(url==ResourceFeed.Latest) {
                        if(!Regex.IsMatch(redirect.AbsoluteUri,@"\A"+Regex.Escape(ResourceFeed.Releases)+@"download/[0-9]+\.[0-9]+\.[0-9]+/resources\.json\z"))
                            throw new InvalidDataException("Unexpected resource manifest");
                    } else if(url==Latest) {
                        if(!Regex.IsMatch(redirect.AbsoluteUri,Regex.Escape(Releases)+@"download/client-[0-9]+\.[0-9]+\.[0-9]+/client\.json\z")
                            || !redirect.AbsoluteUri.StartsWith(Releases,StringComparison.Ordinal))
                            throw new InvalidDataException("Unexpected release manifest");
                    } else if((!url.StartsWith(Releases+"download/",StringComparison.Ordinal) && !url.StartsWith(ResourceFeed.Url,StringComparison.Ordinal) && !url.StartsWith(ResourceFeed.Releases+"download/",StringComparison.Ordinal))
                        || redirect.Host!="release-assets.githubusercontent.com")
                        throw new InvalidDataException("Unexpected release host");
                    if(progress!=null && limit>PartSize) return Ranges(redirect,limit,progress);
                    return Download(redirect.AbsoluteUri,limit);
                } else using(var stream=res.GetResponseStream())
                using(var buffer=new MemoryStream()) {
                    if(res.StatusCode!=HttpStatusCode.OK || res.ContentLength>limit) throw new InvalidDataException("GitHub download failed.");
                    byte[] block=new byte[65536];
                    int n;
                    while((n=stream.Read(block,0,block.Length))>0) {
                        if(buffer.Length+n>limit) throw new InvalidDataException("File size limit exceeded.");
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
    static byte[] Ranges(Uri uri,int size,Action<int> progress) {
        byte[] data=new byte[size];
        int completed=0;
        var options=new System.Threading.Tasks.ParallelOptions {MaxDegreeOfParallelism=4};
        try {
            System.Threading.Tasks.Parallel.For(0,(size+PartSize-1)/PartSize,options,i=>{
                int start=i*PartSize, end=Math.Min(size,start+PartSize)-1;
                for(int attempt=0;;attempt++) {
                    try {
                        var req=(HttpWebRequest)WebRequest.Create(uri);
                        req.AllowAutoRedirect=false;
                        req.UserAgent="Nomads-Updater/2.0";
                        req.ServicePoint.ConnectionLimit=4;
                        req.Timeout=30000; req.ReadWriteTimeout=60000;
                        req.AddRange(start,end);
                        using(var res=(HttpWebResponse)req.GetResponse()) {
                            if(res.StatusCode!=HttpStatusCode.PartialContent ||
                               res.Headers["Content-Range"]!="bytes "+start+"-"+end+"/"+size ||
                               res.ContentLength!=end-start+1)
                                throw new InvalidDataException("Unexpected byte range");
                            using(var input=res.GetResponseStream()) {
                                for(int p=start;p<=end;) {
                                    int n=input.Read(data,p,end-p+1);
                                    if(n==0)throw new EndOfStreamException();
                                    p+=n;
                                }
                            }
                        }
                        break;
                    } catch(WebException e) {
                        if(e.Response!=null)e.Response.Close();
                        if(attempt>=2)throw;
                    } catch(IOException) {
                        if(attempt>=2)throw;
                    }
                    System.Threading.Thread.Sleep(700*(attempt+1));
                }
                lock(data) {
                    completed+=end-start+1;
                    progress(completed);
                }
            });
            return data;
        } catch(AggregateException errors) {
            if(errors.Flatten().InnerExceptions.All(e=>e is InvalidDataException))
                return Download(uri.AbsoluteUri,size);
            throw new IOException("Could not download part of the archive.",errors);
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
    Manifest Parse(string json,bool runtime=false) {
        var m=codec.Deserialize<Manifest>(json);
        var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        if(m==null || (m.format!=1 && m.format!=2) || !Regex.IsMatch(m.commit??"",@"\A[0-9a-f]{40}\z")
            || !Regex.IsMatch(m.version??"",@"\A\d+\.\d+\.\d+\z") || m.files==null || m.files.Length==0)
            throw new InvalidDataException("Unknown update format.");
        if(m.dbLayout!=0 && ((m.dbLayout!=1 && m.dbLayout!=2) || m.format!=2 || (m.archives!=null && m.archives.Length>0)))
            throw new InvalidDataException("Unsupported database layout");
        if(m.editor!=null) {
            if(m.format!=2 || m.editor.path!="bin/Nomads.Editor.exe")
                throw new InvalidDataException("Invalid editor target");
            m.files=m.files.Concat(new[]{m.editor}).ToArray();
        }
        foreach(var f in m.files) {
            Validate(f.path); Validate(f.source);
            if(m.format==1) f.path="gamedata/"+f.path;
            Target(f.path);
            if(!seen.Add(f.path) || !Regex.IsMatch(f.sha256??"",@"\A[0-9a-f]{64}\z")
                || f.size<0 || f.size>(BaseFiles.ContainsKey(f.path)?600000000:f.path=="bin/webui/libcef.dll"?320000000:64000000)) throw new InvalidDataException(f.path);
            if(m.resourceFeed==1 && f.pack=="resources") {
                if(runtime || !Database(f.path) || f.source!=f.path || f.size<=0) throw new InvalidDataException(f.path);
                continue;
            }
            if(m.resourceFeed==1 && !f.path.StartsWith("bin/")) throw new InvalidDataException(f.path);
            if(m.format==2 && (m.packs==null || !Regex.IsMatch(f.pack??"",@"\A(runtime|content)-\d{2}\.zip\z")
                || !m.packs.ContainsKey(f.pack) || m.packs[f.pack]<1 || m.packs[f.pack]>(BaseFiles.ContainsKey(f.path)?605000000:f.path=="bin/webui/libcef.dll"?330000000:67000000)))
                throw new InvalidDataException(f.path);
            if(f.path.StartsWith("bin/")) {
                if(m.format!=2 || f.source!=f.path || !f.pack.StartsWith("runtime-")) throw new InvalidDataException(f.path);
                continue;
            }
            if(m.dbLayout!=0 || Database(f.path) || LegacyDatabase(f.path)) {
                bool allowed=m.dbLayout==2 ? Database(f.path) : m.dbLayout==1 && (LegacyDatabase(f.path) || BaseFiles.ContainsKey(f.path));
                if(!allowed || f.source!=f.path || !f.pack.StartsWith("content-"))
                    throw new InvalidDataException(f.path);
                continue;
            }
            string path=Regex.Replace(f.source,@"^(client|xrRazom)/(?=gamedata/)","");
            if(f.source.StartsWith("xrRazom/gamedata/scripts/")) path="gamedata/scripts/"+Path.GetFileName(path);
            if(path!=f.path) throw new InvalidDataException(f.path);
        }
        if(m.resourceFeed!=0 && (m.resourceFeed!=1 || m.dbLayout!=2 || m.steamAppId!=41700 || !seen.Contains("bin/steam_api64.dll")))
            throw new InvalidDataException("Incompatible resource channel");
        // Read legacy paths only from local install records, never from an incoming release.
        if(runtime && seen.Contains("bin/AnomalyDX11AVX.exe"))
            throw new InvalidDataException("Installation requires a Nomads release.");
        if(m.format==2 && (seen.Contains("bin/NomadsDX11AVX.exe")==seen.Contains("bin/AnomalyDX11AVX.exe") || !seen.Contains("bin/GameNetworkingSockets.dll")
            || (!(runtime && m.resourceFeed==1) && (m.dbLayout==1 ? !seen.Contains("db/addons/az_scripts.db0") || !seen.Contains("db/addons/az_configs.db0")
                  : m.dbLayout==2 ? !seen.Contains("db/configs/zone_scripts.db0") || !seen.Contains("db/configs/zone_configs.db0")
                                : !seen.Contains("gamedata/scripts/xrr_core.script"))))) throw new InvalidDataException("Incomplete build.");
        if(seen.Contains("bin/steam_appid.txt") && !seen.Contains("bin/steam_api64.dll"))
            throw new InvalidDataException("Incomplete Steam runtime");
        foreach(var a in m.archives??new Archive[0]) {
            if(a==null || !seen.Add(a.path)) throw new InvalidDataException("Duplicate archive");
            a.Validate();
        }
        return m;
    }
    public bool Pending { get { return File.Exists(Local("pending")); } }
    public bool CanUndo { get { return Pending || File.Exists(Local("last")); } }
    public string Installed {
        get { string s=Read(Local("installed.json"));return s==null?"—":Parse(s).Display(); }
    }
    void AddResources(Plan plan,Manifest old) {
        var pointer=ResourceFeed.ReadPointer(Fetch(ResourceFeed.Latest,1048576));
        if(old!=null && old.resourceVersion!=null) {
            int order=new Version(pointer.version).CompareTo(new Version(old.resourceVersion));
            if(order<0 || (order==0 && pointer.sha256!=old.resourceDigest))
                throw new InvalidDataException("Resource version conflict "+pointer.version+" / "+old.resourceVersion);
        }
        var spec=new BaseRule {path="@manifest",sha256=pointer.sha256,size=pointer.size};
        byte[] data=Resource(spec,delegate {});
        if(data.Length!=spec.size || Hash(new MemoryStream(data))!=spec.sha256)
            throw new InvalidDataException("Resource manifest checksum");
        var rules=codec.Deserialize<BaseRule[]>(Encoding.UTF8.GetString(data));
        var required=Install.Rules().ToDictionary(r=>r.path);
        var files=plan.release.files.ToList();
        foreach(var r in rules) {
            BaseRule known;
            if(required.TryGetValue(r.path,out known)) {
                required.Remove(r.path);
                if(!r.path.StartsWith("db/",StringComparison.Ordinal)) {
                    if(r.size!=known.size || r.sha256!=known.sha256) throw new InvalidDataException("Unexpected runtime change");
                    continue;
                }
            }
            if(!Database(r.path)) throw new InvalidDataException("Unknown database");
            files.Add(new Entry{path=r.path,source=r.path,sha256=r.sha256,size=checked((int)r.size),pack="resources"});
        }
        if(required.Count!=0) throw new InvalidDataException("Incomplete resource release");
        plan.release.files=files.ToArray();
        plan.release.resourceVersion=pointer.version;
        plan.release.resourceDigest=pointer.sha256;
        // Keep installed.json readable by clients predating the optional editor.
        if(plan.release.editor!=null)
            plan.release.files=plan.release.files.Where(f=>f!=plan.release.editor).ToArray();
        plan.json=codec.Serialize(plan.release);
        plan.release=Parse(plan.json);
    }
    public Plan Check() {
        if(Pending) throw new IOException("Recover the interrupted update first.");
        Status("Получение списка файлов…");
        var p=new Plan();
        p.previous=Read(Local("installed.json"));
        p.json=Encoding.UTF8.GetString(Fetch(Latest,4194304));
        p.release=Parse(p.json,true);
        if(p.release.format!=2) throw new InvalidDataException("A full client release is required.");
        var old=p.previous==null?null:Parse(p.previous);
        if(old!=null && new Version(old.version)>new Version(p.release.version))
            throw new IOException("The installed version is newer than the published release.");
        if(p.release.dbLayout==1 || (old!=null && old.dbLayout>p.release.dbLayout))
            throw new IOException("This installation requires a release with db archives.");
        if(old!=null && old.steamAppId==41700 && p.release.steamAppId!=41700)
            throw new IOException("No compatible update is available for the Steam version yet.");
        if(p.release.resourceFeed==1) AddResources(p,old);
        var changes=new List<Change>();
        var paths=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        int i=0;
        foreach(var f in p.release.files) {
            if(i++%20==0) Status("Проверка файлов   "+i+" / "+p.release.files.Length);
            paths.Add(f.path);
            if(f.pack=="resources" && BaseFiles.ContainsKey(f.path) && old!=null &&
               old.files.Any(prev=>prev.path==f.path && prev.sha256==f.sha256)) {
                var file=new FileInfo(Game(f.path));
                if(file.Exists && file.Length==f.size) continue;
            }
            string before=Digest(Game(f.path));
            if(before!=f.sha256) changes.Add(new Change{path=f.path,before=before,after=f.sha256,size=f.size});
        }
        if(old!=null) foreach(var f in old.files) {
            if(paths.Contains(f.path)) continue;
            if(BaseFiles.ContainsKey(f.path))
                throw new InvalidDataException("The release is missing the updated base archive: "+f.path);
            string hash=Digest(Game(f.path));
            if(hash==null) continue;
            if(hash==f.sha256) changes.Add(new Change{path=f.path,before=hash});
            else p.preserved++;
        }
        foreach(var a in p.release.archives??new Archive[0]) {
            Status("Проверка архива   "+a.path);
            string hash=Digest(Resolve(a.path));
            if(a.clean.Contains(hash) || a.Supported().Any(v=>v.after==hash)) continue;
            var variant=a.Supported().FirstOrDefault(v=>v.before==hash);
            if(variant==null) { p.skippedArchives++; continue; }
            changes.Add(new Change{path=a.path,before=hash,after=variant.after});
        }
        p.changes=changes.ToArray();
        var needed=new HashSet<string>(changes.Where(c=>c.after!=null).Select(c=>c.path));
        foreach(var group in p.release.files.Where(f=>needed.Contains(f.path)).GroupBy(f=>f.pack)) {
            long bytes=group.Sum(f=>(long)f.size);
            if(group.Key=="resources") { p.Transfer+=bytes+28L*group.Count(); continue; }
            if(p.release.dbLayout!=0 || group.Key.StartsWith("runtime-") || bytes>=p.release.packs[group.Key] || group.Count()>40) {
                p.bundles.Add(group.Key);
                p.Transfer+=p.release.packs[group.Key];
            } else p.Transfer+=bytes;
        }
        return p;
    }
    IDisposable Lock() {
        foreach(var process in Process.GetProcesses()) using(process) {
            string name;
            try { name=process.ProcessName; } catch(InvalidOperationException) { continue; }
            if(name.StartsWith("NomadsDX",StringComparison.OrdinalIgnoreCase)
               || name.StartsWith("AnomalyDX",StringComparison.OrdinalIgnoreCase)
               || name=="VerifiedDX11") throw new IOException("Close the game first.");
        }
        Directory.CreateDirectory(Resolve(State));
        return new FileStream(Local("lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None);
    }
    static void Expect(string path,string hash) {
        if(Digest(path)!=hash) throw new IOException("File changed: "+path);
    }
    void Stage(Entry f,string commit,string dest) {
        if(Digest(dest)==f.sha256) return;
        string url=Site+commit+"/"+String.Join("/",f.source.Split('/').Select(Uri.EscapeDataString));
        Save(f,Fetch(url,f.size),dest);
    }
    void Save(Entry f,byte[] data,string dest) {
        if(data.Length!=f.size || Hash(new MemoryStream(data))!=f.sha256) throw new InvalidDataException("SHA-256 mismatch for "+f.path);
        Directory.CreateDirectory(Path.GetDirectoryName(dest));
        string tmp=Local(Guid.NewGuid().ToString("N"));
        try { File.WriteAllBytes(tmp,data); Replace(tmp,dest); } finally { File.Delete(tmp); }
    }
    internal void StagePack(Plan plan,string name) {
        var m=plan.release;
        var needed=new HashSet<string>(plan.changes.Where(c=>c.after!=null).Select(c=>c.path));
        var list=m.files.Where(f=>f.pack==name && needed.Contains(f.path) && Digest(Local("cache/"+f.path))!=f.sha256).ToList();
        if(list.Count==0) return;
        var url=Releases+"download/client-"+m.version+"/"+name;
        byte[] data=Fetch(url,m.packs[name]);
        if(data.Length!=m.packs[name]) throw new InvalidDataException(name);
        using(var zip=new ZipArchive(new MemoryStream(data),ZipArchiveMode.Read)) {
            foreach(var f in list) {
                var entry=zip.GetEntry(f.path);
                if(entry==null || entry.Length!=f.size) throw new InvalidDataException(f.path);
                using(var stream=entry.Open())
                using(var reader=new BinaryReader(stream)) {
                    var bytes=reader.ReadBytes(f.size);
                    if(stream.ReadByte()!=-1) throw new InvalidDataException(f.path);
                    Save(f,bytes,Local("cache/"+f.path));
                }
            }
        }
    }
    void StageArchive(Plan plan,Change change) {
        var archive=plan.release.archives.Single(a=>a.path==change.path);
        string path=Managed(change), dest=Local("cache/"+change.path);
        Expect(path,change.before);
        if(Digest(dest)==change.after) return;
        Directory.CreateDirectory(Path.GetDirectoryName(dest));
        string tmp=Local(Guid.NewGuid().ToString("N"));
        try {
            archive.Rebuild(path,tmp,archive.Supported().Single(v=>v.before==change.before));
            Expect(tmp,change.after);
            Replace(tmp,dest);
        } finally { File.Delete(tmp); }
    }
    public void Apply(Plan plan) {
        using(Lock()) {
            if(Pending || Read(Local("installed.json"))!=plan.previous) throw new IOException("Check for updates again.");
            string id=Guid.NewGuid().ToString("N");
            var files=plan.release.files.ToDictionary(f=>f.path);
            var journal=new Journal{format=2,changes=plan.changes,previous=plan.previous,priorLast=Read(Local("last"))};
            int index=0;
            foreach(var name in plan.bundles) {
                Status("Загрузка   "+(++index)+" / "+plan.bundles.Count+"   "+name);
                StagePack(plan,name);
            }
            int n=0;
            foreach(var c in plan.changes) {
                Status("Подготовка   "+(++n)+" / "+plan.changes.Length+"   "+Path.GetFileName(c.path));
                if(Archive.IsArchive(c.path) && (plan.release.archives??new Archive[0]).Any(a=>a.path==c.path)) StageArchive(plan,c);
                else if(c.after!=null && files[c.path].pack=="resources") {
                    string dest=Local("cache/"+c.path);
                    if(Digest(dest)!=c.after) {
                        Status("Загрузка   "+n+" / "+plan.changes.Length+"   "+Path.GetFileName(c.path));
                        var rule=new BaseRule {path=c.path,size=c.size,sha256=c.after};
                        Save(files[c.path],Resource(rule,Progress),dest);
                    }
                }
                else if(c.after!=null && !plan.bundles.Contains(files[c.path].pack)) Stage(files[c.path],plan.release.commit,Local("cache/"+c.path));
            }
            foreach(var c in plan.changes) {
                string path=Managed(c);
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
                    string path=Managed(c);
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
        if(!Regex.IsMatch(id??"",@"\A[0-9a-f]{32}\z")) throw new IOException("No backup is available for rollback.");
        var j=codec.Deserialize<Journal>(File.ReadAllText(Local(id+"/journal.json")));
        if(j.format==0) foreach(var c in j.changes) c.path="gamedata/"+c.path;
        if(j.previous!=null) Parse(j.previous);
        foreach(var c in j.changes) {
            string path=Managed(c);
            if(Digest(path)==c.before) continue;
            Expect(path,c.after);
            if(c.before!=null) Expect(Local(id+"/old/"+c.path),c.before);
        }
        Write(Local("pending"),id);
        foreach(var c in j.changes.Reverse()) {
            string path=Managed(c);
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
