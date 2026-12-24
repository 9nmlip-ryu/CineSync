using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

// Takes away exactly what the install list names and what still has the installed content.
// Everything else in the folder stays, whoever put it there.
internal static class Removal {
    const string Trash=".cinesync-uninstall";
    static bool Last(string name){return InstallTree.Fold.Equals(name,Registration.Tool);}
    static bool Link(string path){return (File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0;}
    static void Exclusive(Action job){
        using(var guard=new Mutex(false,InstallTree.Task)){
            try{if(!guard.WaitOne(0))throw new IOException("另一个安装或更新任务正在运行，请等它结束后重试。");}
            catch(AbandonedMutexException){}
            try{job();}finally{guard.ReleaseMutex();}
        }
    }
    static void Restore(string root,string trash,IEnumerable<string> names){
        foreach(var name in names){
            string old=InstallTree.At(trash,"old/"+name),path=InstallTree.At(root,name);
            if(!File.Exists(old)||File.Exists(path))continue;
            Directory.CreateDirectory(Path.GetDirectoryName(path));File.Move(old,path);
        }
    }
    // Deletes the files set aside and returns the first problem, after trying them all.
    static Exception Empty(string trash,Dictionary<string,string> owned,Action<int,int> progress){
        Exception problem=null;int seen=0;
        foreach(var row in owned){
            if(progress!=null)progress(++seen,owned.Count);
            string old=InstallTree.At(trash,"old/"+row.Key);
            for(int attempt=0;File.Exists(old);attempt++){
                // A virus scanner may hold a file that was just moved for a moment.
                try{if(InstallTree.Hash(old)!=row.Value)break;File.Delete(old);}
                catch(Exception ex){if(!(ex is IOException||ex is UnauthorizedAccessException))throw;if(attempt==5){problem=problem??ex;break;}Thread.Sleep(200);}
            }
        }
        if(problem==null){
            var done=InstallTree.At(trash,"done");if(File.Exists(done))File.Delete(done);
            Prune(trash);
        }
        return problem;
    }
    // Empty folders only, and never through a link.
    internal static void Prune(string dir){
        if(!Directory.Exists(dir)||Link(dir))return;
        foreach(var sub in Directory.GetDirectories(dir))Prune(sub);
        try{if(Directory.GetFileSystemEntries(dir).Length==0)Directory.Delete(dir);}catch(IOException){}catch(UnauthorizedAccessException){}
    }
    static void PruneOwned(string root,IEnumerable<string> names){
        var folders=new HashSet<string>(InstallTree.Fold);
        foreach(var name in names)for(int cut=name.LastIndexOf('/');cut>0;cut=name.LastIndexOf('/',cut-1))folders.Add(name.Substring(0,cut));
        folders.Add("app/addons");folders.Add("Addons-Inbox");
        var order=new List<string>(folders);order.Sort(delegate(string a,string b){return b.Length.CompareTo(a.Length);});
        foreach(var name in order){
            var dir=InstallTree.At(root,name);
            if(Directory.Exists(dir)&&Directory.GetFileSystemEntries(dir).Length==0)Directory.Delete(dir);
        }
    }
    static void Free(string root,IEnumerable<string> names){
        var paths=new List<string>();foreach(var name in names)if(!Last(name))paths.Add(InstallTree.At(root,name));
        var busy=Occupied.Locked(paths);
        if(busy!=null)throw new IOException("文件正被其他程序使用："+busy+"\n请关闭相关程序后重试。");
    }
    static Dictionary<string,string> Owned(string root){
        if(Path.GetPathRoot(root)==root)throw new IOException("安装位置无效。");
        InstallTree.Check(root);
        if(!Directory.Exists(root))throw new IOException("安装文件夹已经不存在。");
        return InstallTree.Read(root);
    }
    // After this call the list and the uninstaller itself are all that is left of the
    // program, so a later problem can be repeated from the same entry in Windows.
    internal static void Program(string root,Action<string,int> report,Action checkpoint,Action committing){
        root=Registration.Clean(root);
        Exclusive(delegate{
            report("正在核对安装清单",0);
            Owned(root);
            Occupied.Require(root);
            // An interrupted update first goes back to, or on to, a complete version.
            InstallTree.Recover(root,InstallTree.At(root,".cinesync-rollback"));
            var owned=Owned(root);var trash=InstallTree.At(root,Trash);
            if(File.Exists(InstallTree.At(trash,"done"))){
                var rest=Empty(trash,owned,null);if(rest!=null)throw rest;
            }else if(Directory.Exists(trash)){Restore(root,trash,owned.Keys);Prune(trash);}
            if(Directory.Exists(trash))throw new IOException("安装目录里的 "+Trash+" 含有未知文件，请先移走再重试。");
            var going=new List<string>();int seen=0;
            Free(root,owned.Keys);
            foreach(var row in owned){
                checkpoint();report("正在核对程序文件",20+430*seen++/owned.Count);
                var path=InstallTree.At(root,row.Key);
                // A changed file is no longer the one that was installed.
                if(!Last(row.Key)&&File.Exists(path)&&InstallTree.Hash(path)==row.Value)going.Add(row.Key);
            }
            Occupied.Require(root);Free(root,going);
            committing();checkpoint();
            seen=0;
            try{
                foreach(var name in going){
                    report("正在移除程序文件",450+150*seen++/going.Count);
                    var old=InstallTree.At(trash,"old/"+name);
                    Directory.CreateDirectory(Path.GetDirectoryName(old));File.Move(InstallTree.At(root,name),old);
                }
                Directory.CreateDirectory(trash);
                File.WriteAllText(InstallTree.At(trash,"done"),"ok");
            }catch{Restore(root,trash,going);Prune(trash);throw;}
            var problem=Empty(trash,owned,delegate(int at,int all){report("正在移除程序文件",600+200*at/all);});
            PruneOwned(root,owned.Keys);
            if(problem!=null)throw problem;
        });
    }
    // The very last step: the list, the uninstaller and the folder if nothing else is in it.
    internal static void Finish(string root){
        root=Registration.Clean(root);
        Exclusive(delegate{
            var owned=Owned(root);string tool=InstallTree.At(root,Registration.Tool),expected;
            var link=Registration.Link(Registration.Beta(root));
            string list=InstallTree.At(root,InstallTree.Index);
            var mine=File.Exists(tool)&&owned.TryGetValue(Registration.Tool,out expected)&&InstallTree.Hash(tool)==expected;
            byte[] program=mine?File.ReadAllBytes(tool):null,rows=File.ReadAllBytes(list);
            if(Registration.OwnLink(root,link))File.Delete(link);
            try{
                if(mine)File.Delete(tool);
                File.Delete(list);Registration.Remove(root);
            }catch{
                // The entry in Windows must keep working until everything is gone.
                if(mine&&!File.Exists(tool))File.WriteAllBytes(tool,program);
                if(!File.Exists(list))File.WriteAllBytes(list,rows);
                throw;
            }
            PruneOwned(root,owned.Keys);
            if(Directory.GetFileSystemEntries(root).Length==0)Directory.Delete(root);
        });
    }
    internal static List<string> Remaining(string root){
        var found=new List<string>();Walk(root,"",delegate(string rel,bool link){
            if(!InstallTree.Fold.Equals(rel,InstallTree.Index)&&!Last(rel))found.Add(rel);});
        return found;
    }
    internal static void Walk(string dir,string rel,Action<string,bool> visit){
        if(!Directory.Exists(dir))return;
        foreach(var path in Directory.GetFileSystemEntries(dir)){
            string name=rel.Length==0?Path.GetFileName(path):rel+"/"+Path.GetFileName(path);
            if(Link(path))visit(name,true);
            else if(Directory.Exists(path))Walk(path,name,visit);
            else visit(name,false);
        }
    }
}
// The profile of the released program. Only names CineSync itself writes are deleted: a film,
// a subtitle or anything unknown stays even when it lies between them. Folders of test
// builds ("CineSync Lab …") and data from before the native client are not looked at.
internal sealed class PersonalData {
    // One profile per account, as in runClient. The extension copy lies beside it.
    readonly string home;
    internal readonly string Profile;
    internal readonly List<string> Kept=new List<string>();
    const string Temporary=@"(\.tmp|\.lock|\.(?!backup)[A-Za-z0-9]{6})?";
    const string Shelf=@"(catalog\.sqlite(-wal|-shm|-journal)?|(native|titles)\.ini"+Temporary+@"|filing\.log|profile-v2\.json|hashes\.json"+
        @"|art/[0-9a-f]{16,64}/(poster|banner|logo|thumb|fanart|cover|backdrop)-[\w-]{1,40}\.png"+Temporary+
        @"|subtitle-cache/[0-9a-f]{64}\.[a-z0-9]{2,4}"+
        @"|tasks/(\d{1,9}/)?dht-nodes-v1\.json"+Temporary+@"|tasks/\d{1,9}/(job\.json|removed\.json|payload\.json|magnet\.txt|meta\.torrent|resume\.bin)"+Temporary+")";
    static readonly Regex[] Known={
        Rule(@"(native|voice|addon-host)\.ini"+Temporary),Rule(@"desktop\.lock|embedded-window\.bin"+Temporary),
        Rule(@"(chat|screenings)/[^/]+\.jsonl"+Temporary),Rule(Shelf),
        Rule(@"external/(library|backup-1\.2\.0-\w{6}|incoming-data-\w{6})/"+Shelf),
        // Settings and state of other modules. Documents and media among them stay.
        Rule(@"external/(?!library/|backup-1\.2\.0-|incoming-data-)[^/]+/(.+/)?[^/]+\.(ini|json|jsonl|sqlite|db|sqlite-wal|sqlite-shm|sqlite-journal|log|lock|bin|dat)"+Temporary),
        // Unpacked signed packages: the program's own copies of the modules.
        Rule(@"addon-host/([0-9a-f]{64}|incoming-\w{6}|damaged-[0-9a-f-]{36})/(package\.json|provider\.dll|addon/.+\.(dll|exe|js|json|qml|qmldir|qsb|svg|png|webp|txt|md|so|pak|dat|bin)|addon/(.+/)?(qmldir|LICENSE[^/]*))"),
    };
    static readonly Regex Copy=Rule(@"BrowserExtension(\.previous(-[0-9a-f]{32})?|\.new-\w{6})?");
    // Every file name the extension has had so far. A new one has to be added here, or it is kept and listed.
    static readonly Regex Bundled=Rule(@"(background|bookmark|content|loading|local-update|panel|popup|sampler|server|video-id|watch)\.js|manifest\.json|popup\.html|logo\.svg|icon(16|32|48|128)\.png");
    internal static bool Ships(string name){return Bundled.IsMatch(name);}
    static Regex Rule(string text){return new Regex("^("+text+")$",RegexOptions.IgnoreCase|RegexOptions.CultureInvariant);}
    internal PersonalData(string local){
        home=Path.Combine(local,"CineSync");Profile=Path.Combine(home,"CineSync Native");
    }
    internal static PersonalData Current(){
        return new PersonalData(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData));
    }
    internal static bool Owns(string rel){foreach(var rule in Known)if(rule.IsMatch(rel))return true;return false;}
    // Another copy, for example a portable one, can use the same profile.
    internal void Require(){
        InstallTree.Check(Profile);
        var names=Occupied.Running(Profile);
        if(names.Count!=0)throw new IOException("还有后台任务在使用个人数据（"+String.Join("、",names.ToArray())+"）。\n请等它结束后重试。");
        if(Occupied.Locked(new[]{Path.Combine(Profile,"desktop.lock")})!=null)
            throw new IOException("另一份 M&C 正在使用同一份个人数据，可能是便携版。\n请从系统托盘退出后重试。");
    }
    internal void Delete(Action<string,int> report){
        Require();Kept.Clear();
        var going=new List<string>();
        Removal.Walk(Profile,"",delegate(string rel,bool link){
            if(!link&&Owns(rel))going.Add(Path.Combine(Profile,rel.Replace('/',Path.DirectorySeparatorChar)));
            else Kept.Add(Path.Combine(Profile,rel.Replace('/',Path.DirectorySeparatorChar)));
        });
        var copies=new List<string>();
        if(Directory.Exists(home))foreach(var dir in Directory.GetDirectories(home)){
            if(!Copy.IsMatch(Path.GetFileName(dir))||(File.GetAttributes(dir)&FileAttributes.ReparsePoint)!=0)continue;
            var mark=Path.Combine(dir,"cinesync-managed.txt");
            if(!File.Exists(mark)||File.ReadAllText(mark)!="CineSync Browser Extension 1\n"){Kept.Add(dir);continue;}
            copies.Add(dir);
            foreach(var file in Directory.GetFiles(dir))
                if((File.GetAttributes(file)&FileAttributes.ReparsePoint)==0&&Bundled.IsMatch(Path.GetFileName(file)))going.Add(file);
                else if(file!=mark)Kept.Add(file);
            // The mark goes last, or a repeated attempt would no longer know the folder.
            going.Add(mark);
        }
        var note=Path.Combine(home,"BrowserExtension.lock");if(File.Exists(note))going.Add(note);
        var busy=Occupied.Locked(going);
        if(busy!=null)throw new IOException("个人数据中的文件正被使用："+busy+"\n请关闭相关程序后重试。");
        int seen=0;
        foreach(var path in going){report("正在删除个人数据",800+180*seen++/going.Count);File.Delete(path);}
        Removal.Prune(Profile);foreach(var dir in copies)Removal.Prune(dir);
        if(Directory.Exists(home)&&Directory.GetFileSystemEntries(home).Length==0)Directory.Delete(home);
    }
}
