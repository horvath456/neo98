// SPDX-License-Identifier: GPL-2.0-or-later
// A window of Windows Forms: controls of COMCTL32, a menu, drawing with GDI+,
// a timer, a call from the thread pool and a collection while it is open.
// Compiled and run in the guest by tools/test_dotnet_host.py, which presses the
// button with the mouse.
using System;
using System.Drawing;
using System.IO;
using System.Threading;
using System.Windows.Forms;

class MainForm : Form
{
    static StreamWriter log;
    Label label = new Label();
    ProgressBar bar = new ProgressBar();
    System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();
    int ticks, clicks;

    static void Say(string s) { log.WriteLine(s); log.Flush(); }

    MainForm()
    {
        Text = "Windows Forms";
        StartPosition = FormStartPosition.Manual;
        Location = new Point(0, 0);
        ClientSize = new Size(420, 300);
        MenuStrip menu = new MenuStrip();
        menu.Items.Add("&File");
        menu.Items.Add("&Help");
        label.Text = "Not pressed";
        label.SetBounds(12, 34, 200, 20);
        TextBox box = new TextBox();
        box.Text = "Text box";
        box.SetBounds(12, 58, 200, 20);
        Button button = new Button();
        button.Text = "&Click me";
        button.SetBounds(230, 56, 100, 24);
        button.Click += delegate { label.Text = "Pressed " + ++clicks; };
        ListView list = new ListView();
        list.View = View.Details;
        list.SetBounds(12, 90, 390, 120);
        list.Columns.Add("Name", 160);
        list.Columns.Add("Size", 80);
        for (int i = 0; i < 5; ++i)
            list.Items.Add(new ListViewItem(new string[] { "Item " + i, (i * 100).ToString() }));
        bar.SetBounds(12, 222, 390, 16);
        Controls.AddRange(new Control[] { label, box, button, list, bar, menu });
        timer.Interval = 100;
        timer.Tick += Tick;
        timer.Start();
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        base.OnPaint(e);
        using (Pen pen = new Pen(Color.Red, 3)) e.Graphics.DrawEllipse(pen, 20, 248, 60, 40);
        e.Graphics.DrawString("GDI+ text", Font, Brushes.Blue, 100, 260);
    }

    void Tick(object sender, EventArgs a)
    {
        bar.Value = Math.Min(100, ++ticks * 2);
        if (ticks == 5)
            ThreadPool.QueueUserWorkItem(delegate
            {
                Invoke(new MethodInvoker(delegate { Say("invoked"); Text = "Invoked"; }));
            });
        if (ticks == 10) { GC.Collect(); GC.WaitForPendingFinalizers(); Say("collected"); }
        if (ticks == 50) { Say("clicks " + clicks); Close(); }
    }

    [STAThread]
    static int Main()
    {
        log = new StreamWriter("C:\\FORMS.TXT");
        Application.EnableVisualStyles();
        Application.ThreadException += delegate(object o, ThreadExceptionEventArgs e) { Say("FAIL " + e.Exception); Application.Exit(); };
        Application.Run(new MainForm());
        Say("end");
        return 0;
    }
}
