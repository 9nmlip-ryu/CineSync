using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

// Opens every page of the installer or the uninstaller at several scales and looks for text
// that is covered or cut off. Compiled together with one of the two. Nothing is installed,
// registered or deleted: the pages are filled, their work is never started.
internal static class WindowTests {
    const BindingFlags Any=BindingFlags.Instance|BindingFlags.Static|BindingFlags.NonPublic|BindingFlags.Public;
    static int checks;
    static float tallest;
    static string pictures;
    static object Call(object form,string name,params object[] args){
        for(var type=form.GetType();type!=null;type=type.BaseType)foreach(var method in type.GetMethods(Any|BindingFlags.DeclaredOnly))
            if(method.Name==name&&method.GetParameters().Length==args.Length)return method.Invoke(form,args);
        throw new MissingMethodException(name);
    }
    static T Part<T>(object form,string name){return (T)form.GetType().GetField(name,Any).GetValue(form);}
    static void Look(InstallWindow form,string page){
        Application.DoEvents();
        page=form.GetType().Name+" "+page+" "+InstallWindow.Zoom;
        if(pictures!=null)using(var image=new Bitmap(form.Width,form.Height)){
            form.DrawToBitmap(image,new Rectangle(Point.Empty,form.Size));image.Save(Path.Combine(pictures,page+".png"),ImageFormat.Png);
        }
        var flaws=form.Flaws();checks++;tallest=Math.Max(tallest,form.Tall);
        if(flaws.Count!=0)throw new Exception(page+"\n  "+String.Join("\n  ",flaws.ToArray()));
        // Room for the title bar on a screen of 1920 x 1080 at 150 %.
        if(form.Tall>640)throw new Exception(page+" is "+form.Tall+" high");
    }
    static void Pages(string area){
        var kind=Assembly.GetExecutingAssembly().GetType("Uninstall")??Assembly.GetExecutingAssembly().GetType("Setup");
        string deep=area;
        foreach(var part in new[]{"很长的安装目录名称 with spaces","NoSpacesAtAllInThisVeryLongFolderNameThatCannotBeWrappedBetweenWords","CineSync"})deep=Path.Combine(deep,part);
        Directory.CreateDirectory(deep);
        var trouble=new IOException("对路径的访问被拒绝，文件正由另一进程使用："+Path.Combine(deep,"app","CineSync.Update.exe"));
        if(kind.Name=="Setup"){
            using(var form=(InstallWindow)Activator.CreateInstance(kind,true)){
                form.Show();Look(form,"choose");
                Part<TextBox>(form,"folder").Text=deep;Look(form,"long path");
                Call(form,"Failed",new OperationCanceledException("已取消安装，没有改动已有文件。"));Look(form,"cancelled");
                Call(form,"Failed",trouble);Look(form,"failed");
                Call(form,"Show","正在解压","安装位置："+deep,false,500);Look(form,"progress");
                Call(form,"Show","安装完成","已安装到 "+deep+"\n桌面上已有指向其他位置的同名快捷方式，已保留。\n未能登记到 Windows「已安装的应用」："+trouble.Message,false,1000);Look(form,"finished");
                Call(form,"Choose");Look(form,"back");
            }
            return;
        }
        for(int i=0;i<5;i++)File.WriteAllText(Path.Combine(deep,"我的影片 "+i+" [1080p][简繁内封字幕][WEB-DL][AAC].mkv"),"");
        foreach(bool beta in new[]{false,true})using(var form=(InstallWindow)Activator.CreateInstance(kind,Any,null,new object[]{deep,"1.5.1",beta},null)){
            string name=beta?"beta ":"";
            form.Show();Look(form,name+"choose");
            Part<Label>(form,"shared").Text="另一处安装仍在使用同一份个人数据："+deep;
            Part<CheckBox>(form,"personal").Checked=true;Look(form,name+"personal data");
            Call(form,"Confirm");Look(form,name+"confirm");
            Call(form,"Show","正在移除程序文件","程序位置："+deep,false,500);Look(form,name+"progress");
            Call(form,"Cancel");Look(form,name+"cancel");
            Call(form,"Failed",trouble);Look(form,name+"failed");
            Call(form,"Finished",false);Look(form,name+"finished");
            Call(form,"Finished",true);Look(form,name+"finished with data");
            Call(form,"Choose");Look(form,name+"back");
        }
    }
    [STAThread]
    static int Main(string[] args){
        Application.EnableVisualStyles();
        if(args.Length==1)pictures=args[0];
        var area=Path.Combine(Path.GetTempPath(),"cinesync-windows-"+Guid.NewGuid().ToString("N").Substring(0,8));
        try{
            foreach(var zoom in new[]{1f,1.25f,1.5f,1.75f,2f}){InstallWindow.Zoom=zoom;Pages(area);}
            Console.WriteLine("Window pages: "+checks+" checked, tallest "+tallest);return 0;
        }catch(Exception ex){Console.WriteLine(ex);return 1;}
        finally{try{Directory.Delete(area,true);}catch(Exception){}}
    }
}
