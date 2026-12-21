// Windows bootstrap for the native client and optional signed packages.
using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Security.Cryptography;
using System.Windows.Forms;

[assembly:AssemblyTitle(Digest.Product)]
[assembly:AssemblyVersion(Digest.Version)]
internal sealed class Setup : Form {
    readonly TextBox folder = new TextBox();
    readonly CheckBox shortcut = new CheckBox();
    readonly Button install = new Button();
    readonly Label note = new Label();
    const string Product = Digest.Product;
    static string AvailableFolder(string parent) {
        return Path.Combine(parent,Product.Contains("-beta.")?"CineSync Lab 141":"CineSync");
    }
    Setup() {
        Text = Product + "  ·  安装";
        Font = new Font("Microsoft YaHei UI", 10);
        StartPosition = FormStartPosition.CenterScreen;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false;
        ClientSize = new Size(556, 267);
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        Controls.Add(new Label {Text = Product, Font = new Font(Font.FontFamily, 19, FontStyle.Bold), Left = 24, Top = 18, AutoSize = true});
        Controls.Add(new Label {Text = (Product.Contains("-beta.") ? "Windows 64 位测试版" : "Windows 64 位正式版") + "    /    选择安装目录", Left = 26, Top = 68, AutoSize = true});
        folder.SetBounds(28, 98, 408, 30);
        folder.Text = AvailableFolder(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs"));
        Controls.Add(folder);
        var browse = new Button {Left = 446, Top = 95, Width = 80, Height = 32, Text = "浏览…"};
        browse.Click += delegate {
            using (var dlg = new FolderBrowserDialog {Description = "选择 CineSync 安装目录"}) {
                if (dlg.ShowDialog(this) == DialogResult.OK) folder.Text = dlg.SelectedPath;
            }
        };
        Controls.Add(browse);
        shortcut.SetBounds(28, 141, 400, 27);
        shortcut.Text = "创建桌面快捷方式";
        shortcut.Checked = true;
        Controls.Add(shortcut);
        note.SetBounds(28, 192, 365, 60);
        note.Text = "已有版本和个人数据将保留。\n播放本地影片需要另外安装 PotPlayer。";
        Controls.Add(note);
        install.SetBounds(402, 194, 124, 40);
        EventHandler refresh = delegate {
            try { install.Text = File.Exists(Path.Combine(folder.Text.Trim(),"app","CineSync.exe")) ? "安装新版" : "安装"; }
            catch { install.Text = "安装"; }
        };
        folder.TextChanged += refresh;
        refresh(null,EventArgs.Empty);
        install.Click += delegate {
            try {
                Enabled = false;
                Cursor = Cursors.WaitCursor;
                note.Text = "正在校验和解压…";
                note.Refresh();
                var path = Path.GetFullPath(folder.Text.Trim());
                if(HasContents(path)&&MessageBox.Show("将升级已有 CineSync 安装。请先退出客户端。继续？",Product,MessageBoxButtons.YesNo)!=DialogResult.Yes){
                    Enabled=true;Cursor=Cursors.Default;return;
                }
                Extract(path);
                if (shortcut.Checked) {
                    try {
                        string link = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),Product.Contains("-beta.")?"CineSync Lab 141.lnk":"CineSync.lnk");
                        InstallTree.Check(link);
                        dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                        dynamic item = shell.CreateShortcut(link);
                        if (!File.Exists(link)||String.Equals(item.TargetPath,Path.Combine(path,"CineSync.exe"),StringComparison.OrdinalIgnoreCase)) {
                            item.TargetPath = Path.Combine(path,"CineSync.exe");
                            item.IconLocation = item.TargetPath + ",0";
                            item.WorkingDirectory = path;
                            item.Save();
                        }
                    } catch (Exception ex) { MessageBox.Show("安装已完成，未创建快捷方式。\n" + ex.Message); }
                }
                if (MessageBox.Show("已安装到 " + path + "\n立即打开 CineSync？", Product, MessageBoxButtons.YesNo) == DialogResult.Yes)
                    Process.Start(new ProcessStartInfo(Path.Combine(path, "CineSync.exe")) {WorkingDirectory = path});
                Close();
            } catch (Exception ex) { Enabled = true; Cursor = Cursors.Default; note.Text = "请检查安装位置后重试。"; MessageBox.Show(ex.Message,Product); }
        };
        Controls.Add(install);
        AcceptButton = install;
    }
    static bool HasContents(string target) {
        if (Path.GetPathRoot(target)==target) throw new IOException("请指定安装子目录。");
        InstallTree.Check(target);
        return Directory.Exists(target) && Directory.GetFileSystemEntries(target).Length!=0;
    }
    static void Extract(string target) {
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
        bool legacy=occupied&&!File.Exists(InstallTree.At(target,InstallTree.Index))&&!Directory.Exists(InstallTree.At(target,".cinesync-rollback"));
        if(legacy&&(!File.Exists(InstallTree.At(target,"CineSync.exe"))||!File.Exists(InstallTree.At(target,"app/CineSync.exe"))))
            throw new IOException("此目录已有其他文件。请选择空目录或新的安装目录。");
        var parent = Directory.GetParent(target);
        if (parent == null) throw new IOException("请指定安装子目录。");
        var temp = Path.Combine(parent.FullName, ".cinesync-" + Guid.NewGuid().ToString("N"));
        using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("client.zip"))
        using (var sha = SHA256.Create()) {
            if (BitConverter.ToString(sha.ComputeHash(stream)).Replace("-","") != Digest.Value)
                throw new IOException("安装包校验失败，请重新下载。");
            stream.Position = 0;
            using (var zip = new ZipArchive(stream, ZipArchiveMode.Read)) {
                string prefix = Digest.Folder + "/";
                Directory.CreateDirectory(temp);
                try {
                    foreach (var entry in zip.Entries) {
                        if (!entry.FullName.StartsWith(prefix, StringComparison.Ordinal)) throw new IOException("无效的安装包。");
                        if (entry.Name.Length == 0) continue;
                        var dest = InstallTree.At(temp,entry.FullName.Substring(prefix.Length));
                        if (!dest.StartsWith(temp + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase)) throw new IOException("无效路径。");
                        Directory.CreateDirectory(Path.GetDirectoryName(dest));
                        using (var src = entry.Open())
                        using (var dst = new FileStream(dest, FileMode.CreateNew, FileAccess.Write)) src.CopyTo(dst);
                    }
                    if (!File.Exists(Path.Combine(temp,"CineSync.exe")) || !File.Exists(Path.Combine(temp,"app","CineSync.exe")))
                        throw new IOException("未找到启动器或主程序。");
                    InstallTree.Inventory(temp);
                    if(legacy)InstallTree.Adopt(target);
                    InstallTree.Apply(target,temp,null,!occupied,!occupied);
                } finally { if (Directory.Exists(temp)) Directory.Delete(temp,true); }
            }
        }
    }
    [STAThread]
    static int Main(string[] args) {
        if (args.Length == 2 && args[0] == "--extract") {
            try { Extract(Path.GetFullPath(args[1])); return 0; } catch { return 1; }
        }
        Application.EnableVisualStyles();
        Application.Run(new Setup());
        return 0;
    }
}
