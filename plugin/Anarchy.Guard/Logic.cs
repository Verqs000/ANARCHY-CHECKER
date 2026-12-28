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
    }
    public struct MoveResult { public Vec Undo; public bool ClampVelocity; public Vec Velocity; public bool Teleport; public string Why; }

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
