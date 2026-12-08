using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using Antmicro.Renode.Core;
using Antmicro.Renode.Logging;
using Antmicro.Renode.Peripherals.Bus;
using Antmicro.Renode.Peripherals.Timers;
using Antmicro.Renode.Peripherals.UART;

namespace Antmicro.Renode.Peripherals.PE5400
{
    public sealed class Pe5400Mcs51 : IUART, IDoubleWordPeripheral, IKnownSize, IDisposable
    {
        public Pe5400Mcs51(IMachine machine)
        {
            timer = new LimitTimer(machine.ClockSource, SlicesPerSecond, this, "mcs51",
                limit: 1, eventEnabled: true);
            timer.LimitReached += ClockSlice;
        }

        public event Action<byte> CharReceived;
        public uint BaudRate { get { return 115200; } }
        public Bits StopBits { get { return Bits.One; } }
        public Parity ParityBit { get { return Parity.None; } }
        public long Size { get { return 0x20; } }

        public void LoadImage(string path)
        {
            byte[] image = File.ReadAllBytes(path);
            IntPtr loaded = pe_create(image, image.Length);
            if (loaded == IntPtr.Zero)
            {
                throw new ArgumentException("Invalid MCS-51 image");
            }
            lock (sync)
            {
                pe_destroy(cpu);
                cpu = loaded;
                Reset();
            }
        }

        public void Reset()
        {
            lock (sync)
            {
                incoming.Clear();
                remainingCycles = 0;
                timer.Reset();
                if (cpu != IntPtr.Zero)
                {
                    pe_reset(cpu);
                    timer.Enabled = true;
                }
            }
        }

        public void Dispose()
        {
            lock (sync)
            {
                timer.LimitReached -= ClockSlice;
                pe_destroy(cpu);
                cpu = IntPtr.Zero;
            }
        }

        public void WriteChar(byte value)
        {
            lock (sync)
            {
                if (incoming.Count == MaxIncomingBytes)
                {
                    this.Log(LogLevel.Warning, "UART input queue full");
                    return;
                }
                incoming.Enqueue(value);
            }
        }

        public uint ReadDoubleWord(long offset)
        {
            lock (sync)
            {
                switch (offset)
                {
                    case 0: return (uint)pe_pc(LoadedCpu);
                    case 4: return (uint)pe_sfr(LoadedCpu, 0x81);
                    case 8: return (uint)pe_instructions(LoadedCpu);
                    case 12: return (uint)(pe_instructions(LoadedCpu) >> 32);
                    case 16: return (uint)pe_cycles(LoadedCpu);
                    case 20: return (uint)(pe_cycles(LoadedCpu) >> 32);
                    case 24: return (uint)pe_exception(LoadedCpu);
                    case 28: return pe_overruns(LoadedCpu);
                    default: return 0;
                }
            }
        }

        public void WriteDoubleWord(long offset, uint value)
        {
            this.Log(LogLevel.Warning, "Write to read-only diagnostics at 0x{0:X}", offset);
        }

        public string State()
        {
            lock (sync)
            {
                return string.Format(
                    "PC=0x{0:X4} SP=0x{1:X2} cycles={2} instructions={3} exception={4} uart_overruns={5}",
                    pe_pc(LoadedCpu), pe_sfr(LoadedCpu, 0x81), pe_cycles(LoadedCpu),
                    pe_instructions(LoadedCpu), pe_exception(LoadedCpu), pe_overruns(LoadedCpu));
            }
        }

        public ulong Hits(int address)
        {
            lock (sync)
            {
                return pe_hits(LoadedCpu, address);
            }
        }

        public int ReadXdata(int address)
        {
            lock (sync)
            {
                return pe_xdata(LoadedCpu, address);
            }
        }

        public int ReadSfr(int address)
        {
            if (address < 0x80 || address > 0xff)
            {
                throw new ArgumentOutOfRangeException(nameof(address));
            }
            lock (sync)
            {
                return pe_sfr(LoadedCpu, address);
            }
        }

        public byte[] ReadFramebuffer()
        {
            lock (sync)
            {
                var frame = new byte[1024];
                for (int index = 0; index < frame.Length; ++index)
                {
                    frame[index] = (byte)pe_xdata(LoadedCpu, 0x385f + index);
                }
                return frame;
            }
        }

        public void LoadFram(string path)
        {
            var bytes = File.ReadAllBytes(path);
            lock (sync)
            {
                if (pe_load_fram(LoadedCpu, bytes, bytes.Length) == 0)
                {
                    throw new IOException("The F-RAM image must be exactly 32768 bytes.");
                }
            }
        }

        public void SaveFram(string path)
        {
            var bytes = new byte[32768];
            lock (sync)
            {
                pe_copy_fram(LoadedCpu, bytes, bytes.Length);
            }

            string fullPath = Path.GetFullPath(path);
            string temporary = Path.Combine(Path.GetDirectoryName(fullPath), Path.GetRandomFileName());
            var file = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write);
            try
            {
                using (file)
                {
                    file.Write(bytes, 0, bytes.Length);
                    file.Flush(true);
                }
                if (File.Exists(fullPath))
                {
                    File.Replace(temporary, fullPath, null);
                }
                else
                {
                    File.Move(temporary, fullPath);
                }
            }
            finally
            {
                File.Delete(temporary);
            }
        }

