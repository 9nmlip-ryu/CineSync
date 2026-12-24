using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Threading;

// Looks only. Nothing here ends a process or changes a file.
internal static class Occupied {
    internal static List<string> Running(string root){
        var found=new List<string>();int self;
        using(var me=Process.GetCurrentProcess())self=me.Id;
        string prefix=root.TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar;
        foreach(var process in Process.GetProcesses())using(process){
            if(process.Id==self)continue;
            string path=ProgramPath(()=>process.MainModule.FileName,()=>process.HasExited);
            if(path!=null&&path.StartsWith(prefix,StringComparison.OrdinalIgnoreCase)&&!found.Contains(Path.GetFileName(path)))
                found.Add(Path.GetFileName(path));
        }
        return found;
    }
    // Null for a process that has ended or may not be looked at. While a process starts or ends its
    // module list can be empty, and .NET Framework then fails with a NullReferenceException. A live
    // one gets a moment to finish starting; Locked() covers one that stays unreadable.
    internal static string ProgramPath(Func<string> read,Func<bool> ended){
        for(int i=0;i<5;i++){
            try{
                string path=read();
                if(path!=null)return path;
            }catch(NullReferenceException){}
            catch(Win32Exception){return null;}catch(InvalidOperationException){return null;}catch(NotSupportedException){return null;}
            try{if(ended())return null;}catch(Win32Exception){return null;}catch(InvalidOperationException){return null;}
            Thread.Sleep(20);
        }
        return null;
    }
    // A program that is mapped into memory or open elsewhere cannot be opened for writing.
    internal static string Locked(IEnumerable<string> paths){
        foreach(var path in paths){
            if(!File.Exists(path))continue;
            try{using(new FileStream(path,FileMode.Open,FileAccess.Write,FileShare.None)){}}
            catch(IOException){return path;}
        }
        return null;
    }
    internal static void Require(string root){
        var names=Running(root);
        if(names.Count!=0)throw new IOException("M&C 正在运行（"+string.Join("、",names.ToArray())+"）。\n"+
            "请在系统托盘右键 M&C 选择退出，等它完全关闭后重试。");
        string locked=Locked(new[]{Path.Combine(root,InstallTree.Exe),Path.Combine(root,"app",InstallTree.Exe),Path.Combine(root,"app","MnC.Update.exe"),
            Path.Combine(root,InstallTree.Old),Path.Combine(root,"app",InstallTree.Old),Path.Combine(root,"app","CineSync.Update.exe")});
        if(locked!=null)throw new IOException("文件正被其他程序使用："+Path.GetFileName(locked)+"\n请关闭相关程序后重试。");
    }
}
