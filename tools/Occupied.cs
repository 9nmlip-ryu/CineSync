using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;

// Looks only. Nothing here ends a process or changes a file.
internal static class Occupied {
    internal static List<string> Running(string root){
        var found=new List<string>();int self;
        using(var me=Process.GetCurrentProcess())self=me.Id;
        string prefix=root.TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar;
        foreach(var process in Process.GetProcesses())using(process){
            try{
                if(process.Id==self)continue;
                string path=process.MainModule.FileName;
                if(path!=null&&path.StartsWith(prefix,StringComparison.OrdinalIgnoreCase)&&!found.Contains(Path.GetFileName(path)))
                    found.Add(Path.GetFileName(path));
            }catch(Win32Exception){}catch(InvalidOperationException){}catch(NotSupportedException){}
        }
        return found;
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
        if(names.Count!=0)throw new IOException("CineSync 正在运行（"+string.Join("、",names.ToArray())+"）。\n"+
            "请在系统托盘右键 CineSync 选择退出，等它完全关闭后重试。");
        string locked=Locked(new[]{Path.Combine(root,"CineSync.exe"),Path.Combine(root,"app","CineSync.exe"),Path.Combine(root,"app","CineSync.Update.exe")});
        if(locked!=null)throw new IOException("文件正被其他程序使用："+Path.GetFileName(locked)+"\n请关闭相关程序后重试。");
    }
}
