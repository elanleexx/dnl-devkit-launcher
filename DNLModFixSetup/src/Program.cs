// DNL Mod Fix Setup: instala, actualiza, desactiva o quita el cargador de mods (version.dll) en Dark and Light.
// Idioma: --lang es|en, o la variable DNL_LANG (la pone el DevKit Launcher); si no, el de Windows. Se cambia también desde la ventana.
// Uso sin ventana (pruebas): DNLModFixSetup.exe --game "<carpeta Win64>" --status|--install|--uninstall|--disable|--enable --out <fichero>
// Solo para revisar el diseño: DNLModFixSetup.exe --snapshot <carpeta> (dibuja la ventana fuera de la vista; no cambia nada).
using System;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Microsoft.Win32;

namespace DNLModFixSetup
{
    static class T
    {
        public static bool Es = Default();
        public static string S(string es, string en) { return Es ? es : en; }
        public static string Code { get { return Es ? "es" : "en"; } }
        static bool Default()
        {
            var env = (Environment.GetEnvironmentVariable("DNL_LANG") ?? "").Trim().ToLowerInvariant();
            if (env.StartsWith("es")) return true;
            if (env.StartsWith("en")) return false;
            return CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "es";
        }
    }

    enum State { NoGame, WrongVersion, NotInstalled, Installed, Outdated, Disabled, Foreign }

    class Game
    {
        public const uint FinalTimestamp = 0x5DC9271D;   // DNL.exe de la versión final (build 4388726)
        public const uint ServerTimestamp = 0x5DC92A95;  // DNLServer.exe de la misma versión (servidor dedicado)
        public const string ProductName = "DNL Mod Loader";
        public string Win64;                              // ...\Dark and Light\DNL\Binaries\Win64 (juego o servidor dedicado)

        // El juego trae los dos ejecutables; un servidor dedicado instalado con SteamCMD solo DNLServer.exe.
        public static bool HasExe(string dir) { return dir != null && (File.Exists(Path.Combine(dir, "DNL.exe")) || File.Exists(Path.Combine(dir, "DNLServer.exe"))); }
        public string Exe { get { var g = Path.Combine(Win64, "DNL.exe"); return File.Exists(g) ? g : Path.Combine(Win64, "DNLServer.exe"); } }
        public bool IsServerOnly { get { return Win64 != null && !File.Exists(Path.Combine(Win64, "DNL.exe")); } }
        public string Dll { get { return Path.Combine(Win64, "version.dll"); } }
        public string DisableFlag { get { return Path.Combine(Win64, "DNLModLoader.disable"); } }
        public string LogFile { get { return Path.GetFullPath(Path.Combine(Win64, @"..\..\Saved\DNLModLoader\loader.log")); } }

        public static string Find()
        {
            // Primero el juego (529180); si no está, el servidor dedicado de Steam (630230).
            foreach (var app in new[] { new[] { "529180", "Dark and Light" }, new[] { "630230", "Dark and Light Dedicated Server" } })
                foreach (var lib in SteamLibraries())
                {
                    var acf = Path.Combine(lib, "steamapps", "appmanifest_" + app[0] + ".acf");
                    string dir = app[1];
                    if (File.Exists(acf))
                    {
                        var m = Regex.Match(File.ReadAllText(acf), "\"installdir\"\\s+\"([^\"]+)\"");
                        if (m.Success) dir = m.Groups[1].Value;
                    }
                    var win64 = Path.Combine(lib, "steamapps", "common", dir, "DNL", "Binaries", "Win64");
                    if (HasExe(win64)) return win64;
                }
            return null;
        }

