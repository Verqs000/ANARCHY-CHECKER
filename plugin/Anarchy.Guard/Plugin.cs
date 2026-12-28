using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Reflection;
using BepInEx;
using HarmonyLib;
using UnityEngine;

namespace Anarchy.Guard
{
    [BepInPlugin("anarchy.guard", "Anarchy Guard", "3.1.0")]
    [DefaultExecutionOrder(32000)]                   // after the game and after anything else that moves the player
    public sealed class Plugin : BaseUnityPlugin
    {
        const BindingFlags All = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
        static Plugin _me; Link _link; readonly Game _game = new Game(); readonly ValueLock _values = new ValueLock(); readonly PlayspaceLeash _leash = new PlayspaceLeash(); readonly MovementBudget _budget = new MovementBudget(); readonly Forecast _forecast = new Forecast(); readonly LaunchRule _launch = new LaunchRule();
        Harmony _harmony; readonly List<MethodBase> _tagMethods = new List<MethodBase>(); bool _tagSearched;
        int _moves, _tags, _psa; float _nextBeat, _nextSlow, _nextMotion, _nextTrail; readonly Vec[] _hands = new Vec[2]; readonly bool[] _hadHand = new bool[2]; Vec _headLocal, _headWorld, _walk; bool _walking; Transform _headFrom; bool _haveLast; Component _boundTo;
        readonly Dictionary<string, float> _said = new Dictionary<string, float>(); Vector3 _gravity; bool _haveGravity;
        readonly List<Component> _rigs = new List<Component>(); readonly Dictionary<Component, Trail> _trails = new Dictionary<Component, Trail>(); readonly Trail _self = new Trail();

        static string N3(Vec v) => v.X.ToString("0.###", CultureInfo.InvariantCulture) + " " + v.Y.ToString("0.###", CultureInfo.InvariantCulture) + " " + v.Z.ToString("0.###", CultureInfo.InvariantCulture);
        static string N(double d) => d.ToString("0.####", CultureInfo.InvariantCulture);
        static Vec V(Vector3 v) => new Vec(v.x, v.y, v.z); static Vector3 U(Vec v) => new Vector3((float)v.X, (float)v.Y, (float)v.Z);

        void Awake()
        {
            _me = this; DontDestroyOnLoad(gameObject); gameObject.hideFlags = HideFlags.HideAndDontSave;
            _link = new Link("H\t3.1.0\t" + Link.Clean(Application.version) + "\t" + Link.Clean(Application.unityVersion));
        }
        void Say(string kind, double weight, string text, string extra = "", float every = 20f)
        {
            float now = Time.realtimeSinceStartup; if (_said.TryGetValue(kind, out var t) && now - t < every) return; _said[kind] = now; _link.Send("E", kind, N(weight), text, extra);
        }

