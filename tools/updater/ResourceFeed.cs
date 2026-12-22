using System;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;

namespace AnomalyZone {
internal static class ResourceFeed {
    internal const string Url="https://github.com/ZemMezzer/anomaly-zone-releases/releases/download/base-v1/";
    static readonly Assembly App=Assembly.GetExecutingAssembly();
    internal static bool Available { get { return App.GetManifestResourceInfo("base.key")!=null; } }

    // Windows CNG provides AES-GCM on .NET Framework. Format: nonce (12), tag (16), ciphertext.
    [StructLayout(LayoutKind.Sequential)]
    struct AuthInfo {
        internal int size,version;
        internal IntPtr nonce;
        internal int nonceSize;
        internal IntPtr aad;
        internal int aadSize;
        internal IntPtr tag;
        internal int tagSize;
        internal IntPtr mac;
        internal int macSize,aadUsed;
        internal long dataUsed;
        internal int flags;
    }
    [DllImport("bcrypt.dll",CharSet=CharSet.Unicode)]
    static extern int BCryptOpenAlgorithmProvider(out IntPtr alg,string name,string provider,int flags);
    [DllImport("bcrypt.dll",CharSet=CharSet.Unicode)]
    static extern int BCryptSetProperty(IntPtr alg,string property,string value,int bytes,int flags);
    [DllImport("bcrypt.dll")]
    static extern int BCryptGenerateSymmetricKey(IntPtr alg,out IntPtr handle,IntPtr obj,int length,byte[] key,int size,int flags);
    [DllImport("bcrypt.dll")]
    static extern int BCryptDecrypt(IntPtr key,IntPtr input,int count,ref AuthInfo info,IntPtr iv,int ivSize,
        [Out] byte[] output,int size,out int written,int flags);
    [DllImport("bcrypt.dll")] static extern int BCryptDestroyKey(IntPtr handle);
    [DllImport("bcrypt.dll")] static extern int BCryptCloseAlgorithmProvider(IntPtr alg,int flags);
    static void Validate(int result) {
        if(result!=0) throw new InvalidDataException("Не удалось проверить зашифрованные ресурсы.");
    }
    internal static byte[] Open(byte[] key,byte[] packet,BaseRule rule) {
        if(key.Length!=32 || packet.LongLength!=rule.size+28) throw new InvalidDataException(rule.path);
        var pin=GCHandle.Alloc(packet,GCHandleType.Pinned);
        IntPtr alg=IntPtr.Zero,handle=IntPtr.Zero;
        try {
            Validate(BCryptOpenAlgorithmProvider(out alg,"AES",null,0));
            const string mode="ChainingModeGCM";
            Validate(BCryptSetProperty(alg,"ChainingMode",mode,(mode.Length+1)*2,0));
            Validate(BCryptGenerateSymmetricKey(alg,out handle,IntPtr.Zero,0,key,key.Length,0));
            var ptr=pin.AddrOfPinnedObject();
            var info=new AuthInfo {size=Marshal.SizeOf(typeof(AuthInfo)),version=1,nonce=ptr,nonceSize=12,
                tag=IntPtr.Add(ptr,12),tagSize=16};
            byte[] data=new byte[packet.Length-28];
            int written;
            Validate(BCryptDecrypt(handle,IntPtr.Add(ptr,28),data.Length,ref info,IntPtr.Zero,0,data,data.Length,out written,0));
            if(written!=data.Length || Install.Digest(new MemoryStream(data))!=rule.sha256)
                throw new InvalidDataException("Ошибка SHA-256 в "+rule.path);
            return data;
        } finally {
            if(handle!=IntPtr.Zero) BCryptDestroyKey(handle);
            if(alg!=IntPtr.Zero) BCryptCloseAlgorithmProvider(alg,0);
            pin.Free();
        }
    }
    internal const string Releases="https://github.com/ZemMezzer/anomaly-zone-releases/releases/";
    internal const string Latest=Releases+"latest/download/resources.json";
    internal sealed class Pointer {
        public int format {get;set;}
        public string version {get;set;}
        public string sha256 {get;set;}
        public int size {get;set;}
    }
    internal static Pointer ReadPointer(byte[] bytes) {
        var p=new JavaScriptSerializer().Deserialize<Pointer>(Encoding.UTF8.GetString(bytes));
        if(p==null || p.format!=1 || p.size<1 || p.size>1048576 ||
           !Regex.IsMatch(p.version??"", @"\A(0|[1-9][0-9]{0,8})(\.(0|[1-9][0-9]{0,8})){2}\z") ||
           !Regex.IsMatch(p.sha256??"", @"\A[0-9a-f]{64}\z")) throw new InvalidDataException("Invalid resource release");
        return p;
    }
    internal static byte[] Fetch(BaseRule rule,Action<int> percent) {
        if(!Available) throw new IOException("Online updater required.");
        byte[] key;
        using(var reader=new BinaryReader(App.GetManifestResourceStream("base.key"))) key=reader.ReadBytes(32);
        try {
            string prefix=Url+Install.Digest(new MemoryStream(key)).Substring(0,16)+"-";
            int size=checked((int)rule.size+28);
            percent(0);
            var packet=Client.DownloadPacket(prefix+rule.sha256+".azg",size,n=>percent((int)(100L*n/size)));
            var data=Open(key,packet,rule);
            percent(100);
            return data;
        } finally { Array.Clear(key,0,key.Length); }
    }
    internal static void FetchSupport(string stage,Action<string> report,Action<int> percent) {
        foreach(var rule in Install.Rules()) {
            if(rule.path.StartsWith("db/")) continue;
            report("Steam   "+Path.GetFileName(rule.path));
            string dest=Path.Combine(stage,rule.path);
            Directory.CreateDirectory(Path.GetDirectoryName(dest));
            using(var file=new FileStream(dest,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
                var bytes=Fetch(rule,percent);
                file.Write(bytes,0,bytes.Length);
            }
        }
    }
}
}
