// Installer for the Switchball PhysX mod. It holds the mod's DLL and no game files: the four PhysX levels, eight textures and two water
// sounds are read from the player's own 2007 data file (switchball.batch, from the CD version or the free demo) and converted on their PC.
// The conversion is the same as swport.py's; test/setup_test.py checks that both give the same bytes.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Numerics;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using System.Xml.Linq;
using Microsoft.Win32;

class Stop : Exception { public Stop(string s) : base(s) { } }

// ---------------------------------------------------------------- the 2007 data file
class Batch {
    readonly byte[] b; readonly Dictionary<string, int[]> at = new Dictionary<string, int[]>();
    public Batch(string path) {
        b = File.ReadAllBytes(path);
        try {
            int n = BitConverter.ToInt32(b, 0x20), o = 0x24; if (n < 100 || n > 100000) throw new Exception();
            for (; n > 0; n--) { int l = BitConverter.ToInt32(b, o + 8); at[Mod.L1.GetString(b, o + 12, l).TrimEnd('\0').Replace('\\', '/').ToLowerInvariant()] = new[] { BitConverter.ToInt32(b, o), BitConverter.ToInt32(b, o + 4) }; o += 12 + l; }
        } catch (Exception) { throw new Stop(path + " is not a Switchball (2007) data file."); }
    }
    static byte[] Unchain(byte[] s, int from, int len) { var o = new byte[len]; int p = 0; for (int i = 0; i < len; i++) { int c = s[from + i]; o[i] = (byte)((c ^ 2) - p); p = c; } return o; }
    public byte[] Get(string name) {              // "VNZ" files: chained XOR over a predictor indexed by (previous byte << 7) ^ current byte
        int[] e; if (!at.TryGetValue("data/" + name, out e)) throw new Stop("The 2007 data file has no " + name + ". Is it from Switchball (2007)?");
        int a = e[0], len = e[1]; if (b[a] != 'V' || b[a + 1] != 'N' || b[a + 2] != 'Z') return Unchain(b, a, len);
        int n = BitConverter.ToInt32(b, a + 7); byte[] s = Unchain(b, a + 11, Math.Min(len, b.Length - a - 11)), t = Enumerable.Repeat((byte)32, 32768).ToArray(), o = new byte[n]; int k = 0, i = 0, h = 0, p = 0;
        while (k < n && i < s.Length) { int f = s[i++]; for (int j = 0; j < 8 && k < n; j++) { byte c; if ((f >> j & 1) != 0) c = t[h]; else if (i < s.Length) t[h] = c = s[i++]; else break; o[k++] = c; h = ((p << 7) ^ c) & 32767; p = c; } }
        if (k != n) throw new Stop(name + " did not unpack cleanly."); return o;
    }
    public string Text(string name) { return Mod.L1.GetString(Get(name)).TrimEnd('\0').Replace("\r\n", "\n"); }
}

// ---------------------------------------------------------------- 2007 level -> HD level
static class Convert07 {
    static readonly string[] Frame = { "right", "up", "forward" };
    static string F(double v) {                   // six digits, rounded from the exact binary value (.NET Framework's own "G6" rounds twice)
        double a = Math.Abs(v); if (a > 1e-15 && a < 1e5) {
            int d = 5 - (int)Math.Floor(Math.Log10(a)); long bits = BitConverter.DoubleToInt64Bits(a); int e = 1075 - (int)(bits >> 52 & 2047); BigInteger n = new BigInteger(bits & 0xFFFFFFFFFFFFFL | 0x10000000000000L) * BigInteger.Pow(10, d);
            if (e > 0) { BigInteger q = n >> e, r = n - (q << e), half = BigInteger.One << (e - 1); if (r > half || r == half && !q.IsEven) q += 1; v = Math.Sign(v) * (double)((decimal)q / (decimal)BigInteger.Pow(10, d)); }
        }
        string s = v.ToString("G6", CultureInfo.InvariantCulture).ToLowerInvariant(); return v == 0 && double.IsNegativeInfinity(1 / v) ? "-0" : s; }
    static string F3(IEnumerable<double> v) { return string.Join(" ", v.Select(F)); }
    static string A(XElement o, string k) { return (string)o.Attribute(k); }
    static double[] V(XElement o, string k) { return "xyz".Select(c => double.Parse(A(o, k + "_" + c), CultureInfo.InvariantCulture)).ToArray(); }
    static Dictionary<string, string> Par(XElement o) { var d = new Dictionary<string, string>(); foreach (var p in o.Elements("properties").Elements("param")) d[A(p, "name")] = A(p, "value"); return d; }
    static double[] World(XElement p, XElement c) {
        double[] v = V(c, "pos"), at = V(p, "pos"); var ax = Frame.Select(k => V(p, k)).ToArray();
        return Enumerable.Range(0, 3).Select(i => { double s = 0; for (int j = 0; j < 3; j++) s += v[j] * ax[j][i]; return at[i] + s; }).ToArray();
    }
    static double[] Foot(XElement o) { double[] p = V(o, "pos"), u = V(o, "up"); return new[] { p[0] - u[0], p[1] - u[1], p[2] - u[2] }; }

