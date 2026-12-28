using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using Microsoft.Win32.SafeHandles;

namespace Anarchy.Guard
{
    /// <summary>Sends one line at a time to Anarchy Checker over a named pipe, from its own thread so the game never waits.</summary>
    public sealed class Link
    {
        [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr CreateFileW(string name, uint access, uint share, IntPtr sa, uint disposition, uint flags, IntPtr template);
        [DllImport("kernel32", SetLastError = true)]
        static extern bool WriteFile(IntPtr h, byte[] b, int n, out int written, IntPtr o);
        [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);

        [DllImport("kernel32")] static extern bool QueryPerformanceCounter(out long v);
        [DllImport("kernel32")] static extern bool QueryPerformanceFrequency(out long v);
        static long _hz;
        /// <summary>The PC's own clock, the same one Anarchy Checker reads.</summary>
        public static double Clock { get { if (_hz == 0) QueryPerformanceFrequency(out _hz); QueryPerformanceCounter(out long c); return (double)c / _hz; } }

        readonly Queue<string> _q = new Queue<string>(); readonly string _hello; volatile bool _run = true;
        public volatile bool Connected;
        public Link(string hello) { _hello = hello; new Thread(Loop) { IsBackground = true, Name = "Anarchy link" }.Start(); }
        public static string Clean(string s) => (s ?? "").Replace('\t', ' ').Replace('\n', ' ').Replace('\r', ' ');
        public void Send(params string[] parts)
        {
            for (int i = 0; i < parts.Length; i++) parts[i] = Clean(parts[i]);
            lock (_q) { if (_q.Count > 400) _q.Dequeue(); _q.Enqueue(string.Join("\t", parts)); Monitor.Pulse(_q); }
        }
        public void Stop() { _run = false; lock (_q) Monitor.Pulse(_q); }
        void Loop()
        {
            while (_run)
            {
                IntPtr h = CreateFileW(@"\\.\pipe\AnarchyGuard", 0x40000000, 0, IntPtr.Zero, 3, 0x00100000 /* identify only */, IntPtr.Zero);
                if (h == new IntPtr(-1)) { Thread.Sleep(1000); continue; }
                try
                {
                    Connected = true; if (!Write(h, _hello)) continue;
                    while (_run)
                    {
                        string line; lock (_q) { while (_q.Count == 0 && _run) Monitor.Wait(_q, 500); if (!_run) break; if (_q.Count == 0) continue; line = _q.Dequeue(); }
                        if (!Write(h, line)) break;
                    }
                }
                finally { Connected = false; CloseHandle(h); }
            }
        }
        static bool Write(IntPtr h, string s) { var b = Encoding.UTF8.GetBytes(s + "\n"); return WriteFile(h, b, b.Length, out int n, IntPtr.Zero) && n == b.Length; }
    }
}
