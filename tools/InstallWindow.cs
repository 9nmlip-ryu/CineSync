using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Threading;
using System.Windows.Forms;

// The window of the installer and the uninstaller. Sizes are written for 100 % and pass
// through S() once. Windows Forms must not scale as well: it scaled the controls inside
// the panel twice at 150 %. The rows of a page are stacked by the height of their text.
internal class InstallWindow : Form {
    protected readonly Label heading=new Label(),note=new Label();
    protected readonly ProgressBar bar=new ProgressBar();
    protected readonly Button accept=new Button(),other=new Button();
    protected readonly Panel body=new Panel();
    readonly Label line=new Label();
    static readonly Color Ink=Color.FromArgb(28,32,40),Quiet=Color.FromArgb(96,104,118),Fault=Color.FromArgb(178,38,30);
    protected const int Side=28,Wide=504;
    const int Head=92,Foot=64;
    // Tests draw the window at other scales than the one of the screen.
    internal static float Zoom=1;
    readonly float factor;
    readonly int least;
    sealed class Row{public Control Item,Beside;public int Gap;}
    readonly List<Row> rows=new List<Row>();
    Control[] shown=new Control[0];
    Size page;
    volatile bool stop;
    protected bool Busy{get;private set;}
    protected bool Stopping{get{return stop;}}
    // Replacing files is a transaction that has to reach its end or its rollback.
    volatile bool committing;

