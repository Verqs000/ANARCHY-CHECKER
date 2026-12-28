using System;
using System.Collections.Generic;

namespace Anarchy.Guard
{
    // Every decision the guard makes, on plain numbers: no Unity types, so each rule is unit-tested outside the game.

    public struct Vec
    {
        public double X, Y, Z;
        public Vec(double x, double y, double z) { X = x; Y = y; Z = z; }
        public static Vec operator +(Vec a, Vec b) => new Vec(a.X + b.X, a.Y + b.Y, a.Z + b.Z);
        public static Vec operator -(Vec a, Vec b) => new Vec(a.X - b.X, a.Y - b.Y, a.Z - b.Z);
        public static Vec operator *(Vec a, double k) => new Vec(a.X * k, a.Y * k, a.Z * k);
        public double Dot(Vec o) => X * o.X + Y * o.Y + Z * o.Z;
        public double Length => Math.Sqrt(X * X + Y * Y + Z * Z);
        public double Flat => Math.Sqrt(X * X + Z * Z);
        public Vec Level => new Vec(X, 0, Z);
        public bool Finite => !(double.IsNaN(X + Y + Z) || double.IsInfinity(X + Y + Z));
    }

    /// <summary>The numbers in one place. They are built in; there is no config file.</summary>
    public static class Rules
    {
        // Anti-PSA: room to lean and step before the play space is held still.
        public const double LeashRadius = 0.55, AnchorSpeed = 0.20, RecentreStep = 0.8;
        // Movement: how much of a step may be unexplained in one frame, and the running total before it is undone.
        public const double FrameSlack = 0.025, BucketLimit = 0.08, BucketDrain = 0.12, TeleportStep = 3.0;
        // Ceilings the game itself uses in its fastest mode. The live value from the game's own speed method wins when higher.
        public const double MaxJumpSpeed = 8.5, MaxJumpMultiplier = 1.3, BurstOverCap = 1.5;
        // Forecast: where the body must be, from its speed and the hands that hold on. What is ahead of that may add up to
        // ForecastSlack; ForecastDrain of it is forgiven each second, so rounding never builds up and a steady cheat does.
        public const double ForecastSlack = 0.10, ForecastSlackTouch = 0.12, ForecastDrain = 0.15, ForecastLag = 0.02, ForecastCredit = 0.06;
        // A push gives the body the speed of the hand times the game's multiplier. In a recorded scrim (15,500 pushes, 8 players)
        // 99 of 100 stayed below that. Only clearly more, again and again and in different places, is slowed down.
        public const double LaunchMargin = 1.5, LaunchSpot = 3.0, LaunchMemory = 60; public const int LaunchFree = 2;
        // Tags. A touching hand is well under a metre from the middle of the other player; the rest is room for lag.
        // Checked against 37 player tags in a recorded 41-minute scrim: none is refused, the closest has 0.4 m to spare.
        // Corrections in ten minutes before they count as strong evidence. The busiest player in that scrim needed about 30.
        public const int ManyMoves = 60; public const double ManyMovesSeconds = 600;
        public const double TagReach = 2.0, TagReachRemote = 3.5, TagLagSeconds = 0.15, TagLagMax = 2.0, TagHistory = 0.50;
    }

    /// <summary>
    /// Keeps the player from moving through the map by walking, dragging or offsetting the play space. The head may move
    /// freely inside a leash; the leash follows slowly, so really changing position in the room still works. What goes
    /// beyond it is returned as the distance the in-game body has to be moved back.
    /// </summary>
    public sealed class PlayspaceLeash
    {
        Vec _anchor, _last; bool _have; readonly Queue<double> _jumps = new Queue<double>();
        public double TotalUndone { get; private set; }

        /// <param name="head">Headset position inside the play space (not the world), in real metres.</param>
        public Vec Step(double time, double dt, Vec head)
        {
            head = head.Level;
            if (!head.Finite) return default;
            if (!_have) { _have = true; _anchor = _last = head; return default; }
            Vec step = head - _last; _last = head;
            if (step.Length > Rules.RecentreStep)
            {
                while (_jumps.Count > 0 && time - _jumps.Peek() > 60) _jumps.Dequeue();
                _jumps.Enqueue(time); _anchor = head;
                // One jump is a recentre or the headset waking up. Jumping again and again is movement.
                if (_jumps.Count < 3) return default;
                TotalUndone += step.Length; return step;
            }
            Vec away = head - _anchor; double d = away.Length;
            if (d > 1e-6) _anchor += away * Math.Min(1, Rules.AnchorSpeed * dt / d);
            away = head - _anchor; d = away.Length;
            if (d <= Rules.LeashRadius) return default;
            Vec over = away * ((d - Rules.LeashRadius) / d);
            _anchor += over; TotalUndone += over.Length; return over;
        }
        public void Reset() { _have = false; }
    }

