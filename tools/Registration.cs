using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using Microsoft.Win32;

// The entry under "Installed apps". One key per installed folder, for this account only.
// The key, not the folder's contents, is what makes a copy an installed one: a portable
// folder may hold the same files, and even the same file list after it was copied.
internal static class Registration {
    internal static string Parent=@"Software\Microsoft\Windows\CurrentVersion\Uninstall";
    internal const string Tool="app/MnC.Uninstall.exe";
    const string Prefix="CineSync_";
    internal static string Clean(string root){
        root=Path.GetFullPath(root);
        return Path.GetPathRoot(root)==root?root:root.TrimEnd(Path.DirectorySeparatorChar);
    }
    static bool Same(string a,string b){return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
    static string Key(string root){
        using(var sha=SHA256.Create())
            return Parent+"\\"+Prefix+BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(root.ToLowerInvariant()))).Replace("-","").Substring(0,16);
    }
    internal static bool Present(string root){
        root=Clean(root);
        using(var key=Registry.CurrentUser.OpenSubKey(Key(root)))
            return key!=null&&Same(key.GetValue("InstallLocation") as string,root);
    }
    internal static bool Beta(string root){return File.Exists(InstallTree.At(root,"docs/CineSync-Lab-141.txt"));}
    internal static string Version(string root){
        return FileVersionInfo.GetVersionInfo(InstallTree.At(root,"app/"+InstallTree.Name(root))).ProductVersion??"";
    }
    // Writes the entry, or brings version, size and path of the existing one up to date.
    internal static void Write(string root){
        root=Clean(root);
        string tool=InstallTree.At(root,Tool);
        if(!File.Exists(tool))return;
        long size=0;
        foreach(var name in InstallTree.Read(root).Keys){
            var file=new FileInfo(InstallTree.At(root,name));
            if(file.Exists)size+=file.Length;
        }
        using(var key=Registry.CurrentUser.CreateSubKey(Key(root))){
            key.SetValue("InstallLocation",root);
            key.SetValue("UninstallString","\""+tool+"\"");
            key.SetValue("DisplayIcon",InstallTree.At(root,InstallTree.Name(root))+",0");
            key.SetValue("DisplayVersion",Version(root));
            key.SetValue("Publisher","9nmLip");
            key.SetValue("URLInfoAbout","https://github.com/9nmlip-ryu/CineSync");
            key.SetValue("InstallDate",DateTime.Now.ToString("yyyyMMdd",CultureInfo.InvariantCulture));
            key.SetValue("EstimatedSize",(int)Math.Min(int.MaxValue,size/1024),RegistryValueKind.DWord);
            key.SetValue("NoModify",1,RegistryValueKind.DWord);
            key.SetValue("NoRepair",1,RegistryValueKind.DWord);
            // Windows lists a key only once it has a name.
            key.SetValue("DisplayName",Beta(root)?"M&C 测试版":"M&C");
        }
    }
    internal static void Remove(string root){
        root=Clean(root);
        if(Present(root))Registry.CurrentUser.DeleteSubKeyTree(Key(root),false);
    }
    static IEnumerable<string> Locations(){
        var found=new List<string>();
        using(var parent=Registry.CurrentUser.OpenSubKey(Parent)){
            if(parent==null)return found;
            foreach(var name in parent.GetSubKeyNames()){
                if(!name.StartsWith(Prefix,StringComparison.OrdinalIgnoreCase))continue;
                using(var key=parent.OpenSubKey(name)){
                    var at=key==null?null:key.GetValue("InstallLocation") as string;
                    if(!String.IsNullOrEmpty(at)&&Same(Key(at),Parent+"\\"+name))found.Add(at);
                }
            }
        }
        return found;
    }
    // Our own entries whose folder was deleted by hand. An absent drive proves nothing.
    internal static void Prune(){
        foreach(var root in Locations())try{
            if(new DriveInfo(Path.GetPathRoot(root)).IsReady&&!Directory.Exists(root))Remove(root);
        }catch(Exception){}
    }
    // Other installed copies that use the same personal data.
    internal static List<string> Others(string root){
        var found=new List<string>();root=Clean(root);
        foreach(var at in Locations())if(!Same(at,root)&&InstallTree.Holds(at))found.Add(at);
        return found;
    }
    // Folder names: for new installations, and up to 1.5.1.
    static string Folder(bool beta){return beta?"CineSync Lab 141":"MnC";}
    static string Former(bool beta){return beta?"CineSync Lab 141":"CineSync";}
    static bool Program(string at){return InstallTree.Holds(at);}
    static string Usual(string name){
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Programs",name);
    }
    // What the installer suggests: the copy that is already installed, or the usual place.
    internal static string Suggested(bool beta){
        string usual=Usual(Folder(beta));
        foreach(var name in new[]{Folder(beta),Former(beta)})if(Program(Usual(name)))return Usual(name);
        foreach(var at in Locations())if(Program(at)&&Beta(at)==beta)return at;
        return usual;
    }
    // The program folder for a place that was picked. A folder that holds the program is taken as it
    // is, any other gets a folder of our own inside. It need not exist, installing creates it.
    internal static string Inside(string picked,bool beta){
        picked=Clean(picked);
        if(Program(picked))return picked;
        if(Same(Path.GetFileName(picked),Folder(beta))&&Free(picked))return picked;
        // A copy under the former name stays where it is.
        if(!Program(Path.Combine(picked,Folder(beta)))&&Program(Path.Combine(picked,Former(beta))))return Path.Combine(picked,Former(beta));
        return Path.Combine(picked,Folder(beta));
    }
    // A path that was typed counts as it stands, unless other files are in there already.
    internal static string Typed(string path,bool beta){
        path=Clean(path);
        return Path.GetPathRoot(path)!=path&&(Free(path)||Program(path))?path:Inside(path,beta);
    }
    static bool Free(string at){
        // An installation that was interrupted continues in its own folder.
        try{return !Directory.Exists(at)||Directory.GetFileSystemEntries(at).Length==0||Directory.Exists(Path.Combine(at,".cinesync-rollback"));}
        catch(Exception){return false;}
    }
    internal static string Desktop=Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
    internal static string Link(bool beta){return Path.Combine(Desktop,beta?"CineSync Lab 141.lnk":"M&C.lnk");}
    internal static string FormerLink(bool beta){return Path.Combine(Desktop,Former(beta)+".lnk");}
    // The program a desktop shortcut starts, or null.
    internal static string Target(string link){
        try{
            if(!File.Exists(link))return null;
            var type=Type.GetTypeFromProgID("WScript.Shell");
            var item=type.InvokeMember("CreateShortcut",BindingFlags.InvokeMethod,null,Activator.CreateInstance(type),new object[]{link});
            return item.GetType().InvokeMember("TargetPath",BindingFlags.GetProperty,null,item,null) as string;
        }catch(Exception){return null;}
    }
    internal static bool OwnLink(string root,string link){
        var target=Target(link);
        return target!=null&&(Same(target,Path.Combine(Clean(root),InstallTree.Exe))||Same(target,Path.Combine(Clean(root),InstallTree.Old)));
    }
    // Both names a desktop shortcut to this copy can have.
    internal static List<string> OwnLinks(string root){
        var found=new List<string>();
        foreach(var link in new[]{Link(Beta(root)),FormerLink(Beta(root))})if(!found.Contains(link)&&OwnLink(root,link))found.Add(link);
        return found;
    }
    // Lets a shortcut start the program of this folder. One with the same name for another place stays.
    internal static bool Point(string root,string link){
        root=Clean(root);
        InstallTree.Check(link);
        if(File.Exists(link)&&!OwnLink(root,link))return false;
        var type=Type.GetTypeFromProgID("WScript.Shell");
        var item=type.InvokeMember("CreateShortcut",BindingFlags.InvokeMethod,null,Activator.CreateInstance(type),new object[]{link});
        string exe=Path.Combine(root,InstallTree.Name(root));
        Action<string,string> set=(name,value)=>item.GetType().InvokeMember(name,BindingFlags.SetProperty,null,item,new object[]{value});
        set("TargetPath",exe);set("IconLocation",exe+",0");set("WorkingDirectory",root);
        item.GetType().InvokeMember("Save",BindingFlags.InvokeMethod,null,item,null);
        return true;
    }
    // After an upgrade from the former name: one shortcut, with the present name, that works.
    internal static void Rename(string root){
        string old=FormerLink(Beta(root)),link=Link(Beta(root));
        if(old==link||!OwnLink(root,old))return;
        if(Point(root,link))File.Delete(old);else Point(root,old);
    }
    // For the updater. Up to 1.5.0 the installer left no entry, so an installed copy without
    // one is only recognised by what that installer alone produced: its default folder or
    // its desktop shortcut. Anything else may be a copied folder and stays unregistered.
    internal static bool Installed(string root){
        root=Clean(root);
        if(Present(root))return true;
        bool beta=Beta(root);
        return Same(root,Usual(Folder(beta)))||Same(root,Usual(Former(beta)))||OwnLinks(root).Count!=0;
    }
}
