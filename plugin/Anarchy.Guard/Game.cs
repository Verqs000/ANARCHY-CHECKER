using System;
using System.Collections.Generic;
using System.Linq;
using System.Linq.Expressions;
using System.Reflection;
using UnityEngine;

namespace Anarchy.Guard
{
    /// <summary>
    /// Everything the guard knows about Gorilla Tag's own code, looked up by name when the game starts. A name a future update
    /// removes switches off only the check that needs it, and Anarchy Checker shows which one.
    /// </summary>
    public sealed class Game
    {
        const BindingFlags All = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
        public readonly List<string> Missing = new List<string>();
        public Type PlayerType, RigType, NetPlayerType, ManagerType;
        public Component Player;
        FieldInfo _left, _right, _headCollider; FieldInfo _hController, _hFollower; readonly List<Func<object, bool>> _excuses = new List<Func<object, bool>>();
        MethodInfo _touching; FieldInfo _touchHand; readonly FieldInfo[] _touchBody = new FieldInfo[2]; FieldInfo _palm;
        FieldInfo _boostUntil; PropertyInfo _body; MethodInfo _speed; PropertyInfo _velocity;
        float _nextFind;

        public static Type FindType(params string[] names)
        {
            foreach (var a in AppDomain.CurrentDomain.GetAssemblies())
                foreach (var n in names) { try { var t = a.GetType(n, false); if (t != null) return t; } catch { } }
            return null;
        }
        T Need<T>(T value, string what) where T : class { if (value == null) Missing.Add(what); return value; }

        public bool Bind()
        {
            if (PlayerType != null) return true;
            PlayerType = FindType("GorillaLocomotion.GTPlayer", "GorillaLocomotion.Player"); if (PlayerType == null) return false;
            Missing.Clear();
            _left = Need(PlayerType.GetField("leftHand", All), "leftHand"); _right = Need(PlayerType.GetField("rightHand", All), "rightHand"); _headCollider = Need(PlayerType.GetField("headCollider", All), "headCollider");
            if (_left != null) { _hController = Need(_left.FieldType.GetField("controllerTransform", All), "controllerTransform"); _hFollower = _left.FieldType.GetField("handFollower", All); }
            _touching = PlayerType.GetMethod("IsHandTouching", All, null, new[] { typeof(bool) }, null); if (_touching != null && _touching.ReturnType != typeof(bool)) _touching = null;
            FieldInfo Flag(Type t, params string[] names) { foreach (var n in names) { var f = t.GetField(n, All); if (f != null && f.FieldType == typeof(bool)) return f; } return null; }
            if (_left != null) { _touchHand = Flag(_left.FieldType, "isColliding", "wasColliding"); _palm = _left.FieldType.GetField("handOffset", All); if (_palm != null && _palm.FieldType != typeof(Vector3)) _palm = null; }
            _touchBody[0] = Flag(PlayerType, "wasLeftHandTouching", "wasLeftHandColliding"); _touchBody[1] = Flag(PlayerType, "wasRightHandTouching", "wasRightHandColliding"); if (!TouchKnown) Missing.Add("hand contact");
            _body = PlayerType.GetProperty("playerRigidBody", All); _boostUntil = PlayerType.GetField("boostEnabledUntilTimestamp", All);
            foreach (var n in new[] { "anyHandIsSliding", "headInWater", "bodyInWater", "isClimbing", "isHandHoldMoving", "isClimbableMoving", "teleportToTrain", "disableMovement", "inOverlay" }) { var f = PlayerType.GetField(n, All); if (f != null && f.FieldType == typeof(bool)) _excuses.Add(o => (bool)f.GetValue(o)); }
            foreach (var n in new[] { "IsBodySliding", "enableHoverMode", "InWater" }) { var p = PlayerType.GetProperty(n, All); if (p != null && p.PropertyType == typeof(bool) && p.CanRead) _excuses.Add(o => (bool)p.GetValue(o, null)); }
            if (_excuses.Count < 4) Missing.Add("movement states");
            RigType = Need(FindType("VRRig"), "VRRig"); NetPlayerType = Need(FindType("NetPlayer"), "NetPlayer"); ManagerType = Need(FindType("GorillaGameManager"), "GorillaGameManager");
            _speed = ManagerType?.GetMethod("LocalPlayerSpeed", All, null, Type.EmptyTypes, null);
            _velocity = typeof(Rigidbody).GetProperty("linearVelocity") ?? typeof(Rigidbody).GetProperty("velocity");
            return true;
        }
        public static UnityEngine.Object Any(Type t)
        {
            foreach (var o in Resources.FindObjectsOfTypeAll(t)) if (o is Component c && c != null && c.gameObject.scene.IsValid()) return o;
            return null;
        }
        public bool Ready()
        {
            if (Player != null) return true; if (Time.realtimeSinceStartup < _nextFind) return false; _nextFind = Time.realtimeSinceStartup + 1f;
            if (!Bind()) return false; Player = (Instance(PlayerType) ?? Any(PlayerType)) as Component; return Player != null;
        }
        public Rigidbody Body => (_body?.GetValue(Player, null) as Rigidbody) ?? Player.GetComponent<Rigidbody>();
        public Vector3 Velocity(Rigidbody b) => (Vector3)_velocity.GetValue(b, null);
        public void SetVelocity(Rigidbody b, Vector3 v) => _velocity.SetValue(b, v, null);
        public Transform Head => (_headCollider?.GetValue(Player) as Component)?.transform;
        object Hand(int i) => (i == 0 ? _left : _right)?.GetValue(Player);
        public Transform Controller(int i) => Hand(i) is object h ? _hController?.GetValue(h) as Transform : null;
        /// <summary>The game can say whether a hand holds on to something. Without that the forecast is off and the coarser check remains.</summary>
        public bool TouchKnown => _touching != null || _touchHand != null || (_touchBody[0] != null && _touchBody[1] != null);
        public bool Touching(int i)
        {
            try { if (_touching != null) return (bool)_touching.Invoke(Player, new object[] { i == 0 }); if (_touchHand != null) return Hand(i) is object h && (bool)_touchHand.GetValue(h); return _touchBody[i] != null && (bool)_touchBody[i].GetValue(Player); } catch { return false; }
        }
        /// <summary>The point of the hand that touches things, in the world.</summary>
        public Vector3 Palm(int i, Transform c) { try { if (_palm != null && Hand(i) is object h) return c.position + c.rotation * (Vector3)_palm.GetValue(h); } catch { } return c.position; }
        public Transform Follower(int i) => Hand(i) is object h ? _hFollower?.GetValue(h) as Transform : null;
        public bool Excused { get { foreach (var e in _excuses) { try { if (e(Player)) return true; } catch { } } return _boostUntil != null && _boostUntil.GetValue(Player) is float f && f > Time.time; } }