    public struct MoveInput
    {
        public double Time, Dt, Scale;
        public Vec Body, Velocity;          // world position and rigidbody velocity
        public double HandTravel;           // the larger distance a hand moved relative to the body this frame
        public double HeadTravel;           // how far the head moved in the play space this frame
        public bool Excused;                // sliding, water, climbing, boosted, on something that moves, hoverboard ...
        public double SpeedCap;             // the game's own jump speed x multiplier right now
        public bool TouchKnown, TouchLeft, TouchRight;   // whether the game says a hand holds on to something
        public Vec LeftStep, RightStep;     // how each controller moved relative to the body this frame, in world directions
        public double Multiplier;           // the game's jump multiplier, 0 = unknown
    }
    public struct MoveResult { public Vec Undo; public bool ClampVelocity; public Vec Velocity; public bool Teleport; public string Why; public double Ahead; }

    /// <summary>
    /// A body moves because of its velocity, or because a hand pushes it, or because the head moved. Pull mods, speed and fly
    /// cheats add distance on top of that. The part nothing explains is returned so it can be undone.
    /// </summary>
    public sealed class MovementBudget
    {
        Vec _body, _velocity; bool _have; double _bucket, _excusedUntil;
        public double Bucket => _bucket;
        public MoveResult Step(MoveInput m)
        {
            var r = new MoveResult { Velocity = m.Velocity };
            if (!m.Body.Finite || !m.Velocity.Finite) { _have = false; return r; }
            if (!_have || m.Dt <= 0 || m.Dt > 0.25) { _have = true; Keep(m.Body, m.Velocity); _bucket = 0; return r; }
            if (m.Excused) _excusedUntil = m.Time + 0.5;
            double scale = Math.Max(0.1, m.Scale); Vec step = m.Body - _body; double moved = step.Length;
            if (moved > Rules.TeleportStep * Math.Max(1, scale)) { r.Teleport = true; _bucket = 0; Keep(m.Body, m.Velocity); return r; }
            if (m.Time < _excusedUntil) { _bucket = 0; Keep(m.Body, m.Velocity); return r; }

            // Speed that appears from nowhere: more than any push could have given.
            double cap = Math.Max(1, m.SpeedCap) * Math.Max(1, scale), before = _velocity.Flat, now = m.Velocity.Flat;
            if (now > cap * Rules.BurstOverCap && now - before > cap * 0.5)
            {
                double keep = Math.Max(before, cap) / now; r.ClampVelocity = true; r.Velocity = new Vec(m.Velocity.X * keep, m.Velocity.Y, m.Velocity.Z * keep); r.Why = "speed boost";
            }
            double speed = Math.Max(_velocity.Length, r.Velocity.Length);
            double explained = speed * m.Dt * 1.15 + m.HandTravel * scale * 1.25 + m.HeadTravel * scale * 1.1 + Rules.FrameSlack * scale;
            double extra = Math.Max(0, moved - explained);
            _bucket = Math.Max(0, _bucket + extra - Rules.BucketDrain * scale * m.Dt);
            if (extra > 0 && _bucket > Rules.BucketLimit * scale)
            {
                r.Undo = step * (extra / moved); r.Why = r.Why ?? "pull or push without a hand";
                _bucket = Rules.BucketLimit * scale;                           // stays armed while the cheat keeps going
            }
            Keep(m.Body - r.Undo, r.Velocity); return r;
        }
        void Keep(Vec b, Vec v) { _body = b; _velocity = v; }
        public void Reset() { _have = false; _bucket = 0; }
    }

