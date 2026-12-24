using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Threading;
using Microsoft.Win32;

// Everything happens in a temporary folder and under a registry key of its own.
internal static class InstallTests {
    static string area;
    static int checks;
    static string extension;
    static bool unix=Path.DirectorySeparatorChar=='/';
    static void Check(bool ok,string what){checks++;if(!ok)throw new Exception("FAILED: "+what);}
    static string P(string root,string rel){return Path.Combine(root,rel.Replace('/',Path.DirectorySeparatorChar));}
    static void Put(string root,string rel,string text){
        var path=P(root,rel);Directory.CreateDirectory(Path.GetDirectoryName(path));File.WriteAllText(path,text);
    }
    static bool Has(string root,string rel){return File.Exists(P(root,rel));}
    static string Refused(Action job){try{job();return null;}catch(Exception ex){return ex.Message;}}
    static void Link(string link,string target){
        Directory.CreateDirectory(Path.GetDirectoryName(link));
        var info=unix?new ProcessStartInfo("ln","-s \""+target+"\" \""+link+"\""):
            new ProcessStartInfo("cmd.exe","/d /c mklink /J \""+link+"\" \""+target+"\"");
        info.UseShellExecute=false;info.CreateNoWindow=true;
        using(var p=Process.Start(info)){p.WaitForExit();if(p.ExitCode!=0)throw new Exception("link");}
    }
    static readonly string[] Files={"MnC.exe","app/MnC.exe","app/MnC.Update.exe","app/MnC.Uninstall.exe","app/qml/deep/a.qml",
        "app/addons/library.csaddon","docs/README.md","extension/manifest.json"};
    static string Copy(string name){
        var root=P(area,name);
        foreach(var file in Files)Put(root,file,"installed "+file);
        InstallTree.Inventory(root);return root;
    }
    static string Fresh(string name){var root=Copy(name);Registration.Write(root);return root;}
    static void Quiet(string text,int value){Check(value>=0&&value<=1000,"progress range");}
    static void Remove(string root){Removal.Program(root,Quiet,delegate{},delegate{});}
    static int Entries(){using(var key=Registry.CurrentUser.OpenSubKey(Registration.Parent))return key==null?0:key.SubKeyCount;}

