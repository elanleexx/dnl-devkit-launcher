// DNL DevKit Launcher, creado por elanleexx. Ventana que configura y controla devkit_update.py (el ejecutor de la receta).
// Interfaz dibujada por código con los colores de Dark and Light (azul noche y oro). Si encuentra la imagen de arranque de la
// copia del juego del usuario (DNL\Content\Splash\Splash.bmp) la usa de fondo; el programa no lleva ninguna imagen del juego.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("DNL DevKit Launcher")]
[assembly: AssemblyProduct("DNL DevKit Launcher")]
[assembly: AssemblyCompany("elanleexx")]
[assembly: AssemblyCopyright("© 2026 elanleexx · proyecto de la comunidad, no oficial")]
[assembly: AssemblyDescription("Actualiza el DevKit de Dark and Light y genera Shard of Faith desde tu copia del juego. Creado por elanleexx.")]

namespace DNLDevKitLauncher
{
    static class T
    {
        public static bool Es = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "es";
        public static string S(string es, string en) { return Es ? es : en; }
    }

    static class Native
    {
        [DllImport("user32.dll")] public static extern bool ReleaseCapture();
        [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, int msg, IntPtr w, IntPtr l);
        [DllImport("uxtheme.dll", CharSet = CharSet.Unicode)] public static extern int SetWindowTheme(IntPtr h, string app, string id);
        [DllImport("dwmapi.dll")] public static extern int DwmSetWindowAttribute(IntPtr h, int attr, ref int value, int size);
        public static void Drag(Control c) { ReleaseCapture(); SendMessage(c.Handle, 0xA1, (IntPtr)2, IntPtr.Zero); }
        public static void Dark(Control c) { try { SetWindowTheme(c.Handle, "DarkMode_Explorer", null); } catch { } }
    }

    // ---------------------------------------------------------------- tema
    static class Th
    {
        public static Color C(int r, int g, int b) { return Color.FromArgb(r, g, b); }
        public static readonly Color Bg = C(0x0A, 0x10, 0x15), Bar = C(0x06, 0x0B, 0x0F), Card = C(0x10, 0x1A, 0x22), Edge = C(0x26, 0x36, 0x40),
            Field = C(0x0A, 0x12, 0x18), Gold = C(0xD6, 0xB0, 0x68), GoldHi = C(0xF3, 0xDA, 0x9C), GoldLo = C(0x8A, 0x68, 0x30), Pale = C(0xFB, 0xEC, 0xC2),
            Text = C(0xE6, 0xDB, 0xC2), Muted = C(0x93, 0xA3, 0xAC), Dim = C(0x5B, 0x69, 0x73), Teal = C(0x58, 0xA6, 0xB2), Ok = C(0x9E, 0xC7, 0x72),
            Err = C(0xDA, 0x61, 0x4B), Warn = C(0xE0, 0xA2, 0x4A), Night = C(0x0B, 0x16, 0x1E);
        public static float K = 1f;                              // escala: ppp de la pantalla, reducida si la ventana no cabe
        public static float Pulse;                               // 0..1, para el paso en curso
        public static int S(float v) { return (int)Math.Round(v * K); }

        static string serif;
        public static string Serif
        {
            get
            {
                if (serif != null) return serif;
                var have = new HashSet<string>(new InstalledFontCollection().Families.Select(f => f.Name), StringComparer.OrdinalIgnoreCase);
                serif = new[] { "Palatino Linotype", "Book Antiqua", "Constantia", "Georgia", "Times New Roman" }.FirstOrDefault(have.Contains) ?? FontFamily.GenericSerif.Name;
                return serif;
            }
        }
        static readonly Dictionary<string, Font> fonts = new Dictionary<string, Font>();
        // Fuente en píxeles de pantalla (controles) o, con logical=true, en unidades lógicas (fondo dibujado con ScaleTransform).
        public static Font F(float px, bool bold = false, bool serifFace = false, bool mono = false, bool logical = false, bool italic = false)
        {
            var key = px + "|" + bold + serifFace + mono + logical + italic;
            Font f;
            if (!fonts.TryGetValue(key, out f))
            {
                var style = (bold ? FontStyle.Bold : FontStyle.Regular) | (italic ? FontStyle.Italic : FontStyle.Regular);
                f = new Font(mono ? "Consolas" : serifFace ? Serif : "Segoe UI", px * (logical ? 1f : K), style, GraphicsUnit.Pixel);
                fonts[key] = f;
            }
            return f;
        }

        public static GraphicsPath Round(RectangleF r, float rad)
        {
            var p = new GraphicsPath(); float d = rad * 2;
            if (d < 1) { p.AddRectangle(r); return p; }
            p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
            p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90); p.AddArc(r.X, r.Bottom - d, d, d, 90, 90); p.CloseFigure();
            return p;
        }

        public static void Hq(Graphics g)
        {
            g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        }

        // Línea dorada que se desvanece en los extremos.
        public static void Hairline(Graphics g, float x, float y, float w, float h, int alpha = 200)
        {
            if (w < 2) return;
            using (var lg = new LinearGradientBrush(new RectangleF(x - 1, y, w + 2, h), Color.Black, Color.Black, 0f))
            {
                lg.InterpolationColors = new ColorBlend { Colors = new[] { Color.FromArgb(0, Gold), Color.FromArgb(alpha, Gold), Color.FromArgb(0, Gold) }, Positions = new[] { 0f, .5f, 1f } };
                g.FillRectangle(lg, x, y, w, h);
            }
        }

        // Tarjeta: fondo liso (los controles de dentro usan el mismo color), borde y esquinas doradas.
        public static void CardBox(Graphics g, RectangleF r)
        {
            using (var p = Round(r, 4)) { using (var b = new SolidBrush(Card)) g.FillPath(b, p); using (var pen = new Pen(Edge)) g.DrawPath(pen, p); }
            Hairline(g, r.X + 10, r.Y, r.Width - 20, 1.5f);
            float L = 11;
            using (var pen = new Pen(GoldLo, 1.6f))
            {
                g.DrawLines(pen, new[] { new PointF(r.X, r.Y + L), new PointF(r.X, r.Y), new PointF(r.X + L, r.Y) });
                g.DrawLines(pen, new[] { new PointF(r.Right - L, r.Y), new PointF(r.Right, r.Y), new PointF(r.Right, r.Y + L) });
                g.DrawLines(pen, new[] { new PointF(r.X, r.Bottom - L), new PointF(r.X, r.Bottom), new PointF(r.X + L, r.Bottom) });
                g.DrawLines(pen, new[] { new PointF(r.Right - L, r.Bottom), new PointF(r.Right, r.Bottom), new PointF(r.Right, r.Bottom - L) });
            }
        }

        public static void Diamond(Graphics g, float cx, float cy, float r, Color c)
        {
            using (var b = new SolidBrush(c)) g.FillPolygon(b, new[] { new PointF(cx, cy - r), new PointF(cx + r, cy), new PointF(cx, cy + r), new PointF(cx - r, cy) });
        }

        // Texto con espaciado entre letras; devuelve la x final.
        public static float Tracked(Graphics g, string s, Font f, Color c, float x, float y, float tracking)
        {
            using (var b = new SolidBrush(c))
                foreach (var ch in s)
                {
                    var t = ch.ToString();
                    g.DrawString(t, f, b, x, y, StringFormat.GenericTypographic);
                    x += (ch == ' ' ? f.Size * 0.3f : g.MeasureString(t, f, PointF.Empty, StringFormat.GenericTypographic).Width) + tracking;
                }
            return x;
        }
        public static float TrackedWidth(Graphics g, string s, Font f, float tracking)
        {
            float w = 0;
            foreach (var ch in s) w += (ch == ' ' ? f.Size * 0.3f : g.MeasureString(ch.ToString(), f, PointF.Empty, StringFormat.GenericTypographic).Width) + tracking;
            return w - tracking;
        }

        // Encabezado de sección: rombo, título dorado y línea.
        public static void Header(Graphics g, string text, float x, float y, float w)
        {
            Diamond(g, x + 4, y + 9, 4, Gold);
            var end = Tracked(g, text.ToUpper(), F(13, true, true, logical: true), Gold, x + 14, y + 1, 1.6f);
            if (x + w - end - 10 > 4)
                using (var lg = new LinearGradientBrush(new RectangleF(end + 9, y + 9, x + w - end - 9, 1), Color.FromArgb(160, GoldLo), Color.FromArgb(0, GoldLo), 0f))
                    g.FillRectangle(lg, end + 10, y + 9, x + w - end - 10, 1);
        }

        // Texto dorado con degradado y sombra (como las letras de Dark and Light).
        public static void GoldText(Graphics g, string s, Font f, RectangleF r, StringFormat sf, float shadow = 2)
        {
            using (var p = new GraphicsPath())
            {
                p.AddString(s, f.FontFamily, (int)f.Style, f.Size, r, sf);
                var b = p.GetBounds(); if (b.Height < 1) return;
                if (shadow > 0)
                    using (var sp = (GraphicsPath)p.Clone()) using (var m = new Matrix())
                    {
                        m.Translate(0, shadow); sp.Transform(m);
                        using (var sb = new SolidBrush(Color.FromArgb(170, 0, 0, 0))) g.FillPath(sb, sp);
                    }
                using (var lg = new LinearGradientBrush(new RectangleF(b.X, b.Y - 1, Math.Max(1, b.Width), b.Height + 2), GoldHi, GoldLo, 90f))
                {
                    lg.InterpolationColors = new ColorBlend { Colors = new[] { Pale, GoldHi, Gold, GoldLo }, Positions = new[] { 0f, .35f, .62f, 1f } };
                    g.FillPath(lg, p);
                }
            }
        }

        // Emblema: disco dorado eclipsado por la noche (luz y oscuridad).
        public static void Eclipse(Graphics g, RectangleF r)
        {
            using (var p = new GraphicsPath())
            {
                p.AddEllipse(r);
                using (var pg = new PathGradientBrush(p) { CenterPoint = new PointF(r.X + r.Width * .68f, r.Y + r.Height * .38f), CenterColor = Pale, SurroundColors = new[] { GoldLo } })
                    g.FillEllipse(pg, r);
                var st = g.Save(); g.SetClip(p, CombineMode.Intersect);
                using (var b = new SolidBrush(Night)) g.FillEllipse(b, r.X - r.Width * .16f, r.Y + r.Height * .05f, r.Width * .82f, r.Height * .82f);
                g.Restore(st);
                using (var pen = new Pen(Color.FromArgb(220, GoldHi), Math.Max(1f, r.Width * .06f))) g.DrawEllipse(pen, r);
            }
        }

        // Paisaje de reserva (si no hay imagen del juego): cielo, sol y montañas por capas.
        public static void Landscape(Graphics g, RectangleF r)
        {
            using (var lg = new LinearGradientBrush(r, Color.Black, Color.Black, 90f))
            {
                lg.InterpolationColors = new ColorBlend { Colors = new[] { C(0x0B, 0x16, 0x1D), C(0x1C, 0x36, 0x40), C(0x5E, 0x5A, 0x44), C(0x2A, 0x2E, 0x2A) }, Positions = new[] { 0f, .45f, .75f, 1f } };
                g.FillRectangle(lg, r);
            }
            var sun = new RectangleF(r.X + r.Width * .55f - r.Height * .7f, r.Y + r.Height * .62f - r.Height * .7f, r.Height * 1.4f, r.Height * 1.4f);
            using (var sp = new GraphicsPath())
            {
                sp.AddEllipse(sun);
                using (var pg = new PathGradientBrush(sp) { CenterColor = Color.FromArgb(170, 0xF2, 0xC8, 0x7A), SurroundColors = new[] { Color.FromArgb(0, 0xF2, 0xC8, 0x7A) } })
                    g.FillEllipse(pg, sun);
            }
            var rnd = new Random(7);
            var layers = new[] { C(0x2C, 0x40, 0x48), C(0x1A, 0x29, 0x31), C(0x0D, 0x16, 0x1C) };
            for (int i = 0; i < layers.Length; i++)
            {
                var pts = new List<PointF> { new PointF(r.X, r.Bottom) };
                float baseY = r.Y + r.Height * (.55f + i * .13f), amp = r.Height * (.28f - i * .06f), y = baseY;
                for (float x = r.X; x <= r.Right + 20; x += r.Width / 28)
                {
                    y = Math.Max(r.Y + r.Height * .25f, Math.Min(r.Bottom, y + (float)(rnd.NextDouble() - .5) * amp));
                    pts.Add(new PointF(x, y));
                }
                pts.Add(new PointF(r.Right, r.Bottom));
                using (var b = new SolidBrush(layers[i])) g.FillPolygon(b, pts.ToArray());
            }
        }