    static string Cannon(Match m) {               // 2007 water cannons hang from the barrel; HD's cannon code wants the foot as root (one unit lower)
        var r = XElement.Parse(m.Value); double[] pos = Foot(r); var par = Par(r); var kid = r.Elements("object").ToDictionary(c => A(c, "type").Substring(12));
        string ax = string.Join(" ", Frame.SelectMany(k => "xyz".Select(c => k + "_" + c + "=\"" + A(r, k + "_" + c) + "\"")));
        var o = new List<string> { "    <object type=\"CANNON_FOOT\" id=\"" + A(r, "id") + "\" " + ax + " " + string.Join(" ", Enumerable.Range(0, 3).Select(i => "pos_" + "xyz"[i] + "=\"" + F(pos[i]) + "\"")) + ">", "        <properties>" };
        foreach (var k in new[] { "behaviour string", "dynamic string", "respawn bool" }) { var q = k.Split(' '); o.Add("            <param name=\"" + q[0] + "\" value=\"" + par[q[0]] + "\" data_type=\"" + q[1] + "\" />"); }
        o.Add("        </properties>"); const string one = "right_x=\"1\" right_y=\"0\" right_z=\"0\" up_x=\"0\" up_y=\"1\" up_z=\"0\" forward_x=\"0\" forward_y=\"0\" forward_z=\"1\"";
        o.Add("        <object type=\"WATERCANNON_STAND\" id=\"" + A(kid["STAND"], "id") + "\" " + one + " pos_x=\"0\" pos_y=\"0.24\" pos_z=\"0\" />");
        o.Add("        <object type=\"WATERCANNON_BARREL\" id=\"" + A(kid["FOOT"], "id") + "\" " + one + " pos_x=\"0\" pos_y=\"1\" pos_z=\"0\" />");
        o.Add("        <object type=\"CANNON_LID\" id=\"" + A(kid["LID"], "id") + "\" right_x=\"-1\" right_y=\"0\" right_z=\"0\" up_x=\"0\" up_y=\"1\" up_z=\"0\" forward_x=\"0\" forward_y=\"0\" forward_z=\"-1\" pos_x=\"0\" pos_y=\"0.5\" pos_z=\"0.56\" />");
        o.Add("        <object type=\"WATERCANNON_TANK\" id=\"" + A(kid["TANK"], "id") + "\" right_x=\"0\" right_y=\"0\" right_z=\"-1\" up_x=\"0\" up_y=\"1\" up_z=\"0\" forward_x=\"1\" forward_y=\"0\" forward_z=\"0\" pos_x=\"0\" pos_y=\"1.47\" pos_z=\"0.08\" />");
        return string.Join("\n", o) + "\n    </object>\n";
    }
    // The gyrocopter that ends Lava 4 heads for waypoint 2818, which the 2007 file does not have. This is where the one in the regular Lava 4 goes.
    const string Exit = "    <object type=\"WAYPOINT\" id=\"2818\" right_x=\"1\" right_y=\"0\" right_z=\"0\" up_x=\"0\" up_y=\"1\" up_z=\"0\" forward_x=\"0\" forward_y=\"0\" forward_z=\"1\" pos_x=\"-207\" pos_y=\"7.4416\" pos_z=\"-63.6024\">\n        <properties>\n"
        + "            <param name=\"dynamic\" value=\"default\" data_type=\"string\" />\n            <param name=\"respawn\" value=\"false\" data_type=\"bool\" />\n        </properties>\n    </object>\n";
    public static string Level(string old, string hd) {
        string head = Regex.Match(hd, "<properties>.*?</properties>", RegexOptions.Singleline).Value; if (head == "") throw new Stop("Switchball HD's own level file is not as expected.");
        string t = new Regex("<properties>.*?</properties>", RegexOptions.Singleline).Replace(old, m => head, 1);      // HD's world name and light
        t = Regex.Replace(t, "[ \\t]*<object type=\"FLUID_\\w+\"[^>]*?(?:/>|>.*?</object>)\\n", "", RegexOptions.Singleline); int k = 0;
        t = Regex.Replace(t, "<object type=\"PLAYER_SPAWNPOINT\".*?</object>", m => { int n = m.Value.Contains("name=\"first_spawnpoint\" value=\"true\"") ? 0 : ++k;
            return Regex.Replace(m.Value, "([ \\t]*)(<param name=\"powerball_can_spawn\")", q => q.Groups[1].Value + "<param name=\"order_number\" value=\"" + n + "\" data_type=\"int\" />\n" + q.Groups[1].Value + q.Groups[2].Value); }, RegexOptions.Singleline);
        t = Regex.Replace(t, "    <object type=\"WATERCANNON_BARREL\".*?\\n    </object>\\n", new MatchEvaluator(Cannon), RegexOptions.Singleline);
        t = Regex.Replace(t, "(<object type=\"PIPE_GLASS(?:_START|_BEND_SHORT)?\" [^>]*? pos_x=\")([^\"]*)\"", m => m.Groups[1].Value + F(double.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture) + 0.005) + "\"");      // glass tubes stand 0.005 aside: the regular Cloud 5 has 20 of them in the very same places, and the DLL must tell them apart
        if (t.Contains("name=\"first_waypoint_id\" value=\"2818\"") && !t.Contains("id=\"2818\"")) t = t.Replace("</level>", Exit + "</level>");
        XDocument.Parse(t); return t.Replace("\n", "\r\n");
    }
    static Dictionary<string, string[]> Surfaces(string t) {
        var d = new Dictionary<string, string[]>(); foreach (Match m in Regex.Matches(t, "<physic_material\\b[^>]*?str_id\\s*=\\s*\"(\\w+)\".*?/>", RegexOptions.Singleline)) d[m.Groups[1].Value] = new[] { "static_friction", "dynamic_friction", "restitution" }.Select(k => Regex.Match(m.Value, "\\b" + k + "\\s*=\\s*\"([^\"]*)\"").Groups[1].Value).ToArray(); return d;
    }
    public static string Water(string name, string old, string sw07, string hw07, string hd) {      // what the water DLL needs, as plain lines in level units
        var objs = XDocument.Parse(old).Root.Elements("object").ToList(); var by = new Dictionary<string, XElement>(); foreach (var o in objs) by[A(o, "id")] = o;
        var L = new List<string> { "level " + name, "world " + name.Substring(0, name.IndexOf("world")) };
        foreach (var e in objs.Where(o => A(o, "type") == "FLUID_EMITTER")) {
            var own = by[Par(e)["attached_to_id"]]; string eid = A(e, "id"), oid = A(own, "id"); var p = Par(own);
            if (A(own, "type") == "WATERTANK") L.Add("tank " + oid + " " + F3(V(own, "pos")) + " " + (p["open"] == "true" ? 1 : 0) + " " + F3(World(own, own.Element("object"))) + " " + F3(V(own, "right")) + " " + F3(V(own, "up")));
            else L.Add("cannon " + oid + " " + F3(Foot(own)) + " " + p["behaviour"] + " " + F3(V(own, "pos")) + " " + F3(V(own, "forward")) + " " + F3(V(own, "up")) + " " + F3(World(own, own.Elements().First(c => A(c, "type") == "WATERCANNON_TANK"))));
            L.Add("emitter " + eid + " " + F3(V(e, "pos")) + " " + F3(V(e, "right")) + " " + F3(V(e, "up")) + " " + Par(e)["particle_lifetime"]);
            foreach (var x in objs.Where(o => A(o, "type") == "FLUID_DRAIN")) { string to = Par(x)["attached_to_id"]; if (to == eid || to == oid) L.Add("drain " + string.Join(" ", new[] { "pos", "right", "up", "forward" }.Select(k => F3(V(x, k).Select(c => c * (k != "pos" ? 0.125 : 1)))))); }
        }
        foreach (var o in objs) { int kind = Array.IndexOf(new[] { "PIPE_GLASS", "PIPE_GLASS_START", "PIPE_GLASS_BEND_SHORT" }, A(o, "type")) + 2; if (kind < 2) continue; var p = V(o, "pos"); p[0] += 0.005; L.Add("tube " + kind + " " + F3(p) + " " + F3(V(o, "right")) + " " + F3(V(o, "up"))); }
        var gears = objs.Where(o => A(o, "type") == "WATERWHEEL_GEARWHEEL").ToList();
        foreach (var s in objs.Where(o => A(o, "type") == "WATERWHEEL_STAND")) {
            var p = Par(s); var k = new Dictionary<string, XElement>(); foreach (var c in s.Elements("object")) k[A(c, "type")] = c; string ax = F3(V(s, "forward")), act; if (!p.TryGetValue("object_to_activate", out act)) act = "0";
            L.Add("wheel " + A(s, "id") + " " + F3(World(s, k["WATERWHEEL"])) + " " + ax + " " + F3(V(by[p["trigger_id"]], "pos")) + " " + act);
            if (!k.ContainsKey("WATERWHEEL_GEARWHEEL")) continue;
            double[] q = World(s, k["WATERWHEEL_GEARWHEEL"]); L.Add("gear " + F3(q) + " " + ax + " 1"); var left = gears.Select(g => V(g, "pos")).ToList(); int sg = 1;
            while (left.Count > 0) { var n = left.OrderBy(v => (v[0] - q[0]) * (v[0] - q[0]) + (v[1] - q[1]) * (v[1] - q[1]) + (v[2] - q[2]) * (v[2] - q[2])).First(); left.Remove(n); sg = -sg; q = n; L.Add("gear " + F3(q) + " " + ax + " " + sg); }      // along the chain every neighbour turns the other way
        }
        var a = Surfaces(sw07); var b = Surfaces(hw07); var c2 = Surfaces(hd);
        foreach (var kv in b) { string[] v, h; a.TryGetValue(kv.Key, out v); if ((v == null || !v.SequenceEqual(kv.Value)) && c2.TryGetValue(kv.Key, out h)) L.Add("friction " + kv.Key + " " + string.Join(" ", h) + " " + kv.Value[0] + " " + kv.Value[1]); }      // only what 2007 changed for its PhysX levels
        return string.Join("\r\n", L) + "\r\n";
    }
}