    static void Entry(){
        var root=Fresh("entry one");
        Check(Registration.Present(root)&&Entries()==1,"registered");
        Registration.Write(root);Registration.Write(root+Path.DirectorySeparatorChar);
        Check(Entries()==1,"one entry however often it is written");
        if(!unix){Registration.Write(root.ToUpperInvariant());Check(Entries()==1,"spelling of the folder");}
        using(var parent=Registry.CurrentUser.OpenSubKey(Registration.Parent))
        using(var key=parent.OpenSubKey(parent.GetSubKeyNames()[0])){
            Check((string)key.GetValue("DisplayName")=="M&C"&&(string)key.GetValue("Publisher")=="9nmLip","name and publisher");
            Check((int)key.GetValue("NoModify")==1&&(int)key.GetValue("NoRepair")==1,"no change or repair");
            Check(((string)key.GetValue("UninstallString")).EndsWith("MnC.Uninstall.exe\""),"command is quoted");
            Check(key.GetValue("DisplayVersion")!=null&&key.GetValue("EstimatedSize")!=null&&key.GetValue("DisplayIcon")!=null,"version, size, icon");
        }
        // The same files, list included, in another folder are not an installed copy.
        var copy=Copy("entry copy");
        Check(!Registration.Present(copy)&&!Registration.Installed(copy),"a copied folder is not installed");
        var second=Fresh("entry two");
        Check(Entries()==2&&Registration.Others(root).Count==1&&Registration.Others(copy).Count==2,"instances are separate");
        Remove(second);Removal.Finish(second);
        Check(Entries()==1&&Registration.Present(root)&&!Directory.Exists(second),"removing one keeps the other");
        foreach(var file in Files)Check(Has(root,file)&&Has(copy,file),"files of the others");
        Directory.Delete(root,true);Registration.Prune();
        Check(Entries()==0,"entry of a deleted folder");
        var old=Copy("entry old");File.Delete(P(old,"app/MnC.Uninstall.exe"));Registration.Write(old);
        Check(Entries()==0,"no entry without an uninstaller");
    }
    static void Places(){
        var games=P(area,"games");Directory.CreateDirectory(games);
        string own=P(games,"MnC");
        Check(Registration.Inside(games,false)==own,"the folder name is added");
        Check(Registration.Inside(own,false)==own,"but only once");
        Check(Registration.Typed(P(games,"Mine"),false)==P(games,"Mine")&&Registration.Typed(games,false)==games,"a new or empty folder is taken as typed");
        Put(games,"other.txt","mine");
        Check(Registration.Typed(games,false)==own,"next to other files a folder of its own");
        Put(own,"other.txt","mine");
        Check(Registration.Inside(own,false)==P(own,"MnC"),"a folder of the same name with other files");
        var drive=Path.GetPathRoot(area);
        Check(Registration.Inside(drive,false)==Path.Combine(drive,"MnC"),"a whole drive");
        var root=Copy("anywhere");
        Check(Registration.Inside(root,false)==root&&Registration.Typed(root,false)==root,"an installed copy is upgraded in place");
        var past=P(area,"past");Former("past/CineSync");
        Check(Registration.Inside(past,false)==P(past,"CineSync")&&Registration.Typed(P(past,"CineSync"),false)==P(past,"CineSync"),"a copy under the former name too");
    }
    // An installed copy as version 1.5.1 left it, with its entry.
    static string Before(string file){return file.StartsWith("app/MnC")||file=="MnC.exe"?file.Replace("MnC","CineSync"):file;}
    static string Former(string name){
        var root=P(area,name);
        // The entry is only written next to an uninstaller; the key is the same in both versions.
        Put(root,Registration.Tool,"x");
        foreach(var file in Files)Put(root,Before(file),"former "+file);
        InstallTree.Inventory(root);
        File.Delete(P(root,InstallTree.Index));File.Delete(P(root,Registration.Tool));
        InstallTree.Inventory(root);return root;
    }
    static void Renamed(){
        var root=Former("renamed");int before=Entries();
        Put(root,Registration.Tool,"x");Registration.Write(root);File.Delete(P(root,Registration.Tool));
        Check(Entries()==before+1&&InstallTree.Name(root)==InstallTree.Old,"a copy under the former name");
        Check(Registration.Others(P(area,"elsewhere")).Contains(root),"it counts as an installed copy");
        Put(root,"My films/a.mp4","mine");Put(root,"CineSync.ini","mine");
        Registration.Desktop=P(area,"desk");Directory.CreateDirectory(Registration.Desktop);
        string old=Registration.FormerLink(false),link=Registration.Link(false);
        if(!unix)Check(Registration.Point(root,old)&&Registration.OwnLink(root,old),"its shortcut");
        InstallTree.Apply(root,Copy("renamed stage"),null,false);
        foreach(var file in Files)Check(Has(root,file)&&(Before(file)==file||!Has(root,Before(file))),"only the present name: "+file);
        Check(Has(root,"My films/a.mp4")&&Has(root,"CineSync.ini"),"the user's files stay");
        Registration.Write(root);
        Check(Entries()==before+1&&Registration.Present(root),"still one entry");
        using(var parent=Registry.CurrentUser.OpenSubKey(Registration.Parent))foreach(var name in parent.GetSubKeyNames())using(var key=parent.OpenSubKey(name))
            if((string)key.GetValue("InstallLocation")==root)
                Check(((string)key.GetValue("UninstallString")).EndsWith("MnC.Uninstall.exe\"")&&((string)key.GetValue("DisplayIcon")).EndsWith("MnC.exe,0"),"the entry names the present files");
        if(unix){Registration.Remove(root);return;}
        Registration.Rename(root);
        Check(!File.Exists(old)&&Registration.Target(link).EndsWith("\\MnC.exe",StringComparison.OrdinalIgnoreCase),"one shortcut, renamed");
        Registration.Rename(root);Check(Registration.Point(root,link)&&Registration.OwnLinks(root).Count==1,"and it stays one");
        // Shortcuts of another copy are left alone; ours keeps its name then, but works.
        var other=Fresh("renamed other");Registration.Point(other,old);
        Registration.Rename(root);Check(File.Exists(old)&&Registration.OwnLink(other,old),"another copy's shortcut");
        File.Delete(old);File.Delete(link);
        Registration.Point(other,link);Registration.Point(root,old);
        Registration.Rename(root);
        Check(Registration.OwnLink(other,link)&&Registration.Target(old).EndsWith("\\MnC.exe",StringComparison.OrdinalIgnoreCase),"the name is taken");
        Remove(root);Removal.Finish(root);
        Check(!File.Exists(old)&&File.Exists(link),"uninstalling removes only its own shortcut");
        Registration.Remove(other);
    }
    static void Program(){
        var root=Fresh("program");
        string[] own={"app/Film 2024.mkv","docs/notes.txt","My films/a.mp4","My films/a.srt","app/addons/mine.csaddon","Addons-Inbox/new.csaddon","CineSync.ini"};
        foreach(var file in own)Put(root,file,"mine");
        Put(root,"extension/manifest.json","changed by hand");
        Remove(root);
        Check(Registration.Present(root)&&Has(root,Registration.Tool)&&Has(root,InstallTree.Index),"entry works until the end");
        Remove(root);Removal.Finish(root);
        foreach(var file in own)Check(File.ReadAllText(P(root,file))=="mine","kept "+file);
        Check(File.ReadAllText(P(root,"extension/manifest.json"))=="changed by hand","changed file kept");
        foreach(var file in Files)if(file!="extension/manifest.json")Check(!Has(root,file),"removed "+file);
        Check(!Directory.Exists(P(root,"app/qml"))&&!Registration.Present(root)&&!Has(root,InstallTree.Index),"empty folders, list and entry");
        Check(Removal.Remaining(root).Count==own.Length+1,"what is left can be named");
        var clean=Fresh("clean");Remove(clean);Removal.Finish(clean);
        Check(!Directory.Exists(clean),"nothing left behind");
    }
    static void Trouble(){
        var root=Fresh("trouble");
        using(new FileStream(P(root,"docs/README.md"),FileMode.Open,FileAccess.Read,FileShare.None))
            Check((Refused(delegate{Remove(root);})??"").Contains("使用"),"a file in use is named");
        foreach(var file in Files)Check(Has(root,file),"nothing moved: "+file);
        Check(Registration.Present(root),"entry stays");
        // Stopped by a power cut while files were being set aside.
        Directory.CreateDirectory(P(root,".cinesync-uninstall/old/app"));
        File.Move(P(root,"app/MnC.exe"),P(root,".cinesync-uninstall/old/app/MnC.exe"));
        bool stopped=Refused(delegate{Removal.Program(root,Quiet,delegate{throw new OperationCanceledException();},delegate{});})!=null;
        Check(stopped&&Has(root,"app/MnC.exe")&&!Directory.Exists(P(root,".cinesync-uninstall")),"restored, then cancelled");
        // Stopped after that, while the files were being deleted.
        Directory.CreateDirectory(P(root,".cinesync-uninstall/old/app"));
        File.Move(P(root,"app/MnC.exe"),P(root,".cinesync-uninstall/old/app/MnC.exe"));
        Put(root,".cinesync-uninstall/done","ok");
        Remove(root);Removal.Finish(root);Check(!Directory.Exists(root),"continued and finished");

        var odd=Fresh("odd");Put(odd,".cinesync-uninstall/film.mkv","mine");
        Check(Refused(delegate{Remove(odd);})!=null&&Has(odd,"app/MnC.exe")&&Has(odd,".cinesync-uninstall/film.mkv"),"unknown content in our folder");
        foreach(var row in new[]{"../outside.txt","app/addons/mine.csaddon","My films/a.mp4","app/../../x"}){
            var bad=Fresh("bad"+checks);Put(bad,"app/addons/mine.csaddon","mine");
            File.AppendAllText(P(bad,InstallTree.Index),new string('0',64)+"\t"+row+"\n");
            Check(Refused(delegate{Remove(bad);})!=null&&Has(bad,"app/MnC.exe"),"list naming "+row);
        }
        Check(Refused(delegate{Remove(Path.GetPathRoot(area));})!=null,"a drive");
        Check(Refused(delegate{Remove(P(area,"missing"));})!=null,"a missing folder");
        using(var held=new Mutex(false,InstallTree.Task)){
            var busy=Fresh("busy");string answer=null;held.WaitOne();
            var other=new Thread(delegate(){answer=Refused(delegate{Remove(busy);});});other.Start();other.Join();held.ReleaseMutex();
            Check(answer!=null&&Has(busy,"app/MnC.exe"),"another installation is running");
        }
    }
    static void Links(){
        var films=P(area,"films");Put(films,"a.mkv","film");
        var root=Fresh("links");Link(P(root,"Linked films"),films);
        Remove(root);Removal.Finish(root);
        Check(Has(films,"a.mkv")&&Directory.Exists(P(root,"Linked films")),"a linked folder is not entered");
        // A component folder replaced by a link to somewhere else.
        var swapped=Fresh("swapped");var away=P(area,"away");
        Directory.Move(P(swapped,"docs"),away);Link(P(swapped,"docs"),away);
        Check(Refused(delegate{Remove(swapped);})!=null&&Has(away,"README.md")&&Has(swapped,"app/MnC.exe"),"links inside the program");
        var real=Fresh("real");Link(P(area,"alias"),real);
        Check(!Registration.Present(P(area,"alias"))&&Refused(delegate{Remove(P(area,"alias"));})!=null&&Has(real,"MnC.exe"),"the folder itself is a link");
    }
    static void Data(){
        string local=P(area,"local"),own="CineSync/CineSync Native/",hash=new string('a',64);
        string[] written={"native.ini","voice.ini","addon-host.ini","desktop.lock","embedded-window.bin","chat/x.jsonl","screenings/y.jsonl",
            "addon-host/"+hash+"/package.json","addon-host/"+hash+"/provider.dll","addon-host/"+hash+"/addon/worker/CineSyncTransfer.exe",
            "external/library/catalog.sqlite","external/library/catalog.sqlite-wal","external/library/native.ini","external/library/titles.ini",
            "external/library/filing.log","external/library/profile-v2.json","external/library/art/"+hash+"/poster-user.png",
            "external/library/art/"+hash+"/thumb-scene-v2.png","external/library/subtitle-cache/"+hash+".ass","external/library/tasks/12/job.json",
            "external/library/tasks/12/resume.bin.tmp","external/library/tasks/dht-nodes-v1.json","external/other/state.ini","catalog.sqlite","tasks/3/meta.torrent"};
        string[] mine={"external/library/接收/Film.mkv","external/library/接收/Film.ass","external/library/tasks/12/Film.mkv","external/library/my.srt",
            "external/library/subtitle-cache/Film.ass","external/other/clip.mp4","external/other/report.docx","external/other/state.json.backup","native.ini.backup","chat/export.txt","Film.mkv","notes.txt","art/holiday.png",
            "addon-host/"+hash+"/Film.mkv"};
        string[] elsewhere={"CineSync/CineSync Lab 0123456789/native.ini","CineSync/CineSync Lab 0123456789/chat/x.jsonl","CineSync/other.txt","CineSync 3/config.json"};
        foreach(var file in written)Put(local,own+file,"data");
        foreach(var file in mine)Put(local,own+file,"mine");
        foreach(var file in elsewhere)Put(local,file,"other");
        Put(local,"CineSync/BrowserExtension/manifest.json","{}");Put(local,"CineSync/BrowserExtension/film.mkv","mine");Put(local,"CineSync/BrowserExtension/my-list.json","mine");
        Put(local,"CineSync/BrowserExtension/cinesync-managed.txt","CineSync Browser Extension 1\n");
        Put(local,"CineSync/BrowserExtension.previous/manifest.json","mine");
        var films=P(area,"films");Put(films,"a.ini","film settings");Link(P(local,own+"external/linked"),films);

        var data=new PersonalData(local);
        using(new FileStream(P(local,own+"desktop.lock"),FileMode.Open,FileAccess.ReadWrite,FileShare.None))
            Check(Refused(delegate{data.Delete(Quiet);})!=null&&Has(local,own+"native.ini"),"a running copy keeps its data");
        data.Delete(Quiet);
        foreach(var file in written)Check(!Has(local,own+file),"deleted "+file);
        foreach(var file in mine)Check(Has(local,own+file)&&data.Kept.Contains(P(local,own+file)),"kept "+file);
        foreach(var file in elsewhere)Check(Has(local,file),"kept "+file);
        Check(Has(films,"a.ini"),"a linked folder is not entered");
        Check(!Has(local,"CineSync/BrowserExtension/manifest.json")&&Has(local,"CineSync/BrowserExtension/film.mkv")&&Has(local,"CineSync/BrowserExtension/my-list.json"),"extension copy");
        if(extension!=null)foreach(var file in Directory.GetFiles(extension))Check(PersonalData.Ships(Path.GetFileName(file)),"shipped extension file "+file);
        Check(Has(local,"CineSync/BrowserExtension.previous/manifest.json"),"unmarked extension folder");
        data.Delete(Quiet);
        string empty=P(area,"empty");foreach(var file in written)Put(empty,own+file,"data");
        new PersonalData(empty).Delete(Quiet);Check(!Directory.Exists(P(empty,"CineSync")),"nothing left behind");
        new PersonalData(P(area,"never")).Delete(Quiet);
    }
    // After a failed replacement the old version is whole and the unpacked new one is gone.
    static string Incoming(string name){
        var stage=P(area,name);
        foreach(var file in Files)Put(stage,file,"new "+file);
        Put(stage,"app/new/only.dll","new");
        // The same in both versions, so it is never moved out of the unpacked folder.
        Put(stage,"app/addons/library.csaddon","installed app/addons/library.csaddon");
        InstallTree.Inventory(stage);Put(stage,"app/new/mine.txt","mine");return stage;
    }
    static void RolledBack(){
        var root=Copy("rollback");
        Action<string> whole=what=>{foreach(var file in Files)Check(File.ReadAllText(P(root,file))=="installed "+file,what+" "+file);};
        Action<string,string> cleared=(stage,what)=>Check(Directory.GetFiles(stage,"*",SearchOption.AllDirectories).Length==1&&Has(stage,"app/new/mine.txt"),what);
        var first=Incoming("CineSync-verify");
        Check(Refused(()=>InstallTree.Apply(root,first,()=>{throw new IOException("not ready");},false))=="not ready","the reason is kept");
        whole("rolled back");cleared(first,"only the unknown file stays");
        Check(!Has(root,"app/new/only.dll")&&!Directory.Exists(P(root,".cinesync-rollback")),"no traces in the program folder");
        // Refused before anything was moved.
        Put(root,"app/qml/deep/a.qml","edited");
        var second=Incoming("CineSync-refused");
        Check(Refused(()=>InstallTree.Apply(root,second,null,false))!=null,"an edited program file");
        cleared(second,"nothing was replaced");Put(root,"app/qml/deep/a.qml","installed app/qml/deep/a.qml");
        // The recovery itself cannot finish: both sides have to stay.
        var third=Incoming("CineSync-stuck");
        Check(Refused(()=>InstallTree.Apply(root,third,()=>{Put(root,"docs/README.md","edited meanwhile");throw new IOException("not ready");},false))!=null,"stuck");
        Check(Has(root,".cinesync-rollback/plan")&&Has(third,"app/addons/library.csaddon"),"unfinished recovery keeps the unpacked files");
        Put(root,"docs/README.md","new docs/README.md");
        InstallTree.Recover(root,P(root,".cinesync-rollback"));whole("recovered later");
    }
    static void Unreadable(){
        int reads=0;
        Check(Occupied.ProgramPath(()=>{if(++reads<3)throw new NullReferenceException();return "a";},()=>false)=="a"&&reads==3,"a starting process is read again");
        reads=0;
        Check(Occupied.ProgramPath(()=>{reads++;throw new NullReferenceException();},()=>true)==null&&reads==1,"a process that has just ended");
        Check(Occupied.ProgramPath(()=>{throw new NullReferenceException();},()=>false)==null,"a process that stays unreadable");
        Check(Occupied.ProgramPath(()=>{throw new InvalidOperationException();},()=>false)==null,"an ended process");
        Check(Refused(()=>Occupied.ProgramPath(()=>{throw new IOException("other");},()=>false))=="other","other errors are not hidden");
        // What cannot be seen as a process is still found by its open file.
        var root=Copy("in use");
        Check(Refused(()=>Occupied.Require(root))==null,"free");
        using(new FileStream(P(root,"app/MnC.exe"),FileMode.Open,FileAccess.Read,FileShare.Read)){
            Check(Occupied.Running(root).Count==0,"nobody is running");
            Check((Refused(()=>Occupied.Require(root))??"").Contains("MnC.exe"),"an open file stops the work");
        }
        Check(Refused(()=>Occupied.Require(root))==null,"free again");
    }
    // Programs start and end all the time while the list of processes is read. Windows only.
    static void Churn(string tools){
        var root=P(area,"churn");Directory.CreateDirectory(root);
        var brief=P(root,"Brief.exe");File.Copy(P(tools,"FakeApp-1.3.0.exe"),brief);
        var stays=P(root,"Stays.exe");File.Copy(brief,stays);
        bool stop=false;int started=0;Exception broken=null;
        var threads=new List<Thread>();
        for(int i=0;i<3;i++){
            var thread=new Thread(()=>{
                try{
                    while(!Volatile.Read(ref stop)){
                        using(var p=Process.Start(new ProcessStartInfo(brief){UseShellExecute=false}))p.WaitForExit();
                        Interlocked.Increment(ref started);
                    }
                }catch(Exception ex){broken=ex;}
            });
            thread.Start();threads.Add(thread);
        }
        try{
            using(var p=Process.Start(new ProcessStartInfo(stays,"--stay"){UseShellExecute=false}))try{
                bool always=true;int rounds=0;
                Thread.Sleep(500);
                for(var clock=Stopwatch.StartNew();clock.ElapsedMilliseconds<10000;rounds++)always&=Occupied.Running(root).Contains("Stays.exe");
                Check(always&&rounds>2,"a running program is always found");
            }finally{p.Kill();p.WaitForExit();}
        }finally{Volatile.Write(ref stop,true);foreach(var thread in threads)thread.Join();}
        Check(broken==null&&started>10,"short programs ran meanwhile");
        Check(Occupied.Running(root).Count==0,"all have ended");
    }
    // The real update helper replaces one folder of stand-ins by the next. Windows only.
    static string Version(string root){return Registration.Version(root);}
    static string Tree(string tools,string name,string version,bool former=false){
        var root=P(area,"up date/"+name);
        foreach(var file in Files)Put(root,former?Before(file):file,version+" "+file);
        File.Copy(P(tools,"FakeApp-"+version+".exe"),P(root,former?"app/CineSync.exe":"app/MnC.exe"),true);
        InstallTree.Inventory(root);return root;
    }
    static Process Helper(string tools,string root,string stage){
        // The real client waits for its own end by process number; the stand-in needs a moment.
        for(int i=0;i<100&&Occupied.Running(root).Count!=0;i++)Thread.Sleep(100);
        var run=P(area,"helper-"+Guid.NewGuid().ToString("N")+".exe");File.Copy(P(tools,"Update.exe"),run);
        return Process.Start(new ProcessStartInfo(run,"\""+root+"\" \""+stage+"\" "+InstallTree.Hash(P(stage,InstallTree.Index))+" 2147483000"){UseShellExecute=false,WorkingDirectory=area});
    }
    static void Update(string tools){
        var root=Tree(tools,"CineSync","1.0.0",true);
        using(var p=Helper(tools,root,Tree(tools,"CineSync-1.1.0-a","1.1.0")))Check(p.WaitForExit(60000)&&p.ExitCode==0,"update runs");
        Check(Version(root)=="1.1.0"&&!Registration.Present(root)&&!Has(root,"CineSync.exe")&&!Has(root,"app/CineSync.exe"),"updated; a copy without proof of an installer gets no entry");
        Registration.Write(root);
        try{
            using(var p=Helper(tools,root,Tree(tools,"CineSync-1.2.0-b","1.2.0")))Check(p.WaitForExit(60000)&&p.ExitCode==0,"second update runs");
            Check(Shown(root)=="1.2.0","entry follows the update");
            // This one never reports that it is ready.
            var refused=Tree(tools,"CineSync-1.3.0-c","1.3.0");
            using(var p=Helper(tools,root,refused)){
                bool back=false;
                for(int i=0;i<600&&!back;i++){Thread.Sleep(100);try{back=p.MainWindowHandle!=IntPtr.Zero||p.HasExited;}catch(InvalidOperationException){}p.Refresh();}
                if(!p.HasExited){p.Kill();p.WaitForExit();}
                Check(back&&Version(root)=="1.2.0"&&Shown(root)=="1.2.0","failed update: program and entry stay at the old version");
                Check(!Directory.Exists(refused),"failed update: the unpacked new version is removed");
            }
        }finally{Registration.Remove(root);}
    }
    static string Shown(string root){
        using(var parent=Registry.CurrentUser.OpenSubKey(Registration.Parent))foreach(var name in parent.GetSubKeyNames())
            using(var key=parent.OpenSubKey(name))
                if(String.Equals(key.GetValue("InstallLocation") as string,root,StringComparison.OrdinalIgnoreCase))return key.GetValue("DisplayVersion") as string;
        return null;
    }
    static int Main(string[] args){
        // For the window test: the entry of one folder, by the same code as the installer.
        if(args.Length==2&&args[0]=="--register"){Registration.Write(args[1]);return Registration.Present(args[1])?0:1;}
        if(args.Length==2&&args[0]=="--registered")return Registration.Present(args[1])?0:1;
        if(args.Length==3&&args[0]=="--tools")extension=args[2];
        area=Path.Combine(Path.GetTempPath(),"cinesync-install-"+Guid.NewGuid().ToString("N").Substring(0,8));
        Directory.CreateDirectory(area);
        // Cleared by its own name only, never through the variable: that may point to Windows' list.
        string real=Registration.Parent,own=@"Software\CineSync Install Test "+Guid.NewGuid().ToString("N");
        Registration.Parent=own;
        try{
            Entry();Registry.CurrentUser.DeleteSubKeyTree(own,false);
            Unreadable();RolledBack();Places();Renamed();Program();Trouble();Links();Data();
            // The helper is a program of its own and knows only the real list. It gets one entry, for this folder.
            if(args.Length==3&&args[0]=="--tools"){Churn(args[1]);Registration.Parent=real;Update(args[1]);}
            Console.WriteLine("Installed copies: "+checks+" checks passed");return 0;
        }catch(Exception ex){Console.WriteLine(ex);return 1;}
        finally{
            Registry.CurrentUser.DeleteSubKeyTree(own,false);
            // Links first, so that clearing the area cannot follow one.
            Unlink(area);try{Directory.Delete(area,true);}catch(Exception){}
        }
    }
    static void Unlink(string dir){
        foreach(var sub in Directory.GetFileSystemEntries(dir)){
            if((File.GetAttributes(sub)&FileAttributes.ReparsePoint)!=0){if(unix)File.Delete(sub);else Directory.Delete(sub);}
            else if(Directory.Exists(sub))Unlink(sub);
        }
    }
}