        // ------------------------------------------------------------------------------------------------ values
        static readonly string[] FixedValues = { "maxArmLength", "velocityLimit", "slideVelocityLimit", "defaultSlideFactor", "frictionConstant", "unStickDistance", "minimumRaycastDistance", "defaultPrecision" };
        static readonly string[] FixedHandValues = { "maxArmLength" }; static readonly string[] HandOffsets = { "handOffset", "handRotOffset" };
        readonly List<(string name, Func<double> get, Action<double> set, FieldInfo[] chain)> _watch = new List<(string, Func<double>, Action<double>, FieldInfo[])>(); readonly List<(string name, Func<Vector3> get, Action<Vector3> set, Vector3 good)> _vectors = new List<(string, Func<Vector3>, Action<Vector3>, Vector3)>();
        void BindValues()
        {
            _watch.Clear(); _vectors.Clear(); _values.Clear(); object p = _game.Player; var t = _game.PlayerType;
            void Float(string n, FieldInfo f, Func<object> owner, FieldInfo[] chain, bool isFixed) { if (f == null || f.FieldType != typeof(float) || f.IsLiteral || f.IsInitOnly) return; _watch.Add((n, () => (float)f.GetValue(owner()), v => { var o = owner(); f.SetValue(o, (float)v); if (chain.Length == 2 && chain[0].FieldType.IsValueType) chain[0].SetValue(p, o); }, chain)); if (isFixed) _values.Fix(n, (float)f.GetValue(owner())); }
            foreach (var n in FixedValues) { var f = t.GetField(n, All); Float(n, f, () => p, new[] { f }, true); }
            foreach (var n in new[] { "maxJumpSpeed", "_jumpMultiplier", "jumpMultiplier" }) { var f = t.GetField(n, All); Float(n, f, () => p, new[] { f }, false); }
            foreach (var side in new[] { "leftHand", "rightHand" })
            {
                var h = t.GetField(side, All); if (h == null) continue;
                foreach (var n in FixedHandValues) { var f = h.FieldType.GetField(n, All); Float(side + "." + n, f, () => h.GetValue(p), new[] { h, f }, true); }
                foreach (var n in HandOffsets) { var f = h.FieldType.GetField(n, All); if (f == null || f.FieldType != typeof(Vector3)) continue; _vectors.Add((side + "." + n, () => (Vector3)f.GetValue(h.GetValue(p)), v => { var o = h.GetValue(p); f.SetValue(o, v); if (h.FieldType.IsValueType) h.SetValue(p, o); }, (Vector3)f.GetValue(h.GetValue(p)))); }
            }
            foreach (var w in _watch) { try { long a = Game.AddressOf(p, w.chain); float direct = BitConverter.ToSingle(BitConverter.GetBytes(System.Runtime.InteropServices.Marshal.ReadInt32(new IntPtr(a))), 0); if (direct.Equals((float)w.get())) _link.Send("A", w.name, a.ToString(CultureInfo.InvariantCulture), N(w.get()), _values.Known(w.name) ? "1" : "0"); } catch { } }
        }
        void KeepValues()
        {
            var mode = _game.ModeSpeed(); double speed = Rules.MaxJumpSpeed, mult = Rules.MaxJumpMultiplier; if (mode != null && mode.Length >= 2 && mode[0] < 20 && mode[1] < 3) { speed = Math.Max(speed, mode[0]); mult = Math.Max(mult, mode[1]); }
            _values.Cap("maxJumpSpeed", speed); _values.Cap("_jumpMultiplier", mult); _values.Cap("jumpMultiplier", mult);
            foreach (var w in _watch) { double now = w.get(); if (!_values.Check(w.name, now, out var want)) continue; w.set(want); Changed(w.name, now, want); }
            foreach (var v in _vectors) { var now = v.get(); if ((now - v.good).sqrMagnitude < 1e-6f) continue; v.set(v.good); _values.Fix(v.name, 0); _values.Check(v.name, 1, out _); Changed(v.name, (now - v.good).magnitude, 0); }
            float ts = Time.timeScale; if (ts > 1.001f || (ts > 0f && ts < 0.999f)) { Time.timeScale = 1f; _values.Fix("timeScale", 1); _values.Check("timeScale", ts, out _); Changed("timeScale", ts, 1); }
            if (!_haveGravity) { _gravity = Physics.gravity; _haveGravity = true; if (Math.Abs(_gravity.magnitude - 9.81f) > 0.2f) _gravity = new Vector3(0, -9.81f, 0); }
            if ((Physics.gravity - _gravity).sqrMagnitude > 1e-4f) { double was = Physics.gravity.magnitude; Physics.gravity = _gravity; _values.Fix("gravity", _gravity.magnitude); _values.Check("gravity", was + 1, out _); Changed("gravity", was, _gravity.magnitude); }
        }
        void Changed(string name, double now, double want) { int n = _values.RevertsOf(name); Say("value:" + name, n >= 20 ? 0.75 : n >= 3 ? 0.55 : 0.3, "Game value " + name + " was changed and put back", N(now) + " -> " + N(want), n >= 20 ? 60f : 5f); }