    /// <summary>
    /// Predicts each step of the body and compares. In the air only its own speed can move it, so even a centimetre a frame
    /// shows up. While a hand holds on, the body goes exactly as far as that hand pulls it, and in that direction.
    /// </summary>
    public sealed class Forecast
    {
        Vec _body, _velocity; bool _have; double _ahead, _quiet, _recent, _blind, _seenTouch = double.NegativeInfinity, _lastTouch = double.NegativeInfinity;
        public double Ahead => _ahead;
        /// <summary>True once the game reported "no contact" while the body clearly followed a hand. Then this check stands down.</summary>
        public bool Blind { get; private set; }
        /// <returns>How much of this step has to be taken back.</returns>
        public Vec Step(MoveInput m)
        {
            Vec none = default; if (!m.Body.Finite || !m.Velocity.Finite || !m.LeftStep.Finite || !m.RightStep.Finite) { _have = false; return none; }
            if (m.TouchLeft || m.TouchRight) _seenTouch = _lastTouch = m.Time; if (m.Excused) _quiet = m.Time + 0.5;
            if (!_have || m.Dt <= 0 || m.Dt > 0.1) { _have = true; _ahead = 0; _recent = m.Velocity.Length; Keep(m.Body, m.Velocity); return none; }
            Vec step = m.Body - _body; double moved = step.Length, scale = Math.Max(0.1, m.Scale), speed = Math.Max(_velocity.Length, m.Velocity.Length);
            _recent = Math.Max(speed, _recent - 4 * m.Dt);           // a landing does not wipe out the rounding of the flight before it
            // The game's word about contact is used only while it proves to be alive.
            if (Blind || !m.TouchKnown || m.Time - _seenTouch > 30 || m.Time < _quiet || moved > Rules.TeleportStep * Math.Max(1, scale)) { _ahead = 0; Keep(m.Body, m.Velocity); return none; }
            bool touch = m.Time - _lastTouch < 0.05; double can = 0;
            if (moved > 1e-6)
            {
                Vec way = step * (1 / moved); can = Math.Max(_velocity.Dot(way), m.Velocity.Dot(way)) * m.Dt;
                if (touch)
                {
                    double l = -m.LeftStep.Dot(way), r = -m.RightStep.Dot(way); double hand = Math.Max(l, r) * 1.08;      // both hands: the game takes the middle, never more than the larger
                    can = Math.Max(can, Math.Max(hand, 0) + 0.002 * scale);
                }
                can = Math.Max(can, 0) + m.HeadTravel * scale * 0.1;
                if (!touch && moved - can > 0.01 * scale && ((step + m.LeftStep).Length < 0.25 * moved || (step + m.RightStep).Length < 0.25 * moved)) { if (++_blind > 40) { Blind = true; _ahead = 0; Keep(m.Body, m.Velocity); return none; } } else _blind = Math.Max(0, _blind - 0.02);
            }
            else can = touch ? 0 : speed * m.Dt;                    // physics runs on its own beat: no step now means two in a later frame
            double change = moved - can; if (touch) change = Math.Max(change, -0.5 * scale * m.Dt);       // a hand that slips must not refill the allowance
            _ahead = Math.Max(-Rules.ForecastCredit * scale - _recent * 0.012, _ahead + change - Rules.ForecastDrain * scale * m.Dt);
            double limit = (touch ? Rules.ForecastSlackTouch : Rules.ForecastSlack) * scale + _recent * Rules.ForecastLag; Vec undo = none;
            if (_ahead > limit && moved > 1e-6) { double back = Math.Min(moved, _ahead - limit); undo = step * (back / moved); _ahead -= back; }
            Keep(m.Body - undo, m.Velocity); return undo;
        }
        /// <summary>Tells the forecast that the guard itself moved or slowed the body after <see cref="Step"/>.</summary>
        public void Moved(Vec by) { _body += by; }
        public void Slowed(Vec v) { _velocity = v; }
        void Keep(Vec b, Vec v) { _body = b; _velocity = v; }
        public void Reset() { _have = false; _ahead = _blind = 0; Blind = false; }
    }

    /// <summary>
    /// Compares the speed after a push with the hand that pushed. A place in the map that throws players does it in one spot; a
    /// speed boost does it wherever the player goes, so only the latter is slowed down.
    /// </summary>
    public sealed class LaunchRule
    {
        struct H { public double T, V, B; } readonly Queue<H> _h = new Queue<H>(); readonly List<KeyValuePair<double, Vec>> _spots = new List<KeyValuePair<double, Vec>>(); double _quiet, _last, _fair; bool _have;
        public int Count { get; private set; }
        /// <param name="hand">Speed of the faster controller relative to the body.</param>
        /// <returns>True when the speed has to be lowered to <paramref name="want"/>.</returns>
        public bool Step(MoveInput m, double hand, out Vec want)
        {
            want = m.Velocity; double now = m.Velocity.Flat; if (double.IsNaN(now) || double.IsInfinity(now) || double.IsNaN(hand)) return false; if (m.Excused) _quiet = m.Time + 0.5; bool was = _have; double before = _last, fair = _fair; _have = true; _last = now;
            _fair = !was || m.Time < _quiet || now <= fair ? now : now - before < 0.5 ? fair + Math.Max(0, now - before) : now;      // speed that was earned; a boost does not earn the next one
            double push = hand, had = 0; while (_h.Count > 0 && m.Time - _h.Peek().T > 0.35) _h.Dequeue(); foreach (var x in _h) { push = Math.Max(push, x.V); had = Math.Max(had, x.B); } bool full = _h.Count >= 6; _h.Enqueue(new H { T = m.Time, V = hand, B = _fair });
            if (!was || !full || m.Time < _quiet || now - before < 0.5) return false;
            double scale = Math.Max(1, m.Scale), most = Math.Max(had, Math.Max(push * scale, 0) * Math.Max(1.1, Math.Min(m.Multiplier, 2)) * 1.1) + Rules.LaunchMargin * scale; if (now <= most) return false; double earned = most - Rules.LaunchMargin * scale; _fair = earned; Amend(earned);
            _spots.RemoveAll(s => m.Time - s.Key > Rules.LaunchMemory); bool here = false; foreach (var s in _spots) here |= (s.Value - m.Body).Length < Rules.LaunchSpot * scale; if (!here) _spots.Add(new KeyValuePair<double, Vec>(m.Time, m.Body)); Count++;
            if (here || _spots.Count <= Rules.LaunchFree) return false;
            double k = earned / now; want = new Vec(m.Velocity.X * k, m.Velocity.Y, m.Velocity.Z * k); _last = want.Flat; return true;
        }
        void Amend(double fair) { int n = _h.Count; for (int i = 0; i < n; i++) { var x = _h.Dequeue(); if (i == n - 1) x.B = fair; _h.Enqueue(x); } }
        public void Reset() { _h.Clear(); _have = false; }
    }