        /// <summary>The jump speed and multiplier the current game mode asks for, from the game itself.</summary>
        public float[] ModeSpeed()
        {
            try { if (_speed == null) return null; object m = null; if (!_speed.IsStatic) { m = Instance(ManagerType); if (m == null) return null; } return _speed.Invoke(m, null) as float[]; } catch { return null; }
        }
        public static object Instance(Type t)
        {
            foreach (var n in new[] { "instance", "Instance", "_instance", "activeManager" }) { try { var v = t.GetProperty(n, All | BindingFlags.FlattenHierarchy)?.GetValue(null, null) ?? t.GetField(n, All | BindingFlags.FlattenHierarchy)?.GetValue(null); if (v != null && !(v is UnityEngine.Object u && u == null)) return v; } catch { } }
            return null;
        }

        // ---- other players ----
        FieldInfo _rigList; bool _rigSearched; Type _parent;
        /// <summary>The players in the room, from the game's own list. Searching every object costs a frame, so that is only the fallback.</summary>
        public void Rigs(List<Component> into)
        {
            into.Clear(); if (RigType == null) return;
            if (!_rigSearched) { _rigSearched = true; _parent = FindType("GorillaParent"); _rigList = _parent?.GetField("vrrigs", All); }
            if (_rigList != null && Instance(_parent) is object p && _rigList.GetValue(p) is System.Collections.IEnumerable l) { foreach (var o in l) if (o is Component c && c != null) into.Add(c); if (into.Count > 0) return; }
            foreach (var o in UnityEngine.Object.FindObjectsOfType(RigType)) if (o is Component c && c != null) into.Add(c);
        }
        readonly Dictionary<Type, Func<object, object>> _owner = new Dictionary<Type, Func<object, object>>();
        public object OwnerOf(Component rig)
        {
            if (rig == null || NetPlayerType == null) return null;
            if (!_owner.TryGetValue(rig.GetType(), out var get))
            {
                foreach (var n in new[] { "Creator", "creator", "OwningNetPlayer", "owningNetPlayer" }) { var p = rig.GetType().GetProperty(n, All); if (p != null && NetPlayerType.IsAssignableFrom(p.PropertyType)) { get = o => p.GetValue(o, null); break; } var f = rig.GetType().GetField(n, All); if (f != null && NetPlayerType.IsAssignableFrom(f.FieldType)) { get = o => f.GetValue(o); break; } }
                _owner[rig.GetType()] = get; if (get == null && !Missing.Contains("VRRig owner")) Missing.Add("VRRig owner");
            }
            try { return get?.Invoke(rig); } catch { return null; }
        }
        /// <summary>Address of a float field in game memory, from the runtime itself, so Anarchy Checker can watch it from outside.</summary>
        public static long AddressOf(object instance, params FieldInfo[] chain)
        {
            var dm = new System.Reflection.Emit.DynamicMethod("anarchy_addr", typeof(IntPtr), new[] { typeof(object) }, typeof(Game).Module, true); var il = dm.GetILGenerator();
            il.Emit(System.Reflection.Emit.OpCodes.Ldarg_0); il.Emit(System.Reflection.Emit.OpCodes.Castclass, chain[0].DeclaringType);
            for (int i = 0; i < chain.Length - 1; i++) il.Emit(chain[i].FieldType.IsValueType ? System.Reflection.Emit.OpCodes.Ldflda : System.Reflection.Emit.OpCodes.Ldfld, chain[i]);
            il.Emit(System.Reflection.Emit.OpCodes.Ldflda, chain[chain.Length - 1]); il.Emit(System.Reflection.Emit.OpCodes.Conv_U); il.Emit(System.Reflection.Emit.OpCodes.Ret);
            return ((Func<object, IntPtr>)dm.CreateDelegate(typeof(Func<object, IntPtr>)))(instance).ToInt64();
        }
    }
}
