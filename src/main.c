#include <stdio.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "vm.h"
#include "opcodes.h"
#include "os.h"

// Global flag for an autosave request.
static volatile sig_atomic_t autosave_requested = 0;

// Signal handler to catch SIGINT/SIGTERM.
// Sets flags so that main() can perform an autosave. Only async-signal-safe
// calls (write) are used here.
static void handle_signal(int signum) {
    (void)signum;
    static const char msg[] = "\nSignal received. Autosaving state and shutting down VM...\n";
    vm_stop_requested = 1;
    autosave_requested = 1;
    ssize_t ignored = write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    (void)ignored;
}

int main(int argc, char *argv[]) {
    // Check for the --reload flag.
    if (argc >= 3 && strcmp(argv[1], "--reload") == 0) {
        strncpy(reload_path, argv[2], sizeof(reload_path) - 1);
        reload_path[sizeof(reload_path)-1] = '\0';
    }

    // Register signal handlers. SA_RESTART is deliberately not set, so a
    // blocking read in the nested shell is interrupted and the VM can stop.
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    VM vm;
    init_vm(&vm);

    int program[] = {
        OP_LOAD, 0, 10,        //  0: R0 = 10
        OP_LOAD, 1, 20,        //  3: R1 = 20
        OP_ADD,  0, 1,         //  6: R0 = R0 + R1 => 30
        OP_PRINT, 0,           //  9: Print R0 (30)
        OP_PUSH, 5,            // 11: Push 5 onto the stack
        OP_POP,  2,            // 13: Pop into R2 (5)
        OP_PRINT, 2,           // 15: Print R2 (5)
        OP_JMPZ, 2, 21,        // 17: If R2 == 0, jump to address 21 (won't jump)
        OP_CALL, 34,           // 20: Call function at address 34
        OP_PRINT, 0,           // 22: Print R0 (updated by function)
        OP_CALL_OS,            // 24: Enter nested OS shell
        OP_HALT,               // 25: Halt execution
        0, 0, 0, 0, 0, 0, 0, 0, // Addresses 26-33: filler
        OP_LOAD, 3, 2,         // 34: Function: load R3 with 2
        OP_MUL,  0, 3,         // 37: Function: R0 = R0 * R3 (30*2 = 60)
        OP_RET                // 40: Return from function call
    };

    size_t program_size = sizeof(program) / sizeof(program[0]);
    if (load_program(&vm, program, program_size) != 0) {
        return 1;
    }

    // Run the VM. run_vm() returns early if a signal sets vm_stop_requested.
    run_vm(&vm);

    // If an autosave was requested (via Ctrl-C), save the OS state.
    if (autosave_requested) {
        const char *savefile = "states/save.osstate";
        if (save_state(savefile) == 0) {
            printf("Autosaved state to %s\n", savefile);
        }
    }

    printf("VM terminated.\n");
    return 0;
}