    public enum LockKind { Fixed, Ceiling }

    /// <summary>Remembers what a value was when the game set it up and says what it must be put back to.</summary>
    public sealed class ValueLock
    {
        sealed class Entry { public LockKind Kind; public double Good, Limit; public int Reverts; }
        readonly Dictionary<string, Entry> _all = new Dictionary<string, Entry>();
        public int Reverted { get; private set; }
        public void Fix(string name, double value) { if (!_all.ContainsKey(name)) _all[name] = new Entry { Kind = LockKind.Fixed, Good = value }; }
        public void Cap(string name, double limit)
        {
            if (!_all.TryGetValue(name, out var e)) _all[name] = e = new Entry { Kind = LockKind.Ceiling };
            e.Limit = limit;
        }
        /// <returns>True when the value has to be written back as <paramref name="want"/>.</returns>
        public bool Check(string name, double now, out double want)
        {
            want = now;
            if (!_all.TryGetValue(name, out var e)) return false;
            bool bad = double.IsNaN(now) || double.IsInfinity(now);
            if (e.Kind == LockKind.Fixed) { if (!bad && Math.Abs(now - e.Good) <= Math.Max(1e-4, Math.Abs(e.Good) * 1e-3)) return false; want = e.Good; }
            else { if (!bad && now <= e.Limit * 1.001) return false; want = e.Limit; }
            e.Reverts++; Reverted++; return true;
        }
        public int RevertsOf(string name) => _all.TryGetValue(name, out var e) ? e.Reverts : 0;
        public bool Known(string name) => _all.ContainsKey(name);
        public void Clear() => _all.Clear();
    }

    /// <summary>Where a player's hands, head and body were over the last moments, so lag cannot turn a real tag into a bad one.</summary>
    public sealed class Trail
    {
        struct P { public double T; public Vec[] V; }
        readonly LinkedList<P> _p = new LinkedList<P>();
        public void Add(double t, params Vec[] points)
        {
            _p.AddLast(new P { T = t, V = points });
            while (_p.Count > 0 && t - _p.First.Value.T > 1.0) _p.RemoveFirst();
        }
        public int Count => _p.Count;
        public double Speed
        {
            get
            {
                if (_p.Count < 2) return 0; var a = _p.First.Value; var b = _p.Last.Value; double dt = b.T - a.T;
                return dt < 0.05 ? 0 : (b.V[0] - a.V[0]).Length / dt;
            }
        }
        /// <summary>Closest that any point of this trail came to any point of the other one within the last moments.</summary>
        public double Closest(Trail other, double now, double window)
        {
            double best = double.MaxValue;
            foreach (var a in _p) if (now - a.T <= window) foreach (var b in other._p) if (now - b.T <= window)
                        foreach (var u in a.V) foreach (var v in b.V) best = Math.Min(best, (u - v).Length);
            return best;
        }
    }

    public struct TagVerdict { public bool Allow; public double Distance, Limit; }

    /// <summary>
    /// Refuses only tags that cannot have happened: nobody's hand, head or body was anywhere near the other player, even
    /// after allowing for both players' speed and the connection. Anything uncertain is let through.
    /// </summary>
    public static class TagRule
    {
        public static TagVerdict Judge(Trail tagger, Trail target, double now, double scale, bool local)
        {
            if (tagger == null || target == null || tagger.Count < 3 || target.Count < 3) return new TagVerdict { Allow = true, Distance = -1 };
            double lag = Math.Min(Rules.TagLagMax, (tagger.Speed + target.Speed) * (local ? Rules.TagLagSeconds : Rules.TagLagSeconds * 2));
            double limit = (local ? Rules.TagReach : Rules.TagReachRemote) * Math.Max(1, scale) + lag;
            double d = tagger.Closest(target, now, Rules.TagHistory);
            return new TagVerdict { Allow = !(d > limit) || d == double.MaxValue, Distance = d, Limit = limit };
        }
    }
}
