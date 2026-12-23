using System;
using System.Drawing;
using System.IO;
using System.Threading;
using System.Windows.Forms;

// The window of the installer and the uninstaller. Coordinates are for 100 %;
// Windows Forms scales them once, together with the font.
internal class InstallWindow : Form {
    protected readonly Label heading=new Label(),note=new Label();
    protected readonly ProgressBar bar=new ProgressBar();
    protected readonly Button accept=new Button(),other=new Button();
    protected readonly Panel body=new Panel();
    static readonly Color Ink=Color.FromArgb(28,32,40),Quiet=Color.FromArgb(96,104,118),Fault=Color.FromArgb(178,38,30);
    protected const int Side=28,Wide=504;
    volatile bool stop;
    protected bool Busy{get;private set;}
    protected bool Stopping{get{return stop;}}
    // Replacing files is a transaction that has to reach its end or its rollback.
    volatile bool committing;

    protected InstallWindow(string caption,string product,string subtitle,int height){
        SuspendLayout();
        AutoScaleDimensions=new SizeF(96,96);AutoScaleMode=AutoScaleMode.Dpi;
        Text=caption;Font=new Font("Microsoft YaHei UI",10);BackColor=Color.White;ForeColor=Ink;
        StartPosition=FormStartPosition.CenterScreen;FormBorderStyle=FormBorderStyle.FixedDialog;
        MaximizeBox=false;ClientSize=new Size(Wide+2*Side,height);
        try{Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);}catch(Exception){}
        var mark=new PictureBox{Left=Side,Top=24,Width=48,Height=48,SizeMode=PictureBoxSizeMode.Zoom};
        try{if(Icon!=null)using(var large=new Icon(Icon,64,64))mark.Image=large.ToBitmap();}catch(Exception){}
        Controls.Add(mark);
        Controls.Add(new Label{Text=product,Font=new Font(Font.FontFamily,17,FontStyle.Bold),Left=Side+58,Top=20,AutoSize=true});
        Controls.Add(new Label{Text=subtitle,ForeColor=Quiet,Left=Side+61,Top=54,AutoSize=true});
        body.SetBounds(0,92,ClientSize.Width,height-92-64);Controls.Add(body);
        heading.SetBounds(Side,4,Wide,24);heading.Font=new Font(Font,FontStyle.Bold);
        note.SetBounds(Side,32,Wide,body.Height-32-22);note.ForeColor=Quiet;
        bar.SetBounds(Side,body.Height-14,Wide,8);bar.Maximum=1000;
        var line=new Label{BackColor=Color.FromArgb(226,230,236),Left=0,Top=height-64,Width=ClientSize.Width,Height=1};Controls.Add(line);
        accept.SetBounds(ClientSize.Width-Side-132,height-48,132,34);
        other.SetBounds(ClientSize.Width-Side-132-10-100,height-48,100,34);
        Controls.Add(accept);Controls.Add(other);AcceptButton=accept;
        body.Controls.AddRange(new Control[]{heading,note,bar});
    }
    // Scaling happens once, so everything has to be in the tree before this.
    protected void Ready(){ResumeLayout(false);PerformLayout();}
    protected void Only(params Control[] shown){
        foreach(Control item in body.Controls)item.Visible=Array.IndexOf(shown,item)>=0;
    }
    protected void Show(string title,string text,bool fault=false,int permille=-1){
        if(permille>=0)Only(heading,note,bar);else Only(heading,note);
        heading.Text=title;heading.ForeColor=fault?Fault:Ink;note.Text=text;
        if(permille>=0)Progress(permille);
    }
    void Progress(int permille){
        // Theme animation makes the bar lag; stepping one back shows the value at once.
        permille=Math.Max(0,Math.Min(1000,permille));
        if(permille<1000)bar.Value=permille+1;
        bar.Value=permille;
    }
    protected void Report(string text,int permille){
        try{BeginInvoke(new Action(delegate{if(Busy){if(heading.Text!=text)heading.Text=text;Progress(permille);}}));}
        catch(InvalidOperationException){}
    }
    // Called by the worker. A cancel that came first still counts, a later one cannot be pressed.
    protected void Commit(){Invoke(new Action(delegate{committing=true;other.Enabled=false;}));}
    protected void Cancel(){stop=true;other.Enabled=false;note.Text="正在取消并清理临时文件…";}
    protected void Work(Action job,Action<Exception> finished){
        Busy=true;stop=committing=false;accept.Enabled=false;
        var worker=new Thread(delegate(){
            Exception reason=null;
            try{job();}catch(Exception ex){reason=ex;}
            try{BeginInvoke(new Action(delegate{Busy=committing=false;accept.Enabled=other.Enabled=true;finished(reason);}));}
            catch(InvalidOperationException){}
        });
        // A foreground thread: the process waits for a transaction that has begun.
        worker.Start();
    }
    protected override void OnFormClosing(FormClosingEventArgs e){
        if(Busy&&e.CloseReason==CloseReason.UserClosing){
            e.Cancel=true;
            if(committing)note.Text="正在处理程序文件，请等它完成。中途停止会先恢复原样。";
            else if(!stop)Cancel();
        }
        base.OnFormClosing(e);
    }
    // Reasons in the words of the person in front of the screen.
    protected static string Explain(Exception ex){
        if(ex is UnauthorizedAccessException)return "没有写入权限，或文件被设为只读。\n"+ex.Message;
        var io=ex as IOException;
        if(io!=null){
            int code=io.HResult&0xffff;
            if(code==32||code==33)return "有文件正被其他程序使用。请退出 CineSync 和相关程序后重试。\n"+ex.Message;
            if(code==112||code==39)return "磁盘空间不足，请清理后重试。\n"+ex.Message;
        }
        return ex.Message;
    }
}