// ---------------------------------------------------------------- install, remove
class Mod {
    public static readonly Encoding L1 = Encoding.GetEncoding(28591); public const string Version = "0.9.6";
    const string TestedExe = "41ecfee8cc01abe478d58af17ef562d38ef8b8636322a3e8091a216e93a422b2";
    static readonly string[] Levels = { "caveworld5", "cloudworld5", "iceworld6", "lavaworld4" }, Worlds = { "cave", "cloud", "ice", "lava" }, LevelHash = {
        "51464cb57c083d2dcfa0d65d6a6f30018162dd5b59fb00235c6426540c424f07", "15d5e308ae7f43d5c654f27187fe7f7996a6480702126f1a71bdcb7ca09b533c", "0317746f2f35f3c067d7e1a999dbca74360f6de176eac697328f662c8e35e357", "459771459e554b35a3567a6d12661a0f4fa3f22aa9abbfe3f6fc39d3fdbf1ab4" };
    static readonly int[] Number = { 5, 5, 6, 4 };
    static readonly string[] Tex = (from n in new[] { "watertank", "watertank_tap", "waterwheel", "waterwheel_stand" } from p in "dn" select p + "_" + n).ToArray();
    static readonly string[][] Sounds = { new[] { "water_pour", "event_water_pour" }, new[] { "water_cannon", "water_cannon" } };
    static readonly string[][] Drops = { new[] { "waterdrop.dds", "ren_waterdrop3" }, new[] { "waterglow.dds", "ren_fluid_env" } };      // what the 2007 water look is drawn with
    readonly string hd, water, back; readonly Action<string> say; readonly bool skipSound;
    string P(string rel) { return Path.Combine(hd, rel.Replace('/', '\\')); }
    string B(string rel) { return Path.Combine(back, "files", rel.Replace('/', '\\')); }
    string Real { get { return P("PhysXLoader64_original.dll"); } }
    public Mod(string game, Action<string> log, bool noSound = false) {
        hd = game.TrimEnd('\\'); say = log; skipSound = noSound; water = P("physx_water"); back = Path.Combine(water, "backup"); string no = Problem(hd); if (no != null) throw new Stop(no);
    }
    public static string Problem(string d) { return File.Exists(Path.Combine(d, "switchball.exe")) && File.Exists(Path.Combine(d, "PhysXLoader64.dll")) && File.Exists(Path.Combine(d, @"data\switchball.vnr")) ? null : "Switchball HD was not found in " + d; }
    public static string Sha(byte[] b) { using (var h = SHA256.Create()) return string.Concat(h.ComputeHash(b).Select(x => x.ToString("x2"))); }
    public static uint Crc(string s) { uint c = ~0u; foreach (byte x in L1.GetBytes(s)) { c ^= x; for (int i = 0; i < 8; i++) c = (c & 1) != 0 ? c >> 1 ^ 0xEDB88320 : c >> 1; } return ~c; }
    public bool Tested { get { return Sha(File.ReadAllBytes(P("switchball.exe"))) == TestedExe; } }
    void Closed() { foreach (var p in Process.GetProcessesByName("switchball")) { string f = null; try { f = p.MainModule.FileName; } catch (Exception) { } if (f == null || string.Equals(f, P("switchball.exe"), StringComparison.OrdinalIgnoreCase)) throw new Stop("Close Switchball HD first."); } }