        public static void FadeH(Graphics g, RectangleF r, Color c, bool toRight)
        {
            using (var lg = new LinearGradientBrush(new RectangleF(r.X - 1, r.Y, r.Width + 2, r.Height), toRight ? c : Color.FromArgb(0, c), toRight ? Color.FromArgb(0, c) : c, 0f))
                g.FillRectangle(lg, r);
        }
        public static void FadeV(Graphics g, RectangleF r, Color c)
        {
            using (var lg = new LinearGradientBrush(new RectangleF(r.X, r.Y - 1, r.Width, r.Height + 2), Color.FromArgb(0, c), c, 90f))
                g.FillRectangle(lg, r);
        }

        // Icono de estado de un paso.
        public static void Glyph(Graphics g, float cx, float cy, string st)
        {
            float r = 7 * K, w = Math.Max(1.2f, 1.6f * K);
            var box = new RectangleF(cx - r, cy - r, 2 * r, 2 * r);
            switch (st)
            {
                case "hecho":
                    using (var b = new SolidBrush(Color.FromArgb(45, Ok))) g.FillEllipse(b, box);
                    using (var p = new Pen(Ok, w)) { g.DrawEllipse(p, box); g.DrawLines(p, new[] { new PointF(cx - r * .45f, cy), new PointF(cx - r * .1f, cy + r * .38f), new PointF(cx + r * .5f, cy - r * .35f) }); }
                    break;
                case "en_curso":
                    using (var b = new SolidBrush(Color.FromArgb((int)(60 + 140 * Pulse), Teal))) g.FillEllipse(b, box);
                    using (var p = new Pen(Teal, w)) g.DrawEllipse(p, box);
                    using (var b = new SolidBrush(Pale)) g.FillEllipse(b, cx - r * .3f, cy - r * .3f, r * .6f, r * .6f);
                    break;
                case "error":
                    using (var p = new Pen(Err, w)) { g.DrawEllipse(p, box); g.DrawLine(p, cx - r * .4f, cy - r * .4f, cx + r * .4f, cy + r * .4f); g.DrawLine(p, cx + r * .4f, cy - r * .4f, cx - r * .4f, cy + r * .4f); }
                    break;
                case "desde el launcher":
                    using (var p = new Pen(GoldLo, w)) g.DrawPolygon(p, new[] { new PointF(cx, cy - r), new PointF(cx + r, cy), new PointF(cx, cy + r), new PointF(cx - r, cy) });
                    break;
                default:
                    using (var p = new Pen(Dim, w)) g.DrawEllipse(p, box);
                    break;
            }
        }