        static string[] SteamLibraries()
        {
            var list = new System.Collections.Generic.List<string>();
            string steam = null;
            try { steam = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath", null) as string; } catch { }
            if (string.IsNullOrEmpty(steam)) steam = @"C:\Program Files (x86)\Steam";
            steam = steam.Replace('/', '\\');
            list.Add(steam);
            var vdf = Path.Combine(steam, "steamapps", "libraryfolders.vdf");
            if (File.Exists(vdf))
                foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"path\"\\s+\"([^\"]+)\""))
                    list.Add(m.Groups[1].Value.Replace(@"\\", @"\"));
            return list.Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
        }

        public static uint PeTimestamp(string file)
        {
            using (var f = new BinaryReader(File.OpenRead(file)))
            {
                f.BaseStream.Seek(0x3C, SeekOrigin.Begin);
                int pe = f.ReadInt32();
                f.BaseStream.Seek(pe + 8, SeekOrigin.Begin);
                return f.ReadUInt32();
            }
        }

        public static Version DllVersion(string file, out bool ours)
        {
            var v = FileVersionInfo.GetVersionInfo(file);
            ours = v.ProductName == ProductName;
            Version r;
            if (ours) return Version.TryParse(v.FileVersion ?? "", out r) ? r : new Version(0, 0);
            // Cargadores anteriores a la 1.0 sin información de versión: se reconocen por el texto de su registro.
            var marker = System.Text.Encoding.Unicode.GetBytes("=== DNL Mod Loader ");
            var bytes = File.ReadAllBytes(file);
            for (int i = 0; i + marker.Length <= bytes.Length; i++)
            {
                int k = 0; while (k < marker.Length && bytes[i + k] == marker[k]) k++;
                if (k == marker.Length) { ours = true; return new Version(0, 0); }
            }
            return new Version(0, 0);
        }

        public static Version Bundled()
        {
            // La versión del cargador incluido se lee del propio recurso (se copia a un fichero temporal para leer su información).
            var tmp = Path.Combine(Path.GetTempPath(), "dnlmodfix_check_" + Guid.NewGuid().ToString("N") + ".dll");
            try { File.WriteAllBytes(tmp, Payload()); bool ours; return DllVersion(tmp, out ours); }
            finally { try { File.Delete(tmp); } catch { } }
        }

        public static byte[] Payload()
        {
            using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("version.dll"))
            using (var m = new MemoryStream()) { s.CopyTo(m); return m.ToArray(); }
        }

        public State GetState(out string detail)
        {
            detail = "";
            if (Win64 == null || !File.Exists(Exe)) return State.NoGame;
            uint ts = PeTimestamp(Exe);
            if (ts != (IsServerOnly ? ServerTimestamp : FinalTimestamp)) { detail = Path.GetFileName(Exe) + " " + ts.ToString("X8"); return State.WrongVersion; }
            if (!File.Exists(Dll)) return State.NotInstalled;
            bool ours; var v = DllVersion(Dll, out ours);
            if (!ours) return State.Foreign;
            detail = v.ToString(2);
            if (File.Exists(DisableFlag)) return State.Disabled;
            return v < Bundled() ? State.Outdated : State.Installed;
        }

        public static bool GameRunning() { return Process.GetProcessesByName("DNL").Length > 0 || Process.GetProcessesByName("DNLServer").Length > 0; }

        public void Install()
        {
            string d; var st = GetState(out d);
            if (st == State.NoGame || st == State.WrongVersion) throw new InvalidOperationException(Describe(st, d));
            if (st == State.Foreign) throw new InvalidOperationException(Describe(st, d));
            if (GameRunning()) throw new InvalidOperationException(T.S("Cierra Dark and Light (juego y servidor) antes de continuar.", "Close Dark and Light (game and server) first."));
            var tmp = Dll + ".new";
            File.WriteAllBytes(tmp, Payload());
            if (File.Exists(Dll)) File.Delete(Dll);
            File.Move(tmp, Dll);
            if (File.Exists(DisableFlag)) File.Delete(DisableFlag);
        }

        public void Uninstall()
        {
            string d; var st = GetState(out d);
            if (st == State.Foreign) throw new InvalidOperationException(Describe(st, d));
            if (GameRunning()) throw new InvalidOperationException(T.S("Cierra Dark and Light (juego y servidor) antes de continuar.", "Close Dark and Light (game and server) first."));
            if (st != State.NoGame && File.Exists(Dll)) File.Delete(Dll);
            if (File.Exists(DisableFlag)) File.Delete(DisableFlag);
        }

        public void SetEnabled(bool on)
        {
            string d; var st = GetState(out d);
            if (st != State.Installed && st != State.Outdated && st != State.Disabled) throw new InvalidOperationException(Describe(st, d));
            if (on) { if (File.Exists(DisableFlag)) File.Delete(DisableFlag); }
            else File.WriteAllText(DisableFlag, "DNL Mod Loader disabled\r\n");
        }

        public static string Describe(State st, string d)
        {
            switch (st)
            {
                case State.NoGame: return T.S("No se encuentra Dark and Light. Elige la carpeta DNL\\Binaries\\Win64 del juego o del servidor dedicado.",
                                              "Dark and Light was not found. Choose the DNL\\Binaries\\Win64 folder of the game or the dedicated server.");
                case State.WrongVersion: return T.S("Este ejecutable no es de la versión final (" + d + "). El arreglo solo funciona con la versión final de Steam.",
                                                    "This executable is not the final version (" + d + "). The fix only works with the final Steam version.");
                case State.NotInstalled: return T.S("El arreglo no está instalado.", "The fix is not installed.");
                case State.Installed: return T.S("Instalado y activo (versión " + d + ").", "Installed and enabled (version " + d + ").");
                case State.Outdated: return d == "0.0"
                    ? T.S("Hay instalada una versión de prueba anterior. Pulsa Actualizar.", "An earlier test version is installed. Press Update.")
                    : T.S("Instalado (versión " + d + "). Hay una versión nueva: pulsa Actualizar.", "Installed (version " + d + "). A newer version is included: press Update.");
                case State.Disabled: return T.S("Instalado pero desactivado (versión " + d + ").", "Installed but disabled (version " + d + ").");
                case State.Foreign: return T.S("Ya hay un version.dll de otro programa en la carpeta del juego. No se toca: quítalo tú si quieres usar este arreglo.",
                                               "Another program's version.dll is already in the game folder. It will not be touched: remove it yourself to use this fix.");
            }
            return "";
        }
    }