    protected InstallWindow(string caption,string version,string subtitle,int height){
        using(var g=Graphics.FromHwnd(IntPtr.Zero))factor=g.DpiX/96*Zoom;
        least=height;
        AutoScaleMode=AutoScaleMode.None;
        // Left to itself, Windows Forms reads the & as a shortcut mark and announces "MC".
        AccessibleName=caption;
        Text=caption;Font=Letters(10,FontStyle.Regular);BackColor=Color.White;ForeColor=Ink;
        StartPosition=FormStartPosition.CenterScreen;FormBorderStyle=FormBorderStyle.FixedDialog;
        MaximizeBox=false;ClientSize=page=new Size(S(Wide+2*Side),S(height));
        try{Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);}catch(Exception){}
        // Icon without its tile, the drawn name and beside it the version.
        var mark=new PictureBox{SizeMode=PictureBoxSizeMode.Zoom,AccessibleName="M&C"};
        mark.SetBounds(S(Side),S(24),S(LogoWide),S(48));
        mark.Image=Logo();
        Controls.Add(mark);
        Controls.Add(new Label{Text=version,Font=Letters(12,FontStyle.Regular),ForeColor=Quiet,Left=S(Side+LogoWide+8),Top=S(23),AutoSize=true});
        Controls.Add(new Label{Text=subtitle,ForeColor=Quiet,Left=S(Side+LogoWide+9),Top=S(49),AutoSize=true});
        body.SetBounds(0,S(Head),page.Width,S(height-Head-Foot));Controls.Add(body);
        line.BackColor=Color.FromArgb(226,230,236);Controls.Add(line);
        Controls.Add(accept);Controls.Add(other);AcceptButton=accept;
        heading.Font=new Font(Font,FontStyle.Bold);note.ForeColor=Quiet;bar.Maximum=1000;
        Add(heading,0,Wide,4);Add(note,0,Wide,8);
        bar.SetBounds(S(Side),0,S(Wide),S(8));body.Controls.Add(bar);
    }
    const int LogoWide=136;
    static Image Logo(){
        using(var stream=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("logo.png"))
        using(var image=Image.FromStream(stream))return new Bitmap(image);
    }
    protected int S(int value){return (int)Math.Round(value*factor);}
    // In pixels, so that the text follows the same factor as everything around it.
    Font Letters(float points,FontStyle style){return new Font("Microsoft YaHei UI",points*96/72*factor,style,GraphicsUnit.Pixel);}
    // Adds a row below the others, with the space that follows it.
    protected void Add(Control item,int indent,int width,int gap,Control beside=null){
        item.SetBounds(S(Side+indent),0,S(width),S(28));
        rows.Add(new Row{Item=item,Beside=beside,Gap=gap});body.Controls.Add(item);
        if(beside!=null)body.Controls.Add(beside);
        var text=item as Label;
        if(text!=null){text.UseMnemonic=false;text.TextChanged+=delegate{Arrange();};}
    }
    const TextFormatFlags Wrapped=TextFormatFlags.WordBreak|TextFormatFlags.TextBoxControl|TextFormatFlags.NoPrefix;
    static Size Needs(Control item,int width){
        return TextRenderer.MeasureText(item.Text.Length==0?" ":item.Text,item.Font,new Size(width,Int32.MaxValue),Wrapped);
    }
    void Arrange(){
        if(shown.Length==0)return;
        int top=S(4),end=top;bool progress=Array.IndexOf(shown,bar)>=0;
        foreach(var row in rows){
            if(Array.IndexOf(shown,row.Item)<0)continue;
            // Slightly narrower than the label, so that rounding never costs the last line.
            if(row.Item is Label)row.Item.Height=Needs(row.Item,row.Item.Width-S(4)).Height+S(2);
            int tall=row.Beside!=null?Math.Max(row.Item.Height,row.Beside.Height):row.Item.Height;
            row.Item.Top=top+(tall-row.Item.Height)/2;
            if(row.Beside!=null)row.Beside.Top=top+(tall-row.Beside.Height)/2;
            end=top+tall;top=end+S(row.Gap);
        }
        int inside=Math.Max(S(least-Head-Foot),end+S(progress?28:8));
        body.Height=inside;bar.Top=inside-S(14);
        int foot=body.Top+inside;
        line.SetBounds(0,foot,page.Width,1);
        accept.SetBounds(page.Width-S(Side+132),foot+S(15),S(132),S(34));
        other.SetBounds(accept.Left-S(110),accept.Top,S(100),S(34));
        page=new Size(page.Width,foot+S(Foot));
        if(ClientSize==page)return;
        ClientSize=page;
        if(!IsHandleCreated)return;
        // A page that grew must not push its buttons below the screen.
        var area=Screen.FromControl(this).WorkingArea;
        if(Bottom>area.Bottom)Top=Math.Max(area.Top,area.Bottom-Height);
    }
    internal float Tall{get{return page.Height/factor;}}
    // For tests: everything that overlaps, leaves its parent or cannot show all of its text.
    internal List<string> Flaws(){
        var found=new List<string>();
        foreach(var parent in new Control[]{this,body}){
            // Windows keeps a window within the screen; the page is what was asked for.
            var room=new Rectangle(Point.Empty,parent==this?page:body.Size);
            var seen=new List<Control>();
            foreach(Control item in parent.Controls)if(item.Visible)seen.Add(item);
            for(int i=0;i<seen.Count;i++){
                var item=seen[i];string name=item.GetType().Name+" \""+item.Text+"\" "+item.Bounds;
                if(!room.Contains(item.Bounds))found.Add("outside: "+name);
                for(int j=0;j<i;j++)if(item.Bounds.IntersectsWith(seen[j].Bounds))found.Add("overlap: "+name+" and \""+seen[j].Text+"\" "+seen[j].Bounds);
                if(item is Label&&item!=line&&!item.AutoSize){
                    var needs=Needs(item,item.Width);
                    if(needs.Height>item.Height||needs.Width>item.Width)found.Add("cut off: "+name+" needs "+needs);
                }else if(item is ButtonBase&&TextRenderer.MeasureText(item.Text,item.Font).Width+S(item is CheckBox?20:4)>item.Width)found.Add("cut off: "+name);
            }
        }
        return found;
    }
    protected void Only(params Control[] visible){
        shown=visible;
        foreach(Control item in body.Controls)item.Visible=Array.IndexOf(visible,item)>=0;
        Arrange();
    }
    protected void Show(string title,string text,bool fault=false,int permille=-1){
        heading.Text=title;heading.ForeColor=fault?Fault:Ink;note.Text=text;
        if(permille>=0)Only(heading,note,bar);else Only(heading,note);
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
            if(code==32||code==33)return "有文件正被其他程序使用。请退出 M&C 和相关程序后重试。\n"+ex.Message;
            if(code==112||code==39)return "磁盘空间不足，请清理后重试。\n"+ex.Message;
        }
        return ex.Message;
    }
}