        // ------------------------------------------------------------------------------------------------ movement
        void LateUpdate()
        {
            try
            {
                float now = Time.realtimeSinceStartup;
                if (now >= _nextBeat) { _nextBeat = now + 1f; _link.Send("B", _values.Reverted.ToString(), _moves.ToString(), _tags.ToString(), N(_leash.TotalUndone), _game.Player != null ? "1" : "0", _tagMethods.Count.ToString(), string.Join(",", _game.Missing)); }
                if (!_game.Ready()) { _haveLast = false; return; }
                if (!ReferenceEquals(_boundTo, _game.Player)) { _boundTo = _game.Player; BindValues(); _leash.Reset(); _budget.Reset(); _forecast.Reset(); _launch.Reset(); _haveLast = false; }
                KeepValues(); Move(now); if (now >= _nextTrail) { _nextTrail = now + 0.05f; Trails(now); } if (now >= _nextSlow) { _nextSlow = now + 5f; Slow(); }
            }
            catch (Exception e) { Say("guard-error", 0, "The in-game guard hit an error", e.GetType().Name + ": " + e.Message, 30f); }
        }
        void Move(float now)
        {
            var body = _game.Body; var head = _game.Head; var root = _game.Player.transform; if (body == null || head == null) return; double scale = Math.Max(0.1, root.lossyScale.x), dt = Time.deltaTime; if (dt <= 0) return;
            // Positions inside the play space: what the headset and controllers really did, without the player moving in the world.
            var cam = Camera.main != null && Camera.main.transform.IsChildOf(root) ? Camera.main.transform : head; var frame = cam.parent != null ? cam.parent : root; var steps = new Vec[2]; var speeds = new double[2]; var palms = new Transform[2]; Vec headLocal = V(cam.parent != null ? cam.localPosition : root.InverseTransformPoint(cam.position)); double hand = 0;
            // Turning with the stick swings the player's root around the head, and leaning moves the head but not the player. So the
            // body's step is what the head did in the world minus what it did in the room.
            Vec room = V(frame.TransformVector(U(headLocal - _headLocal))), walked = V(cam.position) - _headWorld - room;
            for (int i = 0; i < 2; i++) { var c = palms[i] = _game.Controller(i); if (c == null) continue; var w = V(_game.Palm(i, c)); if (_haveLast && _hadHand[i]) { steps[i] = w - _hands[i] - walked; double d = steps[i].Length / scale; hand = Math.Max(hand, d); speeds[i] = d / dt; } }
            double headMove = _haveLast ? (headLocal - _headLocal).Length : 0; _headLocal = headLocal; bool first = !_haveLast || _headFrom != cam; _haveLast = true; _headFrom = cam;
            void Remember() { _headWorld = V(cam.position); for (int i = 0; i < 2; i++) { _hadHand[i] = palms[i] != null; if (_hadHand[i]) _hands[i] = V(_game.Palm(i, palms[i])); } }
            if (first) { if (!_walking) { _walk = V(root.position); _walking = true; } Remember(); return; }
            _walk += walked;

            Vec over = _leash.Step(now, dt, headLocal);
            if (over.Length > 1e-5) { Shift(body, root, -(frame.TransformVector(U(over)))); _psa++; if (_leash.TotalUndone > 0.5) Say("play-space-abuse", _leash.TotalUndone > 5 ? 0.6 : 0.3, "Moving with the play space was undone", N(_leash.TotalUndone) + " m in total"); }

            float cap = 0; foreach (var w in _watch) if (w.name == "maxJumpSpeed") cap = (float)w.get(); double mult = 1; foreach (var w in _watch) if (w.name.EndsWith("umpMultiplier", StringComparison.Ordinal)) mult = Math.Max(mult, w.get()); if (cap <= 0) cap = (float)Rules.MaxJumpSpeed;
            bool known = _game.TouchKnown, left = known && _game.Touching(0), right = known && _game.Touching(1), excused = _game.Excused || body.isKinematic;
            var m = new MoveInput { Time = now, Dt = dt, Scale = scale, Body = _walk, Velocity = V(_game.Velocity(body)), HandTravel = hand, HeadTravel = headMove, Excused = excused, SpeedCap = cap * mult, TouchKnown = known, TouchLeft = left, TouchRight = right, LeftStep = steps[0], RightStep = steps[1], Multiplier = mult };
            var raw = m; bool saw = _forecast.Blind; var ahead = _forecast.Step(m); if (ahead.Length > 0) { Shift(body, root, -U(ahead)); _walk -= ahead; _moves++; m.Body = _walk; Say("ahead-of-forecast", Often(now) > Rules.ManyMoves ? 0.7 : 0.35, "The body got ahead of where its speed and hands put it; that part was undone", N(ahead.Length) + " m", 5f); }
            if (_launch.Step(m, Math.Max(speeds[0], speeds[1]), out var slower)) { double was = m.Velocity.Flat; _game.SetVelocity(body, U(slower)); _forecast.Slowed(slower); m.Velocity = slower; _moves++; Say("launch-boost", Often(now) > Rules.ManyMoves ? 0.7 : 0.45, "A push came out much faster than the hand that made it and was slowed down", N(was) + " -> " + N(slower.Flat) + " m/s", 5f); }
            var r = _budget.Step(m); if (r.Undo.Length > 0) _forecast.Moved(r.Undo * -1); if (r.ClampVelocity) _forecast.Slowed(r.Velocity);
            if (_forecast.Blind && !saw) Say("forecast-off", 0, "The game does not report hand contact the way it used to, so the exact movement forecast is off. The coarser checks stay on");
            if (r.ClampVelocity) { _game.SetVelocity(body, U(r.Velocity)); _moves++; Often(now); Say("speed-boost", 0.45, "A burst of speed no push could give was removed", "", 5f); }
            if (r.Undo.Length > 0) { Shift(body, root, -U(r.Undo)); _walk -= r.Undo; _moves++; Say("pull-mod", Often(now) > Rules.ManyMoves ? 0.7 : 0.4, "Movement nothing in the game caused was undone (pull mod, fly or speed)", N(r.Undo.Length) + " m", 5f); }
            if (r.Teleport) Say("teleport", 0, "The player jumped to another place", "", 5f);
            // What the body did before anything was corrected, and the correction. The checker records it and judges it by itself.
            _link.Send("F", Link.Clock.ToString("0.0000", CultureInfo.InvariantCulture), N3(raw.Body), N3(_walk - raw.Body), N3(raw.Velocity), N(Math.Max(speeds[0], speeds[1])), known && !_forecast.Blind ? ((left ? 1 : 0) | (right ? 2 : 0)).ToString() : "-1", excused || r.Teleport ? "1" : "0", N(mult), N(scale));
            Remember();
            { var hp = V(head.position); double G(Transform x) => x == null ? double.NaN : (V(x.position) - hp).Length / scale; _link.Send("P", Link.Clock.ToString("0.00000", CultureInfo.InvariantCulture), N(G(_game.Controller(0))), N(G(_game.Controller(1)))); }
            if (now >= _nextMotion) { _nextMotion = now + 0.1f; var hp = head.position; string D(Transform x) => x == null ? "" : N((x.position - hp).magnitude / scale); _link.Send("M", D(_game.Controller(0)), D(_game.Controller(1)), D(_game.Follower(0)), D(_game.Follower(1)), N(V(_game.Velocity(body)).Flat), N(cap * mult), N(scale), _game.Excused ? "1" : "0"); }
        }
        readonly Queue<float> _recent = new Queue<float>();
        /// <summary>Corrections in the last ten minutes, so a long honest session never adds up to a cheat.</summary>
        int Often(float now) { _recent.Enqueue(now); while (_recent.Count > 0 && now - _recent.Peek() > Rules.ManyMovesSeconds) _recent.Dequeue(); return _recent.Count; }
        static void Shift(Rigidbody b, Transform root, Vector3 by) { root.position += by; b.position = root.position; }