    class MainForm : Form
    {
        readonly Game game = new Game();
        readonly TextBox path = new TextBox { ReadOnly = true, Width = 470 };
        readonly Label status = new Label { AutoSize = false, Width = 560, Height = 60 };
        readonly Button browse = new Button(), install = new Button(), uninstall = new Button(), toggle = new Button(), log = new Button(), folder = new Button(), lang = new Button();
        readonly Label intro = new Label { AutoSize = false, Width = 560, Height = 60, Location = new Point(15, 12) };
        readonly Label lbl = new Label { AutoSize = true, Location = new Point(15, 80) };

        public MainForm()
        {
            Text = "DNL Mod Fix " + Game.Bundled().ToString(2);
            FormBorderStyle = FormBorderStyle.FixedDialog; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(590, 300); Font = new Font("Segoe UI", 9f);
            path.Location = new Point(15, 100);
            browse.Location = new Point(495, 98); browse.Width = 80;
            status.Location = new Point(15, 135);
            install.Location = new Point(15, 205); install.Width = 135;
            uninstall.Location = new Point(160, 205); uninstall.Width = 135;
            toggle.Location = new Point(305, 205); toggle.Width = 135;
            log.Location = new Point(15, 250); log.Width = 135;
            folder.Location = new Point(160, 250); folder.Width = 135;
            lang.Location = new Point(440, 250); lang.Width = 135;
            Controls.AddRange(new Control[] { intro, lbl, path, browse, status, install, uninstall, toggle, log, folder, lang });
            lang.Click += (s, e) => { T.Es = !T.Es; ApplyTexts(); };
            Shown += (s, e) => { path.SelectionLength = 0; ActiveControl = install.Enabled ? (Control)install : browse; };

            browse.Click += (s, e) => Browse();
            install.Click += (s, e) => Run(() => game.Install(), T.S("Arreglo instalado. Ya puedes abrir el juego.", "Fix installed. You can start the game now."));
            uninstall.Click += (s, e) => Run(() => game.Uninstall(), T.S("Arreglo quitado.", "Fix removed."));
            toggle.Click += (s, e) => { string d; bool dis = game.GetState(out d) == State.Disabled; Run(() => game.SetEnabled(dis), dis ? T.S("Arreglo activado.", "Fix enabled.") : T.S("Arreglo desactivado.", "Fix disabled.")); };
            log.Click += (s, e) => { if (File.Exists(game.LogFile)) Process.Start("notepad.exe", "\"" + game.LogFile + "\""); else MessageBox.Show(T.S("Todavía no hay registro: abre el juego una vez.", "No log yet: start the game once.")); };
            folder.Click += (s, e) => { if (game.Win64 != null) Process.Start("explorer.exe", "\"" + game.Win64 + "\""); };

            game.Win64 = Game.Find();
            ApplyTexts();
        }

        // Todos los textos fijos de la ventana; se vuelve a llamar al cambiar de idioma.
        void ApplyTexts()
        {
            intro.Text = T.S("Arreglo de la comunidad para Dark and Light: hace que funcionen los mods con ID alto de Workshop y que las ramas de los mods aparezcan en el árbol tecnológico; con el mod Community Fixes, además corrige fallos del juego. No es oficial ni de Snail Games.",
                             "Community fix for Dark and Light: makes high-ID Workshop mods load and adds mod branches to the tech tree; with the Community Fixes mod it also fixes game bugs. Not official and not affiliated with Snail Games.");
            lbl.Text = T.S("Carpeta del juego (DNL\\Binaries\\Win64):", "Game folder (DNL\\Binaries\\Win64):");
            browse.Text = T.S("Elegir...", "Browse...");
            uninstall.Text = T.S("Quitar", "Uninstall");
            log.Text = T.S("Ver registro", "Open log");
            folder.Text = T.S("Abrir carpeta", "Open folder");
            lang.Text = T.S("English", "Español");
            Refresh2();
        }