        public void SetPortLevels(int port, int levels)
        {
            lock (sync)
            {
                if (pe_port(LoadedCpu, port, levels) == 0)
                {
                    throw new ArgumentOutOfRangeException("port/levels", "Use port 0-3 and levels 0-255");
                }
            }
        }

        public void Export(string file, int kind)
        {
            lock (sync)
            {
                if (pe_export(LoadedCpu, file, kind) == 0)
                {
                    throw new IOException("Cannot write trace: " + file);
                }
            }
        }

        public void SetKey(int row, int column, bool pressed)
        {
            lock (sync)
            {
                if (pe_key(LoadedCpu, row, column, pressed ? 1 : 0) == 0)
                {
                    throw new ArgumentOutOfRangeException("row/column", "Use row 0-3 and port B bit 4-7");
                }
            }
        }

        public void SetBoardProfile(int profile)
        {
            lock (sync)
            {
                if (pe_board_profile(LoadedCpu, profile) == 0)
                {
                    throw new ArgumentOutOfRangeException("profile", "Use 0-3");
                }
            }
        }

        public void SetAdcSample(int sample)
        {
            lock (sync)
            {
                if (pe_adc_sample(LoadedCpu, sample) == 0)
                {
                    throw new ArgumentOutOfRangeException("sample", "Use 0-65535");
                }
            }
        }

        public void SetBoardFaults(int faults)
        {
            lock (sync)
            {
                if (pe_board_fault(LoadedCpu, faults) == 0)
                {
                    throw new ArgumentOutOfRangeException("faults", "Use 0-15");
                }
            }
        }

        public int BoardValue(int field)
        {
            lock (sync)
            {
                return pe_board_value(LoadedCpu, field);
            }
        }

        public void StartBoardCapture()
        {
            lock (sync)
            {
                pe_capture_board(LoadedCpu);
            }
        }

        public void SaveBoardCapture(string path)
        {
            lock (sync)
            {
                if (pe_finish_board_capture(LoadedCpu) >= 8192)
                {
                    throw new IOException("Board capture buffer is full");
                }
                if (pe_export(LoadedCpu, path, 2) == 0)
                {
                    throw new IOException("Cannot write board capture: " + path);
                }
            }
        }

        private void ClockSlice()
        {
            lock (sync)
            {
                if (cpu == IntPtr.Zero)
                {
                    return;
                }
                remainingCycles += MachineCyclesPerSecond;
                int cycles = remainingCycles / SlicesPerSecond;
                remainingCycles %= SlicesPerSecond;
                while (cycles > 0)
                {
                    // Check the receive queue at sub-frame intervals when data is pending.
                    if (incoming.Count > 0 && pe_rx(cpu, incoming.Peek()) != 0)
                    {
                        incoming.Dequeue();
                    }
                    int count = incoming.Count > 0 ? Math.Min(32, cycles) : cycles;
                    if (pe_run(cpu, count) != 0)
                    {
                        this.Log(LogLevel.Error, "MCS51 execution stopped at 0x{0:X4}, code {1}",
                            pe_error_pc(cpu), pe_exception(cpu));
                        timer.Enabled = false;
                        break;
                    }
                    cycles -= count;
                }
                for (int value = pe_tx(cpu); value >= 0; value = pe_tx(cpu))
                {
                    var handler = CharReceived;
                    if (handler != null)
                    {
                        handler((byte)value);
                    }
                }
            }
        }

        private IntPtr LoadedCpu
        {
            get
            {
                if (cpu == IntPtr.Zero)
                {
                    throw new InvalidOperationException("LoadImage must be called first");
                }
                return cpu;
            }
        }

        private readonly LimitTimer timer;
        private readonly object sync = new object();
        private readonly Queue<byte> incoming = new Queue<byte>();
        private IntPtr cpu;
        private int remainingCycles;
        private const int MachineCyclesPerSecond = 1843200;
        private const int SlicesPerSecond = 1000;
        private const int MaxIncomingBytes = 4096;
        private const string Library = "pe5400_mcs51";

        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern IntPtr pe_create(byte[] image, int size);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern void pe_destroy(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern void pe_reset(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_run(IntPtr state, int cycles);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_pc(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_error_pc(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_exception(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_sfr(IntPtr state, int address);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_xdata(IntPtr state, int address);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_copy_fram(IntPtr state, [Out] byte[] data, int size);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_load_fram(IntPtr state, byte[] data, int size);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern ulong pe_cycles(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern ulong pe_instructions(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern uint pe_overruns(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern ulong pe_hits(IntPtr state, int address);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_rx(IntPtr state, int value);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_tx(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_port(IntPtr state, int port, int levels);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_key(IntPtr state, int row, int column, int pressed);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_board_profile(IntPtr state, int profile);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_adc_sample(IntPtr state, int sample);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_board_fault(IntPtr state, int faults);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_board_value(IntPtr state, int field);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern void pe_capture_board(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)]
        private static extern int pe_finish_board_capture(IntPtr state);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int pe_export(IntPtr state, string path, int kind);
    }
}