    // Loading screen pictures: pictures/physx_load_<world>.png, as many as there are. A bonus level without one shows the world's own.
    const string Glass = "data/rmlui/loadscreen_glass.rcss";
    static byte[] Res(string name) { using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name)) { if (s == null) return null; var m = new MemoryStream(); s.CopyTo(m); return m.ToArray(); } }
    static string Loading(string t) {
        foreach (var w in Worlds) if (!t.Contains("#loadscreen #image_load_" + w + " { decorator: loading-art(" + w + "); }")) throw new Stop(Glass + " is not the expected page. The game may have been updated.");
        return t + "\r\n/* PhysX bonus level */\r\n" + string.Concat(Worlds.Where(w => Res("physx_load_" + w + ".png") != null).Select(w => "#loadscreen.physx #image_load_" + w + " { decorator: image(physx_load_" + w + ".png fill); }\r\n"));
    }
    // The help window about water cannons. Only the PhysX levels had it, and HD's page stops one short of it. The DLL marks the page "physx" for it.
    const string Help = "data/rmlui/slevel_tutorial.rml", Mark = "<!-- PhysX bonus level -->";
    static string HelpPage(string t) {
        string box = "position: absolute; left: ", look = "px; color: #fff4dfff; text-align: center; display: none; }\r\n", last = "\t<p id=\"string_description24\" class=\"vc\"><span>#slevel_tutorial.string_description24</span></p>\r\n";
        t = One(t, "</head>\r\n", Mark + "\r\n<style>\r\n#slevel_tutorial #title25 { " + box + "776px; top: 306px; width: 368px; height: 120px; font-size: 44" + look + "#slevel_tutorial #string_description25 { " + box + "720px; top: 426px; width: 480px; height: 288px; font-size: 33" + look
            + "#slevel_tutorial.physx #title25 { display: block; }\r\n#slevel_tutorial.physx #string_description25 { display: flex; }\r\n</style>\r\n</head>\r\n", Help);
        return One(t, last, last + "\t<p id=\"title25\">Water Cannon</p>\r\n\t<p id=\"string_description25\" class=\"vc\"><span>Water cannons SPRAY water for as long as you hold the action button.</span></p>\r\n", Help);
    }
    // The loading screen names the PhysX version: HD would say "Level 5" and light up the 5, as it does for its own level. The row of numbers gets a seventh place, as the level menu has,
    // and that is the one lit. The DLL marks the page "physx" for a bonus level; without that mark nothing changes.
    const string Load = "data/rmlui/loadscreen.rml";
    static string LoadPage(string t) {
        string me = "#loadscreen.physx ", css = "#loading_physx, #loading_slot7 { display: none; }\r\n" + me + "#loading_level { display: none; }\r\n"
            + me + "#loading_physx { display: block; position: absolute; left: 1240px; top: 417px; width: 560px; height: 112px; font-size: 84px; font-weight: 700; text-align: center; white-space: nowrap; color: #fff0b8; font-effect: glow(0px 12px #ffbd3ec0), shadow(0px 1px #683b1950), loading-gradient(#fffce0 #f3ad3e); }\r\n"
            + me + ".loading-slot.current { color: #f4fcff; border: 2px transparent; font-weight: 600; font-effect: glow(0px 4px #86d9ff70), loading-gradient(#ffffff #b5ddff); decorator: loading-disc(#ffffffff 36px 0px); }\r\n"
            + me + "#loading_slot7 { display: block; font-size: 20px; color: #fff4d3; font-weight: 700; font-effect: glow(0px 6px #ffe295a0), loading-gradient(#fffef0 #ffd57c); decorator: loading-disc-gold(#ffffffff 36px 0px); }\r\n";
        for (int i = 1; i < 8; i++) css += me + "#loading_slot" + i + " { left: " + (1168 + 78 * i) + "px; }\r\n"; string nl = t.Contains("\r\n") ? "\r\n" : "\n", six = "<p id='loading_slot6' class='loading-slot'>6</p>", level = "<p id=\"loading_level\"></p>";
        t = One(t, "</head>" + nl, Mark + nl + "<style>" + nl + css.Replace("\r\n", nl) + "</style>" + nl + "</head>" + nl, Load); t = One(t, level, level + "<p id=\"loading_physx\">PhysX Level</p>", Load);
        return One(t, six, six + "<p id='loading_slot7' class='loading-slot'>PhysX</p>", Load);
    }
    // Three more rows on the settings page. All rows move closer together to make room; the DLL does the rest (menu.cpp).
    const string Rows = "data/rmlui/help_settings.rml";
    static string SettingsPage(string t) {
        string css = "", id = "#help_settings #", nine = "26.6667% 26.6667% 26.6667% 26.6667%"; int k = 0;
        foreach (int n in new[] { 0, 2, 3, 4, 5, 6, 7, 8, 9 }) {
            string c = id + "Chooser" + n, at = "top: " + (300 + 57 * k++) + "px; height: 51px;"; bool mine = n > 6;
            css += id + "ListHeader" + n + " { " + (mine ? "position: absolute; left: 480px; width: 544px; font-size: 36px; color: #fff4dfff; text-align: left; white-space: nowrap; " : "") + at + " }\r\n" + c + " { " + (mine ? "position: absolute; left: 1048px; width: 360px; " : "") + at + " }\r\n"
                + c + "_arrow_left { left: -60px; top: 0px; width: 56px; height: 51px; }\r\n" + c + "_arrow_right { left: 364px; top: 0px; width: 56px; height: 51px; }\r\n";
            if (mine) css += id + "TooltipChooser" + n + " { position: absolute; left: 576px; top: 826px; width: 768px; height: 88px; display: none; font-size: 30px; color: #fff4dfff; text-align: center; }\r\n" + id + "TooltipChooser" + n + " span { white-space: normal; word-break: break-word; }\r\n"
                + c + ", " + c + " .chooser-item { decorator: ninepatch(metal-outer, metal-inner, " + nine + "); }\r\n" + string.Join(", ", new[] { ".sel", ":focus", ".sel .chooser-item", ":focus .chooser-item", ":hover", ":hover .chooser-item" }.Select(x => c + x)) + " { decorator: ninepatch(metal-focus-outer, metal-focus-inner, " + nine + "); color: #0b2033; font-effect: none; }\r\n";
        }
        string tip = "\t<p id=\"TooltipChooser6\" class=\"vc\">", head = "\t<div id=\"Chooser0\" class=\"skin-Chooser\">\r\n", end = "\t</div>\r\n</body>\r\n";
        t = One(t, "</head>\r\n", Mark + "\r\n<style>\r\n" + css + "</style>\r\n</head>\r\n", Rows);
        t = One(t, tip, "\t<p id=\"TooltipChooser9\" class=\"vc\"><span>2007 is a little heavier and grips better. Its times stay off the online tables.</span></p>\r\n\t<p id=\"TooltipChooser8\" class=\"vc\"><span>How cloth rips under the Metalball. 2007: small rips with straight edges. Realistic: a large, frayed one.</span></p>\r\n\t<p id=\"TooltipChooser7\" class=\"vc\"><span>How the water in the PhysX levels looks. Both styles play the same.</span></p>\r\n" + tip, Rows);
        t = One(t, head, "\t<p id=\"ListHeader7\" class=\"vc\"><span>PhysX Water</span></p>\r\n\t<p id=\"ListHeader8\" class=\"vc\"><span>PhysX Cloth</span></p>\r\n\t<p id=\"ListHeader9\" class=\"vc\"><span>Ball Physics</span></p>\r\n" + head, Rows);
        return One(t, end, "\t</div>\r\n" + Choice(7, "2007", "Realistic") + Choice(8, "2007", "Realistic") + Choice(9, "HD", "2007") + "</body>\r\n", Rows);
    }
    static string Choice(int n, string a, string b) {
        string c = "\t\t<div id=\"Chooser" + n + "_arrow_", i = "\t\t<p id=\"Chooser" + n + "_item";
        return "\t<div id=\"Chooser" + n + "\" class=\"skin-Chooser\">\r\n" + c + "left\" class=\"chooser-arrow chooser-arrow-left off\"><span class=\"menu-chevron chevron-left\"></span></div>\r\n" + c + "right\" class=\"chooser-arrow chooser-arrow-right\"><span class=\"menu-chevron chevron-right\"></span></div>\r\n"
            + i + "0\" class=\"chooser-item\"><span>" + a + "</span></p>\r\n" + i + "1\" class=\"chooser-item off\"><span>" + b + "</span></p>\r\n\t</div>\r\n";
    }
    // The game files that the mod changes. Each is recognised by what the mod puts in it, so a game update or a Steam repair is told apart from the mod.
    static IEnumerable<string> Changed() { yield return "PhysXLoader64.dll"; yield return "data/switchball.vnr"; yield return Glass; yield return Help; yield return Rows; yield return Load; foreach (var w in Worlds) { yield return "data/rmlui/single_level_" + w + ".rml"; yield return "data/rmlui/single_level_" + w + ".rcss"; } }
    static bool Ours(string rel, byte[] b) {
        string t = L1.GetString(b); if (rel.EndsWith(".dll")) return t.Contains("Water_CreatePhysicsSDK") || t.Contains("physx_water\\"); if (rel.EndsWith(".vnr")) return t.Contains(Row("d_watertank")) && File0(t);
        if (rel == Help || rel == Rows || rel == Load) return t.Contains(Mark); return t.Contains(rel.EndsWith(".rml") ? "id=\"Btn7\"" : "/* PhysX bonus level */");
    }
    static bool File0(string t) { return Tex.All(x => t.Contains(Row(x))); }
    static string Row(string x) { return "rid=\"" + Crc("render_texture_" + x) + "\" tid=\"" + Crc("dds") + "\""; }
    static void Write(string f, byte[] b) {       // never leaves a half-written game file
        Directory.CreateDirectory(Path.GetDirectoryName(f)); string t = f + ".new"; File.WriteAllBytes(t, b); if (!File.Exists(f)) { File.Move(t, f); return; } try { File.Replace(t, f, null, true); } catch (IOException) { File.Copy(t, f, true); File.Delete(t); }
    }
    byte[] Original(string rel) {                 // the unmodified file: from the backup if the mod is in, else the file itself
        byte[] now = File.ReadAllBytes(P(rel)); if (!Ours(rel, now)) return now;
        if (File.Exists(B(rel))) { var b = File.ReadAllBytes(B(rel)); if (!Ours(rel, b)) return b; }
        throw new Stop(rel + " already holds an earlier version of this mod and there is no backup of the original.\r\nRemove that version first, or let Steam repair the game (Properties > Installed Files > Verify), then try again.");
    }
    static string Vnr(byte[] orig, out List<string> added) {      // HD only finds textures that are listed in switchball.vnr
        string t = L1.GetString(orig); var m = Regex.Match(t, "(<resources_b11_r0 .*?<container bid=\"0\" pid=\"" + Crc("common") + "\" number_resources=\")(\\d+)(\">\\r\\n)(.*?)(\\t</container>)", RegexOptions.Singleline); if (!m.Success) throw new Stop("data\\switchball.vnr is not as expected.");
        string body = m.Groups[4].Value, stamp = Regex.Match(body, "thi=\"\\d+\" tlo=\"\\d+\"").Value; added = Tex.Where(x => !body.Contains(Row(x))).ToList(); if (stamp == "") throw new Stop("data\\switchball.vnr is not as expected.");
        return t.Substring(0, m.Index) + m.Groups[1].Value + (int.Parse(m.Groups[2].Value) + added.Count) + m.Groups[3].Value + body + string.Concat(added.Select(x => "\t\t<data " + Row(x) + " " + stamp + "/>\r\n")) + m.Groups[5].Value + t.Substring(m.Index + m.Length);
    }
    static string One(string t, string a, string b, string rel) { int i = t.IndexOf(a, StringComparison.Ordinal); if (i < 0 || t.IndexOf(a, i + 1, StringComparison.Ordinal) >= 0) throw new Stop(rel + " is not the expected page. The game may have been updated."); return t.Replace(a, b); }
    static string Page(string t, int level, string rel) {      // a seventh tile at the end of a world's level menu
        string tip = "\t<p id=\"TooltipBtn6\" class=\"vc\">", btn = "\t<div id=\"Btn6\" class=\"skin-AchievementButton\">", art = "\t<div id=\"level_6\"></div>", lab = "\t<div id=\"complete_6\"></div>";
        t = One(t, tip, "\t<p id=\"TooltipBtn7\" class=\"vc\"><span>PhysX bonus: Level " + level + " with the 2007 water</span></p>\r\n" + tip, rel); t = One(t, btn, "\t<div id=\"Btn7\" class=\"skin-AchievementButton\"><div class=\"shine\"></div></div>\r\n" + btn, rel);
        t = One(t, art, "\t<div id=\"level_7\"></div>\r\n" + art, rel); return One(t, lab, "\t<div id=\"Btn7_label\" class=\"ach-label\"><span>PhysX</span></div>\r\n" + lab, rel);
    }
    static string Style(string t, string rel) {   // the row of tiles moves half a tile to the left to stay centred
        string extra = "\r\n/* PhysX bonus level */\r\n"; var left = new Regex("left: (\\d+)px");
        foreach (var o in new[] { "Btn6", "level_6", "Btn6_label", "TooltipBtn6" }) {
            string n = o.Replace('6', '7'), r = Regex.Match(t, "#" + o + "\\r\\n\\{\\r\\n.*?\\r\\n\\}\\r\\n", RegexOptions.Singleline).Value; if (r == "") throw new Stop(rel + " is not the expected page. The game may have been updated.");
            r = "#" + n + r.Substring(o.Length + 1); if (n == "Btn7_label") r = r.Replace("\tdisplay: none;\r\n", "");
            r = n[0] == 'T' ? r.Replace("\tcolor: #0f0f0fff;\r\n", "\tcolor: #fff4dfff;\r\n") : left.Replace(r, m => "left: " + (int.Parse(m.Groups[1].Value) + 88) + "px"); extra += r + "\r\n";
        }
        int k = 0; t = Regex.Replace(t, "#(?:Btn|level_|lock_|complete_|gold_|silver_|bronze_)[1-6](?:_label)?\\r\\n\\{.*?\\}", m => { k++; return left.Replace(m.Value, q => "left: " + (int.Parse(q.Groups[1].Value) - 88) + "px", 1); }, RegexOptions.Singleline);
        if (k != 48) throw new Stop(rel + " is not the expected page. The game may have been updated."); return t + extra;
    }

    public void Install(string batch) {
        Closed(); say("Reading the 2007 data file..."); var src = new Batch(batch); var add = new Dictionary<string, byte[]>(); var set = new Dictionary<string, byte[]>(); var orig = Changed().ToDictionary(r => r, r => Original(r));
        for (int i = 0; i < 4; i++) {             // everything is prepared before the first game file is touched
            string n = Levels[i], w = Worlds[i], old = src.Text("v-nuke/level/" + n + "hw.vnl"), set07 = "resource/" + w + "world/setup/";
            if (Sha(L1.GetBytes(old)) != LevelHash[i]) throw new Stop("The PhysX level " + n + " in this 2007 data file differs from the known one. Use an unmodified copy of the game or its demo.");
            add["physx_water/levels/" + n + ".vnl"] = L1.GetBytes(Convert07.Level(old, File.ReadAllText(P("data/bod/common/script/level/" + n + ".vnl"), L1).Replace("\r\n", "\n")));
            add["physx_water/" + n + ".txt"] = L1.GetBytes(Convert07.Water(n, old, src.Text(set07 + "physic.vnp"), src.Text(set07 + "physic_hw.vnp"), File.ReadAllText(P("data/bod/" + w + "_world/script/physic.vnp"), L1)));
            string page = "data/rmlui/single_level_" + w; set[page + ".rml"] = L1.GetBytes(Page(L1.GetString(orig[page + ".rml"]), Number[i], page + ".rml")); set[page + ".rcss"] = L1.GetBytes(Style(L1.GetString(orig[page + ".rcss"]), page + ".rcss")); say("Converted " + n);
        }
        List<string> tex; set["data/switchball.vnr"] = L1.GetBytes(Vnr(orig["data/switchball.vnr"], out tex)); set["PhysXLoader64.dll"] = Res("PhysXLoader64.dll"); set[Glass] = L1.GetBytes(Loading(L1.GetString(orig[Glass]))); set[Help] = L1.GetBytes(HelpPage(L1.GetString(orig[Help]))); set[Rows] = L1.GetBytes(SettingsPage(L1.GetString(orig[Rows]))); set[Load] = L1.GetBytes(LoadPage(L1.GetString(orig[Load])));
        foreach (var w in Worlds) { byte[] p = Res("physx_load_" + w + ".png"); if (p != null) add["data/rmlui/physx_load_" + w + ".png"] = p; }
        foreach (var x in tex) { var d = src.Get("resource/common/graphic/texture/" + x + ".dds"); if (L1.GetString(d, 0, 4) != "DDS ") throw new Stop(x + " did not unpack cleanly."); add["data/bod/common/render/texture/" + x + ".dds"] = d; }
        foreach (var x in Drops) { var d = src.Get("resource/common/graphic/texture/" + x[1] + ".dds"); if (L1.GetString(d, 0, 4) != "DDS ") throw new Stop(x[1] + " did not unpack cleanly."); add["physx_water/" + x[0]] = d; }
        if (!skipSound) foreach (var s in Sounds) {
            string f = "physx_water/" + s[0] + ".wav"; if (File.Exists(P(f))) continue; say("Decoding the sound " + s[0] + "...");
            try { add[f] = Ogg.Wav(src.Get("resource/common/sound/" + s[1] + ".ogg")); } catch (Exception e) { say("  not decoded (" + e.Message + "). Everything else works; the water stays silent."); }
        }
        Closed(); foreach (var o in orig) if (!File.Exists(B(o.Key)) || !File.ReadAllBytes(B(o.Key)).SequenceEqual(o.Value)) { Write(B(o.Key), o.Value); if (Sha(File.ReadAllBytes(B(o.Key))) != Sha(o.Value)) throw new Stop("The backup of " + o.Key + " could not be checked."); }
        foreach (var a in add) Write(P(a.Key), a.Value); Write(Real, orig["PhysXLoader64.dll"]); foreach (var s in set) Write(P(s.Key), s.Value);
        say("\r\nDone. The Ice, Cave, Cloud and Lava level menus now have a PhysX tile at the end.");
    }
    public void Remove() {
        Closed(); var stuck = new List<string>(); int n = 0;
        foreach (var rel in Changed()) { byte[] now = File.ReadAllBytes(P(rel)); if (!Ours(rel, now)) continue; if (File.Exists(B(rel)) && !Ours(rel, File.ReadAllBytes(B(rel)))) { Write(P(rel), File.ReadAllBytes(B(rel))); n++; } else stuck.Add(rel); }
        if (stuck.Count > 0) throw new Stop("There is no backup of: " + string.Join(", ", stuck) + "\r\nUse Steam's Properties > Installed Files > Verify, then press Remove again to clear the mod's own files.");
        string vnr = File.ReadAllText(P("data/switchball.vnr"), L1); foreach (var x in Tex) if (!vnr.Contains(Row(x))) n += Gone(P("data/bod/common/render/texture/" + x + ".dds"));
        n += Gone(Real); foreach (var w in Worlds) n += Gone(P("data/rmlui/physx_load_" + w + ".png")); foreach (var l in Levels) { n += Gone(Path.Combine(water, l + ".txt")); n += Gone(Path.Combine(water, "levels", l + ".vnl")); Gone(Path.Combine(water, "start", l + ".vnl")); } foreach (var f in new[] { "water_pour.wav", "water_cannon.wav", "log.txt", "unlock.txt", "my_unlocks.txt", "menu.txt", "start.txt", "waterdrop.dds", "waterglow.dds" }) n += Gone(Path.Combine(water, f));
        foreach (var rel in Changed()) Gone(B(rel));
        foreach (var d in new[] { @"backup\files\data\rmlui", @"backup\files\data", @"backup\files", "backup", "levels", "start", "" }.Select(x => Path.Combine(water, x))) if (Directory.Exists(d) && !Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d);
        say(n == 0 ? "The mod is not installed here; nothing to remove." : "Switchball HD is back to how it was."); if (Directory.Exists(Path.Combine(back, "save"))) say("Copies of your save were left in " + Path.Combine(back, "save"));
    }
    static int Gone(string f) { if (!File.Exists(f)) return 0; File.Delete(f); return 1; }
    public void Worlds5(bool open) {              // the DLL does this itself the next time the page with the five worlds is shown
        Closed(); if (!File.Exists(Real) || !Ours("PhysXLoader64.dll", File.ReadAllBytes(P("PhysXLoader64.dll")))) throw new Stop("Install the mod first.");
        string steam = Find.Steam(); if (open && steam != null && Directory.Exists(Path.Combine(steam, "userdata"))) foreach (var u in Directory.GetDirectories(Path.Combine(steam, "userdata"))) {
            string s = Path.Combine(u, @"1588760\remote\user.cfg"); if (!File.Exists(s)) continue; byte[] b = File.ReadAllBytes(s); string to = Path.Combine(back, "save", Sha(b).Substring(0, 12) + "_user.cfg"); if (!File.Exists(to)) { Write(to, b); say("Copied your save to " + to); }
        }
        File.WriteAllText(Path.Combine(water, "unlock.txt"), open ? "all" : "mine"); say(open ? "All 30 single player levels open the next time you choose Single Player in the game." : "Only the levels you earned stay open, from the next time you choose Single Player in the game.");
    }
}