        // ------------------------------------------------------------------------------------------------ tags
        void Trails(float now)
        {
            if (_game.RigType == null) return; var h = _game.Head; if (h != null) _self.Add(now, V(h.position), V((_game.Follower(0) ?? h).position), V((_game.Follower(1) ?? h).position), V(_game.Body.position));
            foreach (var r in _rigs) if (r != null && r.gameObject.activeInHierarchy) { if (!_trails.TryGetValue(r, out var t)) _trails[r] = t = new Trail(); t.Add(now, RigPoints(r)); }
        }
        readonly Dictionary<Component, Transform[]> _points = new Dictionary<Component, Transform[]>();
        Vec[] RigPoints(Component r)
        {
            if (!_points.TryGetValue(r, out var p))
            {
                var l = new List<Transform> { r.transform };
                foreach (var n in new[] { "headMesh", "leftHandTransform", "rightHandTransform" }) { var f = r.GetType().GetField(n, All); var v = f?.GetValue(r); if (v is Transform t && t != null) l.Add(t); else if (v is GameObject g && g != null) l.Add(g.transform); }
                _points[r] = p = l.ToArray();
            }
            var o = new Vec[p.Length]; for (int i = 0; i < p.Length; i++) o[i] = V(p[i] != null ? p[i].position : r.transform.position); return o;
        }
        void FindTagMethods()
        {
            _harmony = new Harmony("anarchy.guard"); var pre = new HarmonyMethod(typeof(Plugin).GetMethod(nameof(TagPrefix), All)) { priority = Priority.First };
            foreach (var t in new[] { Game.FindType("GorillaGameModes.GameMode", "GameMode"), Game.FindType("GorillaTagManager"), Game.FindType("GorillaAmbushManager"), Game.FindType("GorillaFreezeTagManager"), Game.FindType("GorillaHuntManager") }.Where(t => t != null))
                foreach (var m in t.GetMethods(All | BindingFlags.DeclaredOnly).Where(m => m.Name == "ReportTag" && !m.IsAbstract && !m.ContainsGenericParameters && m.GetParameters().Any(p => _game.NetPlayerType != null && _game.NetPlayerType.IsAssignableFrom(p.ParameterType))))
                    try { _harmony.Patch(m, prefix: pre); _tagMethods.Add(m); } catch (Exception e) { Say("tag-hook", 0, "A tag method could not be watched", m.DeclaringType.Name + ": " + e.Message); }
            if (_tagMethods.Count == 0) _game.Missing.Add("tag methods");
        }
        /// <summary>Runs before the game reports or accepts a tag. Returning false drops it.</summary>
        static bool TagPrefix(object[] __args)
        {
            try { return _me == null || _me.AllowTag(__args); } catch { return true; }          // never break the game over a check
        }
        bool AllowTag(object[] args)
        {
            var who = args.Where(a => a != null && _game.NetPlayerType.IsInstanceOfType(a)).ToArray(); if (who.Length == 0) return true; float now = Time.realtimeSinceStartup; double scale = Math.Max(1, _game.Player != null ? _game.Player.transform.lossyScale.x : 1);
            Trail target = TrailOf(who[0], out bool targetIsMe), tagger = who.Length > 1 ? TrailOf(who[1], out bool taggerIsMe) : null; bool local = who.Length == 1; if (local) tagger = _self; else { TrailOf(who[1], out taggerIsMe); if (taggerIsMe) { tagger = _self; local = true; } }
            if (targetIsMe) target = _self; if (ReferenceEquals(tagger, target)) return true;
            var v = TagRule.Judge(tagger, target, now, scale, local); if (v.Allow) return true;
            _tags++; Say(local ? "impossible-tag" : "impossible-tag-other", local ? (_tags >= 5 ? 0.7 : 0.4) : 0, local ? "A tag was dropped: nobody was within reach" : "Another player's impossible tag was dropped", N(v.Distance) + " m away, " + N(v.Limit) + " m allowed", 3f); return false;
        }
        Trail TrailOf(object net, out bool me)
        {
            me = false; foreach (var n in new[] { "IsLocal", "isLocal" }) { var p = net.GetType().GetProperty(n, All); if (p != null && p.PropertyType == typeof(bool)) { me = (bool)p.GetValue(net, null); break; } }
            foreach (var r in _rigs) if (r != null && r.gameObject.activeInHierarchy && Equals(_game.OwnerOf(r), net)) return _trails.TryGetValue(r, out var t) ? t : null; return null;
        }

