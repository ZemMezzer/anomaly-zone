using System;
using System.IO.Compression;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Web.Script.Serialization;

namespace AnomalyZone {
internal sealed class BaseRule {
    public string path { get;set; }
    public string sha256 { get;set; }
    public long size { get;set; }
}
internal static class Install {
    internal const string ArchiveName="AnomalyZone-Base-1.zip";
    const string SteamHash="e6d9bafb9a41e42fba7b21553db49f8719027af3f0deb23ff86cfc44d60e776d";
    internal static string Digest(Stream stream) {
        using(var h=SHA256.Create()) return BitConverter.ToString(h.ComputeHash(stream)).Replace("-","").ToLowerInvariant();
    }
    internal static BaseRule[] Rules(string resource="base.json") {
        using(var reader=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream(resource)))
            return new JavaScriptSerializer().Deserialize<BaseRule[]>(reader.ReadToEnd());
    }
    internal static void ExtractBase(string source,string stage,Action<string> status) {
        var rules=Rules().ToDictionary(r=>r.path,StringComparer.Ordinal);
        using(var input=File.OpenRead(source))
        using(var zip=new ZipArchive(input,ZipArchiveMode.Read)) {
            if(zip.Entries.Count!=rules.Count) throw new InvalidDataException("Неверный состав "+ArchiveName);
            var seen=new HashSet<string>(StringComparer.Ordinal);
            foreach(var entry in zip.Entries) {
                BaseRule rule;
                if(!rules.TryGetValue(entry.FullName,out rule) || !seen.Add(entry.FullName) || entry.Length!=rule.size)
                    throw new InvalidDataException("Неверный состав "+ArchiveName+". Выберите проверенную базу Anomaly Zone.");
            }
            var buffer=new byte[1024*1024];
            int n=0;
            foreach(var entry in zip.Entries) {
                var rule=rules[entry.FullName];
                status("Распаковка и проверка   "+(++n)+" / "+rules.Count+"   "+Path.GetFileName(rule.path));
                var dest=Path.Combine(stage,rule.path);
                Directory.CreateDirectory(Path.GetDirectoryName(dest));
                using(var hash=new SHA256Cng())
                using(var data=entry.Open())
                using(var output=new FileStream(dest,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
                    long left=rule.size;
                    int count;
                    while((count=data.Read(buffer,0,buffer.Length))>0) {
                        left-=count;
                        if(left<0) throw new InvalidDataException(rule.path);
                        hash.TransformBlock(buffer,0,count,null,0);
                        output.Write(buffer,0,count);
                    }
                    hash.TransformFinalBlock(buffer,0,0);
                    if(left!=0 || BitConverter.ToString(hash.Hash).Replace("-","").ToLowerInvariant()!=rule.sha256)
                        throw new InvalidDataException("Ошибка SHA-256 в "+rule.path+". Проверьте архив базы.");
                }
            }
        }
    }
    internal static void Prepare(string stage) {
        foreach(var name in new[]{"zone_configs.db0","zone_scripts.db0"})
            if(!File.Exists(Path.Combine(stage,"db","configs",name)))
                throw new InvalidDataException("Отсутствует обязательный архив "+name);
        foreach(string dir in new[]{"logs","savedgames","screenshots","shaders_cache"})
            Directory.CreateDirectory(Path.Combine(stage,"appdata",dir));
    }


    // Only load the pinned Steam redistributable from the verified runtime pack.
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern IntPtr LoadLibraryEx(string path,IntPtr file,uint flags);
    [DllImport("kernel32.dll",CharSet=CharSet.Ansi,ExactSpelling=true)]
    static extern IntPtr GetProcAddress(IntPtr module,string symbol);
    [DllImport("kernel32.dll")] static extern bool FreeLibrary(IntPtr module);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int Init(IntPtr error);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void Shutdown();
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate IntPtr Api();
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate uint AppId(IntPtr self);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate byte Check(IntPtr self,uint id);
    static T Bind<T>(IntPtr mod,string key) where T:class {
        var addr=GetProcAddress(mod,"SteamAPI_"+key);
        if(addr==IntPtr.Zero)throw new IOException("Steam API: "+key);
        return (T)(object)Marshal.GetDelegateForFunctionPointer(addr,typeof(T));
    }
    static void CheckSteam(string dll) {
        if(Environment.GetEnvironmentVariable("SteamAppId")!="41700")
            throw new IOException("Начните установку через «Зов Припяти» в Steam.");
        using(var file=File.OpenRead(dll)) {
            if(Digest(file)!=SteamHash) throw new InvalidDataException("Неверная версия Steam API.");
            var mod=LoadLibraryEx(dll,IntPtr.Zero,0x900);
            if(mod==IntPtr.Zero) throw new IOException("Не удалось загрузить Steam API.");
            try {
                var shutdown=Bind<Shutdown>(mod,"Shutdown");
                var error=Marshal.AllocHGlobal(1024);
                try {
                    if(Bind<Init>(mod,"InitFlat")(error)!=0) throw new IOException("Не удалось подключиться к Steam.");
                } finally {Marshal.FreeHGlobal(error);}
                try {
                    var apps=Bind<Api>(mod,"SteamApps_v009")();
                    var utils=Bind<Api>(mod,"SteamUtils_v011")();
                    if(apps==IntPtr.Zero || utils==IntPtr.Zero || Bind<AppId>(mod,"ISteamUtils_GetAppID")(utils)!=41700
                       || Bind<Check>(mod,"ISteamApps_BIsSubscribedApp")(apps,41700)==0
                       || Bind<Check>(mod,"ISteamApps_BIsAppInstalled")(apps,41700)==0)
                        throw new IOException("Установите лицензионный «Зов Припяти» через Steam.");
                } finally { shutdown(); }
            } finally {FreeLibrary(mod);}
        }
    }
    internal static void VerifyLicense(Client client,Plan plan,string stage) {
        if(plan.release.dbLayout!=2 || plan.release.steamAppId!=41700 || plan.release.files.Any(f=>f.path=="bin/steam_appid.txt"))
            throw new IOException("Для версии «Зов Припяти» пока нет совместимого релиза.");
        var steam=plan.release.files.Single(f=>f.path=="bin/steam_api64.dll");
        if(steam.sha256!=SteamHash) throw new IOException("Обновите установщик Steam.");
        client.StagePack(plan,steam.pack);
        CheckSteam(Path.Combine(stage,".anomaly-zone/cache/bin/steam_api64.dll"));
    }
}
}
