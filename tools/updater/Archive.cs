using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace AnomalyZone {
public class Variant { public string before, after; public string[] remove; }
public class Archive {
    public string path;
    public string[] remove, clean;
    public Variant[] variants, incremental;
    public IEnumerable<Variant> Supported() { return variants.Concat(incremental ?? new Variant[0]); }

    public static bool IsArchive(string path) {
        return Regex.IsMatch(path??"",@"\Adb/(sounds|textures|meshes|levels)/[a-zA-Z0-9_-]+\.db[0-9]+\z");
    }
    static bool Hash(string s) { return Regex.IsMatch(s??"", @"\A[a-f0-9]{64}\z"); }
    public void Validate() {
        if(!IsArchive(path) || remove==null || remove.Length==0 ||
           remove.Any(n=>String.IsNullOrEmpty(n) || n.Contains("..") || n.Contains("\\") || n.EndsWith("/")) ||
           variants==null || variants.Length==0 || Supported().Any(v=>v==null || !Hash(v.before) || !Hash(v.after) || v.before==v.after ||
               (v.remove!=null && (v.remove.Length==0 || v.remove.Except(remove).Any()))) ||
           Supported().Select(v=>v.before).Distinct().Count()!=Supported().Count() || clean==null || !clean.All(Hash))
            throw new InvalidDataException("Invalid archive rule: "+path);
    }

    // X-Ray chunks: optional metadata, payload, final directory. Never extract paths to disk.
    public void Rebuild(string source,string dest,Variant variant=null) {
        using(var input=new BinaryReader(File.OpenRead(source)))
        using(var output=new BinaryWriter(new FileStream(dest,FileMode.CreateNew,FileAccess.Write))) {
            var file=input.BaseStream;
            uint kind=input.ReadUInt32();
            if(kind==666) {
                int bytes=input.ReadInt32();
                if(bytes<0 || bytes>1048576) throw new InvalidDataException(path);
                output.Write(kind); output.Write(bytes); output.Write(input.ReadBytes(bytes));
                kind=input.ReadUInt32();
            }
            if(kind!=0) throw new InvalidDataException(path);
            long length=input.ReadUInt32(), start=file.Position, end=start+length;
            if(end>file.Length-8) throw new InvalidDataException(path);
            file.Position=end;
            uint id=input.ReadUInt32();
            int size=input.ReadInt32();
            if((id!=1 && id!=0x80000001) || size<0 || size>33554432 || file.Length-file.Position!=size)
                throw new InvalidDataException(path);
            byte[] table=input.ReadBytes(size);
            if(id!=1) table=new Lzhuf().Decode(table);
            var missing=new HashSet<string>(variant!=null && variant.remove!=null ? variant.remove : remove,StringComparer.OrdinalIgnoreCase);
            var selected=new HashSet<string>(missing, StringComparer.OrdinalIgnoreCase);
            var blocks=new SortedDictionary<uint,uint>();
            var records=new List<int>();
            for(int i=0;i<table.Length;) {
                if(table.Length-i<18) throw new InvalidDataException(path);
                int next=i+BitConverter.ToUInt16(table,i)+2;
                if(next<i+18 || next>table.Length) throw new InvalidDataException(path);
                string name=Encoding.GetEncoding(1251).GetString(table,i+14,next-i-18).Replace('\\','/');
                if(selected.Contains(name)) missing.Remove(name);
                else {
                    uint count=BitConverter.ToUInt32(table,i+6), offset=BitConverter.ToUInt32(table,next-4);
                    records.Add(i);
                    if(count!=0) {
                        uint prior;
                        if(offset<start || (long)offset+count>end || (blocks.TryGetValue(offset,out prior) && prior!=count))
                            throw new InvalidDataException(path);
                        blocks[offset]=count;
                    } else if(offset!=0 && (offset<start || offset>end)) throw new InvalidDataException(path+" invalid empty block");
                }
                i=next;
            }
            if(missing.Count!=0 || blocks.Count==0) throw new InvalidDataException(path+" missing "+missing.Count+" blocks "+blocks.Count);
            // Several names may share one payload. Keep each referenced block once.
            output.Write(0); output.Write(checked((uint)blocks.Values.Sum(v=>(long)v)));
            var offsets=new Dictionary<uint,uint>{{0,0}};
            var buffer=new byte[131072];
            long last=start;
            foreach(var pair in blocks) {
                if(pair.Key<last) throw new InvalidDataException(path);
                offsets.Add(pair.Key,checked((uint)output.BaseStream.Position));
                file.Position=pair.Key;
                for(long left=pair.Value;left>0;) {
                    int n=file.Read(buffer,0,(int)Math.Min(left,buffer.Length));
                    if(n==0) throw new EndOfStreamException();
                    output.Write(buffer,0,n);
                    left-=n;
                }
                last=file.Position;
            }
            // LocatorAPI::open_chunk supports a plain index (chunk 1).
            output.Write(1); output.Write(records.Sum(i=>BitConverter.ToUInt16(table,i)+2));
            foreach(int i in records) {
                int len=BitConverter.ToUInt16(table,i)-2;
                output.Write(table,i,len);
                output.Write(BitConverter.ToUInt32(table,i+6)==0 ? 0u : offsets[BitConverter.ToUInt32(table,i+len)]);
            }
        }
    }
}

// Managed reader for src/xrCore/LzHuf.cpp. Only the directory is compressed here.
sealed class Lzhuf {
    const int Symbols=314, Nodes=2*Symbols-1, Root=Nodes-1;
    readonly int[] freq=new int[Nodes], child=new int[Nodes], parent=new int[Nodes+Symbols];
    byte[] data;
    int bit=32;
    int Bits(int n) {
        if(bit+n>data.Length*8) throw new InvalidDataException("Short LZHUF stream");
        int v=0;
        while(n-->0) { v=v*2+((data[bit/8]>>(7-bit%8))&1); bit++; }
        return v;
    }
    void Link(int node,int value) {
        child[node]=value;
        parent[value]=node;
        if(value<Nodes) parent[value+1]=node;
    }
    void Build() {
        int leaves=0;
        for(int i=0;i<Nodes;i++) if(child[i]>=Nodes) {
            freq[leaves]=(freq[i]+1)/2;
            child[leaves++]=child[i];
        }
        for(int j=Symbols;j<Nodes;j++) {
            int i=2*(j-Symbols), f=freq[i]+freq[i+1], k=j;
            while(k>0 && freq[k-1]>f) {
                freq[k]=freq[k-1]; child[k]=child[k-1]; k--;
            }
            freq[k]=f; child[k]=i;
        }
        for(int i=0;i<Nodes;i++) Link(i,child[i]);
    }
    int Symbol() {
        int leaf=child[Root];
        while(leaf<Nodes) leaf=child[leaf+Bits(1)];
        if(freq[Root]==0x4000) Build();
        int node=parent[leaf];
        while(true) {
            int f=++freq[node], k=node;
            while(k<Root && freq[k+1]<f) k++;
            if(k!=node) {
                freq[node]=freq[k]; freq[k]=f;
                int tmp=child[node]; Link(node,child[k]); Link(k,tmp);
            }
            if(k==Root) break;
            node=parent[k];
        }
        return leaf-Nodes;
    }
    int Distance() {
        // Canonical prefix lengths for the upper six distance bits.
        int code=Bits(3), high=0;
        foreach(int count in Counts) {
            if(code<count) return (high+code)*64+Bits(6)+1;
            high+=count; code=(code-count)*2+Bits(1);
        }
        throw new InvalidDataException();
    }
    static readonly int[] Counts={1,3,8,12,24,16};
    public byte[] Decode(byte[] input) {
        data=input;
        if(input.Length<4) throw new InvalidDataException();
        int len=BitConverter.ToInt32(data,0);
        if(len<=0 || len>33554432) throw new InvalidDataException();
        var result=new byte[len];
        for(int i=0;i<Symbols;i++) { freq[i]=1; child[i]=Nodes+i; }
        Build();
        for(int pos=0;pos<len;) {
            int s=Symbol();
            if(s<256) result[pos++]=(byte)s;
            else {
                int from=pos-Distance(), n=s-253;
                if(n>len-pos) throw new InvalidDataException();
                for(int j=0;j<n;j++,from++) result[pos++]=from<0?(byte)32:result[from];
            }
        }
        return result;
    }
}
}