        // ------------------------------------------------------------------------------------------------ other code in the game
        readonly HashSet<string> _seenCode = new HashSet<string>();
        void Slow()
        {
            if (_game.RigType != null) { _game.Rigs(_rigs); foreach (var k in _trails.Keys.Where(k => k == null).ToList()) _trails.Remove(k); foreach (var k in _points.Keys.Where(k => k == null).ToList()) _points.Remove(k); }
            if (!_tagSearched) { _tagSearched = true; FindTagMethods(); }
            foreach (var m in Harmony.GetAllPatchedMethods().ToList())
            {
                var info = Harmony.GetPatchInfo(m); if (info == null) continue;
                foreach (var owner in info.Owners) if (owner != "anarchy.guard" && _seenCode.Add("h:" + owner + m.Name)) Say("patch:" + owner, 0.75, "Another mod changes the game's code", owner + " patched " + m.DeclaringType?.Name + "." + m.Name, 1f);
                if (_tagMethods.Contains(m) && !info.Owners.Contains("anarchy.guard")) { _harmony.Patch(m, prefix: new HarmonyMethod(typeof(Plugin).GetMethod(nameof(TagPrefix), All))); Say("guard-unpatched", 0.8, "Something switched off the tag check; it is back on"); }
            }
            foreach (var p in BepInEx.Bootstrap.Chainloader.PluginInfos.Values) if (p.Metadata.GUID != "anarchy.guard" && _seenCode.Add("p:" + p.Metadata.GUID)) Say("plugin:" + p.Metadata.GUID, 0.75, "Another mod is loaded", p.Metadata.Name + " " + p.Metadata.Version, 1f);
        }
        void OnDestroy() { _link?.Send("E", "guard-destroyed", "0.6", "The in-game guard was removed while the game was running", ""); }
        void OnApplicationQuit() { _link?.Send("Q"); }
    }
}