// ---------------------------------------------------------------- Ogg -> WAV, with the browser that Windows has
static class Ogg {
    public static byte[] Wav(byte[] ogg) {
        string exe = (from v in new[] { "ProgramFiles(x86)", "ProgramFiles", "ProgramW6432", "LocalAppData" } from p in new[] { @"Microsoft\Edge\Application\msedge.exe", @"Google\Chrome\Application\chrome.exe" } let r = Environment.GetEnvironmentVariable(v) where r != null select Path.Combine(r, p)).OrderBy(p => p.EndsWith("chrome.exe")).FirstOrDefault(File.Exists);
        if (exe == null) throw new Exception("Microsoft Edge or Chrome is needed for this"); if (Mod.L1.GetString(ogg, 0, 4) != "OggS") throw new Exception("not an Ogg file"); int rate = BitConverter.ToInt32(ogg, 40);
        long want = 0; for (int i = ogg.Length - 14; i >= 0; i--) if (ogg[i] == 'O' && ogg[i + 1] == 'g' && ogg[i + 2] == 'g' && ogg[i + 3] == 'S') { want = BitConverter.ToInt64(ogg, i + 6); break; }
        string dir = Path.Combine(Path.GetTempPath(), "swbphysx_" + Guid.NewGuid().ToString("N")); Directory.CreateDirectory(dir);
        try {
            string page = Path.Combine(dir, "a.html"); File.WriteAllText(page, "<body>wait<script>(async()=>{try{const b=Uint8Array.from(atob(\"" + Convert.ToBase64String(ogg) + "\"),c=>c.charCodeAt(0));const a=await new OfflineAudioContext(1,1," + rate + ").decodeAudioData(b.buffer);\n" +
                "const f=a.getChannelData(0),o=new Uint8Array(f.length*2),v=new DataView(o.buffer);for(let i=0;i<f.length;i++)v.setInt16(2*i,Math.max(-32768,Math.min(32767,Math.round(f[i]*32767))),true);\n" +
                "let s=\"\";for(let i=0;i<o.length;i+=8190)s+=btoa(String.fromCharCode(...o.subarray(i,i+8190)));document.body.textContent=\"PCM:\"+s+\":END\"}catch(e){document.body.textContent=\"failed \"+e}})()</script>");
            var si = new ProcessStartInfo(exe, "--headless=new --disable-gpu --no-first-run \"--user-data-dir=" + dir + "\\p\" --virtual-time-budget=20000 --dump-dom \"" + new Uri(page).AbsoluteUri + "\"") { UseShellExecute = false, RedirectStandardOutput = true, CreateNoWindow = true }; string all;
            using (var p = Process.Start(si)) { var read = p.StandardOutput.ReadToEndAsync(); if (!read.Wait(90000)) { try { p.Kill(); } catch (Exception) { } throw new Exception("the browser did not answer"); } all = read.Result; p.WaitForExit(10000); }
            var m = Regex.Match(all, "PCM:([A-Za-z0-9+/=]+):END"); if (!m.Success) throw new Exception("the browser could not decode it"); byte[] pcm = Convert.FromBase64String(m.Groups[1].Value); if (Math.Abs(pcm.Length / 2 - want) >= 3000) throw new Exception("unexpected length");
            var w = new BinaryWriter(new MemoryStream()); Action<string> id = s => w.Write(Mod.L1.GetBytes(s)); id("RIFF"); w.Write(36 + pcm.Length); id("WAVEfmt "); w.Write(16); w.Write((short)1); w.Write((short)1); w.Write(rate); w.Write(rate * 2); w.Write((short)2); w.Write((short)16); id("data"); w.Write(pcm.Length); w.Write(pcm); return ((MemoryStream)w.BaseStream).ToArray();
        } finally { for (int i = 0; i < 10; i++) try { Directory.Delete(dir, true); break; } catch (Exception) { Thread.Sleep(300); } }
    }
}

