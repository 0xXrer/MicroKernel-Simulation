/*
 * MicroKernel Simulation - Windows Compatible Version
 * A minimalistic kernel simulation demonstrating core OS concepts
 * Author: Xrer
 * License: MIT
 * Platform: Windows (Visual Studio / MinGW compatible)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include <stdbool.h>

// Windows compatibility layer
#ifdef _WIN32
    #include <windows.h>
    #define sleep_ms(x) Sleep(x)
    #pragma warning(disable: 4996) // Disable deprecated function warnings
#else
    #include <unistd.h>
    #define sleep_ms(x) usleep((x) * 1000)
#endif

// =============================================================================
// CONSTANTS AND CONFIGURATION
// =============================================================================

#define MAX_PROCESSES 32
#define MAX_MEMORY_BLOCKS 128
#define MEMORY_BLOCK_SIZE 1024
#define TOTAL_MEMORY_SIZE (MAX_MEMORY_BLOCKS * MEMORY_BLOCK_SIZE)
#define MAX_SYSCALL_QUEUE 64
#define QUANTUM_TIME_MS 100

// Process states following standard OS design
typedef enum {
    PROC_NEW = 0,
    PROC_READY,
    PROC_RUNNING,
    PROC_WAITING,
    PROC_TERMINATED
} process_state_t;

// System call types - minimal but functional set
typedef enum {
    SYSCALL_PRINT = 1,
    SYSCALL_ALLOCATE_MEMORY,
    SYSCALL_FREE_MEMORY,
    SYSCALL_CREATE_PROCESS,
    SYSCALL_EXIT,
    SYSCALL_SLEEP
} syscall_type_t;

// =============================================================================
// DATA STRUCTURES
// =============================================================================

/**
 * Process Control Block (PCB)
 * Contains essential process information for context switching and management
 */
typedef struct {
    uint32_t pid;                    // Process ID
    process_state_t state;           // Current process state
    uint32_t priority;               // Process priority (0 = highest)
    uint32_t program_counter;        // Simulated PC register
    uint32_t stack_pointer;          // Simulated SP register
    uint32_t allocated_memory[16];   // Memory blocks allocated to this process
    uint32_t memory_count;           // Number of allocated memory blocks
    clock_t creation_time;           // Process creation timestamp
    clock_t last_scheduled;          // Last time process was scheduled
    char name[32];                   // Process name for debugging
} process_t;

/**
 * Memory Block Structure
 * Manages physical memory allocation with simple bitmap approach
 */
typedef struct {
    bool is_allocated;               // Allocation status
    uint32_t owner_pid;             // Process that owns this block
    size_t size;                    // Block size (fixed for simplicity)
    void* virtual_address;          // Simulated virtual address
} memory_block_t;

/**
 * System Call Request
 * Queued system call for asynchronous processing
 */
typedef struct {
    uint32_t caller_pid;            // Process making the syscall
    syscall_type_t type;            // System call type
    uint32_t param1, param2;        // Generic parameters
    char string_param[256];         // String parameter for print syscalls
} syscall_request_t;

/**
 * Kernel State Structure
 * Central kernel state management
 */
typedef struct {
    process_t processes[MAX_PROCESSES];     // Process table
    uint32_t process_count;                 // Current number of processes
    uint32_t current_process;               // Currently running process index
    uint32_t next_pid;                      // Next available PID
    
    memory_block_t memory[MAX_MEMORY_BLOCKS];   // Memory management
    uint32_t free_memory_blocks;                // Available memory blocks
    
    syscall_request_t syscall_queue[MAX_SYSCALL_QUEUE];  // System call queue
    uint32_t syscall_head, syscall_tail;                 // Queue pointers
    
    bool kernel_running;                    // Kernel main loop control
    clock_t boot_time;                      // System boot timestamp
} kernel_state_t;

// Global kernel state - in real kernel this would be more carefully managed
static kernel_state_t g_kernel;

// =============================================================================
// UTILITY FUNCTIONS
// =============================================================================

/**
 * Cross-platform high resolution timer
 * Returns time in milliseconds
 */
