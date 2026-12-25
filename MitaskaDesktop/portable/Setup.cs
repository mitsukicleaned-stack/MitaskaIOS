using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Diagnostics;
using System.Text;
using System.Text.RegularExpressions;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
using System.Windows.Forms;

class Setup {
    const string Expected = "EXE_DIGEST";
    static string Read(string file) {
        if (file.EndsWith(".json", StringComparison.OrdinalIgnoreCase)) {
            if(new FileInfo(file).Length>8192) throw new InvalidDataException();
            return File.ReadAllText(file);
        }
        using(var z = ZipFile.OpenRead(file)) foreach(var e in z.Entries) {
            if (e.Name=="client.json" && e.Length<=8192)
                using(var reader=new StreamReader(e.Open())) return reader.ReadToEnd();
        }
        throw new InvalidDataException("В архиве нет client.json.");
    }
    static int Fill(byte[] bytes,byte[] marker,byte[] value,bool id) {
        int count=0;
        for(int i=0;i<=bytes.Length-marker.Length;i++) {
            if(bytes[i]!=marker[0]) continue;
            int j=1;
            while(j<marker.Length && bytes[i+j]==marker[j])j++;
            if(j!=marker.Length)continue;
            if(id && (i<1 || bytes[i-1]!=0xba || bytes[i+4]!=0x48 || bytes[i+5]!=0x8d))
                throw new InvalidDataException("Unexpected API slot at "+i);
            Array.Copy(value,0,bytes,i,value.Length);count++;i+=marker.Length-1;
        }
        return count;
    }
    [STAThread]
    static int Main(string[] args) {
        bool test=args.Length==1 && args[0]=="--self-test";
        try {
            string dir=AppDomain.CurrentDomain.BaseDirectory, dest=Path.Combine(dir,"Mitaska.exe");
            if(!test && File.Exists(dest)) {
                MessageBox.Show("Клиент уже создан. Откройте Mitaska.exe.");return 0;
            }
            string file=Path.Combine(dir,"client.json");
            if(!File.Exists(file)) {
                if(test)throw new FileNotFoundException();
                using(var dialog=new OpenFileDialog()) {
                    dialog.Title="Выберите client.json или старый ZIP Mitaska Connect";
                    dialog.Filter="Mitaska|client.json;*.zip";
                    if(dialog.ShowDialog()!=DialogResult.OK)return 0;
                    file=dialog.FileName;
                }
            }
            var config=new JavaScriptSerializer().Deserialize<Dictionary<string,object>>(Read(file));
            string hash=Convert.ToString(config["hash"]);
            int id=Convert.ToInt32(config["id"]);
            if(id<1 || !Regex.IsMatch(hash,@"\A[0-9a-fA-F]{32}\z"))throw new InvalidDataException();
            byte[] bytes=File.ReadAllBytes(Path.Combine(dir,"Mitaska.bin"));
            using(var sha=SHA256.Create()) {
                if(BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","")!=Expected)
                    throw new InvalidDataException("Неверная контрольная сумма.");
            }
            int ids=Fill(bytes,BitConverter.GetBytes(100000001),BitConverter.GetBytes(id),true);
            int hashes=Fill(bytes,Encoding.ASCII.GetBytes("aaaaaaaa00000000bbbbbbbb00000000"),Encoding.ASCII.GetBytes(hash),false);
            if(test) Console.WriteLine("API slots {0}, hash slots {1}",ids,hashes);
            if(ids!=4 || hashes!=1)throw new InvalidDataException("Неизвестная версия.");
            using(var f=new FileStream(dest,FileMode.CreateNew,FileAccess.Write)) f.Write(bytes,0,bytes.Length);
            if(!test)Process.Start(dest);
            return 0;
        } catch(Exception ex) {
            if(test) Console.Error.WriteLine(ex.ToString());
            else MessageBox.Show("Ошибка подготовки. Распакуйте весь архив в новую папку с правом записи и выберите исходный client.json. "+ex.GetType().Name);
            return 1;
        }
    }
}