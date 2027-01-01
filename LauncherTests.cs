// SPDX-License-Identifier: AGPL-3.0-only
// Exercise the actual embedded XAML and client checks without launching a game.
using System;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

static class LauncherTests {
    static void Require(bool value, [System.Runtime.CompilerServices.CallerLineNumber] int line = 0) {
        if (!value) throw new Exception("Launcher regression at line " + line);
    }
    [STAThread]
    public static void Main() {
        string output = AppDomain.CurrentDomain.BaseDirectory;
        Client client = Client.Read();
        string folder = Path.Combine(output, "launcher-test-" + Guid.NewGuid().ToString("N"));
        string original = Directory.GetCurrentDirectory();
        Directory.CreateDirectory(folder);
        Directory.SetCurrentDirectory(folder);
        try {
            Require(Client.Valid(Client.Host("  byond://game.example.com:1337 ")));
            foreach (string bad in new[] { "", "a:65536", "host:0", "host:3 /flag", "a&b", "https://host" })
                Require(!Client.Valid(bad));
            var defaults = Launcher.Layout();
            new Launcher(defaults, client);
            Require(((CheckBox)defaults.FindName("Models")).IsChecked == true);
            Require(((CheckBox)defaults.FindName("Face")).IsChecked == false);
            defaults.Close();
            File.WriteAllText("structure-models.ini", "[Models]\r\nEnabled=0\r\nFacePlayer=1\r\n");
            File.WriteAllText("servers.txt", "byond://game.example.com:1337\r\nbad host\r\n");
            var window = Launcher.Layout();
            var app = new Launcher(window, client);
            string installed = client.Find();
            string standard = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), @"BYOND\bin");
            if (client.Compatible(standard) && String.IsNullOrEmpty(Environment.GetEnvironmentVariable("PRIMERA_BYOND_BIN"))) {
                Require(String.Equals(standard, installed, StringComparison.OrdinalIgnoreCase));
                Console.WriteLine("Automatic discovery of BYOND in Program Files (x86): OK");
            }
            app.SetClient(installed);
            var address = (TextBox)window.FindName("Address");
            Require(address.Text == "game.example.com:1337");
            address.Text = "byond://example.net:1234";
            Require(address.Text == "example.net:1234");
            var models = (CheckBox)window.FindName("Models");
            var face = (CheckBox)window.FindName("Face");
            Require(models.IsChecked == false && face.IsChecked == true);
            Require((string)face.Content == "Поворачивать модели без ракурсов ко мне");
            Require(!face.IsEnabled);
            models.IsChecked = true;
            Require(face.IsEnabled && face.IsChecked == true);
            face.IsChecked = false;
            var view = (FrameworkElement)window.Content;
            view.Measure(new Size(552, 572));
            view.Arrange(new Rect(0, 0, 552, 572));
            view.UpdateLayout();
            var image = new RenderTargetBitmap(552, 572, 96, 96, PixelFormats.Pbgra32);
            image.Render(view);
            var png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(image));
            using (var file = File.Create(Path.Combine(output, "launcher-preview.png"))) png.Save(file);
            window.Close();
            var stage = Directory.CreateDirectory("stage").FullName;
            string archive = Path.Combine(stage, "client.zip");
            File.WriteAllText(archive, "bad");
            try { client.Install(stage); throw new Exception("Accepted corrupt ZIP"); }
            catch (InvalidDataException) { Require(!Directory.Exists(Client.Folder)); }
            var source = Environment.GetEnvironmentVariable("PRIMERA_TEST_BYOND_ZIP");
            if (!String.IsNullOrEmpty(source)) {
                File.Copy(source, archive, true);
                string bin = client.Install(stage);
                Require(client.Compatible(bin));
                string other = Directory.CreateDirectory(@"Program Files (x86)\BYOND\bin").FullName;
                File.Copy(Path.Combine(bin, "dreamseeker.exe"), Path.Combine(other, "dreamseeker.exe"));
                File.WriteAllText(Path.Combine(other, "byondcore.dll"), "wrong version");
                Require(client.FirstCompatible(new[] {other, bin}) == bin);
                Directory.CreateDirectory("bin");
                File.WriteAllText(@"bin\launch.exe", "");
                File.WriteAllText(@"bin\scene_probe.dll", "");
                var start = client.StartInfo(bin, "example.net:1337");
                Require(start.CreateNoWindow && !start.UseShellExecute && start.Arguments.EndsWith(" byond://example.net:1337"));
                File.AppendAllText(Path.Combine(bin, "byondwin.dll"), "invalid");
                Require(!client.Compatible(bin));
                Console.WriteLine("Portable client, hashes, silent helper startup configuration: OK");
            }
            Console.WriteLine("Launcher UI, settings, server history, URL validation and corrupt ZIP: OK");
        } finally {
            Directory.SetCurrentDirectory(original);
            Directory.Delete(folder, true);
        }
    }
}
