# 🖥️ MicroKernel Simulation

A minimal **microkernel simulation in C**, built for educational purposes.  
Demonstrates core OS concepts like **process management, scheduling, memory allocation, and system calls** — but runs entirely in **user space**.

> ⚡ This is **not a real OS kernel**. It’s a learning project that simulates how a microkernel might behave.

---

## 📌 Features
- Cross-platform: Windows (Visual Studio / MinGW) and POSIX (Linux/macOS).
- Process management with up to `32` processes.
- Priority-based round-robin scheduler.
- Memory subsystem: `128` blocks × 1 KB each.
- System calls:
  - `PRINT`
  - `ALLOCATE_MEMORY`
  - `FREE_MEMORY`
  - `CREATE_PROCESS`
  - `EXIT`
  - `SLEEP`
- Kernel statistics: uptime, memory usage, active processes.

---

## 🛠️ Build & Run

### Windows (MinGW / GCC)
```bash
gcc microkernel.c -o microkernel.exe
./microkernel.exe
````

### Linux / macOS

```bash
gcc microkernel.c -o microkernel
./microkernel
```

### Visual Studio

* Create new C project.
* Add `microkernel.c`.
* Build & run.

---

## 🚀 Demo Output

```
MicroKernel Simulation for Windows
=== MicroKernel Simulation Starting ===
[MEMORY] Initialized 128 blocks (128 KB total)
[PROCESS] Process management initialized
[SYSCALL] System call interface initialized
[KERNEL] All subsystems initialized
[KERNEL] Available memory: 128 KB
[KERNEL] Maximum processes: 32

=== Creating Demo Processes ===
[PROCESS] Created process 'init' with PID 1 (Priority: 0)
[PROCESS] Created process 'shell' with PID 2 (Priority: 1)
[PROCESS] Created process 'background_task' with PID 3 (Priority: 2)
...
```

---

## 📄 License

MIT — see [LICENSE](./LICENSE).