        // --snapshot: dibuja la ventana en los dos idiomas sin mostrarla ni tocar nada.
        public void Snapshot(string dir)
        {
            Directory.CreateDirectory(dir);
            foreach (var es in new[] { true, false })
            {
                T.Es = es; ApplyTexts();
                using (var b = new Bitmap(Width, Height)) { DrawToBitmap(b, new Rectangle(0, 0, Width, Height)); b.Save(Path.Combine(dir, es ? "modfix_es.png" : "modfix_en.png")); }
            }
        }

        void Browse()
        {
            using (var d = new FolderBrowserDialog { Description = T.S("Elige la carpeta DNL\\Binaries\\Win64 de Dark and Light (juego o servidor dedicado)", "Choose Dark and Light's DNL\\Binaries\\Win64 folder (game or dedicated server)") })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                var p = d.SelectedPath;
                var nested = Path.Combine(p, "DNL", "Binaries", "Win64");
                if (!Game.HasExe(p) && Game.HasExe(nested)) p = nested;
                game.Win64 = p; Refresh2();
            }
        }

        void Run(Action a, string ok)
        {
            try { a(); Refresh2(); MessageBox.Show(this, ok, Text); }
            catch (UnauthorizedAccessException)
            {
                if (MessageBox.Show(this, T.S("Windows no deja escribir en la carpeta del juego. ¿Abrir el instalador como administrador?",
                                              "Windows does not allow writing to the game folder. Restart the installer as administrator?"), Text, MessageBoxButtons.YesNo) == DialogResult.Yes)
                {
                    try { Process.Start(new ProcessStartInfo(Application.ExecutablePath, "--lang " + T.Code) { Verb = "runas", UseShellExecute = true }); Close(); } catch { }
                }
            }
            catch (Exception ex) { Refresh2(); MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        }

        void Refresh2()
        {
            string d; var st = game.GetState(out d);
            path.Text = game.Win64 ?? "";
            status.Text = Game.Describe(st, d);
            bool ok = st != State.NoGame && st != State.WrongVersion && st != State.Foreign;
            install.Enabled = ok;
            install.Text = st == State.NotInstalled ? T.S("Instalar", "Install") : (st == State.Outdated ? T.S("Actualizar", "Update") : T.S("Reinstalar", "Reinstall"));
            uninstall.Enabled = st == State.Installed || st == State.Outdated || st == State.Disabled;
            toggle.Enabled = uninstall.Enabled;
            toggle.Text = st == State.Disabled ? T.S("Activar", "Enable") : T.S("Desactivar", "Disable");
        }
    }

    static class Program
    {
        [STAThread]
        static int Main(string[] args)
        {
            // --lang es|en (lo pasa el DevKit Launcher) se quita antes de mirar el resto de argumentos
            var rest = new System.Collections.Generic.List<string>();
            for (int i = 0; i < args.Length; i++)
            {
                if (args[i] == "--lang" && i + 1 < args.Length) { var l = args[++i].ToLowerInvariant(); if (l.StartsWith("es")) T.Es = true; else if (l.StartsWith("en")) T.Es = false; }
                else rest.Add(args[i]);
            }
            Application.EnableVisualStyles();
            int si = rest.IndexOf("--snapshot");
            if (si >= 0 && si + 1 < rest.Count)
            {
                using (var f = new MainForm { StartPosition = FormStartPosition.Manual, Location = new Point(-32000, -32000), ShowInTaskbar = false })
                { f.Show(); Application.DoEvents(); f.Snapshot(rest[si + 1]); f.Close(); }
                return 0;
            }
            if (rest.Count > 0) return Cli(rest.ToArray());
            Application.Run(new MainForm());
            return 0;
        }

        // Modo sin ventana para pruebas y scripts: escribe el resultado en --out.
        static int Cli(string[] args)
        {
            string gameDir = null, outFile = null, action = null;
            for (int i = 0; i < args.Length; i++)
            {
                if (args[i] == "--game" && i + 1 < args.Length) gameDir = args[++i];
                else if (args[i] == "--out" && i + 1 < args.Length) outFile = args[++i];
                else action = args[i];
            }
            var g = new Game { Win64 = gameDir ?? Game.Find() };
            string result; int code = 0;
            try
            {
                switch (action)
                {
                    case "--install": g.Install(); break;
                    case "--uninstall": g.Uninstall(); break;
                    case "--disable": g.SetEnabled(false); break;
                    case "--enable": g.SetEnabled(true); break;
                    case "--status": break;
                    default: throw new ArgumentException("unknown action " + action);
                }
                string d; var st = g.GetState(out d);
                result = action + " OK | " + st + " " + d + " | " + g.Win64;
            }
            catch (Exception ex) { string d; result = action + " ERROR | " + ex.Message + " | state " + g.GetState(out d); code = 1; }
            if (outFile != null) File.WriteAllText(outFile, result + Environment.NewLine);
            return code;
        }
    }
}