static uint64_t get_time_ms(void) {
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

/**
 * Safe string copy function
 */
static void safe_strcpy(char* dest, const char* src, size_t dest_size) {
    if (dest_size == 0) return;
    
    size_t src_len = strlen(src);
    size_t copy_len = (src_len < dest_size - 1) ? src_len : dest_size - 1;
    
    memcpy(dest, src, copy_len);
    dest[copy_len] = '\0';
}

// =============================================================================
// MEMORY MANAGEMENT SUBSYSTEM
// =============================================================================

/**
 * Initialize memory management system
 * Sets up memory blocks and allocation bitmap
 */
void memory_init(void) {
    int i;
    for (i = 0; i < MAX_MEMORY_BLOCKS; i++) {
        g_kernel.memory[i].is_allocated = false;
        g_kernel.memory[i].owner_pid = 0;
        g_kernel.memory[i].size = MEMORY_BLOCK_SIZE;
        g_kernel.memory[i].virtual_address = (void*)(0x10000000ULL + (uint64_t)i * MEMORY_BLOCK_SIZE);
    }
    g_kernel.free_memory_blocks = MAX_MEMORY_BLOCKS;
    
    printf("[MEMORY] Initialized %d blocks (%d KB total)\n", 
           MAX_MEMORY_BLOCKS, TOTAL_MEMORY_SIZE / 1024);
}

/**
 * Allocate memory block to process
 * Simple first-fit allocation algorithm
 */
void* memory_allocate(uint32_t pid, size_t size) {
    int i, j;
    
    if (g_kernel.free_memory_blocks == 0) {
        printf("[MEMORY] Allocation failed: Out of memory\n");
        return NULL;
    }
    
    // Find first available block
    for (i = 0; i < MAX_MEMORY_BLOCKS; i++) {
        if (!g_kernel.memory[i].is_allocated) {
            g_kernel.memory[i].is_allocated = true;
            g_kernel.memory[i].owner_pid = pid;
            g_kernel.free_memory_blocks--;
            
            // Add to process memory list
            for (j = 0; j < MAX_PROCESSES; j++) {
                if (g_kernel.processes[j].pid == pid && 
                    g_kernel.processes[j].memory_count < 16) {
                    g_kernel.processes[j].allocated_memory[g_kernel.processes[j].memory_count++] = i;
                    break;
                }
            }
            
            printf("[MEMORY] Allocated block %d to PID %d (Virtual: %p)\n", 
                   i, pid, g_kernel.memory[i].virtual_address);
            return g_kernel.memory[i].virtual_address;
        }
    }
    
    return NULL;
}

/**
 * Free memory block
 */
bool memory_free(void* virtual_addr, uint32_t pid) {
    int i;
    
    for (i = 0; i < MAX_MEMORY_BLOCKS; i++) {
        if (g_kernel.memory[i].virtual_address == virtual_addr) {
            if (!g_kernel.memory[i].is_allocated) {
                printf("[MEMORY] Double free detected for block %d\n", i);
                return false;
            }
            
            if (g_kernel.memory[i].owner_pid != pid) {
                printf("[MEMORY] Security violation: PID %d tried to free block owned by PID %d\n", 
                       pid, g_kernel.memory[i].owner_pid);
                return false;
            }
            
            g_kernel.memory[i].is_allocated = false;
            g_kernel.memory[i].owner_pid = 0;
            g_kernel.free_memory_blocks++;
            
            printf("[MEMORY] Freed block %d from PID %d\n", i, pid);
            return true;
        }
    }
    
    printf("[MEMORY] Invalid virtual address %p for PID %d\n", virtual_addr, pid);
    return false;
}

/**
 * Free all memory allocated to a process
 */
void memory_free_process(uint32_t pid) {
    int i;
    int freed_blocks = 0;
    
    for (i = 0; i < MAX_MEMORY_BLOCKS; i++) {
        if (g_kernel.memory[i].is_allocated && g_kernel.memory[i].owner_pid == pid) {
            g_kernel.memory[i].is_allocated = false;
            g_kernel.memory[i].owner_pid = 0;
            g_kernel.free_memory_blocks++;
            freed_blocks++;
        }
    }
    
    if (freed_blocks > 0) {
        printf("[MEMORY] Cleanup: Freed %d blocks from terminated PID %d\n", freed_blocks, pid);
    }
}

// =============================================================================
// PROCESS MANAGEMENT SUBSYSTEM
// =============================================================================

/**
 * Initialize process management subsystem
 */
void process_init(void) {
    int i;
    
    g_kernel.process_count = 0;
    g_kernel.current_process = 0;
    g_kernel.next_pid = 1;
    
    for (i = 0; i < MAX_PROCESSES; i++) {
        g_kernel.processes[i].pid = 0;
        g_kernel.processes[i].state = PROC_NEW;
        g_kernel.processes[i].memory_count = 0;
    }
    
    printf("[PROCESS] Process management initialized\n");
}

/**
 * Create new process
 */
uint32_t process_create(const char* name, uint32_t priority) {
    int slot = -1;
    int i;
    process_t* proc;
    
    if (g_kernel.process_count >= MAX_PROCESSES) {
        printf("[PROCESS] Cannot create process '%s': Process table full\n", name);
        return 0;
    }
    
    // Find empty slot
    for (i = 0; i < MAX_PROCESSES; i++) {
        if (g_kernel.processes[i].pid == 0) {
            slot = i;
            break;
        }
    }
    
    if (slot == -1) {
        printf("[PROCESS] Internal error: No free process slot\n");
        return 0;
    }
    
    // Initialize PCB
    proc = &g_kernel.processes[slot];
    proc->pid = g_kernel.next_pid++;
    proc->state = PROC_READY;
    proc->priority = priority;
    proc->program_counter = 0x1000;
    proc->stack_pointer = 0x2000;
    proc->memory_count = 0;
    proc->creation_time = clock();
    proc->last_scheduled = 0;
    safe_strcpy(proc->name, name, sizeof(proc->name));
    
    g_kernel.process_count++;
    
    printf("[PROCESS] Created process '%s' with PID %d (Priority: %d)\n", 
           name, proc->pid, priority);
    
    return proc->pid;
}

/**
 * Terminate process
 */
bool process_terminate(uint32_t pid) {
    int i;
    
    for (i = 0; i < MAX_PROCESSES; i++) {
        if (g_kernel.processes[i].pid == pid) {
            process_t* proc = &g_kernel.processes[i];
            
            printf("[PROCESS] Terminating process '%s' (PID %d)\n", proc->name, pid);
            
            memory_free_process(pid);
            
            proc->state = PROC_TERMINATED;
            proc->pid = 0;
            g_kernel.process_count--;
            
            if (g_kernel.current_process == (uint32_t)i) {
                g_kernel.current_process = 0;
            }
            
            return true;
        }
    }
    
    printf("[PROCESS] Cannot terminate PID %d: Process not found\n", pid);
    return false;
}

/**
 * Get process by PID
 */
process_t* process_get(uint32_t pid) {
    int i;
    
    for (i = 0; i < MAX_PROCESSES; i++) {
        if (g_kernel.processes[i].pid == pid) {
            return &g_kernel.processes[i];
        }
    }
    return NULL;
}

// =============================================================================
// SCHEDULER SUBSYSTEM
// =============================================================================

/**
 * Simple round-robin scheduler with priority
 */
int scheduler_next_process(void) {
    int best_process = -1;
    uint32_t highest_priority = UINT32_MAX;
    clock_t current_time = clock();
    int i;
    
    if (g_kernel.process_count == 0) {
        return -1;
    }
    
    for (i = 0; i < MAX_PROCESSES; i++) {
        process_t* proc = &g_kernel.processes[i];
        
        if (proc->pid != 0 && proc->state == PROC_READY) {
            if (proc->priority < highest_priority || 
                (proc->priority == highest_priority && best_process != -1 &&
                 proc->last_scheduled < g_kernel.processes[best_process].last_scheduled)) {
                highest_priority = proc->priority;
                best_process = i;
            }
        }
    }
    
    if (best_process != -1) {
        g_kernel.processes[best_process].last_scheduled = current_time;
        g_kernel.processes[best_process].state = PROC_RUNNING;
        
        // Set other running processes back to ready
        for (i = 0; i < MAX_PROCESSES; i++) {
            if (i != best_process && g_kernel.processes[i].state == PROC_RUNNING) {
                g_kernel.processes[i].state = PROC_READY;
            }
        }
    }
    
    return best_process;
}

/**
 * Context switch
 */
void scheduler_switch_context(void) {
    int next = scheduler_next_process();
    
    if (next == -1) {
        return;
    }
    
    if (next != (int)g_kernel.current_process) {
        process_t* current = (g_kernel.current_process < MAX_PROCESSES) ? 
            &g_kernel.processes[g_kernel.current_process] : NULL;
        process_t* new_proc = &g_kernel.processes[next];
        
        printf("[SCHEDULER] Context switch: %s (PID %d) -> %s (PID %d)\n",
               current ? current->name : "idle",
               current ? current->pid : 0,
               new_proc->name,
               new_proc->pid);
        
        g_kernel.current_process = next;
    }
}

// =============================================================================
// SYSTEM CALL SUBSYSTEM
// =============================================================================

/**
 * Initialize syscall subsystem
 */
void syscall_init(void) {
    g_kernel.syscall_head = 0;
    g_kernel.syscall_tail = 0;
    printf("[SYSCALL] System call interface initialized\n");
}

/**
 * Queue system call
 */
bool syscall_queue(uint32_t caller_pid, syscall_type_t type, 
                   uint32_t param1, uint32_t param2, const char* str_param) {
    uint32_t next_tail = (g_kernel.syscall_tail + 1) % MAX_SYSCALL_QUEUE;
    syscall_request_t* req;
    
    if (next_tail == g_kernel.syscall_head) {
        printf("[SYSCALL] Queue full, dropping syscall from PID %d\n", caller_pid);
        return false;
    }
    
    req = &g_kernel.syscall_queue[g_kernel.syscall_tail];
    req->caller_pid = caller_pid;
    req->type = type;
    req->param1 = param1;
    req->param2 = param2;
    
    if (str_param) {
        safe_strcpy(req->string_param, str_param, sizeof(req->string_param));
    } else {
        req->string_param[0] = '\0';
    }
    
    g_kernel.syscall_tail = next_tail;
    return true;
}

/**
 * Process pending syscalls
 */
void syscall_process_pending(void) {
    syscall_request_t* req;
    process_t* caller;
    
    if (g_kernel.syscall_head == g_kernel.syscall_tail) {
        return;
    }
    
    req = &g_kernel.syscall_queue[g_kernel.syscall_head];
    caller = process_get(req->caller_pid);
    
    if (!caller) {
        printf("[SYSCALL] Dropping syscall from terminated PID %d\n", req->caller_pid);
        g_kernel.syscall_head = (g_kernel.syscall_head + 1) % MAX_SYSCALL_QUEUE;
        return;
    }
    
    printf("[SYSCALL] Processing syscall type %d from PID %d\n", req->type, req->caller_pid);
    
    switch (req->type) {
        case SYSCALL_PRINT:
            printf("[PROCESS %d] %s\n", req->caller_pid, req->string_param);
            break;
            
        case SYSCALL_ALLOCATE_MEMORY:
            memory_allocate(req->caller_pid, req->param1);
            break;
            
        case SYSCALL_FREE_MEMORY:
            memory_free((void*)(uintptr_t)req->param1, req->caller_pid);
            break;
            
        case SYSCALL_CREATE_PROCESS:
            process_create(req->string_param, req->param1);
            break;
            
        case SYSCALL_EXIT:
            process_terminate(req->caller_pid);
            break;
            
        case SYSCALL_SLEEP:
            caller->state = PROC_WAITING;
            printf("[PROCESS] PID %d sleeping\n", req->caller_pid);
            break;
            
        default:
            printf("[SYSCALL] Unknown syscall type %d from PID %d\n", req->type, req->caller_pid);
            break;
    }
    
    g_kernel.syscall_head = (g_kernel.syscall_head + 1) % MAX_SYSCALL_QUEUE;
}

// =============================================================================
// KERNEL MAIN FUNCTIONS
// =============================================================================

/**
 * Initialize kernel
 */
void kernel_init(void) {
    printf("=== MicroKernel Simulation Starting ===\n");
    printf("[KERNEL] Platform: Windows Compatible Version\n");
    
    g_kernel.kernel_running = true;
    g_kernel.boot_time = clock();
    
    memory_init();
    process_init();
    syscall_init();
    
    printf("[KERNEL] All subsystems initialized\n");
    printf("[KERNEL] Available memory: %d KB\n", (g_kernel.free_memory_blocks * MEMORY_BLOCK_SIZE) / 1024);
    printf("[KERNEL] Maximum processes: %d\n", MAX_PROCESSES);
}

/**
 * Create demo processes
 */
void create_demo_processes(void) {
    uint32_t pid1, pid2, pid3;
    
    printf("\n=== Creating Demo Processes ===\n");
    
    pid1 = process_create("init", 0);
    pid2 = process_create("shell", 1);
    pid3 = process_create("background_task", 2);
    
    if (pid1) {
        syscall_queue(pid1, SYSCALL_PRINT, 0, 0, "System initialization complete");
        syscall_queue(pid1, SYSCALL_ALLOCATE_MEMORY, 2048, 0, NULL);
    }
    
    if (pid2) {
        syscall_queue(pid2, SYSCALL_PRINT, 0, 0, "Shell started, waiting for commands");
        syscall_queue(pid2, SYSCALL_ALLOCATE_MEMORY, 1024, 0, NULL);
        syscall_queue(pid2, SYSCALL_CREATE_PROCESS, 3, 0, "user_app");
    }
    
    if (pid3) {
        syscall_queue(pid3, SYSCALL_PRINT, 0, 0, "Background task running");
        syscall_queue(pid3, SYSCALL_SLEEP, 1000, 0, NULL);
        syscall_queue(pid3, SYSCALL_EXIT, 0, 0, NULL);
    }
}

/**
 * Print kernel statistics
 */
void kernel_print_stats(void) {
    clock_t uptime;
    int i;
    
    printf("\n=== Kernel Statistics ===\n");
    
    uptime = clock() - g_kernel.boot_time;
    printf("Uptime: %.2f seconds\n", (double)uptime / CLOCKS_PER_SEC);
    printf("Total processes created: %d\n", g_kernel.next_pid - 1);
    printf("Active processes: %d\n", g_kernel.process_count);
    printf("Free memory blocks: %d/%d\n", g_kernel.free_memory_blocks, MAX_MEMORY_BLOCKS);
    printf("Memory utilization: %.1f%%\n", 
           ((double)(MAX_MEMORY_BLOCKS - g_kernel.free_memory_blocks) / MAX_MEMORY_BLOCKS) * 100);
    
    printf("\nActive Processes:\n");
    for (i = 0; i < MAX_PROCESSES; i++) {
        if (g_kernel.processes[i].pid != 0) {
            process_t* proc = &g_kernel.processes[i];
            printf("  PID %d: %s (State: %d, Priority: %d, Memory blocks: %d)\n",
                   proc->pid, proc->name, proc->state, proc->priority, proc->memory_count);
        }
    }
}

/**
 * Main kernel loop
 */
void kernel_main_loop(void) {
    int loop_count = 0;
    clock_t last_status = clock();
    int i;
    
    printf("[KERNEL] Entering main loop\n");
    
    while (g_kernel.kernel_running) {
        // Process syscalls
        for (i = 0; i < 3; i++) {
            syscall_process_pending();
        }
        
        // Schedule processes
        scheduler_switch_context();
        
        // Simulate time slice
        sleep_ms(QUANTUM_TIME_MS);
        
        // Status report every 5 seconds
        loop_count++;
        if (clock() - last_status > CLOCKS_PER_SEC * 5) {
            printf("[KERNEL] Status: %d processes, %d free memory blocks, loop #%d\n",
                   g_kernel.process_count, g_kernel.free_memory_blocks, loop_count);
            last_status = clock();
        }
        
        // Auto-shutdown for demo
        if (loop_count > 50 || g_kernel.process_count == 0) {
            printf("[KERNEL] Shutdown condition met (loop: %d, processes: %d)\n", 
                   loop_count, g_kernel.process_count);
            g_kernel.kernel_running = false;
        }
    }
    
    printf("[KERNEL] Main loop terminated\n");
}

// =============================================================================
// MAIN FUNCTION
// =============================================================================

int main(void) {
    printf("MicroKernel Simulation for Windows\n");
    printf("Compiled on: %s %s\n", __DATE__, __TIME__);
    
#ifdef _WIN32
    printf("Platform: Windows\n");
#else
    printf("Platform: POSIX\n");
#endif
    
    srand((unsigned int)time(NULL));
    
    kernel_init();
    create_demo_processes();
    kernel_main_loop();
    kernel_print_stats();
    
    printf("\n=== MicroKernel Simulation Terminated ===\n");
    printf("Press Enter to exit...\n");
    getchar();
    
    return 0;
}