// ---------------------------------------------------------------- where things are
static class Find {
    static string Reg(string key, string name) { try { return Registry.GetValue(key, name, null) as string; } catch (Exception) { return null; } }
    public static string Steam() { string s = Reg(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath") ?? Reg(@"HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"); return s == null ? null : s.Replace('/', '\\'); }
    public static string Game() {
        var at = new List<string> { AppDomain.CurrentDomain.BaseDirectory, Reg(@"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 1588760", "InstallLocation") }; string s = Steam();
        if (s != null) { at.Add(Path.Combine(s, @"steamapps\common\Switchball")); try { foreach (Match m in Regex.Matches(File.ReadAllText(Path.Combine(s, @"steamapps\libraryfolders.vdf")), "\"path\"\\s*\"([^\"]+)\"")) at.Add(Path.Combine(m.Groups[1].Value.Replace(@"\\", @"\"), @"steamapps\common\Switchball")); } catch (Exception) { } }
        return at.FirstOrDefault(d => !string.IsNullOrEmpty(d) && Mod.Problem(d) == null) ?? "";
    }
    public static string Data() {
        var at = new List<string> { AppDomain.CurrentDomain.BaseDirectory }; foreach (var d in DriveInfo.GetDrives()) { try { if (d.DriveType != DriveType.Fixed || !d.IsReady) continue; } catch (Exception) { continue; }
            foreach (var r in new[] { @"Program Files (x86)\Sierra Online", @"Program Files\Sierra Online", @"Program Files (x86)\Sierra", @"Program Files (x86)", @"Program Files", "Games", "" }) at.Add(Path.Combine(d.Name, r)); }
        foreach (var a in at) { string f = Path.Combine(a, "switchball.batch"); if (File.Exists(f)) return f; try { foreach (var s in Directory.GetDirectories(a, "Switch*")) if (File.Exists(f = Path.Combine(s, "switchball.batch"))) return f; } catch (Exception) { } } return "";
    }
}

class Window : Form {
    readonly TextBox game = new TextBox(), data = new TextBox(), log = new TextBox(); readonly List<Button> all = new List<Button>();
    Button Btn(string t, int x, int y, int w, EventHandler f) { var b = new Button { Text = t, Left = x, Top = y, Width = w, Height = 28 }; b.Click += f; Controls.Add(b); all.Add(b); return b; }
    void Row(string t, TextBox b, int y, EventHandler f) { Controls.Add(new Label { Text = t, Left = 12, Top = y, Width = 600, AutoSize = false, Height = 17 }); b.Left = 12; b.Top = y + 19; b.Width = 480; Controls.Add(b); Btn("Browse...", 500, y + 16, 96, f); }
    public Window() {
        Text = "Switchball PhysX mod " + Mod.Version; ClientSize = new Size(608, 420); FormBorderStyle = FormBorderStyle.FixedSingle; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen; Font = new Font("Segoe UI", 9); AutoScaleMode = AutoScaleMode.Dpi; AutoScaleDimensions = new SizeF(96, 96);
        Row("Switchball HD folder (Steam)", game, 12, (s, e) => { using (var d = new FolderBrowserDialog { Description = "The folder with Switchball HD's switchball.exe", SelectedPath = game.Text }) if (d.ShowDialog(this) == DialogResult.OK) game.Text = d.SelectedPath; });
        Row("switchball.batch from Switchball (2007): the CD version or the free demo", data, 66, (s, e) => { using (var d = new OpenFileDialog { Filter = "Switchball 2007 data|switchball.batch|All files|*.*" }) if (d.ShowDialog(this) == DialogResult.OK) data.Text = d.FileName; });
        Btn("Install", 12, 124, 110, (s, e) => Run(m => m.Install(data.Text), true)); Btn("Remove", 128, 124, 110, (s, e) => Run(m => m.Remove(), false)); Btn("Open all worlds", 310, 124, 140, (s, e) => Run(m => m.Worlds5(true), false)); Btn("Close them again", 456, 124, 140, (s, e) => Run(m => m.Worlds5(false), false));
        log.Multiline = true; log.ReadOnly = true; log.ScrollBars = ScrollBars.Vertical; log.SetBounds(12, 164, 584, 244); log.BackColor = Color.White; Controls.Add(log);
        game.Text = Find.Game(); data.Text = Find.Data(); log.Text = "No game files are included. The PhysX levels are made on this PC from your own 2007 copy." + (game.Text == "" ? "\r\nSwitchball HD was not found; choose its folder." : "") + (data.Text == "" ? "\r\nThe 2007 data file was not found. Install the CD version or the free demo (it does not have to start), or choose the file." : ""); log.Select(0, 0);
    }
    void Say(string s) { BeginInvoke((Action)(() => log.AppendText(s + "\r\n"))); }
    void Run(Action<Mod> what, bool install) {
        log.Clear(); string g = game.Text; try {
            if (install && !File.Exists(data.Text)) throw new Stop("Choose the switchball.batch file from Switchball (2007) first.");
            var m = new Mod(g, Say); if (install && !m.Tested && MessageBox.Show(this, "This version of Switchball HD is not the one the mod was tested with. Parts of the mod may switch themselves off.\r\n\r\nInstall anyway?", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
            foreach (var b in all) b.Enabled = false; UseWaitCursor = true;
            new Thread(() => { try { what(m); } catch (Exception e) { Say("\r\n" + Program.Plain(e)); } BeginInvoke((Action)(() => { foreach (var b in all) b.Enabled = true; UseWaitCursor = false; })); }) { IsBackground = false }.Start();
        } catch (Exception e) { log.AppendText(Program.Plain(e)); }
    }
}

static class Program {
    public static string Plain(Exception e) { return e is Stop ? e.Message : e is UnauthorizedAccessException ? "Windows did not allow changes to the game folder. Close the game, then right-click this program and choose Run as administrator.\r\n(" + e.Message + ")" : "That did not work: " + e.Message; }
    // Without a window, for tests and scripts: install <game> <switchball.batch> [nosound] | remove <game> | open <game> | close <game> | find
    [STAThread] static int Main(string[] a) {
        if (a.Length == 0) { Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); Application.Run(new Window()); return 0; }
        var log = new StringBuilder(); int rc = 0; Action<string> say = s => log.AppendLine(s);
        try {
            if (a[0] == "find") { say(Find.Game()); say(Find.Data()); } else if (a[0] == "install" && a.Length > 2) { var m = new Mod(a[1], say, a.Contains("nosound")); if (File.Exists(Path.Combine(a[1], "switchball.exe")) && !m.Tested) say("Note: untested version of Switchball HD."); m.Install(a[2]); }
            else if (a[0] == "remove" && a.Length > 1) new Mod(a[1], say).Remove(); else if ((a[0] == "open" || a[0] == "close") && a.Length > 1) new Mod(a[1], say).Worlds5(a[0] == "open"); else throw new Stop("install <game> <switchball.batch> [nosound] | remove <game> | open <game> | close <game> | find");
        } catch (Exception e) { say(Plain(e)); rc = 1; }
        using (var o = Console.OpenStandardOutput()) { var b = Encoding.UTF8.GetBytes(log.ToString()); o.Write(b, 0, b.Length); } return rc;
    }
}
