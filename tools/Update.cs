using System;
using System.Diagnostics;
using System.IO;
using System.Threading;
using System.Windows.Forms;
internal static class Update {
    static int Main(string[] args){
        if(args.Length!=4&&!(args.Length==5&&args[4]=="legacy132"))return 2;
        try{
            string root=Path.GetFullPath(args[0]),stage=Path.GetFullPath(args[1]);
            if(Directory.GetParent(root).FullName!=Directory.GetParent(stage).FullName||
               !Path.GetFileName(stage).StartsWith("CineSync-")||root==stage||
               InstallTree.Hash(InstallTree.At(stage,InstallTree.Index))!=args[2])return 3;
            try { using(var parent=Process.GetProcessById(int.Parse(args[3])))
                if(!parent.WaitForExit(30000))return 4;
            }catch(ArgumentException){}
            if(args.Length==5)InstallTree.Adopt(root);
            InstallTree.Apply(root,stage,delegate{
                string nonce=Guid.NewGuid().ToString("N");
                using(var signal=new EventWaitHandle(false,EventResetMode.ManualReset,@"Local\CineSync-Ready-"+nonce))
                using(var child=Process.Start(new ProcessStartInfo(InstallTree.At(root,"app/"+InstallTree.Exe),"--upgrade-start "+nonce){WorkingDirectory=root})){
                    for(int i=0;i<300&&!child.HasExited;i++)if(signal.WaitOne(100)){
                        if(!child.WaitForExit(350))return;
                        break;
                    }
                    if(!child.HasExited){child.Kill();child.WaitForExit();}
                    throw new IOException("新版未就绪，已请求回退");
                }
            },false);
            // The new version runs. An installed copy gets its entry, or the entry its new version.
            try{if(Registration.Installed(root))Registration.Write(root);}catch(Exception){}
            try{Registration.Rename(root);}catch(Exception){}
            return 0;
        }catch(Exception ex){MessageBox.Show(ex.Message+"\n请从原入口启动，必要时重新运行安装器恢复。","M&C 更新");return 1;}
    }
}