        public static string Dur(double min)
        {
            if (min < 1) return "< 1 min";
            int m = (int)Math.Round(min);
            return m < 60 ? m + " min" : (m / 60) + " h " + (m % 60).ToString("00") + " min";
        }
    }

    // ---------------------------------------------------------------- controles dibujados
    class DButton : Control
    {
        public enum Kind { Normal, Primary, Ghost, TitleBar, Tab }
        public Kind Style; public bool Selected; public string Glyph; public Font Face;
        bool hover, down;
        public DButton(string text, Kind k = Kind.Normal)
        {
            Text = text; Style = k;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            BackColor = Color.Transparent; Cursor = Cursors.Hand; TabStop = k != Kind.TitleBar;
        }
        protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hover = down = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e) { if (e.Button == MouseButtons.Left) { down = true; Invalidate(); } base.OnMouseDown(e); }
        protected override void OnMouseUp(MouseEventArgs e) { down = false; Invalidate(); base.OnMouseUp(e); }
        protected override void OnEnabledChanged(EventArgs e) { Cursor = Enabled ? Cursors.Hand : Cursors.Default; Invalidate(); base.OnEnabledChanged(e); }
        protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }
        protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
        protected override bool IsInputKey(Keys k) { return k == Keys.Enter || k == Keys.Space || base.IsInputKey(k); }
        protected override void OnKeyDown(KeyEventArgs e) { if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) { OnClick(EventArgs.Empty); e.Handled = true; } base.OnKeyDown(e); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            var r = new RectangleF(.5f, .5f, Width - 1.5f, Height - 1.5f);
            var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center, Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap };
            switch (Style)
            {
                case Kind.TitleBar:
                    if (hover) using (var b = new SolidBrush(Glyph == "close" ? Th.Err : Color.FromArgb(28, 255, 255, 255))) g.FillRectangle(b, 0, 0, Width, Height);
                    using (var p = new Pen(hover ? Color.White : Th.Muted, Math.Max(1f, Th.K * 1.2f)))
                    {
                        float cx = Width / 2f, cy = Height / 2f, s = 5 * Th.K;
                        if (Glyph == "close") { g.DrawLine(p, cx - s, cy - s, cx + s, cy + s); g.DrawLine(p, cx + s, cy - s, cx - s, cy + s); }
                        else g.DrawLine(p, cx - s, cy + .5f, cx + s, cy + .5f);
                    }
                    return;
                case Kind.Tab:
                    using (var b = new SolidBrush(Selected ? Th.GoldHi : hover ? Th.Text : Th.Muted)) g.DrawString(Text.ToUpper(), Face ?? Th.F(12.5f, true, true), b, r, sf);
                    if (Selected) Th.Hairline(g, 4, Height - 3 * Th.K, Width - 8, Math.Max(2, 2 * Th.K), 255);
                    return;
                case Kind.Ghost:
                    using (var b = new SolidBrush(hover ? Th.GoldHi : Th.Gold)) g.DrawString(Text, Face ?? Th.F(12.5f), b, r, sf);
                    return;
            }
            using (var path = Th.Round(r, 3 * Th.K))
            {
                Color top, bot, edge, fore;
                if (!Enabled) { top = bot = Th.C(0x10, 0x18, 0x1E); edge = Th.C(0x2A, 0x34, 0x3B); fore = Th.Dim; }
                else if (Style == Kind.Primary)
                {
                    top = down ? Th.Gold : hover ? Th.Pale : Th.GoldHi; bot = down ? Th.C(0x6E, 0x52, 0x24) : Th.GoldLo;
                    edge = Th.Pale; fore = Th.C(0x1E, 0x14, 0x08);
                }
                else
                {
                    top = down ? Th.C(0x0E, 0x17, 0x1D) : hover ? Th.C(0x22, 0x33, 0x3D) : Th.C(0x1A, 0x28, 0x31);
                    bot = down ? Th.C(0x0B, 0x12, 0x17) : Th.C(0x10, 0x1A, 0x21);
                    edge = hover || Focused ? Th.Gold : Th.GoldLo; fore = hover ? Th.GoldHi : Th.Text;
                }
                using (var lg = new LinearGradientBrush(new RectangleF(0, 0, Width, Height + 1), top, bot, 90f)) g.FillPath(lg, path);
                if (Enabled && Style == Kind.Primary)
                    using (var hl = new SolidBrush(Color.FromArgb(50, 255, 255, 255))) g.FillRectangle(hl, 3 * Th.K, 2 * Th.K, Width - 6 * Th.K, Height * .38f);
                using (var p = new Pen(edge, Math.Max(1f, Th.K))) g.DrawPath(p, path);
                using (var b = new SolidBrush(fore)) g.DrawString(Text.ToUpper(), Face ?? Th.F(12.5f, true, true), b, new RectangleF(4, 1, Width - 8, Height), sf);
            }
        }
    }

    class DLabel : Control
    {
        public Color Fore = Th.Text; public Font Face; public bool Gold; public StringAlignment Align = StringAlignment.Near;
        public DLabel()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            BackColor = Color.Transparent; TabStop = false;
        }
        public void Set(string text, Color c) { if (Text != text || Fore != c) { Fore = c; Text = text; Invalidate(); } }
        protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            var sf = new StringFormat { Alignment = Align, LineAlignment = StringAlignment.Center, Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap };
            var f = Face ?? Th.F(13);
            if (Gold) Th.GoldText(g, Text, f, new RectangleF(0, 0, Width, Height), sf, 2 * Th.K);
            else using (var b = new SolidBrush(Fore)) g.DrawString(Text, f, b, new RectangleF(0, 0, Width, Height), sf);
        }
    }

    // Campo de ruta: caja de texto, marca de válido / no válido y botón para elegir.
    class DField : Control
    {
        public readonly TextBox Box = new TextBox { BorderStyle = BorderStyle.None };
        public readonly DButton Browse = new DButton("…");
        public Func<string, bool> Valid;
        public DField()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            BackColor = Color.Transparent;
            Box.BackColor = Th.Field; Box.ForeColor = Th.Text; Box.Font = Th.F(13);
            Browse.Face = Th.F(14, true);
            Controls.Add(Box); Controls.Add(Browse);
            Box.GotFocus += (s, e) => Invalidate(); Box.LostFocus += (s, e) => Invalidate(); Box.TextChanged += (s, e) => Invalidate();
        }
        protected override void OnMouseDown(MouseEventArgs e) { Box.Focus(); base.OnMouseDown(e); }
        protected override void OnLayout(LayoutEventArgs e)
        {
            int bw = Height - Th.S(6);
            Browse.Bounds = new Rectangle(Width - bw - Th.S(3), Th.S(3), bw, bw);
            Box.Location = new Point(Th.S(9), (Height - Box.Height) / 2);
            Box.Width = Browse.Left - Th.S(30) - Box.Left;
            base.OnLayout(e);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            using (var p = Th.Round(new RectangleF(.5f, .5f, Width - 1.5f, Height - 1.5f), 3 * Th.K))
            {
                using (var b = new SolidBrush(Th.Field)) g.FillPath(b, p);
                using (var pen = new Pen(Box.Focused ? Th.Gold : Th.Edge, Math.Max(1f, Th.K))) g.DrawPath(pen, p);
            }
            if (Valid == null || Box.Text.Trim() == "") return;
            bool ok; try { ok = Valid(Box.Text.Trim()); } catch { ok = false; }
            float cx = Browse.Left - Th.S(14), cy = Height / 2f, r = 4.5f * Th.K;
            using (var pen = new Pen(ok ? Th.Ok : Th.Err, Math.Max(1.2f, 1.6f * Th.K)))
                if (ok) g.DrawLines(pen, new[] { new PointF(cx - r, cy), new PointF(cx - r * .2f, cy + r * .8f), new PointF(cx + r, cy - r * .7f) });
                else { g.DrawLine(pen, cx - r * .8f, cy - r * .8f, cx + r * .8f, cy + r * .8f); g.DrawLine(pen, cx + r * .8f, cy - r * .8f, cx - r * .8f, cy + r * .8f); }
        }
    }

    // Barra de progreso dorada con marcas de las fases (A-F) y un brillo que avanza mientras trabaja.
    class DProgress : Control
    {
        public double Value; public bool Active; public float Shine;
        public List<KeyValuePair<double, string>> Marks = new List<KeyValuePair<double, string>>();
        public DProgress()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            BackColor = Color.Transparent;
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            float bh = 20 * Th.K, w = Width - 1;
            var tr = new RectangleF(.5f, .5f, w - .5f, bh);
            using (var path = Th.Round(tr, 4 * Th.K))
            {
                using (var b = new SolidBrush(Th.C(0x05, 0x09, 0x0C))) g.FillPath(b, path);
                float fw = (float)(w * Math.Max(0, Math.Min(1, Value)));
                if (fw > 1)
                {
                    var st = g.Save(); g.SetClip(path, CombineMode.Intersect);
                    var fill = new RectangleF(0, 0, fw, bh + 1);
                    using (var lg = new LinearGradientBrush(new RectangleF(0, 0, Math.Max(fw, 2), bh), Th.GoldLo, Th.GoldHi, 0f))
                    {
                        lg.InterpolationColors = new ColorBlend { Colors = new[] { Th.C(0x6E, 0x50, 0x20), Th.Gold, Th.GoldHi }, Positions = new[] { 0f, .7f, 1f } };
                        g.FillRectangle(lg, fill);
                    }
                    using (var hl = new SolidBrush(Color.FromArgb(55, 255, 250, 230))) g.FillRectangle(hl, 0, 0, fw, bh * .42f);
                    if (Active)
                    {
                        float band = 90 * Th.K, x = (Shine % 1f) * (fw + band * 2) - band;
                        using (var lg = new LinearGradientBrush(new RectangleF(x, 0, band, bh), Color.Black, Color.Black, 0f))
                        {
                            lg.InterpolationColors = new ColorBlend { Colors = new[] { Color.FromArgb(0, 255, 255, 255), Color.FromArgb(110, 255, 250, 225), Color.FromArgb(0, 255, 255, 255) }, Positions = new[] { 0f, .5f, 1f } };
                            g.FillRectangle(lg, Math.Max(0, x), 0, Math.Min(band, fw - Math.Max(0, x)), bh);
                        }
                    }
                    g.Restore(st);
                }
                using (var p = new Pen(Th.Bg, Math.Max(1f, Th.K)))
                    foreach (var m in Marks) if (m.Key > 0.001) { float x = (float)(m.Key * w); g.DrawLine(p, x, 2, x, bh - 1); }
                using (var p = new Pen(Th.GoldLo, Math.Max(1f, Th.K))) g.DrawPath(p, path);
            }
            var sf = new StringFormat { Alignment = StringAlignment.Center };
            for (int i = 0; i < Marks.Count; i++)
            {
                double a = Marks[i].Key, z = i + 1 < Marks.Count ? Marks[i + 1].Key : 1;
                if ((z - a) * w < 12 * Th.K) continue;            // fase demasiado corta para su letra
                using (var b = new SolidBrush(Value >= z - 1e-6 ? Th.Gold : Value > a ? Th.GoldHi : Th.Dim))
                    g.DrawString(Marks[i].Value, Th.F(10.5f, true, true), b, new RectangleF((float)(a * w), bh + 2 * Th.K, (float)((z - a) * w), 14 * Th.K), sf);
            }
        }
    }

    class StepInfo
    {
        public string Id = "", Title = "", TitleEn = "", Status = "", Phase = "";
        public int Min; public double Real = -1;
        public string Name { get { return T.Es || TitleEn == "" ? Title : TitleEn; } }
    }

    // Lista de pasos dibujada a mano (ListView en modo propietario, una sola columna).
    class DSteps : ListView
    {
        public Func<StepInfo, string> TimeText = s => "";
        public DSteps()
        {
            View = View.Details; FullRowSelect = true; HeaderStyle = ColumnHeaderStyle.None; OwnerDraw = true; DoubleBuffered = true;
            BorderStyle = BorderStyle.None; BackColor = Th.Card; ForeColor = Th.Text; MultiSelect = false; HideSelection = true;
            Columns.Add("", 100); SmallImageList = new ImageList { ImageSize = new Size(1, Th.S(30)) };
        }
        protected override void OnHandleCreated(EventArgs e) { base.OnHandleCreated(e); Native.Dark(this); }
        protected override void OnResize(EventArgs e) { base.OnResize(e); if (Columns.Count > 0) Columns[0].Width = ClientSize.Width; }
        protected override void OnDrawColumnHeader(DrawListViewColumnHeaderEventArgs e) { e.DrawDefault = false; }
        protected override void OnDrawSubItem(DrawListViewSubItemEventArgs e) { e.DrawDefault = false; }
        public static string StatusText(string s)
        {
            switch (s)
            {
                case "hecho": return T.S("hecho", "done");
                case "en_curso": return T.S("en curso", "running");
                case "error": return T.S("error", "error");
                case "listo": return T.S("pendiente", "pending");
                case "desde el launcher": return T.S("botón aparte", "own button");
                default: return T.S("por definir", "not defined");
            }
        }
        protected override void OnDrawItem(DrawListViewItemEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            var s = e.Item.Tag as StepInfo; if (s == null) return;
            var r = e.Bounds; r.Width = ClientSize.Width;
            using (var b = new SolidBrush(e.ItemIndex % 2 == 0 ? Th.Card : Th.C(0x13, 0x1F, 0x28))) g.FillRectangle(b, r);
            if (s.Status == "en_curso")
            {
                using (var b = new SolidBrush(Color.FromArgb(38, Th.Teal))) g.FillRectangle(b, r);
                using (var b = new SolidBrush(Th.Teal)) g.FillRectangle(b, r.X, r.Y, Math.Max(2, Th.S(3)), r.Height);
            }
            else if (e.Item.Selected && Focused) using (var b = new SolidBrush(Color.FromArgb(30, Th.Gold))) g.FillRectangle(b, r);
            Th.Glyph(g, r.X + Th.S(17), r.Y + r.Height / 2f, s.Status);
            var sf = new StringFormat { LineAlignment = StringAlignment.Center, Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap };
            bool done = s.Status == "hecho";
            using (var b = new SolidBrush(done ? Th.GoldLo : Th.Gold)) g.DrawString(s.Id, Th.F(13, true, true), b, new RectangleF(r.X + Th.S(32), r.Y, Th.S(44), r.Height), sf);
            float right = r.Right - Th.S(8);
            var sfr = new StringFormat(sf) { Alignment = StringAlignment.Far };
            Color sc = done ? Th.Ok : s.Status == "error" ? Th.Err : s.Status == "en_curso" ? Th.Teal : Th.Dim;
            using (var b = new SolidBrush(sc)) g.DrawString(StatusText(s.Status), Th.F(12, s.Status == "en_curso"), b, new RectangleF(right - Th.S(88), r.Y, Th.S(88), r.Height), sfr);
            using (var b = new SolidBrush(Th.Muted)) g.DrawString(TimeText(s), Th.F(12), b, new RectangleF(right - Th.S(240), r.Y, Th.S(146), r.Height), sfr);
            using (var b = new SolidBrush(done ? Th.Muted : Th.Text)) g.DrawString(s.Name, Th.F(13), b, new RectangleF(r.X + Th.S(78), r.Y, right - Th.S(246) - r.X - Th.S(78), r.Height), sf);
        }
    }

    class DLog : RichTextBox
    {
        int lines;
        public DLog()
        {
            BorderStyle = BorderStyle.None; ReadOnly = true; BackColor = Th.Card; ForeColor = Th.Text; DetectUrls = false;
            ScrollBars = RichTextBoxScrollBars.Vertical; WordWrap = true; Font = Th.F(12, mono: true);
        }
        protected override void OnHandleCreated(EventArgs e) { base.OnHandleCreated(e); Native.Dark(this); }
        public void Add(string s, Color c)
        {
            if (++lines > 6000)
            {
                ReadOnly = false; Select(0, GetFirstCharIndexFromLine(2000)); SelectedText = ""; ReadOnly = true; lines -= 2000;
            }
            SelectionStart = TextLength; SelectionLength = 0; SelectionColor = c; AppendText(s + "\n");
            SelectionStart = TextLength; ScrollToCaret();
        }
        public static Color ColorFor(string s)
        {
            var u = s.ToUpperInvariant();
            if (s.StartsWith("==")) return Th.GoldHi;
            if (u.Contains("ERROR") || u.Contains("FALTA") || u.Contains("MISSING") || u.Contains("INCOMPLET") || u.Contains("PARADA") || u.Contains("STOPPED")) return Th.Err;
            if (u.Contains("AVISO") || u.Contains("WARNING")) return Th.Warn;
            if (Regex.IsMatch(s, @"\sOK\s") || u.Contains("HECHO EN") || u.Contains("DONE IN") || u.Contains("CORRECTOS") || u.Contains("REQUIREMENTS OK") || u == "FIN" || u == "END") return Th.Ok;
            return Th.Muted;
        }
    }

    // Diálogo con el mismo estilo (preguntas y créditos).
    class DDialog : Form
    {
        class Ln { public string Text, Num; public Font Font; public Color Color; public bool Gold, Center; public float Gap; public RectangleF Rect; }
        readonly string title; List<Ln> lines = new List<Ln>();
        bool result;
        public static bool Quiet;                                // solo para --snapshot
        protected override bool ShowWithoutActivation { get { return Quiet; } }

        // Coloca las líneas desde y0; las de paso (Num) llevan sangría para el número. Devuelve la y final.
        static float LayoutLines(Graphics g, List<Ln> ls, int w, float y)
        {
            foreach (var l in ls)
            {
                y += l.Gap * Th.K;
                float ind = l.Num != null ? Th.S(44) : 0;
                var h = g.MeasureString(l.Text, l.Font, (int)(w - Th.S(64) - ind)).Height + (l.Gold ? 4 * Th.K : 0);
                if (!string.IsNullOrEmpty(l.Num)) h = Math.Max(h, Th.S(26));
                l.Rect = new RectangleF(Th.S(32) + ind, y, w - Th.S(64) - ind, h); y += h;
            }
            return y;
        }
        void Init()
        {
            FormBorderStyle = FormBorderStyle.None; StartPosition = FormStartPosition.CenterParent; ShowInTaskbar = false; BackColor = Th.Bg;
            DoubleBuffered = true; KeyPreview = true; Text = title;
        }

        // Guía: varias páginas con pestañas y, por página, un botón de acción opcional.
        readonly List<Ln>[] pages; readonly DButton[] tabs; DButton action; readonly string[] actionText; readonly Action<int> onAction;
        public int Page { get; private set; }
        DDialog(string title, string[] tabNames, List<Ln>[] pages, string[] actionText, Action<int> onAction, string close, int width)
        {
            this.title = title; this.pages = pages; this.actionText = actionText; this.onAction = onAction; Init();
            int w = Th.S(width); float y = 0;
            using (var g = CreateGraphics()) foreach (var p in pages) y = Math.Max(y, LayoutLines(g, p, w, Th.S(116)));
            y += Th.S(24);
            var by = (int)y; ClientSize = new Size(w, by + Th.S(40) + Th.S(26));
            tabs = new DButton[tabNames.Length];
            int tx = Th.S(32);
            for (int i = 0; i < tabNames.Length; i++)
            {
                int k = i; var b = new DButton(tabNames[i], DButton.Kind.Tab);
                using (var g = CreateGraphics()) b.Bounds = new Rectangle(tx, Th.S(70), (int)g.MeasureString(tabNames[i].ToUpper(), Th.F(13, true, true)).Width + Th.S(40), Th.S(32));
                tx = b.Right + Th.S(8);
                b.Click += (s, e) => ShowPage(k); tabs[i] = b; Controls.Add(b);
            }
            var bClose = new DButton(close, DButton.Kind.Primary) { Bounds = new Rectangle(w - Th.S(32) - Th.S(170), by, Th.S(170), Th.S(40)) };
            bClose.Click += (s, e) => Close(); Controls.Add(bClose);
            action = new DButton("") { Bounds = new Rectangle(Th.S(32), by, Th.S(300), Th.S(40)) };
            action.Click += (s, e) => { if (onAction != null) onAction(Page); };
            Controls.Add(action);
            KeyDown += (s, e) =>
            {
                if (e.KeyCode == Keys.Escape || e.KeyCode == Keys.Enter) Close();
                else if (e.KeyCode == Keys.Right || e.KeyCode == Keys.PageDown) ShowPage(Math.Min(Page + 1, pages.Length - 1));
                else if (e.KeyCode == Keys.Left || e.KeyCode == Keys.PageUp) ShowPage(Math.Max(Page - 1, 0));
            };
            ShowPage(0);
        }
        public void ShowPage(int i)
        {
            Page = i; lines = pages[i];
            for (int t = 0; t < tabs.Length; t++) { tabs[t].Selected = t == i; tabs[t].Invalidate(); }
            var at = actionText != null && i < actionText.Length ? actionText[i] : null;
            action.Visible = at != null; if (at != null) action.Text = at;
            Invalidate();
        }

        DDialog(string title, IEnumerable<Ln> content, string yes, string no)
        {
            this.title = title; lines.AddRange(content); Init();
            int w = Th.S(560); float y;
            using (var g = CreateGraphics()) y = LayoutLines(g, lines, w, Th.S(70));
            y += Th.S(26);
            var by = (int)y; ClientSize = new Size(w, by + Th.S(40) + Th.S(26));
            var bYes = new DButton(yes, DButton.Kind.Primary) { Bounds = new Rectangle(w - Th.S(32) - Th.S(170), by, Th.S(170), Th.S(40)) };
            bYes.Click += (s, e) => { result = true; Close(); };
            Controls.Add(bYes);
            if (no != null)
            {
                var bNo = new DButton(no) { Bounds = new Rectangle(bYes.Left - Th.S(12) - Th.S(150), by, Th.S(150), Th.S(40)) };
                bNo.Click += (s, e) => { result = false; Close(); };
                Controls.Add(bNo);
            }
            KeyDown += (s, e) =>
            {
                if (e.KeyCode == Keys.Escape) { result = false; Close(); }
                else if (e.KeyCode == Keys.Enter) { result = true; Close(); }
            };
        }
        protected override CreateParams CreateParams { get { var cp = base.CreateParams; cp.ClassStyle |= 0x20000; return cp; } }
        protected override void OnHandleCreated(EventArgs e) { base.OnHandleCreated(e); try { int v = 2; Native.DwmSetWindowAttribute(Handle, 33, ref v, 4); } catch { } }
        protected override void OnMouseDown(MouseEventArgs e) { if (e.Button == MouseButtons.Left && e.Y < Th.S(60)) Native.Drag(this); base.OnMouseDown(e); }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Th.Bg);
            using (var p = new Pen(Th.GoldLo, Math.Max(1f, Th.K))) g.DrawRectangle(p, 0, 0, ClientSize.Width - 1, ClientSize.Height - 1);
            Th.Hairline(g, Th.S(20), Th.S(1), ClientSize.Width - Th.S(40), Math.Max(1.5f, 1.5f * Th.K), 230);
            Th.Diamond(g, Th.S(36), Th.S(36), 5 * Th.K, Th.Gold);
            Th.GoldText(g, title.ToUpper(), Th.F(20, true, true), new RectangleF(Th.S(48), Th.S(22), ClientSize.Width - Th.S(80), Th.S(30)), new StringFormat(), 2 * Th.K);
            Th.Hairline(g, Th.S(32), Th.S(58), ClientSize.Width - Th.S(64), Math.Max(1f, Th.K), 120);
            foreach (var l in lines)
            {
                if (!string.IsNullOrEmpty(l.Num))                // número del paso: medallón dorado
                {
                    float d = Th.S(30); var c = new RectangleF(l.Rect.X - Th.S(44), l.Rect.Y - 3 * Th.K, d, d);
                    using (var b = new SolidBrush(Th.Night)) g.FillEllipse(b, c);
                    using (var p = new Pen(Th.Gold, Math.Max(1.2f, 1.4f * Th.K))) g.DrawEllipse(p, c);
                    using (var b = new SolidBrush(Th.GoldHi))
                        g.DrawString(l.Num, Th.F(14, true, true), b, c, new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center });
                }
                var sf = new StringFormat { Alignment = l.Center ? StringAlignment.Center : StringAlignment.Near };
                if (l.Gold) Th.GoldText(g, l.Text, l.Font, l.Rect, sf, 2 * Th.K);
                else using (var b = new SolidBrush(l.Color)) g.DrawString(l.Text, l.Font, b, l.Rect, sf);
            }
        }

        static Ln L(string text, Font f, Color c, float gap = 6, bool center = false, bool gold = false) { return new Ln { Text = text, Font = f, Color = c, Gap = gap, Center = center, Gold = gold }; }

        public static bool Ask(IWin32Window owner, string title, string body, string yes, string no)
        {
            using (var d = new DDialog(title, new[] { L(body, Th.F(14), Th.Text, 4) }, yes, no)) { d.ShowDialog(owner); return d.result; }
        }
        public static void Info(IWin32Window owner, string title, string body)
        {
            using (var d = new DDialog(title, new[] { L(body, Th.F(14), Th.Text, 4) }, T.S("Aceptar", "OK"), null)) d.ShowDialog(owner);
        }
        public static void Credits(IWin32Window owner, string version) { using (var d = MakeCredits(version)) d.ShowDialog(owner); }

        // Guía paso a paso: 1) conseguir el DevKit y actualizarlo, 2) parche para jugadores.
        public const string EpicStoreUrl = "https://store.epicgames.com/p/dark-and-light";
        public static void Guide(IWin32Window owner, Action openPatch, int page = 0)
        {
            using (var d = MakeGuide(openPatch)) { d.ShowPage(page); d.ShowDialog(owner); }
        }
        public static DDialog MakeGuide(Action openPatch)
        {
            Func<string, string, string, List<Ln>, List<Ln>> step = (n, head, body, list) =>
            {
                list.Add(new Ln { Num = n, Text = head, Font = Th.F(14.5f, true, true), Color = Th.GoldHi, Gap = 12 });
                list.Add(new Ln { Num = "", Text = body, Font = Th.F(13), Color = Th.Text, Gap = 1 });
                return list;
            };
            var p1 = new List<Ln> { L(T.S("El DevKit es el editor oficial de mods de Dark and Light (Unreal Engine 4.5). Es gratis y se descarga con Epic Games. " +
                                          "Este launcher lo pone al día con la versión final del juego y le añade Shard of Faith.",
                                          "The DevKit is Dark and Light's official mod editor (Unreal Engine 4.5). It is free and comes from Epic Games. " +
                                          "This launcher brings it up to date with the final game and adds Shard of Faith."), Th.F(13, italic: true), Th.Muted, 0) };
            step("1", T.S("Instala el Epic Games Launcher", "Install the Epic Games Launcher"),
                 T.S("Descárgalo de epicgames.com, instálalo e inicia sesión con tu cuenta de Epic (crearla es gratis).",
                     "Download it from epicgames.com, install it and sign in with your Epic account (creating one is free)."), p1);
            step("2", T.S("Consigue «Dark and Light Editor»", "Get “Dark and Light Editor”"),
                 T.S("En la tienda de Epic busca «Dark and Light Editor» y pulsa Obtener: es gratis. El botón de abajo abre esa página.",
                     "In the Epic store, search for “Dark and Light Editor” and press Get: it is free. The button below opens that page."), p1);
            step("3", T.S("Instálalo desde la Biblioteca", "Install it from your Library"),
                 T.S("En Biblioteca, pulsa Instalar en Dark and Light Editor. La descarga es muy grande (trae todo el arte del juego): elige un disco con mucho espacio.",
                     "In Library, press Install on Dark and Light Editor. It is a very large download (it carries all the game's art): pick a drive with plenty of space."), p1);
            step("4", T.S("Ten listos el juego y Blender", "Have the game and Blender ready"),
                 T.S("Dark and Light instalado y actualizado en Steam, y Blender (blender.org, gratis). Deja además unos 30 GB libres para la carpeta de trabajo.",
                     "Dark and Light installed and up to date on Steam, and Blender (blender.org, free). Also keep about 30 GB free for the work folder."), p1);
            step("5", T.S("Actualízalo con este launcher", "Update it with this launcher"),
                 T.S("Cierra la guía, revisa las rutas (se detectan solas), pulsa Comprobar y después Empezar. Tarda varias horas; puedes detenerlo y continuar. " +
                     "No toques las ventanas del editor que se abran.",
                     "Close this guide, check the paths (they are detected automatically), press Check and then Start. It takes several hours; you can stop and resume. " +
                     "Do not touch the editor windows that open."), p1);
            step("6", T.S("Ábrelo y crea tus mods", "Open it and make your mods"),
                 T.S("Al terminar, abre el DevKit como siempre desde la Biblioteca de Epic. No uses «Verificar» en Epic: podría deshacer parte de la actualización.",
                     "When it finishes, open the DevKit as usual from your Epic Library. Do not use “Verify” in Epic: it could undo part of the update."), p1);

            var p2 = new List<Ln> { L(T.S("Los mods nuevos de Steam Workshop tienen un ID muy alto y el juego final no los carga bien. El parche (DNL Mod Loader) lo arregla " +
                                          "y hace que las ramas de los mods salgan en el árbol tecnológico. Lo necesita cada jugador que use esos mods; no hace falta el DevKit.",
                                          "New Steam Workshop mods have a very high ID and the final game does not load them properly. The patch (DNL Mod Loader) fixes that " +
                                          "and makes mod branches show up in the tech tree. Every player using those mods needs it; the DevKit is not required."), Th.F(13, italic: true), Th.Muted, 0) };
            step("1", T.S("Cierra Dark and Light", "Close Dark and Light"),
                 T.S("El parche no se puede instalar ni quitar con el juego abierto.", "The patch cannot be installed or removed while the game is running."), p2);
            step("2", T.S("Abre el instalador", "Open the installer"),
                 T.S("Pulsa el botón de abajo o «Parche jugadores» en el launcher. Es el programa DNLModFixSetup.exe: los jugadores sin el launcher usan el mismo.",
                     "Press the button below or “Player patch” in the launcher. It is the DNLModFixSetup.exe program: players without the launcher use the same one."), p2);
            step("3", T.S("Comprueba la carpeta del juego", "Check the game folder"),
                 T.S("Encuentra Dark and Light solo. Si no, pulsa Elegir… y escoge la carpeta DNL\\Binaries\\Win64 del juego.",
                     "It finds Dark and Light by itself. If not, press Browse… and choose the game's DNL\\Binaries\\Win64 folder."), p2);
            step("4", T.S("Pulsa Instalar", "Press Install"),
                 T.S("Copia version.dll en esa carpeta. Si Windows no deja escribir, acepta abrirlo como administrador. Si ya hay un version.dll de otro programa, no lo toca y te avisa.",
                     "It copies version.dll into that folder. If Windows blocks writing, accept running it as administrator. If another program's version.dll is there, it is left alone and you are told."), p2);
            step("5", T.S("Juega con tus mods", "Play with your mods"),
                 T.S("Abre el juego, suscríbete a los mods en Steam Workshop y actívalos como siempre.",
                     "Start the game, subscribe to the mods on Steam Workshop and enable them as usual."), p2);
            step("6", T.S("Para quitarlo", "To remove it"),
                 T.S("Con el juego cerrado, abre el instalador otra vez y pulsa Quitar (o Desactivar para dejarlo sin efecto).",
                     "With the game closed, open the installer again and press Uninstall (or Disable to turn it off)."), p2);

            return new DDialog(T.S("Guía", "Guide"),
                new[] { T.S("1 · Conseguir el DevKit", "1 · Get the DevKit"), T.S("2 · Parche para jugadores", "2 · Player patch") },
                new[] { p1, p2 },
                new[] { T.S("Abrir la tienda de Epic", "Open the Epic store"), T.S("Abrir el instalador del parche", "Open the patch installer") },
                pg =>
                {
                    if (pg == 0) { try { Process.Start(EpicStoreUrl); } catch { } }
                    else if (openPatch != null) openPatch();
                },
                T.S("Cerrar", "Close"), 720);
        }
        public static DDialog MakeCredits(string version)
        {
            var c = new List<Ln>
            {
                L(T.S("Creado por", "Created by"), Th.F(13), Th.Muted, 2, true),
                L("elanleexx", Th.F(40, true, true), Th.Gold, 0, true, true),
                L(T.S("Idea, desarrollo, pruebas y dirección del proyecto.", "Idea, development, testing and project lead."), Th.F(14, false, true, italic: true), Th.Text, 2, true),
                L(T.S("HERRAMIENTAS DE TERCEROS", "THIRD-PARTY TOOLS"), Th.F(12.5f, true, true), Th.Gold, 22),
                L("Python 3.13 · Python Software Foundation (PSF License)\nUE Viewer (UModel) · Konstantin Nosov, gildor.org\n" +
                  T.S("Blender · Blender Foundation (lo instala cada usuario)", "Blender · Blender Foundation (installed by each user)"), Th.F(13), Th.Text, 4),
                L(T.S("AVISO", "NOTICE"), Th.F(12.5f, true, true), Th.Gold, 18),
                L(T.S("Dark and Light y Shard of Faith son de Snail Games USA. Este launcher es un proyecto de la comunidad, no oficial ni afiliado. " +
                      "No descarga contenido de Snail Games: todo se genera en tu equipo a partir de tu copia del juego.",
                      "Dark and Light and Shard of Faith belong to Snail Games USA. This launcher is a community project, not official or affiliated. " +
                      "It downloads no Snail Games content: everything is built on your computer from your own copy of the game."), Th.F(12.5f), Th.Muted, 4),
                L(T.S("Gracias a toda la comunidad de Dark and Light.", "Thanks to the whole Dark and Light community.") + "   ·   " + (version == "dev" ? "dev" : "v" + version), Th.F(13, false, true, italic: true), Th.GoldHi, 18, true),
            };
            return new DDialog(T.S("Créditos", "Credits"), c, T.S("Cerrar", "Close"), null);
        }
    }

    // ---------------------------------------------------------------- configuración y detección
    class Config
    {
        public string game_root = "", devkit = "", work = "", blender = "", lang = "";
        public static string FilePath
        {
            get
            {
                var o = Environment.GetEnvironmentVariable("DNL_LAUNCHER_CONFIG");      // para pruebas: otra configuración
                return !string.IsNullOrEmpty(o) ? o : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "DNLDevKitLauncher", "config.json");
            }
        }

        public static Config Load()
        {
            var c = new Config();
            try
            {
                var t = File.ReadAllText(FilePath);
                c.game_root = Get(t, "game_root"); c.devkit = Get(t, "devkit"); c.work = Get(t, "work"); c.blender = Get(t, "blender"); c.lang = Get(t, "lang");
            }
            catch { }
            return c;
        }
        static string Get(string json, string key)
        {
            var m = Regex.Match(json, "\"" + key + "\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\"");
            return m.Success ? Regex.Unescape(m.Groups[1].Value) : "";
        }
        static string Esc(string s) { return (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\""); }
        public string Save(string tools)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(FilePath));
            var json = "{\n  \"game_root\": \"" + Esc(game_root) + "\",\n  \"devkit\": \"" + Esc(devkit) + "\",\n  \"work\": \"" + Esc(work) +
                       "\",\n  \"blender\": \"" + Esc(blender) + "\",\n  \"tools\": \"" + Esc(tools) + "\",\n  \"lang\": \"" + Esc(lang) + "\"\n}\n";
            File.WriteAllText(FilePath, json, new UTF8Encoding(false));
            return FilePath;
        }
    }

    static class Detect
    {
        public static string Tools()
        {
            var d = new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory);
            for (int i = 0; i < 4 && d != null; i++, d = d.Parent)
                if (File.Exists(Path.Combine(d.FullName, "ShardImport", "dnlpaths.py"))) return d.FullName;
            return null;
        }

        public static string Game()
        {
            string steam = null;
            try { steam = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath", null) as string; } catch { }
            if (string.IsNullOrEmpty(steam)) steam = @"C:\Program Files (x86)\Steam";
            steam = steam.Replace('/', '\\');
            var libs = new List<string> { steam };
            var vdf = Path.Combine(steam, "steamapps", "libraryfolders.vdf");
            try { if (File.Exists(vdf)) foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"path\"\\s+\"([^\"]+)\"")) libs.Add(m.Groups[1].Value.Replace(@"\\", @"\")); } catch { }
            foreach (var lib in libs.Distinct(StringComparer.OrdinalIgnoreCase))
            {
                var dnl = Path.Combine(lib, "steamapps", "common", "Dark and Light", "DNL");
                if (File.Exists(Path.Combine(dnl, "Binaries", "Win64", "DNL.exe"))) return dnl;
            }
            return "";
        }

        public static string DevKit()
        {
            // Epic Games Launcher guarda un manifiesto .item (JSON) por instalación.
            var dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), @"Epic\EpicGamesLauncher\Data\Manifests");
            try
            {
                foreach (var f in Directory.GetFiles(dir, "*.item"))
                {
                    var t = File.ReadAllText(f);
                    if (t.IndexOf("Dark and Light", StringComparison.OrdinalIgnoreCase) < 0 && t.IndexOf("DNL", StringComparison.Ordinal) < 0) continue;
                    var m = Regex.Match(t, "\"InstallLocation\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\"");
                    if (!m.Success) continue;
                    var loc = Regex.Unescape(m.Groups[1].Value);
                    if (File.Exists(Path.Combine(loc, "Game", "DNL.uproject"))) return loc;
                }
            }
            catch { }
            return "";
        }

        public static string Blender()
        {
            foreach (var root in new[] { Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), @"C:\Program Files" })
            {
                var bf = Path.Combine(root, "Blender Foundation");
                if (!Directory.Exists(bf)) continue;
                var exe = Directory.GetDirectories(bf).OrderByDescending(x => x).Select(x => Path.Combine(x, "blender.exe")).FirstOrDefault(File.Exists);
                if (exe != null) return exe;
            }
            return "";
        }

        public static string Work()
        {
            var best = DriveInfo.GetDrives().Where(d => d.DriveType == DriveType.Fixed && d.IsReady).OrderByDescending(d => d.AvailableFreeSpace).FirstOrDefault();
            return best == null ? "" : Path.Combine(best.RootDirectory.FullName, "DNLDevKitWork");
        }
    }

    // ---------------------------------------------------------------- ventana principal
    class MainForm : Form
    {
        const int W = 1160, H = 760;                             // tamaño lógico; todo se multiplica por Th.K
        readonly string tools, version;
        readonly Config cfg;
        Bitmap bg, splash;
        bool langScreen = true, planned, logTab;

        readonly DButton bMin = new DButton("", DButton.Kind.TitleBar) { Glyph = "min" }, bClose = new DButton("", DButton.Kind.TitleBar) { Glyph = "close" };
        readonly DButton bLang = new DButton("", DButton.Kind.Ghost);
        readonly DButton bEs = new DButton("Español"), bEn = new DButton("English");
        readonly DField fGame = new DField(), fDevkit = new DField(), fWork = new DField(), fBlender = new DField();
        readonly DButton bStart = new DButton("", DButton.Kind.Primary), bCheck = new DButton(""), bStop = new DButton(""), bUndo = new DButton(""),
                         bLogs = new DButton(""), bPlayer = new DButton(""), bCredits = new DButton(""), bGuide = new DButton("");
        readonly DButton tSteps = new DButton("", DButton.Kind.Tab), tLog = new DButton("", DButton.Kind.Tab);
        readonly DLabel lPct = new DLabel { Gold = true }, lStep = new DLabel { Align = StringAlignment.Far }, lTimes = new DLabel(), lNow = new DLabel(), lSaved = new DLabel { Align = StringAlignment.Far };
        readonly DProgress bar = new DProgress();
        readonly DSteps steps = new DSteps();
        readonly DLog log = new DLog();
        readonly Control[] langOnly, mainOnly;
        readonly List<StepInfo> model = new List<StepInfo>();
        readonly Timer anim = new Timer { Interval = 50 };

        Process runner; string runVerb = "";
        DateTime runStart, curStart;
        bool stopRequested;
        string lastLine = "", note = ""; Color noteColor = Th.Muted;
        double ratio = 1;
        int tick;

        bool demo;                                               // solo para --snapshot: simula un paso en marcha
        bool Running { get { if (demo) return true; try { return runner != null && !runner.HasExited; } catch { return false; } } }
        public bool Quiet;
        protected override bool ShowWithoutActivation { get { return Quiet; } }

        // --snapshot <carpeta>: dibuja las pantallas fuera de la vista y las guarda como PNG (para revisar el diseño sin capturar la pantalla).
        public void Snapshot(string dir)
        {
            Directory.CreateDirectory(dir);
            Action<int> pump = ms => { var end = DateTime.Now.AddMilliseconds(ms); while (DateTime.Now < end) { Application.DoEvents(); System.Threading.Thread.Sleep(15); } };
            Action<Control, string> save = (c, name) =>
            {
                using (var b = new Bitmap(c.Width, c.Height)) { c.DrawToBitmap(b, new Rectangle(0, 0, c.Width, c.Height)); b.Save(Path.Combine(dir, name), System.Drawing.Imaging.ImageFormat.Png); }
            };
            pump(400); save(this, "1_idioma.png");
            Choose(true);
            var until = DateTime.Now.AddSeconds(30); while (Running && DateTime.Now < until) pump(100);
            pump(300); save(this, "2_principal_es.png");
            demo = true; runVerb = "run"; runStart = DateTime.Now.AddMinutes(-80); SetBusy(true);
            var cur = model.FirstOrDefault(s => s.Status != "hecho" && s.Status != "desde el launcher");
            if (cur != null) { cur.Status = "en_curso"; curStart = DateTime.Now.AddMinutes(-25); }
            lastLine = "B3  [1532/4076]  /Game/TheShard/Creatures/Chimera/Meshes/SK_Chimera ... OK";
            anim.Start(); pump(500); UpdateProgress(); pump(200); save(this, "3_en_marcha_es.png");
            T.Es = false; ApplyTexts(); pump(300); save(this, "4_running_en.png");
            foreach (var l in new[] { "== B3 Import the art into the editor", "  backed up 0 originals this step may change", "Final game (DNL.exe)         OK  marca 5DC9271D", "Blender                      MISSING  (not chosen)", "  WARNING original changed: Game/Config/DefaultEngine.ini", "   done in 7.3 min" })
                log.Add(l, DLog.ColorFor(l));
            ShowTab(true); pump(300); save(this, "5_log_en.png");
            T.Es = true;
            DDialog.Quiet = true;
            using (var d = DDialog.MakeCredits(version)) { d.StartPosition = FormStartPosition.Manual; d.Location = new Point(-32000, -32000); d.ShowInTaskbar = false; d.Show(); pump(300); save(d, "6_creditos_es.png"); d.Close(); }
            foreach (var es in new[] { true, false })
            {
                T.Es = es;
                using (var d = DDialog.MakeGuide(null))
                {
                    d.StartPosition = FormStartPosition.Manual; d.Location = new Point(-32000, -32000); d.ShowInTaskbar = false; d.Show(); pump(300);
                    save(d, es ? "7_guia_devkit_es.png" : "9_guide_devkit_en.png");
                    d.ShowPage(1); pump(200); save(d, es ? "8_guia_parche_es.png" : "10_guide_patch_en.png"); d.Close();
                }
            }
            T.Es = true; ApplyTexts(); ShowTab(false); pump(300); save(this, "11_principal_guia_es.png");
            anim.Stop(); demo = false;
        }

        public MainForm(string toolsDir)
        {
            tools = toolsDir; cfg = Config.Load(); version = Toolkit.Version(tools);
            if (cfg.lang == "es") T.Es = true; else if (cfg.lang == "en") T.Es = false;
            Text = "DNL DevKit Launcher"; FormBorderStyle = FormBorderStyle.None; StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(Th.S(W), Th.S(H)); BackColor = Th.Bg; DoubleBuffered = true; KeyPreview = true;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

            fGame.Box.Text = Or(cfg.game_root, Detect.Game()); fDevkit.Box.Text = Or(cfg.devkit, Detect.DevKit());
            fWork.Box.Text = Or(cfg.work, Detect.Work()); fBlender.Box.Text = Or(cfg.blender, Detect.Blender());
            fGame.Valid = p => File.Exists(Path.Combine(p, "Binaries", "Win64", "DNL.exe"));
            fDevkit.Valid = p => File.Exists(Path.Combine(p, "Game", "DNL.uproject"));
            fWork.Valid = p => Path.IsPathRooted(p) && p.Length > 3;
            fBlender.Valid = p => File.Exists(p) && p.EndsWith("blender.exe", StringComparison.OrdinalIgnoreCase);
            LoadSplash();

            // barra de título
            Place(bMin, W - 92, 0, 46, 36); Place(bClose, W - 46, 0, 46, 36); Place(bLang, W - 92 - 170, 4, 160, 28);
            bMin.Click += (s, e) => WindowState = FormWindowState.Minimized;
            bClose.Click += (s, e) => Close();
            bLang.Click += (s, e) => ShowScreen(true);

            // pantalla de idioma
            bEs.Face = bEn.Face = Th.F(20, true, true);
            Place(bEs, W / 2 - 8 - 250, 556, 250, 60); Place(bEn, W / 2 + 8, 556, 250, 60);
            bEs.Click += (s, e) => Choose(true); bEn.Click += (s, e) => Choose(false);
            langOnly = new Control[] { bEs, bEn };

            // pantalla principal: rutas
            var fields = new[] { fGame, fDevkit, fWork, fBlender };
            for (int i = 0; i < fields.Length; i++)
            {
                Place(fields[i], 32, 308 + i * 52, 360, 32);
                var f = fields[i]; bool folder = f != fBlender;
                f.Browse.Click += (s, e) => Browse(f, folder);
            }
            fGame.Box.Leave += (s, e) => { if (splash == null && LoadSplash()) { RenderBg(); Invalidate(true); } };
            Place(bStart, 32, 512, 360, 44);
            Place(bGuide, 32, 564, 360, 32);
            Place(bCheck, 32, 602, 176, 32); Place(bStop, 216, 602, 176, 32);
            Place(bUndo, 32, 640, 176, 32); Place(bLogs, 216, 640, 176, 32);
            Place(bPlayer, 32, 678, 176, 32); Place(bCredits, 216, 678, 176, 32);

            // progreso
            lStep.Face = Th.F(13); lStep.Fore = Th.Muted;
            Place(lStep, 700, 260, 428, 24);
            lPct.Face = Th.F(32, true, true); Place(lPct, 440, 286, 112, 42);
            Place(bar, 560, 294, 568, 36);
            lTimes.Face = Th.F(13.5f); Place(lTimes, 440, 330, 688, 20);
            lNow.Face = Th.F(12.5f); lNow.Fore = Th.Muted; Place(lNow, 440, 350, 688, 20);

            // pasos y registro
            Place(tSteps, 436, 392, 120, 30); Place(tLog, 560, 392, 120, 30);
            lSaved.Face = Th.F(12.5f); lSaved.Fore = Th.Muted; Place(lSaved, 690, 392, 438, 30);
            Place(steps, 436, 430, 696, 272); Place(log, 436, 430, 696, 272);
            tSteps.Click += (s, e) => ShowTab(false); tLog.Click += (s, e) => ShowTab(true);
            steps.TimeText = TimeText;
            mainOnly = new Control[] { bLang, fGame, fDevkit, fWork, fBlender, bStart, bCheck, bStop, bUndo, bLogs, bPlayer, bCredits, bGuide, lStep, lPct, bar, lTimes, lNow, tSteps, tLog, lSaved, steps, log };

            bCheck.Click += (s, e) => Run("check");
            bStart.Click += (s, e) => Start();
            bStop.Click += (s, e) => { if (Running) { stopRequested = true; KillTree(runner.Id); } };
            bUndo.Click += (s, e) =>
            {
                if (DDialog.Ask(this, T.S("Deshacer todo", "Undo everything"),
                        T.S("Se borrará todo lo añadido al DevKit y se restaurarán los ficheros originales que se cambiaron. El progreso guardado vuelve a cero.\n\n¿Continuar?",
                            "Everything added to the DevKit will be deleted and the original files that changed will be restored. Saved progress goes back to zero.\n\nContinue?"),
                        T.S("Deshacer", "Undo"), T.S("Cancelar", "Cancel")))
                    Run("undo");
            };
            bLogs.Click += (s, e) =>
            {
                try { var d = Path.Combine(fWork.Box.Text.Trim(), "DNLUpdate", "logs"); Directory.CreateDirectory(d); Process.Start("explorer.exe", "\"" + d + "\""); }
                catch (Exception ex) { DDialog.Info(this, T.S("Registros", "Logs"), ex.Message); }
            };
            bPlayer.Click += (s, e) => OpenPatch();
            bGuide.Click += (s, e) => DDialog.Guide(this, OpenPatch);
            bCredits.Click += (s, e) => DDialog.Credits(this, version);

            anim.Tick += (s, e) =>
            {
                tick++; Th.Pulse = (float)(.5 + .5 * Math.Sin(tick * .16));
                bar.Shine += .012f; if (bar.Active && bar.Visible) bar.Invalidate();
                var cur = steps.Items.Cast<ListViewItem>().FirstOrDefault(i => ((StepInfo)i.Tag).Status == "en_curso");
                if (cur != null && steps.Visible) steps.Invalidate(cur.Bounds);
                if (tick % 20 == 0) UpdateProgress();
            };
            Shown += (s, e) => (T.Es ? bEs : bEn).Focus();
            FormClosing += (s, e) =>
            {
                if (!Running) return;
                if (!DDialog.Ask(this, T.S("Salir", "Quit"), T.S("Hay un paso en marcha. ¿Detenerlo y salir? El progreso está guardado y podrás continuar más tarde.",
                                                                 "A step is running. Stop it and quit? Progress is saved and you can resume later."),
                                 T.S("Detener y salir", "Stop and quit"), T.S("Seguir", "Keep going"))) e.Cancel = true;
                else { stopRequested = true; KillTree(runner.Id); }
            };
            ShowScreen(true);
        }

        protected override CreateParams CreateParams
        {
            get { var cp = base.CreateParams; cp.ClassStyle |= 0x20000; cp.Style |= 0x20000 | 0x80000; return cp; }   // sombra, minimizar desde la barra de tareas
        }
        protected override void OnHandleCreated(EventArgs e) { base.OnHandleCreated(e); try { int v = 2; Native.DwmSetWindowAttribute(Handle, 33, ref v, 4); } catch { } }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Left && e.Y < Th.S(langScreen ? 470 : 236)) Native.Drag(this);
            base.OnMouseDown(e);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            if (bg == null) return;
            e.Graphics.CompositingMode = CompositingMode.SourceCopy; e.Graphics.InterpolationMode = InterpolationMode.NearestNeighbor;
            e.Graphics.DrawImageUnscaled(bg, 0, 0);
        }
        protected override void OnPaintBackground(PaintEventArgs e) { if (bg == null) base.OnPaintBackground(e); }

        void Place(Control c, int x, int y, int w, int h) { c.Bounds = new Rectangle(Th.S(x), Th.S(y), Th.S(w), Th.S(h)); Controls.Add(c); }
        static string Or(string a, string b) { return string.IsNullOrEmpty(a) ? b : a; }

        // Imagen de arranque de la copia del juego del usuario; no se copia ni se distribuye.
        bool LoadSplash()
        {
            try
            {
                var p = Path.Combine(fGame.Box.Text.Trim(), "Content", "Splash", "Splash.bmp");
                if (!File.Exists(p)) return false;
                using (var fs = File.OpenRead(p)) using (var b = new Bitmap(fs)) splash = new Bitmap(b);
                return true;
            }
            catch { splash = null; return false; }
        }

        void Browse(DField f, bool folder)
        {
            if (folder) { using (var d = new FolderBrowserDialog { SelectedPath = f.Box.Text }) if (d.ShowDialog(this) == DialogResult.OK) f.Box.Text = d.SelectedPath; }
            else { using (var d = new OpenFileDialog { Filter = "blender.exe|blender.exe", FileName = f.Box.Text }) if (d.ShowDialog(this) == DialogResult.OK) f.Box.Text = d.FileName; }
            if (f == fGame && splash == null && LoadSplash()) { RenderBg(); Invalidate(true); }
        }

        // Pantalla de idioma: flechas para elegir, Intro para entrar.
        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            if (langScreen)
            {
                if (keyData == Keys.Left || keyData == Keys.Right) { T.Es = keyData == Keys.Left; MarkLang(); (T.Es ? bEs : bEn).Focus(); return true; }
                if (keyData == Keys.Enter) { Choose(bEn.Focused ? false : bEs.Focused ? true : T.Es); return true; }
            }
            return base.ProcessCmdKey(ref msg, keyData);
        }

        void MarkLang()
        {
            bEs.Style = T.Es ? DButton.Kind.Primary : DButton.Kind.Normal; bEn.Style = T.Es ? DButton.Kind.Normal : DButton.Kind.Primary;
            bEs.Invalidate(); bEn.Invalidate();
        }

        void Choose(bool es)
        {
            T.Es = es; cfg.lang = es ? "es" : "en";
            ShowScreen(false);
            bool first = !planned;
            if (!planned) { planned = true; Run("plan"); }
            else
            {
                try { SaveCfg(); } catch { }
                UpdateProgress();
            }
            // sin DevKit detectado (primera vez): abrir la guía para explicar cómo conseguirlo
            if (first && !Quiet && string.IsNullOrWhiteSpace(fDevkit.Box.Text)) BeginInvoke(new Action(() => DDialog.Guide(this, OpenPatch)));
        }

        void ShowScreen(bool lang)
        {
            langScreen = lang;
            SuspendLayout();
            foreach (var c in mainOnly) c.Visible = !lang;
            foreach (var c in langOnly) c.Visible = lang;
            if (!lang) ShowTab(logTab);
            ResumeLayout();
            if (lang) MarkLang();
            ApplyTexts();
            if (lang) (T.Es ? bEs : bEn).Focus(); else bStart.Focus();
        }

        void OpenPatch()
        {
            var exe = Path.Combine(tools, "DNLModFixSetup.exe");
            if (!File.Exists(exe)) exe = Path.Combine(tools, "DNLModFixSetup", "build", "DNLModFixSetup.exe");
            if (File.Exists(exe)) Process.Start(exe, "--lang " + (T.Es ? "es" : "en")); else DDialog.Info(this, T.S("Parche para jugadores", "Player patch"), T.S("No se encuentra DNLModFixSetup.exe.", "DNLModFixSetup.exe not found."));
        }

        void ShowTab(bool showLog)
        {
            logTab = showLog;
            if (langScreen) return;
            steps.Visible = !showLog; log.Visible = showLog;
            tSteps.Selected = !showLog; tLog.Selected = showLog; tSteps.Invalidate(); tLog.Invalidate();
        }

        void ApplyTexts()
        {
            bLang.Text = T.S("Idioma · Español", "Language · English");
            bCheck.Text = T.S("Comprobar", "Check"); bStop.Text = T.S("Detener", "Stop"); bUndo.Text = T.S("Deshacer todo", "Undo all");
            bLogs.Text = T.S("Registros", "Logs"); bPlayer.Text = T.S("Parche jugadores", "Player patch"); bCredits.Text = T.S("Créditos", "Credits"); bGuide.Text = T.S("Guía paso a paso", "Step-by-step guide");
            tSteps.Text = T.S("Pasos", "Steps"); tLog.Text = T.S("Registro", "Log");
            lSaved.Text = "✓ " + T.S("El progreso se guarda tras cada paso", "Progress is saved after every step");
            RenderBg(); Invalidate(true);
            UpdateProgress(); steps.Invalidate();
        }

        // ---------------------------------------------------------------- fondo (se dibuja una vez por pantalla e idioma)
        void RenderBg()
        {
            var old = bg;
            bg = new Bitmap(Math.Max(1, ClientSize.Width), Math.Max(1, ClientSize.Height));
            using (var g = Graphics.FromImage(bg))
            {
                Th.Hq(g); g.Clear(Th.Bg); g.ScaleTransform(Th.K, Th.K);
                if (langScreen) PaintLang(g); else PaintMain(g);
                PaintTitleBar(g);
            }
            if (old != null) old.Dispose();
        }

        static Font LF(float px, bool bold = false, bool serif = false, bool italic = false) { return Th.F(px, bold, serif, logical: true, italic: italic); }
        static StringFormat Center { get { return new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center }; } }

        void PaintTitleBar(Graphics g)
        {
            using (var b = new SolidBrush(Th.Bar)) g.FillRectangle(b, 0, 0, W, 36);
            Th.Hairline(g, 0, 35, W, 1, 150);
            Th.Eclipse(g, new RectangleF(13, 9, 18, 18));
            var x = Th.Tracked(g, "DNL DEVKIT LAUNCHER", LF(12, true, true), Th.Gold, 40, 11, 1.8f);
            using (var b = new SolidBrush(Th.Dim)) g.DrawString(version == "dev" ? "dev" : "v" + version, LF(11.5f), b, x + 8, 11);
        }

        void PaintFooter(Graphics g, string right)
        {
            using (var b = new SolidBrush(Th.Bar)) g.FillRectangle(b, 0, H - 36, W, 36);
            Th.Hairline(g, 0, H - 36, W, 1, 120);
            if (!langScreen)
            {
                Th.Diamond(g, 22, H - 18, 3.5f, Th.GoldLo);
                float x;
                using (var b = new SolidBrush(Th.Muted)) { var f = LF(13); g.DrawString(T.S("Creado por", "Created by"), f, b, 32, H - 27); x = 32 + g.MeasureString(T.S("Creado por", "Created by"), f).Width; }
                Th.GoldText(g, "elanleexx", LF(16, true, true), new RectangleF(x, H - 30, 200, 26), new StringFormat(), 1.5f);
            }
            using (var b = new SolidBrush(Th.Dim))
                g.DrawString(right, LF(12), b, new RectangleF(0, H - 36, W - 20, 36), new StringFormat { Alignment = langScreen ? StringAlignment.Center : StringAlignment.Far, LineAlignment = StringAlignment.Center });
        }

        void PaintLang(Graphics g)
        {
            float ih = W * 340f / 900f;                         // franja superior de la imagen (sin los logotipos de abajo)
            var area = new RectangleF(0, 36, W, ih);
            if (splash != null)
            {
                g.DrawImage(splash, area, new RectangleF(0, 0, 900, 340), GraphicsUnit.Pixel);
                using (var b = new SolidBrush(Color.FromArgb(50, Th.Bg))) g.FillRectangle(b, area);
            }
            else
            {
                Th.Landscape(g, area);
                Th.Eclipse(g, new RectangleF(W / 2f - 230, 120, 70, 70));
                Th.GoldText(g, "DARK AND LIGHT", LF(60, true, true), new RectangleF(W / 2f - 150, 112, 520, 90), new StringFormat { LineAlignment = StringAlignment.Center }, 3);
            }
            Th.FadeV(g, new RectangleF(0, 36 + ih - 190, W, 191), Th.Bg);
            Th.GoldText(g, "DEVKIT LAUNCHER", LF(40, true, true), new RectangleF(0, 404, W, 56), Center, 3);
            Th.Hairline(g, W / 2f - 220, 462, 440, 1.2f);
            Th.Diamond(g, W / 2f, 462.5f, 4, Th.Gold);
            using (var b = new SolidBrush(Th.Text)) g.DrawString("Elige tu idioma", LF(21, false, true), b, new RectangleF(0, 478, W, 30), Center);
            using (var b = new SolidBrush(Th.Muted)) g.DrawString("Choose your language", LF(15, false, true, true), b, new RectangleF(0, 508, W, 24), Center);
            using (var b = new SolidBrush(Th.Dim)) g.DrawString("← →  ·  Enter", LF(11.5f), b, new RectangleF(0, 622, W, 18), Center);
            var f = LF(11.5f, true);
            var label = "CREADO POR  ·  CREATED BY";
            Th.Tracked(g, label, f, Th.Muted, W / 2f - Th.TrackedWidth(g, label, f, 2.2f) / 2, 648, 2.2f);
            Th.GoldText(g, "elanleexx", LF(34, true, true), new RectangleF(0, 664, W, 48), Center, 2.5f);
            PaintFooter(g, "Proyecto de la comunidad, no oficial  ·  Community project, not official");
        }

        void PaintMain(Graphics g)
        {
            // cabecera: texto a la izquierda, imagen del juego (o paisaje) a la derecha fundida con el fondo
            var head = new RectangleF(0, 36, W, 200);
            using (var lg = new LinearGradientBrush(head, Th.C(0x0F, 0x1A, 0x22), Th.Bg, 90f)) g.FillRectangle(lg, head);
            float iw = 200 * 900f / 340f, ix = W - iw;
            if (splash != null) g.DrawImage(splash, new RectangleF(ix, 36, iw, 200), new RectangleF(0, 0, 900, 340), GraphicsUnit.Pixel);
            else { Th.Landscape(g, new RectangleF(ix, 36, iw, 200)); Th.Eclipse(g, new RectangleF(ix + iw - 130, 70, 64, 64)); }
            Th.FadeH(g, new RectangleF(ix - 1, 36, 280, 200), Th.Bg, true);
            Th.FadeV(g, new RectangleF(0, 186, W, 51), Th.Bg);
            var tag = "DARK AND LIGHT  ·  SHARD OF FAITH";
            Th.Tracked(g, tag, LF(12, true, true), Th.C(0xB8, 0x98, 0x5E), 44, 66, 2.6f);
            Th.GoldText(g, "DEVKIT LAUNCHER", LF(46, true, true), new RectangleF(38, 82, 700, 62), new StringFormat(), 3);
            using (var b = new SolidBrush(Th.Text))
                g.DrawString(T.S("Actualiza tu DevKit con los arreglos de la comunidad y crea Shard of Faith a partir de tu propia copia del juego.",
                                 "Updates your DevKit with the community fixes and builds Shard of Faith from your own copy of the game."),
                             LF(14.5f), b, new RectangleF(44, 146, 560, 44));
            using (var b = new SolidBrush(Th.Dim))
                g.DrawString(T.S("No se descarga contenido de Snail Games: todo se genera en tu equipo.", "No Snail Games content is downloaded: everything is built on your PC."),
                             LF(12.5f, italic: true), b, 44, 196);

            Th.CardBox(g, new RectangleF(16, 252, 392, 460));
            Th.CardBox(g, new RectangleF(424, 252, 720, 124));
            Th.CardBox(g, new RectangleF(424, 384, 720, 328));
            Th.Header(g, T.S("Rutas", "Paths"), 32, 264, 360);
            Th.Header(g, T.S("Progreso", "Progress"), 440, 264, 250);
            var labels = new[] { T.S("Juego  ·  carpeta DNL de Steam", "Game  ·  Steam DNL folder"), T.S("DevKit original  ·  Epic Games", "Original DevKit  ·  Epic Games"),
                                 T.S("Carpeta de trabajo  ·  30 GB libres", "Work folder  ·  30 GB free"), "Blender  ·  blender.exe" };
            using (var b = new SolidBrush(Th.Muted))
                for (int i = 0; i < labels.Length; i++) g.DrawString(labels[i], LF(12.5f, true), b, 32, 290 + i * 52);
            Th.Hairline(g, 40, 503, 344, 1, 90);
            PaintFooter(g, T.S("Proyecto de la comunidad, no oficial  ·  Dark and Light es de Snail Games USA", "Community project, not official  ·  Dark and Light belongs to Snail Games USA"));
        }

        // ---------------------------------------------------------------- ejecutor
        void SaveCfg()
        {
            cfg.game_root = fGame.Box.Text.Trim(); cfg.devkit = fDevkit.Box.Text.Trim(); cfg.work = fWork.Box.Text.Trim(); cfg.blender = fBlender.Box.Text.Trim();
            cfg.Save(tools);
        }

        void Start()
        {
            var msg = T.S("Se va a modificar tu DevKit:\n\n•  Se guarda copia de cada fichero original que cambie (botón «Deshacer todo»).\n•  Tarda varias horas; puedes detenerlo y continuar cuando quieras.\n•  Se abrirán ventanas del editor del DevKit: no las toques ni las cierres.\n\n¿Empezar?",
                          "Your DevKit is going to be modified:\n\n•  Every original file that changes is backed up (“Undo all” button).\n•  It takes several hours; you can stop and resume whenever you want.\n•  DevKit editor windows will open: do not touch or close them.\n\nStart?");
            if (DDialog.Ask(this, bStart.Text, msg, T.S("Empezar", "Start"), T.S("Cancelar", "Cancel"))) Run("run");
        }

        void Run(string verb)
        {
            if (Running) return;
            var cfgDevkit = fDevkit.Box.Text.Trim(); var cfgWork = fWork.Box.Text.Trim();
            if (verb != "plan" && (cfgDevkit == "" || cfgWork == ""))
            {
                DDialog.Info(this, T.S("Faltan rutas", "Missing paths"), T.S("Elige el DevKit y la carpeta de trabajo.", "Choose the DevKit and the work folder.")); return;
            }
            string cfgFile;
            try { SaveCfg(); cfgFile = Config.FilePath; }
            catch (Exception ex) { DDialog.Info(this, "Error", ex.Message); return; }
            var py = Path.Combine(tools, "third_party", "python", "python-3.13.14-embed-amd64", "python.exe");
            var dir = Path.Combine(tools, "DNLDevKitLauncher");
            var code = "import sys,runpy; d=r'" + dir + "'; sys.path.insert(0,d); s=d+r'\\devkit_update.py'; sys.argv=[s]+sys.argv[1:]; runpy.run_path(s, run_name='__main__')";
            var psi = new ProcessStartInfo(py, "-c \"" + code + "\" " + verb + " --config \"" + cfgFile + "\"")
            {
                UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true, CreateNoWindow = true,
                StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8, WorkingDirectory = dir
            };
            psi.EnvironmentVariables["PYTHONIOENCODING"] = "utf-8";
            psi.EnvironmentVariables["DNL_LANG"] = T.Es ? "es" : "en";
            if (verb == "plan") { model.Clear(); steps.Items.Clear(); }
            else { note = ""; stopRequested = false; lastLine = ""; }
            if (verb == "run") runStart = DateTime.Now;
            if (verb == "check" || verb == "undo") ShowTab(true);
            if (verb != "plan") log.Add("", Th.Muted);
            runVerb = verb;
            var p = new Process { StartInfo = psi, EnableRaisingEvents = true };
            p.OutputDataReceived += (s, e) => { if (e.Data != null) Ui(() => OnLine(e.Data, verb)); };
            p.ErrorDataReceived += (s, e) => { if (e.Data != null) Ui(() => log.Add(e.Data, Th.Warn)); };
            p.Exited += (s, e) => { try { p.WaitForExit(); } catch { } Ui(() => Finished(p, verb)); };   // espera a leer toda la salida
            try { p.Start(); }
            catch (Exception ex) { DDialog.Info(this, "Error", T.S("No se pudo iniciar Python: ", "Could not start Python: ") + ex.Message); return; }
            runner = p;
            p.BeginOutputReadLine(); p.BeginErrorReadLine();
            SetBusy(verb != "plan");
            if (verb == "run") anim.Start();
        }

        void Ui(Action a) { try { if (IsHandleCreated && !IsDisposed) BeginInvoke(a); } catch { } }

        void Finished(Process p, string verb)
        {
            int code = -1; try { code = p.ExitCode; } catch { }
            if (verb == "run")
            {
                anim.Stop(); bar.Active = false;
                if (stopRequested) { note = T.S("Detenido. El progreso está guardado: pulsa «Continuar» cuando quieras.", "Stopped. Progress is saved: press “Resume” whenever you want."); noteColor = Th.Gold; }
                else if (code == 0) { note = T.S("¡Terminado! Tu DevKit ya tiene Shard of Faith.", "Finished! Your DevKit now has Shard of Faith."); noteColor = Th.Ok; }
                else { note = T.S("Se paró por un error: mira el registro. Cuando esté arreglado, pulsa «Continuar».", "It stopped because of an error: see the log. Once it is fixed, press “Resume”."); noteColor = Th.Err; ShowTab(true); }
            }
            else if (verb == "check")
            {
                note = code == 0 ? T.S("Requisitos correctos: puedes empezar.", "Requirements OK: you can start.") : T.S("Faltan requisitos: mira el registro.", "Requirements missing: see the log.");
                noteColor = code == 0 ? Th.Ok : Th.Err;
            }
            else if (verb == "undo")
            {
                note = code == 0 ? T.S("DevKit restaurado a como estaba.", "DevKit restored to how it was.") : T.S("Deshacer terminó con avisos: mira el registro.", "Undo finished with warnings: see the log.");
                noteColor = code == 0 ? Th.Ok : Th.Warn;
            }
            SetBusy(false);
            if (verb != "plan") Run("plan"); else UpdateProgress();
        }

        void SetBusy(bool busy)
        {
            bCheck.Enabled = bUndo.Enabled = !busy; bStop.Enabled = busy && runVerb != "plan";
            foreach (var f in new[] { fGame, fDevkit, fWork, fBlender }) { f.Box.ReadOnly = busy; f.Browse.Enabled = !busy; }
            UpdateProgress();
        }

        void OnLine(string line, string verb)
        {
            if (!line.StartsWith("@@"))
            {
                if (verb == "plan") return;                      // la tabla del plan ya se ve en la lista de pasos
                log.Add(line, DLog.ColorFor(line));
                if (line.Trim() != "") lastLine = line.Trim();
                if (runVerb != "plan") lNow.Set(T.S("Ahora: ", "Now: ") + lastLine, Th.Muted);
                return;
            }
            var j = line.Substring(2);
            var id = Field(j, "step"); if (id == "") return;
            var st = model.FirstOrDefault(x => x.Id == id);
            if (st == null)
            {
                st = new StepInfo { Id = id };
                model.Add(st); steps.Items.Add(new ListViewItem(id) { Tag = st });
            }
            var v = Field(j, "titulo"); if (v != "") st.Title = v;
            v = Field(j, "titulo_en"); if (v != "") st.TitleEn = v;
            v = Field(j, "fase"); if (v != "") st.Phase = v;
            int m; if (int.TryParse(Field(j, "min"), out m)) st.Min = m;
            double r; if (double.TryParse(Field(j, "real"), NumberStyles.Float, CultureInfo.InvariantCulture, out r)) st.Real = r;
            var status = Field(j, "status");
            if (status == "en_curso" && st.Status != "en_curso") curStart = DateTime.Now;
            st.Status = status;
            var item = steps.Items.Cast<ListViewItem>().First(i => i.Tag == st);
            if (status == "en_curso") item.EnsureVisible();
            steps.Invalidate(item.Bounds);
            UpdateProgress();
        }

        static double Wt(StepInfo s) { return Math.Max(s.Min, 1); }

        string TimeText(StepInfo s)
        {
            if (s.Status == "desde el launcher") return "";
            if (s.Status == "hecho") return s.Real >= 0 ? Th.Dur(s.Real) : "";
            if (s.Status == "en_curso" && Running && runVerb == "run") return Th.Dur((DateTime.Now - curStart).TotalMinutes) + "  /  ≈ " + Th.Dur(Wt(s) * ratio);
            return "≈ " + Th.Dur(Wt(s) * ratio);
        }

        // Porcentaje y tiempo restante: pesos = minutos estimados de cada paso; la estimación se ajusta a la velocidad real
        // de este equipo con los pasos ya hechos (cuantos más minutos medidos, más se fía de ellos).
        void UpdateProgress()
        {
            var exec = model.Where(s => s.Status != "desde el launcher").ToList();
            if (exec.Count == 0)
            {
                lPct.Text = "—"; bar.Value = 0; bar.Invalidate();
                lStep.Set("", Th.Muted); lTimes.Set(T.S("Leyendo el plan…", "Reading the plan…"), Th.Muted); lNow.Set(note, noteColor);
                bStart.Text = T.S("Empezar", "Start"); bStart.Enabled = false; return;
            }
            double total = exec.Sum(s => Wt(s));
            var done = exec.Where(s => s.Status == "hecho").ToList();
            double doneW = done.Sum(s => Wt(s));
            var cal = done.Where(s => s.Real >= 0).ToList();
            double estCal = cal.Sum(s => Wt(s)), realCal = cal.Sum(s => s.Real);
            ratio = 1;
            if (estCal > 0)
            {
                double raw = Math.Max(.5, Math.Min(3, realCal / estCal)), conf = estCal / (estCal + 60);
                ratio = 1 + conf * (raw - 1);
            }
            bool running = Running && runVerb == "run";
            var cur = running ? exec.FirstOrDefault(s => s.Status == "en_curso") : null;
            double curDone = 0, curLeft = 0;
            if (cur != null)
            {
                double el = (DateTime.Now - curStart).TotalMinutes, exp = Wt(cur) * ratio;
                curDone = Wt(cur) * Math.Min(el / exp, .95); curLeft = Math.Max(exp - el, exp * .05);
            }
            double pct = (doneW + curDone) / total;
            double remain = (total - doneW - (cur != null ? Wt(cur) : 0)) * ratio + curLeft;
            var next = exec.FirstOrDefault(s => s.Status != "hecho");

            var marks = new List<KeyValuePair<double, string>>(); double acc = 0; string last = null;
            foreach (var s in exec)
            {
                var ph = s.Phase.Length > 0 ? s.Phase.Substring(0, 1) : "?";
                if (ph != last) { marks.Add(new KeyValuePair<double, string>(acc / total, ph)); last = ph; }
                acc += Wt(s);
            }
            bar.Marks = marks; bar.Value = pct; bar.Active = running; bar.Invalidate();
            lPct.Text = (int)Math.Floor(pct * 100) + " %";
            lStep.Set(next == null ? T.S("Todos los pasos hechos", "All steps done")
                                   : T.S("Paso ", "Step ") + (done.Count + 1) + T.S(" de ", " of ") + exec.Count + "  ·  " + next.Id + "  " + next.Name,
                      next == null ? Th.Ok : Th.Muted);
            string adj = Math.Abs(ratio - 1) > .1 ? T.S("   (ajustado a tu equipo)", "   (adjusted to your PC)") : "";
            if (running)
            {
                var eta = DateTime.Now.AddMinutes(remain);
                var when = eta.ToString("HH:mm") + (eta.Date == DateTime.Today ? "" : eta.Date == DateTime.Today.AddDays(1) ? T.S(" de mañana", " tomorrow")
                                                                                     : " " + eta.ToString("ddd", new CultureInfo(T.Es ? "es-ES" : "en-US")));
                lTimes.Set(T.S("Transcurrido  ", "Elapsed  ") + Th.Dur((DateTime.Now - runStart).TotalMinutes) + "     ·     " +
                           T.S("Restante ≈ ", "Remaining ≈ ") + Th.Dur(remain) + "     ·     " + T.S("Fin ≈ ", "Done ≈ ") + when + adj, Th.Text);
            }
            else if (next == null) lTimes.Set(T.S("Terminado. Abre tu DevKit y busca TheShard en el Content Browser.", "Finished. Open your DevKit and look for TheShard in the Content Browser."), Th.Ok);
            else if (done.Count == 0) lTimes.Set(T.S("Duración estimada ≈ ", "Estimated duration ≈ ") + Th.Dur(remain) + T.S("     ·     puedes parar y continuar cuando quieras", "     ·     you can stop and resume any time"), Th.Text);
            else lTimes.Set(T.S("Guardado: ", "Saved: ") + done.Count + " / " + exec.Count + T.S(" pasos", " steps") + "     ·     " + T.S("Restante ≈ ", "Remaining ≈ ") + Th.Dur(remain) + adj, Th.Text);
            if (Running && runVerb != "plan") { if (lastLine != "") lNow.Set(T.S("Ahora: ", "Now: ") + lastLine, Th.Muted); else lNow.Set(T.S("Trabajando…", "Working…"), Th.Muted); }
            else lNow.Set(note != "" ? note : T.S("Listo. Pulsa «Comprobar» antes de empezar la primera vez.", "Ready. Press “Check” before starting the first time."), note != "" ? noteColor : Th.Muted);

            if (!Running)
            {
                bStart.Text = done.Count == 0 ? T.S("Empezar", "Start") : next != null ? T.S("Continuar desde ", "Resume from ") + next.Id : T.S("Terminado", "Finished");
                bStart.Enabled = next != null;
            }
            else { bStart.Text = runVerb == "run" ? T.S("En marcha…", "Running…") : bStart.Text; bStart.Enabled = false; }
            bStop.Enabled = Running && runVerb != "plan";
        }

        static string Field(string json, string key)
        {
            var m = Regex.Match(json, "\"" + key + "\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\"");
            return m.Success ? Regex.Unescape(m.Groups[1].Value) : "";
        }

        static void KillTree(int pid)
        {
            try { Process.Start(new ProcessStartInfo("taskkill", "/PID " + pid + " /T /F") { CreateNoWindow = true, UseShellExecute = false }).WaitForExit(); } catch { }
        }
    }

    // Herramientas incrustadas en el propio .exe (recurso «toolkit.zip»): se extraen una vez por versión a
    // %LOCALAPPDATA%\DNLDevKitLauncher\toolkit-<huella>. Así el launcher es un único fichero.
    static class Toolkit
    {
        public static string Prepare()
        {
            var asm = Assembly.GetExecutingAssembly();
            using (var s = asm.GetManifestResourceStream("toolkit.zip"))
            {
                if (s == null) return null;
                byte[] data; using (var m = new MemoryStream()) { s.CopyTo(m); data = m.ToArray(); }
                string key; using (var sha = System.Security.Cryptography.SHA256.Create())
                    key = BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "").Substring(0, 16).ToLowerInvariant();
                var root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "DNLDevKitLauncher");
                var dir = Path.Combine(root, "toolkit-" + key);
                // Las herramientas extraídas por versiones anteriores del launcher ya no se usan.
                try
                {
                    if (Directory.Exists(root))
                        foreach (var old in Directory.GetDirectories(root, "toolkit-*"))
                            if (!string.Equals(old, dir, StringComparison.OrdinalIgnoreCase)) try { Directory.Delete(old, true); } catch { }
                }
                catch { }
                if (File.Exists(Path.Combine(dir, "VERSION.json"))) return dir;
                var tmp = dir + ".tmp";
                if (Directory.Exists(tmp)) Directory.Delete(tmp, true);
                Directory.CreateDirectory(tmp);
                using (var z = new System.IO.Compression.ZipArchive(new MemoryStream(data)))
                    foreach (var e in z.Entries)
                    {
                        var target = Path.GetFullPath(Path.Combine(tmp, e.FullName));
                        if (!target.StartsWith(Path.GetFullPath(tmp), StringComparison.OrdinalIgnoreCase)) continue;
                        if (e.FullName.EndsWith("/")) { Directory.CreateDirectory(target); continue; }
                        Directory.CreateDirectory(Path.GetDirectoryName(target));
                        using (var src = e.Open()) using (var dst = File.Create(target)) src.CopyTo(dst);
                    }
                if (Directory.Exists(dir)) Directory.Delete(dir, true);
                Directory.Move(tmp, dir);
                return dir;
            }
        }

        public static string Version(string tools)
        {
            try { var m = Regex.Match(File.ReadAllText(Path.Combine(tools, "VERSION.json")), "\"version\"\\s*:\\s*\"([^\"]+)\""); return m.Success ? m.Groups[1].Value : "dev"; }
            catch { return "dev"; }
        }
    }

    static class Program
    {
        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            // Escala según los ppp de la pantalla; si la ventana no cabe en el área de trabajo, se reduce.
            try
            {
                float dpi; using (var g = Graphics.FromHwnd(IntPtr.Zero)) dpi = g.DpiX;
                var wa = Screen.FromPoint(Cursor.Position).WorkingArea;
                Th.K = Math.Min(dpi / 96f, Math.Min(wa.Width * .96f / 1160f, wa.Height * .96f / 760f));
            }
            catch { Th.K = 1f; }
            string tools = null;
            try { Cursor.Current = Cursors.WaitCursor; tools = Toolkit.Prepare(); }
            catch (Exception ex)
            {
                MessageBox.Show(T.S("No se pudieron preparar las herramientas: ", "Could not prepare the tools: ") + ex.Message, "DNL DevKit Launcher");
                return;
            }
            finally { Cursor.Current = Cursors.Default; }
            if (tools == null) tools = Detect.Tools();
            if (tools == null)
            {
                MessageBox.Show(T.S("No se encuentran las herramientas (carpeta con ShardImport\\dnlpaths.py) junto al programa.",
                                    "The tools folder (with ShardImport\\dnlpaths.py) was not found next to the program."), "DNL DevKit Launcher");
                return;
            }
            var args = Environment.GetCommandLineArgs();
            int si = Array.IndexOf(args, "--snapshot");
            if (si > 0 && si + 1 < args.Length)
            {
                using (var f = new MainForm(tools) { Quiet = true, StartPosition = FormStartPosition.Manual, Location = new Point(-32000, -32000), ShowInTaskbar = false })
                { f.Show(); f.Snapshot(args[si + 1]); f.Close(); }
                return;
            }
            Application.Run(new MainForm(tools));
        }
    }
}
