using System;
using System.Collections.Generic;
using System.IO;
using System.Diagnostics;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

// Shared by Setup and the out-of-process updater. Never enumerate the target
// to infer ownership. Unlisted files are not part of the transaction.
internal static class InstallTree {
    internal const string Index=".cinesync-install";
    internal const string Task=@"Local\CineSync.FixedInstall";
    // The program, and its name up to 1.5.1. An older copy is upgraded where it is: its files
    // are on its own list, so the ones with the old name go away with the update.
    internal const string Exe="MnC.exe",Old="CineSync.exe";
    internal static bool Holds(string root){return File.Exists(Path.Combine(root,"app",Exe))||File.Exists(Path.Combine(root,"app",Old));}
    internal static string Name(string root){
        return !File.Exists(Path.Combine(root,"app",Exe))&&File.Exists(Path.Combine(root,"app",Old))?Old:Exe;
    }
    internal static readonly StringComparer Fold=StringComparer.OrdinalIgnoreCase;
    internal static string Hash(string path) {
        using(var input=File.OpenRead(path))
        using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(input)).Replace("-","").ToLowerInvariant();
    }
    internal static void Check(string path) {
        for(var p=Path.GetFullPath(path);p!=null;p=Path.GetDirectoryName(p)){
            try { if((File.GetAttributes(p)&FileAttributes.ReparsePoint)!=0)throw new IOException("拒绝链接目录或文件"); }
            catch(FileNotFoundException){}catch(DirectoryNotFoundException){}
        }
    }
    internal static string At(string root,string name) {
        if(name.Contains(":")||name.Contains("\\")||name.StartsWith("/")||name.IndexOfAny(Path.GetInvalidPathChars())>=0)
            throw new IOException("无效路径");
        foreach(var p in name.Split('/'))if(p.Length==0||p.EndsWith(".")||p.EndsWith(" ")||p.IndexOfAny(Path.GetInvalidFileNameChars())>=0)
            throw new IOException("文件名不合法");
        var path=Path.GetFullPath(Path.Combine(root,name));
        if(!path.StartsWith(root+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))throw new IOException("路径越界");
        Check(path);return path;
    }
    internal static void Managed(string name){
        if(name==Index||Fold.Equals(name,Exe)||Fold.Equals(name,Old))return;
        if(name.StartsWith("app/addon/",StringComparison.OrdinalIgnoreCase)||name.StartsWith("app/worker/",StringComparison.OrdinalIgnoreCase)||
           (name.StartsWith("app/addons/",StringComparison.OrdinalIgnoreCase)&&!Fold.Equals(name,"app/addons/library.csaddon")))
            throw new IOException("非标准组件路径");
        foreach(var dir in new[]{"app/","docs/","extension/"})
            if(name.StartsWith(dir,StringComparison.OrdinalIgnoreCase))return;
        throw new IOException("文件不属于安装组件");
    }
    internal static Dictionary<string,string> Read(string dir) {
        var result=new Dictionary<string,string>(Fold);
        var lines=File.ReadAllLines(At(dir,Index));
        if(lines.Length<3||lines[0]!="CineSync/1")throw new IOException("安装清单无效");
        for(int i=1;i<lines.Length;i++){
            var v=lines[i].Split('\t');
            if(v.Length!=2||v[0].Length!=64||Fold.Equals(v[1],Index))throw new IOException("安装记录无效");
            Managed(v[1]);At(dir,v[1]);result.Add(v[1],v[0]);
        }
        if(!(result.ContainsKey(Exe)&&result.ContainsKey("app/"+Exe))&&!(result.ContainsKey(Old)&&result.ContainsKey("app/"+Old)))throw new IOException("缺少安装标识");
        return result;
    }
    // Only the exact public v1.3.2 tree may be adopted, never a guessed sibling.
    internal static void Adopt(string dir){
        Check(dir);
        if(!Directory.Exists(dir)||File.Exists(At(dir,Index)))throw new IOException("旧目录状态不符");
        var rows=new List<string>();
        using(var r=new StreamReader(typeof(InstallTree).Assembly.GetManifestResourceStream("legacy-132"))){
            if(r.ReadLine()!="CineSync/1")throw new IOException("缺少旧版清单");
            rows.Add("CineSync/1");
            while(!r.EndOfStream){
                string row=r.ReadLine();
                var pair=row.Split('\t');
                if(pair.Length!=2||Hash(At(dir,pair[1]))!=pair[0])throw new IOException("与标准 1.3.2 不符，保留原目录");
                rows.Add(row);
            }
        }
        var temp=At(dir,".cinesync-"+Guid.NewGuid().ToString("N"));
        File.WriteAllLines(temp,rows,new UTF8Encoding(false));
        File.Move(temp,At(dir,Index));
    }
    internal static void Inventory(string dir) {
        var rows=new List<string>{"CineSync/1"};
        foreach(var file in Directory.GetFiles(dir,"*",SearchOption.AllDirectories))
            rows.Add(Hash(file)+"\t"+file.Substring(dir.Length+1).Replace('\\','/'));
        File.WriteAllLines(At(dir,Index),rows,new UTF8Encoding(false));
    }
    internal static void Recover(string root,string backup) {
        if(!Directory.Exists(backup))return;
        var journal=At(backup,"plan");
        if(!File.Exists(journal)){
            var done=At(backup,"done");
            if(File.Exists(done)&&File.ReadAllText(done)=="ok")File.Delete(done);
            if(Directory.GetFileSystemEntries(backup).Length==0)Directory.Delete(backup);
            if(Directory.Exists(backup))throw new IOException("更新记录损坏，保留备份供人工恢复");
            return;
        }
        var rows=File.ReadAllLines(journal);
        bool committed=File.Exists(At(backup,"done"))&&File.ReadAllText(At(backup,"done"))=="ok";
        Array.Reverse(rows);
        foreach(var row in rows){
            var v=row.Split('\t');
            if(v.Length!=3)throw new IOException("恢复清单损坏");
            Managed(v[2]);string path=At(root,v[2]),old=At(backup,"old/"+v[2]);
            if(File.Exists(old)&&Hash(old)!=v[0])throw new IOException("备份校验失败");
            if(committed){if(File.Exists(old))File.Delete(old);continue;}
            if(!File.Exists(old)&&v[0]!="-")continue;
            if(File.Exists(path)){
                if(Hash(path)!=v[1])throw new IOException("文件已被修改，保留恢复记录");
                File.Delete(path);
            }
            if(File.Exists(old))File.Move(old,path);
        }
        File.Delete(journal);File.Delete(At(backup,"done"));
        // Leave unexpected files alone, including anything added after a crash.
        Prune(backup);
    }
    static void Prune(string dir){
        Check(dir);
        foreach(var sub in Directory.GetDirectories(dir))Prune(sub);
        if(Directory.GetFileSystemEntries(dir).Length==0)Directory.Delete(dir);
    }
    // Deletes what the list names and nothing else. A file that changed or was added stays.
    static void Clear(string stage,Dictionary<string,string> listed){
        foreach(var v in listed){
            var f=At(stage,v.Key);
            if(File.Exists(f)&&Hash(f)==v.Value)File.Delete(f);
        }
        Prune(stage);
    }
    internal static void Apply(string root,string stage,Action verify,bool repair,bool fresh=false){
        Check(root);Check(stage);
        using(var guard=new Mutex(false,Task)){
            try { if(!guard.WaitOne(0))throw new IOException("另一个安装任务正在运行"); }
            catch(AbandonedMutexException){}
            Dictionary<string,string> incoming=null;string index=null;
            try {
                incoming=Read(stage);index=Hash(At(stage,Index));
                foreach(var v in incoming)if(Hash(At(stage,v.Key))!=v.Value)throw new IOException("新文件校验失败");
                if(!Directory.Exists(root)){
                    if(!repair)throw new IOException("原安装不存在");
                    Directory.Move(stage,root);return;
                }
                var backup=At(root,".cinesync-rollback");
                // Keep an existing empty directory and its permissions. Recheck under the lock.
                if(fresh){
                    if(!repair||Directory.GetFileSystemEntries(root).Length!=0)
                        throw new IOException("安装目录已发生变化，请重新选择空目录。");
                }else Recover(root,backup);
                var owned=fresh?new Dictionary<string,string>(Fold):Read(root);
                // A host-only update must not remove an independently managed seed.
                const string seed="app/addons/library.csaddon";
                if(!incoming.ContainsKey(seed))owned.Remove(seed);
                var names=new HashSet<string>(owned.Keys,Fold);names.UnionWith(incoming.Keys);
                incoming.Add(Index,index);
                if(!fresh)owned.Add(Index,Hash(At(root,Index)));
                var list=new List<string>(names);list.Add(Index);
                var changes=new List<string>();
                foreach(string name in list){
                    string path=At(root,name);
                    string before=File.Exists(path)?Hash(path):"-";
                    if(fresh&&before!="-")throw new IOException("安装目录已发生变化，请重新选择空目录。");
                    string next=incoming.ContainsKey(name)?incoming[name]:"-";
                    if(before!="-"&&((!owned.ContainsKey(name)&&before!=next)||(owned.ContainsKey(name)&&before!=owned[name]&&(!repair||next=="-"))))
                        throw new IOException("目标存在非受管文件或被修改，请先检查并修复");
                    if(before!=next)changes.Add(before+"\t"+next+"\t"+name);
                }
                if(Directory.Exists(backup))throw new IOException("恢复目录中有未知文件");
                Directory.CreateDirectory(backup);
                var draft=At(backup,"draft");
                File.WriteAllLines(draft,changes);
                File.Move(draft,At(backup,"plan"));
                if(File.Exists(At(backup,"done")))throw new IOException("事务状态无效");
                try {
                    foreach(string row in changes){
                        var v=row.Split('\t');var path=At(root,v[2]);
                        if(v[0]!="-"){
                            var old=At(backup,"old/"+v[2]);Directory.CreateDirectory(Path.GetDirectoryName(old));
                            File.Move(path,old);
                        }
                        if(v[1]!="-"){
                            Directory.CreateDirectory(Path.GetDirectoryName(path));
                            File.Move(At(stage,v[2]),path);
                        }
                    }
                    foreach(var v in incoming)if(Hash(At(root,v.Key))!=v.Value)throw new IOException("安装后校验失败");
                    if(verify!=null)verify();
                    File.WriteAllText(At(backup,"done"),"ok");
                }finally{Recover(root,backup);}
                Clear(stage,incoming);
            }catch(Exception){
                // The unpacked version is of no more use once the old one is whole again. While a plan
                // is left the recovery is not finished, and everything stays for it.
                try{
                    if(index!=null&&Directory.Exists(stage)&&!File.Exists(At(root,".cinesync-rollback/plan"))){
                        incoming[Index]=index;Clear(stage,incoming);
                    }
                }catch(Exception){}
                throw;
            }finally{guard.ReleaseMutex();}
        }
    }
}
