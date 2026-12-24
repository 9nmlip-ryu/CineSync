// Windows bootstrap for the native client and optional signed packages.
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Security.Cryptography;
using System.Windows.Forms;

[assembly:AssemblyTitle(Digest.Product)]
[assembly:AssemblyVersion(Digest.Version)]
internal sealed class Setup : InstallWindow {
    readonly TextBox folder = new TextBox();
    readonly CheckBox shortcut = new CheckBox();
    readonly Button browse = new Button();
    readonly Label where = new Label(), hint = new Label();
    const string Product = Digest.Product;
    static bool Beta { get { return Product.Contains("-beta."); } }
    Setup() : base(Product + "  ·  安装", "v" + Digest.Label, Product.Contains("-beta.") ? "Windows 64 位测试版" : "Windows 64 位正式版", 330) {
        where.Text = "安装位置";
        folder.Text = Registration.Suggested(Beta);
        browse.SetBounds(S(Side+Wide-80), 0, S(80), S(30)); browse.Text = "浏览…";
        browse.Click += delegate {
            using (var dlg = new FolderBrowserDialog {Description = "选择安装位置，会自动在里面新建程序文件夹"}) {
                dlg.SelectedPath = Nearest(folder.Text);
                if (dlg.ShowDialog(this) == DialogResult.OK) folder.Text = Registration.Inside(dlg.SelectedPath, Beta);
            }
        };
        shortcut.Text = "创建桌面快捷方式";
        shortcut.Checked = true;
        hint.ForeColor = note.ForeColor;
        Add(where, 0, Wide, 4); Add(folder, 0, Wide-90, 10, browse); Add(shortcut, 0, Wide, 6); Add(hint, 0, Wide, 0);
        folder.TextChanged += delegate { Describe(); };
        Choose();
    }
    // The folder to open the dialog with: the one around the program folder, if it exists yet.
    static string Nearest(string path) {
        try {
            for (var at = Directory.GetParent(Path.GetFullPath(path.Trim())); at != null; at = at.Parent) if (at.Exists) return at.FullName;
        } catch (Exception) { }
        return "";
    }
    void Describe() {
        string present = null, moved = "";
        try {
            string typed = Registration.Clean(folder.Text.Trim()), path = Registration.Typed(typed, Beta);
            if (path != typed) moved = "\n这里已有其他文件，将安装到新文件夹 " + path;
            var exe = Path.Combine(path,"app","CineSync.exe");
            if (File.Exists(exe)) present = FileVersionInfo.GetVersionInfo(exe).ProductVersion ?? "";
        } catch (Exception) { }
        accept.Text = present != null ? "安装新版" : "安装";
        hint.Text = (present != null ? "此处已有 M&C " + present + "，将在原位置升级，个人数据保留。请先从系统托盘退出。" : "已有版本和个人数据将保留。") + moved +
            "\n播放本地影片需要另外安装 PotPlayer。";
    }
    void Actions(string yes, EventHandler run, string no, EventHandler decline) {
        accept.Click -= onAccept; other.Click -= onOther;
        onAccept = run; onOther = decline;
        accept.Click += run; other.Click += decline;
        accept.Text = yes; other.Text = no;
    }
    EventHandler onAccept, onOther;
    void Choose() {
        Only(where,folder,browse,shortcut,hint);
        Actions("安装", delegate { Install(); }, "取消", delegate { Close(); });
        Describe();
    }
    void Install() {
        string path;
        try { path = Registration.Typed(folder.Text.Trim(), Beta); }
        catch (Exception ex) { Failed(ex); return; }
        Show("正在准备", "安装位置：" + path, false, 0);
        Actions(accept.Text, delegate { }, "取消", delegate { Cancel(); });
        Work(delegate {
            Extract(path, Report, delegate { if (Stopping) throw new OperationCanceledException("已取消安装，没有改动已有文件。"); },
                Commit);
        }, delegate(Exception reason) { if (reason != null) Failed(reason); else Finished(path); });
    }
    void Failed(Exception reason) {
        if (reason is OperationCanceledException) { Choose(); hint.Text = reason.Message; return; }
        Show("没有安装完成", Explain(reason), true);
        Actions("重试", delegate { Install(); }, "返回", delegate { Choose(); });
    }
    void Finished(string path) {
        string remark = "";
        try { Registration.Write(path); Registration.Prune(); }
        catch (Exception ex) { remark = "\n未能登记到 Windows「已安装的应用」：" + ex.Message; }
        if (shortcut.Checked) {
            try {
                string link = Registration.Link(Product.Contains("-beta."));
                InstallTree.Check(link);
                dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                dynamic item = shell.CreateShortcut(link);
                if (!File.Exists(link)||String.Equals(item.TargetPath,Path.Combine(path,"CineSync.exe"),StringComparison.OrdinalIgnoreCase)) {
                    item.TargetPath = Path.Combine(path,"CineSync.exe");
                    item.IconLocation = item.TargetPath + ",0";
                    item.WorkingDirectory = path;
                    item.Save();
                } else remark += "\n桌面上已有指向其他位置的同名快捷方式，已保留。";
            } catch (Exception ex) { remark += "\n未创建快捷方式：" + ex.Message; }
        }
        Show("安装完成", "已安装到 " + path + remark, false, 1000);
        Actions("打开 M&&C", delegate {
            try { Process.Start(new ProcessStartInfo(Path.Combine(path, "CineSync.exe")) {WorkingDirectory = path}); Close(); }
            catch (Exception ex) { note.Text = "没能打开 M&C：" + ex.Message; }
        }, "完成", delegate { Close(); });
    }
    static bool HasContents(string target) {
        if (Path.GetPathRoot(target)==target) throw new IOException("请指定安装子目录。");
        InstallTree.Check(target);
        return Directory.Exists(target) && Directory.GetFileSystemEntries(target).Length!=0;
    }
    static void Extract(string target, Action<string,int> report, Action checkpoint, Action committing) {
        report("正在检查安装位置", 0);
        bool occupied=HasContents(target);
        if(occupied && Product.Contains("-beta.") && !File.Exists(InstallTree.At(target,"docs/CineSync-Lab-141.txt")))
            throw new IOException("测试版请选择空目录或同一测试版目录。");
        target=target.TrimEnd(Path.DirectorySeparatorChar);
        if(occupied&&File.Exists(InstallTree.At(target,"app/CineSync.exe"))){
            var info=FileVersionInfo.GetVersionInfo(InstallTree.At(target,"app/CineSync.exe"));
            Version existing;
            if(Version.TryParse(info.ProductVersion,out existing)&&existing>new Version(Digest.Version))
                throw new IOException("当前版本较新，请使用最新版安装包。");
        }
        // An open program would only fail later, halfway through replacing its files.
        if(occupied)Occupied.Require(target);
        bool legacy=occupied&&!File.Exists(InstallTree.At(target,InstallTree.Index))&&!Directory.Exists(InstallTree.At(target,".cinesync-rollback"));
        if(legacy&&(!File.Exists(InstallTree.At(target,"CineSync.exe"))||!File.Exists(InstallTree.At(target,"app/CineSync.exe"))))
            throw new IOException("此目录已有其他文件。请选择空目录或新的安装目录。");
        var parent = Directory.GetParent(target);
        if (parent == null) throw new IOException("请指定安装子目录。");
        var temp = Path.Combine(parent.FullName, ".cinesync-" + Guid.NewGuid().ToString("N"));
        using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("client.zip"))
        using (var sha = SHA256.Create()) {
            var block = new byte[1 << 20];
            long seen = 0;
            for (int n; (n = stream.Read(block, 0, block.Length)) > 0;) {
                checkpoint();
                sha.TransformBlock(block, 0, n, null, 0);
                seen += n;
                report("正在校验安装包", (int)(150 * seen / Math.Max(1, stream.Length)));
            }
            sha.TransformFinalBlock(block, 0, 0);
            if (BitConverter.ToString(sha.Hash).Replace("-","") != Digest.Value)
                throw new IOException("安装包校验失败，请重新下载。");
            stream.Position = 0;
            using (var zip = new ZipArchive(stream, ZipArchiveMode.Read)) {
                string prefix = Digest.Folder + "/";
                Directory.CreateDirectory(temp);
                try {
                    long total = 1, done = 0;
                    foreach (var entry in zip.Entries) total += entry.Length;
                    foreach (var entry in zip.Entries) {
                        if (!entry.FullName.StartsWith(prefix, StringComparison.Ordinal)) throw new IOException("无效的安装包。");
                        if (entry.Name.Length == 0) continue;
                        var dest = InstallTree.At(temp,entry.FullName.Substring(prefix.Length));
                        if (!dest.StartsWith(temp + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase)) throw new IOException("无效路径。");
                        Directory.CreateDirectory(Path.GetDirectoryName(dest));
                        using (var src = entry.Open())
                        using (var dst = new FileStream(dest, FileMode.CreateNew, FileAccess.Write))
                            for (int n; (n = src.Read(block, 0, block.Length)) > 0;) {
                                checkpoint();
                                dst.Write(block, 0, n);
                                done += n;
                                report("正在解压", 150 + (int)(650 * done / total));
                            }
                    }
                    if (!File.Exists(Path.Combine(temp,"CineSync.exe")) || !File.Exists(Path.Combine(temp,"app","CineSync.exe")))
                        throw new IOException("未找到启动器或主程序。");
                    report("正在核对文件", 820);
                    InstallTree.Inventory(temp);
                    if(occupied)Occupied.Require(target);
                    committing();
                    checkpoint();
                    report("正在写入安装位置", 900);
                    if(legacy)InstallTree.Adopt(target);
                    InstallTree.Apply(target,temp,null,!occupied,!occupied);
                } finally { if (Directory.Exists(temp)) Directory.Delete(temp,true); }
            }
        }
    }
    [STAThread]
    static int Main(string[] args) {
        if (args.Length == 2 && args[0] == "--extract") {
            try { Extract(Path.GetFullPath(args[1]), delegate { }, delegate { }, delegate { }); return 0; } catch { return 1; }
        }
        Application.EnableVisualStyles();
        Application.Run(new Setup());
        return 0;
    }
}
