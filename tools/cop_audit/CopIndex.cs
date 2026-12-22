using System;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

// Build together with tools/updater/Archive.cs. Read only the X-Ray directory.
namespace AnomalyZone {
    static class CopIndex {
        static void Scan(string file) {
            using (var reader = new BinaryReader(File.OpenRead(file))) {
                var stream = reader.BaseStream;
                if (reader.ReadUInt32() != 666) throw new InvalidDataException("Missing metadata");
                int length = reader.ReadInt32();
                if (length < 0 || length > 1048576) throw new InvalidDataException("Bad header");
                var header = Encoding.ASCII.GetString(reader.ReadBytes(length));
                string mount = Regex.Match(header, @"(?im)^\s*entry_point\s*=\s*([^\r\n;]+)").Groups[1].Value
                    .Trim().Trim('"').Replace('\\','/').TrimEnd('/').ToLowerInvariant();
                if (mount != "$fs_root$/gamedata" && mount != "gamedata")
                    throw new InvalidDataException("Unsupported mount: " + mount);
                if (reader.ReadUInt32() != 0) throw new InvalidDataException("Missing data chunk");
                uint bytes = reader.ReadUInt32();
                long start = stream.Position, end = start + bytes;
                if (end > stream.Length - 8) throw new InvalidDataException("Truncated payload");
                stream.Position = end;
                uint id = reader.ReadUInt32();
                int size = reader.ReadInt32();
                if ((id != 1 && id != 0x80000001) || size < 0 || size > 33554432 || stream.Length - stream.Position != size)
                    throw new InvalidDataException("Bad directory");
                byte[] data = reader.ReadBytes(size);
                if (id != 1) data = new Lzhuf().Decode(data);
                var encoding = Encoding.GetEncoding(1251);
                for (int i = 0; i < data.Length;) {
                    if (data.Length - i < 18) throw new InvalidDataException("Truncated entry");
                    int next = i + 2 + BitConverter.ToUInt16(data, i);
                    if (next <= i + 18 || next > data.Length) throw new InvalidDataException("Bad record length");
                    string name = encoding.GetString(data, i + 14, next - i - 18).Replace('\\','/');
                    uint real = BitConverter.ToUInt32(data, i + 2), packed = BitConverter.ToUInt32(data, i + 6);
                    uint offset = BitConverter.ToUInt32(data, next - 4);
                    if (packed != 0 && (offset < start || (long)offset + packed > end))
                        throw new InvalidDataException("Bad offset: " + name);
                    if (!name.EndsWith("/")) {
                        if (Regex.IsMatch(name, @"[\t\r\n\0]")) throw new InvalidDataException("Invalid filename");
                        Console.WriteLine("{0}\t{1}\t{2}\t{3}\t{4}", name, real, packed, offset, BitConverter.ToUInt32(data, i + 10));
                    }
                    i = next;
                }
            }
        }
        static void Main(string[] files) {
            if (files.Length == 4 && files[0] == "--rebuild") {
                var archive = new Archive { path = files[1], remove = File.ReadAllLines(files[3]) };
                archive.Rebuild(files[1], files[2]);
                return;
            }
            Console.OutputEncoding = new UTF8Encoding(false);
            foreach (var file in files) {
                Console.WriteLine("@" + file);
                Scan(file);
            }
        }
    }
}
