using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Web.Script.Serialization;

namespace Nomads {
internal sealed class BaseRule {
    public string path { get;set; }
    public string sha256 { get;set; }
    public long size { get;set; }
}
internal static class Install {

    const string SteamHash="e6d9bafb9a41e42fba7b21553db49f8719027af3f0deb23ff86cfc44d60e776d";
    internal static string Digest(Stream stream) {
        using(var h=SHA256.Create()) return BitConverter.ToString(h.ComputeHash(stream)).Replace("-","").ToLowerInvariant();
    }
    internal static BaseRule[] Rules(string resource="base.json") {
        using(var reader=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream(resource)))
            return new JavaScriptSerializer().Deserialize<BaseRule[]>(reader.ReadToEnd());
    }
    internal static void Prepare(string stage) {
        foreach(var name in new[]{"zone_configs.db0","zone_scripts.db0"})
            if(!File.Exists(Path.Combine(stage,"db","configs",name)))
                throw new InvalidDataException("Missing required archive: "+name);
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
            throw new IOException("Start installation through Call of Pripyat in Steam.");
        using(var file=File.OpenRead(dll)) {
            if(Digest(file)!=SteamHash) throw new InvalidDataException("Incorrect Steam API version.");
            var mod=LoadLibraryEx(dll,IntPtr.Zero,0x900);
            if(mod==IntPtr.Zero) throw new IOException("Could not load the Steam API.");
            try {
                var shutdown=Bind<Shutdown>(mod,"Shutdown");
                var error=Marshal.AllocHGlobal(1024);
                try {
                    if(Bind<Init>(mod,"InitFlat")(error)!=0) throw new IOException("Could not connect to Steam.");
                } finally {Marshal.FreeHGlobal(error);}
                try {
                    var apps=Bind<Api>(mod,"SteamApps_v009")();
                    var utils=Bind<Api>(mod,"SteamUtils_v011")();
                    if(apps==IntPtr.Zero || utils==IntPtr.Zero || Bind<AppId>(mod,"ISteamUtils_GetAppID")(utils)!=41700
                       || Bind<Check>(mod,"ISteamApps_BIsSubscribedApp")(apps,41700)==0
                       || Bind<Check>(mod,"ISteamApps_BIsAppInstalled")(apps,41700)==0)
                        throw new IOException("Install a licensed copy of Call of Pripyat through Steam.");
                } finally { shutdown(); }
            } finally {FreeLibrary(mod);}
        }
    }
    internal static void VerifyLicense(Client client,Plan plan,string stage) {
        if(plan.release.dbLayout!=2 || plan.release.steamAppId!=41700 || plan.release.files.Any(f=>f.path=="bin/steam_appid.txt"))
            throw new IOException("No compatible release is available for Call of Pripyat yet.");
        var steam=plan.release.files.Single(f=>f.path=="bin/steam_api64.dll");
        if(steam.sha256!=SteamHash) throw new IOException("Update the Nomads installer for Steam.");
        client.StagePack(plan,steam.pack);
        CheckSteam(Path.Combine(stage,".anomaly-zone/cache/bin/steam_api64.dll"));
    }
}
}
