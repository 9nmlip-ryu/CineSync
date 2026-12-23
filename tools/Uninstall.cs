using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

[assembly:AssemblyTitle("CineSync 卸载")]
internal sealed class Uninstall : InstallWindow {
    readonly string root;
    readonly Label where=new Label(),place=new Label(),plan=new Label(),shared=new Label();
    readonly CheckBox personal=new CheckBox();
    readonly System.Drawing.Color calm;
    readonly PersonalData data=PersonalData.Current();
    EventHandler onAccept,onOther;
    bool programGone;
    const string Keep="卸载后将保留你的个人设置、服务器配置、聊天记录和影视库数据，重新安装后可以继续使用。";
    const string Lose="个人设置、语音身份、聊天记录、观看记录及模组数据将被永久删除，此操作无法撤销。";
    Uninstall(string at,string version,bool beta):base("CineSync  ·  卸载","CineSync"+(version.Length!=0?" v"+version:""),beta?"Windows 64 位测试版":"Windows 64 位正式版",360){
        root=at;calm=note.ForeColor;
        where.Text="程序位置";where.SetBounds(Side,4,300,24);
        place.SetBounds(Side,28,Wide,40);place.ForeColor=calm;place.Text=root;
        plan.SetBounds(Side,72,Wide,46);
        personal.SetBounds(Side,120,Wide,27);personal.Text="同时删除个人数据和设置";
        shared.SetBounds(Side+18,148,Wide-18,44);shared.ForeColor=calm;
        body.Controls.AddRange(new Control[]{where,place,plan,personal,shared});
        Ready();
        // The profile belongs to the account, not to one folder.
        var others=Registration.Others(root);
        if(beta||others.Count!=0){
            personal.Enabled=false;
            shared.Text=beta?"测试版可能与正式版共用个人数据，请从正式版卸载时选择删除。":"另一处安装仍在使用同一份个人数据："+others[0];
        }else shared.Text="便携版与安装版共用这份数据。你的影片、字幕和下载内容不会被删除。";
        personal.CheckedChanged+=delegate{Describe();};
        Choose();
    }
    void Actions(string yes,Action run,string no,Action decline){
        accept.Click-=onAccept;other.Click-=onOther;
        onAccept=delegate{run();};onOther=delegate{decline();};
        accept.Click+=onAccept;other.Click+=onOther;accept.Text=yes;other.Text=no;
        accept.Visible=yes.Length!=0;
    }
    void Describe(){
        plan.Text=personal.Checked?Lose:Keep;
        plan.ForeColor=personal.Checked?System.Drawing.Color.FromArgb(178,38,30):ForeColor;
    }
    void Choose(){
        Only(where,place,plan,personal,shared);Describe();
        Actions("卸载",delegate{if(personal.Checked)Confirm();else Begin();},"取消",Close);
    }
    void Confirm(){
        Show("确认永久删除个人数据？","将删除 "+data.Profile+" 中由 CineSync 写入的内容：\n"+
            "个人设置、自定义颜色、已保存的服务器、语音身份、聊天记录、影视库索引、观看记录和模组数据。\n"+
            "没有导出备份的语音身份无法找回。影片、字幕、下载内容和无法确认来源的文件会保留。",true);
        Actions("删除并卸载",Begin,"返回",Choose);
        ActiveControl=other;
    }
    void Begin(){
        Show("正在准备","程序位置："+root,false,0);
        Actions(accept.Text,delegate{},"取消",Cancel);
        bool everything=personal.Checked;
        Work(delegate{
            // Whatever would stop the second part is found before the first one starts.
            if(everything)data.Require();
            Removal.Program(root,Report,delegate{if(Stopping)throw new OperationCanceledException();},Commit);
            programGone=true;
            if(everything)data.Delete(Report);
            Report("正在完成",990);
            Removal.Finish(root);
        },delegate(Exception reason){if(reason==null)Finished(everything);else Failed(reason);});
    }
    void Failed(Exception reason){
        if(reason is OperationCanceledException){Choose();return;}
        Show("没有卸载完成",Explain(reason)+(programGone?"\n程序文件已经移除，剩余步骤可以重试，也可以稍后从「已安装的应用」继续。":"\n程序没有改动，可以继续使用。"),true);
        Actions("重试",Begin,"关闭",Close);
    }
    void Finished(bool everything){
        var left=new List<string>();
        if(Directory.Exists(root))foreach(var rel in Removal.Remaining(root))left.Add(Path.Combine(root,rel.Replace('/',Path.DirectorySeparatorChar)));
        int here=left.Count;
        if(everything)left.AddRange(data.Kept);
        string text=everything?"程序和个人数据已删除。":"程序已移除，个人数据保留在：\n"+data.Profile;
        if(left.Count!=0){
            text+="\n\n保留了 "+left.Count+" 个不属于程序或已被修改的文件，请自行确认是否需要：";
            for(int i=0;i<left.Count&&i<3;i++)text+="\n"+left[i];
            if(left.Count>3)text+="\n…";
        }
        Show("卸载完成",text);
        if(left.Count==0)Actions("完成",Close,"",delegate{});
        else Actions("打开所在文件夹",delegate{
            try{Process.Start("explorer.exe","\""+(here!=0?root:data.Profile)+"\"");}catch(Exception){}
            Close();
        },"完成",Close);
        other.Visible=left.Count!=0;
    }
    static void Explain(){
        MessageBox.Show("这个文件夹没有登记为已安装的 CineSync，通常是便携版或安装目录的副本，这里不会删除任何内容。\n\n"+
            "要移除它：先退出 CineSync，移走自己放进来的文件，再直接删除整个文件夹。\n"+
            "个人数据位于 "+PersonalData.Current().Profile+"，与其他 CineSync 共用，不会随文件夹删除。\n\n"+
            "如果它确实是用安装程序安装的旧版本，请用新版安装程序在原位置安装一次，再从 Windows「已安装的应用」卸载。","CineSync");
    }
    // A program cannot delete itself while it runs, so the copy in the temporary folder is
    // removed by the command processor. The path travels in a variable, not in the command.
    static void Vanish(string self){
        try{
            var info=new ProcessStartInfo(Environment.GetEnvironmentVariable("ComSpec")??"cmd.exe",
                "/d /c for /l %i in (1,1,30) do @(ping -n 2 127.0.0.1 >nul & del /f /q \"%CINESYNC_REMOVE%\" 2>nul & if not exist \"%CINESYNC_REMOVE%\" exit)");
            info.UseShellExecute=false;info.CreateNoWindow=true;info.WorkingDirectory=Path.GetTempPath();
            info.EnvironmentVariables["CINESYNC_REMOVE"]=self;
            Process.Start(info).Dispose();
        }catch(Exception){}
    }
    [STAThread]
    static int Main(string[] args){
        Application.EnableVisualStyles();
        string self=Path.GetFullPath(Application.ExecutablePath);
        bool copy=args.Length==3&&args[0]=="--from";
        try{
            var folder=Path.GetDirectoryName(self);
            string root=copy?Registration.Clean(args[1]):Path.GetDirectoryName(folder);
            if(!copy&&!String.Equals(Path.GetFileName(folder),"app",StringComparison.OrdinalIgnoreCase)||root==null||
               !Registration.Present(root)||!File.Exists(InstallTree.At(root,InstallTree.Index))){Explain();return 2;}
            if(!copy){
                var temp=Path.Combine(Path.GetTempPath(),"CineSync-Uninstall-"+Guid.NewGuid().ToString("N")+".exe");
                File.Copy(self,temp);
                using(var me=Process.GetCurrentProcess())
                    Process.Start(new ProcessStartInfo(temp,"--from \""+root+"\" "+me.Id){UseShellExecute=false,WorkingDirectory=Path.GetTempPath()}).Dispose();
                return 0;
            }
            try{using(var parent=Process.GetProcessById(int.Parse(args[2])))parent.WaitForExit(10000);}catch(ArgumentException){}
            Application.Run(new Uninstall(root,Registration.Version(root),Registration.Beta(root)));
            return 0;
        }catch(Exception ex){MessageBox.Show(ex.Message,"CineSync 卸载");return 1;}
        finally{if(copy&&Path.GetFileName(self).StartsWith("CineSync-Uninstall-",StringComparison.Ordinal))Vanish(self);}
    }
}
