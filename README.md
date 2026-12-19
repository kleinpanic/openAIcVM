# OpenAIcVM

[![CI](https://github.com/kleinpanic/openAIcVM/actions/workflows/ci.yml/badge.svg)](https://github.com/kleinpanic/openAIcVM/actions/workflows/ci.yml)

**OpenAIcVM** is a small register-and-stack bytecode virtual machine in C with a nested, in-memory "OS" shell. It was written by ChatGPT (o3-mini-high) from a series of prompts, as an experiment in what AI-assisted coding can produce. The prompts are reproduced below.

## Disclaimer 

Much to my embarressment, my bio is no longer true. Sadly, not all of this code was created by humans. It was created on earth, but this ungodly, unhuman creation was created by the gross, monolithic amalgamation algothm with a hat that tries to pretend to be smart and that is known as ChatGPT-03-mini-high. 
I feel this disclaimer is warranted so I can in good contious still have my bio stay the same as it currently is which is (incase I ever change it in the future): "All code made on earth, by humans"

## Overview

When started, the VM runs a built-in demo bytecode program (the `program[]` array in `src/main.c`). That program does some arithmetic, uses the stack, calls a function, prints registers, and then executes `OP_CALL_OS`, which drops you into the nested shell. Leaving the shell with `exit` returns to the VM, which halts.

The nested shell simulates a tiny file system in memory (directories and text files), with a line editor, command history and save/reload of its state to a custom `.osstate` file.

## Requirements

- A C11 compiler (gcc or clang)
- `make`
- A POSIX system (Linux, macOS, BSD): the code uses `sigaction`, `write` and `mkdir`

## Build and run

```bash
make            # builds ./vm
make test       # builds and runs the tests
./vm            # run the demo program, then the shell
./vm --reload states/save.osstate   # start with a saved shell state
```

Pass extra compiler flags with `EXTRA_CFLAGS`, e.g. `make EXTRA_CFLAGS=-Werror` (what CI does).

Expected start of a run:

```
Register 0: 30
Register 2: 5
Register 0: 60
Entering Nested OS Shell. Type 'exit' to return to VM.
shell:/>
```

## Instruction set

A program is an array of `int`s: each instruction is an opcode followed by its operands. Opcodes are defined in `include/opcodes.h`.

| Value | Opcode | Operands | Effect |
|---|---|---|---|
| 0 | `OP_HALT` | none | Stop execution |
| 1 | `OP_PUSH` | value | Push an immediate value onto the stack |
| 2 | `OP_POP` | reg | Pop the top of the stack into `reg` |
| 3 | `OP_LOAD` | reg, value | `reg = value` |
| 4 | `OP_ADD` | dst, src | `dst = dst + src` |
| 5 | `OP_SUB` | dst, src | `dst = dst - src` |
| 6 | `OP_MUL` | dst, src | `dst = dst * src` |
| 7 | `OP_DIV` | dst, src | `dst = dst / src` (integer division) |
| 8 | `OP_PRINT` | reg | Print `Register N: value` |
| 9 | `OP_JMP` | addr | Jump to `addr` |
| 10 | `OP_JMPZ` | reg, addr | Jump to `addr` if `reg == 0` |
| 11 | `OP_CALL` | addr | Push the return address and jump to `addr` |
| 12 | `OP_RET` | none | Pop the return address and jump to it |
| 13 | `OP_CALL_OS` | none | Run the nested OS shell until `exit` |

Addresses are indexes into the program array. The VM has 16 registers (`R0`-`R15`), a 512-entry stack shared by `PUSH`/`POP` and `CALL`/`RET`, and room for 2048 program ints (`include/vm.h`). Arithmetic wraps on overflow.

Any runtime error (bad register, out-of-range jump or return address, stack overflow/underflow, division by zero, `INT_MIN / -1`, missing operand, unknown opcode) prints `Error: ...` to stderr and stops the program.

### Running your own program

There is no bytecode file loader: the program is compiled in. Edit the `program[]` array in `src/main.c` and run `make`. For example, this prints `Register 1: 15` (sum of 5..1):

```c
int program[] = {
    OP_LOAD, 0, 5,     //  0: R0 = 5 (counter)
    OP_LOAD, 1, 0,     //  3: R1 = 0 (sum)
    OP_LOAD, 2, 1,     //  6: R2 = 1
    OP_JMPZ, 0, 20,    //  9: if R0 == 0 goto 20
    OP_ADD, 1, 0,      // 12: R1 += R0
    OP_SUB, 0, 2,      // 15: R0 -= 1
    OP_JMP, 9,         // 18: loop
    OP_PRINT, 1,       // 20
    OP_HALT            // 22
};
```

## Nested OS shell

| Command | Effect |
|---|---|
| `help` | List commands |
| `exit` | Leave the shell and return to the VM |
| `ls` | List the current directory |
| `mkdir <name>` / `rmdir <name>` | Create / remove an (empty) directory |
| `touch <name>` / `rm <name>` | Create / remove a file |
| `cp <src> <dest>` | Copy a file within the current directory |
| `edit <name>` | Line editor (creates the file if needed); type lines, end with a single `.` line. Replaces the file's content |
| `cat <name>` | Show a file |
| `cd <name>` | Change directory (`..` for parent, `/` for root) |
| `pwd` | Print the working directory |
| `history` | Show the last 16 commands |
| `up` | Re-run the previous command (stand-in for the up arrow) |
| `echo <text>` | Print text |
| `save [file]` | Save the shell state (default `states/save.osstate`) |

Ctrl-L followed by Enter clears the screen. Ctrl-D (end of input) leaves the shell.

Limits (`src/os.c`): 64 file system nodes in total (slots are not reused after `rm`/`rmdir`), 16 entries per directory, names up to 31 characters, files up to 1023 bytes, input lines up to 127 characters.

### Saving and reloading

Ctrl-C (SIGINT) or SIGTERM stops the VM and autosaves the shell state to `states/save.osstate` (the `states/` directory is created if needed). Start with `./vm --reload <file>` to restore a saved state the first time the shell is entered; an invalid or corrupt file is rejected and a fresh file system is used instead.

The `.osstate` format is the magic `OSSTATE`, then a version number (1), the node count, the current directory and the raw node table, in the machine's native byte order and struct layout, so state files are not portable between architectures.

## Project structure

```
include/opcodes.h   instruction set
include/vm.h        VM structure and API
include/os.h        nested shell and state save/load API
src/main.c          entry point: demo program, signal handling, --reload
src/vm.c            bytecode interpreter
src/os.c            nested shell and in-memory file system
tests/test_vm.c     unit tests for the interpreter
tests/run_shell_test.sh  end-to-end test of the binary and shell
```

## Purpose

The main purpose of OpenAIcVM is to test and showcase the capabilities of a coding AI - ChatGPT o3-mini-high. In this project:
- Detailed, iterative prompts were used to guide the design and implementation.
- New features and improvements were added progressively, illustrating how an AI can respond to and incorporate feedback.
- The project highlights modular design principles, robust error handling, and advanced functionality using standard C (C11) plus a few POSIX calls.

## Conversation Summary and Analysis

Throughout our conversation, the user guided the project with a series of detailed prompts:
- **Initial VM design:** Requests for a modular VM with a custom instruction set.
- **Nested OS Shell:** Enhancements included creating an interactive shell with simulated file system operations.
- **Feature Extensions:** Additional commands were added (such as file copying, text editing, and autosave on termination), and improvements were made (e.g., handling Control‑L for screen clearing).
- **State Persistence:** The VM was enhanced to support saving and reloading its state via a custom file format.
- **Meta Discussion:** Finally, the user requested a README to explain the project purpose and reflect on the iterative process.

This process illustrates the potential of AI-assisted programming. While internal conversation details and prompts remain confidential, the evolution of OpenAIcVM—from a simple virtual machine to a feature-rich system—is a testament to the dynamic interaction between user guidance and AI-generated code.

## Prompts used: 
- Start Prompt (1): 
```txt 
You are an advanced AI with chain-of-thought reasoning. Your task is to create a more advanced, fully-fledged C-based Virtual Machine from scratch. Do not hallucinate or invent libraries/functions that don’t exist in standard C. Ensure error-free code that strictly follows the C11 (or newer) standard and compiles cleanly under a typical C compiler (gcc/clang) with -Wall -Wextra flags. Provide only the source code, with inline explanations and build instructions. Do not create a README.
Requirements

    Modular Project Structure
        Create a top-level project/ directory.
        Inside project/, have include/ for headers and src/ for .c files.
        Provide separate .h and .c files with robust inline comments.

    Advanced Virtual Machine Design
        Implement a custom instruction set that is more extensive than simple LOAD/PRINT/HALT.
        Include arithmetic instructions (e.g., ADD, SUB, MUL, DIV), branching (e.g., JMP, JMPZ), stack operations (PUSH, POP), and function calls/returns if you wish.
        Manage registers and memory safely; avoid undefined behavior.
        Make sure the VM is capable of interpreting bytecode that you define.
        Provide a well-commented example bytecode program demonstrating these new instructions.

    Nested OS / Shell
        Demonstrate a more feature-rich nested OS or shell that can be entered via an instruction (e.g., OP_CALL_OS).
        Implement at least one or two advanced capabilities in the nested OS (for example, a mini file system simulation in memory, or a small command set that manipulates virtual memory).
        Keep it simple but functional—no need for actual disk I/O, but show how it could be extended.

    Safety & No Extraneous Dependencies
        Write safe, portable C code.
        No external libraries beyond the C standard library.
        Use checks and error messages for invalid registers, memory bounds, or unexpected instruction opcodes.

    Inline Documentation & Build/Run Instructions
        No README—instead, provide a concise set of instructions in your final answer (e.g., compile with gcc -std=c11 -Wall -Wextra -o vm src/*.c).
        Explain the purpose of each file, instruction set design, and how to run the example program within the final answer.
        Show that it is genuinely capable of running the advanced instructions and the nested OS.

    Deliverables
        Present all source code for the project in your final response (i.e., contents of each file in include/ and src/).
        Include a single example bytecode program that demonstrates:
            Arithmetic, branching, stack usage, function calls (if implemented), or any other advanced instructions you have added.
            A transition into and out of the nested OS/shell.
        Indicate how to compile (exact command) and run the resulting VM.

Make sure your final output is self-contained and error-free. Do not hallucinate. Only standard C code, minimal shell commands, and inline documentation. No README.
``` 

- secondary Follow Up Prompt (2): 
```txt 
This is the program it created: (ins)klein@kernelpanic:~/codeWS/C/OpenAIcVM$ ./vm 
Register 0: 30
Register 2: 5
Register 0: 60
Entering Nested OS Shell. Type 'exit' to return to VM.
nested-os> help
Available commands: help, exit, echo <text>
nested-os> echo lol
lol
nested-os> exit                                                           
Exiting Nested OS Shell.
Error: Stack underflow in OP_RET. I would like more options like basic gnu utilities, make it a bit more advanced, do not use actual gnu utilities but like make all of this from scratch in your own mind.  Additionally fix the stack underflow error, possible add more registers and memory and such to accomodate this. It should literally be an OS that you emulate from scratch but it should be able to actually do something beyond those 3 options, for instance make files, make directories, move them, remove them, have a very simple shell, accept system calls like up arrows and stuff. 
```

- third follow up prompt (3): 
```txt 
This is the new output: (ins)klein@kernelpanic:~/codeWS/C/OpenAIcVM$ ./vm 
Register 0: 30
Register 2: 5
Register 0: 60
Entering Nested OS Shell. Type 'exit' to return to VM.
nested-os> help
Available commands:
  help             - Show this help message.
  exit             - Exit the nested OS shell.
  ls               - List directory contents.
  mkdir <name>     - Create a new directory.
  rmdir <name>     - Remove an empty directory.
  touch <name>     - Create a new file.
  rm <name>        - Remove a file.
  cd <name>        - Change directory (.. for parent, / for root).
  pwd              - Print working directory.
  history          - Show command history.
  echo <text>      - Print text.
  cat <name>       - Show file contents (dummy content).
nested-os> ls
Contents of /:
nested-os> pwd
Unknown command. Type 'help' for available commands.
nested-os> pwd
/
nested-os> touch test 
nested-os> ls
Contents of /:
  FILE  test
nested-os> cat test
Contents of test: [This is a dummy file.]
nested-os> . Please only give me the files you change but keep reference to all of the files youve made. I would like the following iprovements: 1) imporove cat to actually show the contents of a file, 2) add a cp command, 3) add a text editor. All of this should be your own creation and your own code. Make the operating system more interactive, more realistic, have a real shell that you make up. 
```

- Fourth follow up prompt (4): 
```txt 
With that new os.c I now get: (ins)klein@kernelpanic:~/codeWS/C/OpenAIcVM$ make
gcc -std=c11 -Wall -Wextra -Iinclude -o vm src/*.c
/usr/bin/ld: /tmp/ccTEcE5I.o: in function run_os':
vm.c:(.text+0xb45): multiple definition of run_os'; /tmp/ccvPItXb.o:os.c:(.text+0xa3f): first defined here
/usr/bin/ld: /tmp/ccTC61kR.o: in function main':
main.c:(.text+0x16): undefined reference to init_vm'
/usr/bin/ld: main.c:(.text+0x1d5): undefined reference to load_program'
/usr/bin/ld: main.c:(.text+0x1ef): undefined reference to run_vm'
collect2: error: ld returned 1 exit status
make: *** [Makefile:11: vm] Error 1 also make sure that the main.c handles control Cs or Ds to properly kill itself and clean itself. 
```

- Fifth follow up prompt - Ending Prompt (5): 
```txt 
Okay thats perfect it compiles. I have one last request for the shell. I would like to add support for control L to clear the inside screen (ie trap it), and add 1 more command and add the supporting functionality to "save" the operating system and the state that the user left it in. Like add a flag to the vm like --reload <path to file>. Make a custom file type for this save like entirely your own idea. Additionally change the control C functionality to autosave as well and by default it should save and make a directory called states where it should save the custom os file type that you make. 
```

## License

GPL-3.0. See [LICENSE](LICENSE).

## Some Beautiful ASCII text to express my love of OpenAI
```txt 
  ______          _       ____                            _____ 
 |  ____|        | |     / __ \                     /\   |_   _|
 | |__ _   _  ___| | __ | |  | |_ __   ___ _ __    /  \    | |  
 |  __| | | |/ __| |/ / | |  | | '_ \ / _ \ '_ \  / /\ \   | |  
 | |  | |_| | (__|   <  | |__| | |_) |  __/ | | |/ ____ \ _| |_ 
 |_|   \__,_|\___|_|\_\  \____/| .__/ \___|_| |_/_/    \_\_____|
                               | |                              
                               |_|                              
```

```txt 
   ____                            _____   _       _____                                 _ _     _       
  / __ \                     /\   |_   _| (_)     |  __ \                               (_) |   | |      
 | |  | |_ __   ___ _ __    /  \    | |    _ ___  | |__) |___  ___ _ __   ___  _ __  ___ _| |__ | | ___  
 | |  | | '_ \ / _ \ '_ \  / /\ \   | |   | / __| |  _  // _ \/ __| '_ \ / _ \| '_ \/ __| | '_ \| |/ _ \ 
 | |__| | |_) |  __/ | | |/ ____ \ _| |_  | \__ \ | | \ \  __/\__ \ |_) | (_) | | | \__ \ | |_) | |  __/ 
  \____/| .__/ \___|_| |_/_/    \_\_____| |_|___/ |_| _\_\___||___/ .__/ \___/|_| |_|___/_|_.__/|_|\___| 
 |  ____| |       | | | |          |  __ \           | | | |      | |   / _| (_) |                       
 | |__ _|_| _ __  | |_| |__   ___  | |  | | ___  __ _| |_| |__    |_|_ | |_   _| |_ ___                  
 |  __/ _ \| '__| | __| '_ \ / _ \ | |  | |/ _ \/ _` | __| '_ \   / _ \|  _| | | __/ __|                 
 | | | (_) | |    | |_| | | |  __/ | |__| |  __/ (_| | |_| | | | | (_) | |   | | |_\__ \                 
 |_|  \___/|_|__   \__|_| |_|\___| |_____/ \___|\__,_|\__|_| |_|  \___/|_|   |_|\__|___/                 
 \ \        / / |   (_)   | | | |      | |   | |                                                         
  \ \  /\  / /| |__  _ ___| |_| | ___  | |__ | | _____      _____ _ __                                   
   \ \/  \/ / | '_ \| / __| __| |/ _ \ | '_ \| |/ _ \ \ /\ / / _ \ '__|                                  
    \  /\  /  | | | | \__ \ |_| |  __/ | |_) | | (_) \ V  V /  __/ |                                     
     \/  \/   |_| |_|_|___/\__|_|\___| |_.__/|_|\___/ \_/\_/ \___|_|                                     
                                                                                                         
                                                                                                         
```

```txt 
   _____                            _ _                           _____               ______                   _ 
  / ____|                     /\   | | |                         |_   _|             |  ____|                 | |
 | (___   __ _ _ __ ___      /  \  | | |_ _ __ ___   __ _ _ __     | |  ___    __ _  | |__ _ __ __ _ _   _  __| |
  \___ \ / _` | '_ ` _ \    / /\ \ | | __| '_ ` _ \ / _` | '_ \    | | / __|  / _` | |  __| '__/ _` | | | |/ _` |
  ____) | (_| | | | | | |  / ____ \| | |_| | | | | | (_| | | | |  _| |_\__ \ | (_| | | |  | | | (_| | |_| | (_| |
 |_____/ \__,_|_| |_| |_| /_/    \_\_|\__|_| |_| |_|\__,_|_| |_| |_____|___/  \__,_| |_|  |_|  \__,_|\__,_|\__,_|
                                                                                                                 
                                                                                                                 
```

```txt
                                             _                                                              
     /\                                     | |                                                             
    /  \      ___ ___  _ __ ___  _ __  _   _| |_ ___ _ __    ___ __ _ _ __    _ __   _____   _____ _ __     
   / /\ \    / __/ _ \| '_ ` _ \| '_ \| | | | __/ _ \ '__|  / __/ _` | '_ \  | '_ \ / _ \ \ / / _ \ '__|    
  / ____ \  | (_| (_) | | | | | | |_) | |_| | ||  __/ |    | (_| (_| | | | | | | | |  __/\ V /  __/ |       
 /_/    \_\  \___\___/|_| |_| |_| .__/ \__,_|\__\___|_|     \___\__,_|_| |_| |_| |_|\___| \_/ \___|_|       
                                | |                                                                         
  _            _          _     |_|                                 _        _     _                        
 | |          | |        | |   | |                                 | |      | |   | |                       
 | |__   ___  | |__   ___| | __| |   __ _  ___ ___ ___  _   _ _ __ | |_ __ _| |__ | | ___                   
 | '_ \ / _ \ | '_ \ / _ \ |/ _` |  / _` |/ __/ __/ _ \| | | | '_ \| __/ _` | '_ \| |/ _ \                  
 | |_) |  __/ | | | |  __/ | (_| | | (_| | (_| (_| (_) | |_| | | | | || (_| | |_) | |  __/_                 
 |_.__/ \___| |_| |_|\___|_|\__,_|  \__,_|\___\___\___/ \__,_|_| |_|\__\__,_|_.__/|_|\___( )                
  _   _                    __                 _ _                         _              |/                 
 | | | |                  / _|               (_) |                       | |                                
 | |_| |__   ___ _ __ ___| |_ ___  _ __ ___   _| |_   _ __ ___  _   _ ___| |_                               
 | __| '_ \ / _ \ '__/ _ \  _/ _ \| '__/ _ \ | | __| | '_ ` _ \| | | / __| __|                              
 | |_| | | |  __/ | |  __/ || (_) | | |  __/ | | |_  | | | | | | |_| \__ \ |_                               
  \__|_| |_|\___|_|  \___|_| \___/|_|  \___| |_|\__| |_| |_| |_|\__,_|___/\__|                              
                                             | |                                                            
  _ __   _____   _____ _ __   _ __ ___   __ _| | _____                                                      
 | '_ \ / _ \ \ / / _ \ '__| | '_ ` _ \ / _` | |/ / _ \                                                     
 | | | |  __/\ V /  __/ |    | | | | | | (_| |   <  __/       _         _           _     _                 
 |_| |_|\___| \_/ \___|_|    |_| |_| |_|\__,_|_|\_\___|      | |       | |         (_)   (_)                
  _ __ ___   __ _ _ __   __ _  __ _  ___ _ __ ___   ___ _ __ | |_    __| | ___  ___ _ ___ _  ___  _ __  ___ 
 | '_ ` _ \ / _` | '_ \ / _` |/ _` |/ _ \ '_ ` _ \ / _ \ '_ \| __|  / _` |/ _ \/ __| / __| |/ _ \| '_ \/ __|
 | | | | | | (_| | | | | (_| | (_| |  __/ | | | | |  __/ | | | |_  | (_| |  __/ (__| \__ \ | (_) | | | \__ \
 |_| |_| |_|\__,_|_| |_|\__,_|\__, |\___|_| |_| |_|\___|_| |_|\__|  \__,_|\___|\___|_|___/_|\___/|_| |_|___/
                               __/ |                                                                        
                              |___/                                                                         
```
