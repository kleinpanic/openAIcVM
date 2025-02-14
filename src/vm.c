#include <stdio.h>
#include "vm.h"
#include "opcodes.h"
#include "os.h"

// Initialize the virtual machine by resetting registers, stack pointer,
// program counter, and clearing program memory.
void init_vm(VM *vm) {
    for (int i = 0; i < NUM_REGISTERS; i++) {
        vm->registers[i] = 0;
    }
    vm->sp = 0;
    vm->pc = 0;
    vm->program_size = 0;
    for (int i = 0; i < PROGRAM_SIZE; i++) {
        vm->program[i] = 0;
    }
}

// Load the given program (array of ints) into the VM's memory.
// Returns 0 on success, or -1 if the program is too large.
int load_program(VM *vm, const int *program, size_t size) {
    if (size > PROGRAM_SIZE) {
        fprintf(stderr, "Error: Program size exceeds memory limit.\n");
        return -1;
    }
    for (size_t i = 0; i < size; i++) {
        vm->program[i] = program[i];
    }
    vm->program_size = size;
    return 0;
}

// Execute the loaded program.
void run_vm(VM *vm) {
    while (vm->pc < vm->program_size) {
        int opcode = vm->program[vm->pc];
        switch (opcode) {
            case OP_HALT: {
                // Halt execution.
                return;
            }
            case OP_PUSH: {
                if (vm->pc + 1 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_PUSH missing operand at PC %zu.\n", vm->pc);
                    return;
                }
                int value = vm->program[vm->pc + 1];
                if (vm->sp >= STACK_SIZE) {
                    fprintf(stderr, "Error: Stack overflow in OP_PUSH.\n");
                    return;
                }
                vm->stack[vm->sp++] = value;
                vm->pc += 2;
                break;
            }
            case OP_POP: {
                if (vm->pc + 1 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_POP missing operand at PC %zu.\n", vm->pc);
                    return;
                }
                int reg = vm->program[vm->pc + 1];
                if (reg < 0 || reg >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register %d in OP_POP.\n", reg);
                    return;
                }
                if (vm->sp <= 0) {
                    fprintf(stderr, "Error: Stack underflow in OP_POP.\n");
                    return;
                }
                vm->registers[reg] = vm->stack[--vm->sp];
                vm->pc += 2;
                break;
            }
            case OP_LOAD: {
                if (vm->pc + 2 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_LOAD missing operands at PC %zu.\n", vm->pc);
                    return;
                }
                int reg = vm->program[vm->pc + 1];
                int value = vm->program[vm->pc + 2];
                if (reg < 0 || reg >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register %d in OP_LOAD.\n", reg);
                    return;
                }
                vm->registers[reg] = value;
                vm->pc += 3;
                break;
            }
            case OP_ADD: {
                if (vm->pc + 2 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_ADD missing operands at PC %zu.\n", vm->pc);
                    return;
                }
                int reg_dest = vm->program[vm->pc + 1];
                int reg_src  = vm->program[vm->pc + 2];
                if (reg_dest < 0 || reg_dest >= NUM_REGISTERS ||
                    reg_src  < 0 || reg_src  >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register in OP_ADD.\n");
                    return;
                }
                vm->registers[reg_dest] += vm->registers[reg_src];
                vm->pc += 3;
                break;
            }
            case OP_SUB: {
                if (vm->pc + 2 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_SUB missing operands at PC %zu.\n", vm->pc);
                    return;
                }
                int reg_dest = vm->program[vm->pc + 1];
                int reg_src  = vm->program[vm->pc + 2];
                if (reg_dest < 0 || reg_dest >= NUM_REGISTERS ||
                    reg_src  < 0 || reg_src  >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register in OP_SUB.\n");
                    return;
                }
                vm->registers[reg_dest] -= vm->registers[reg_src];
                vm->pc += 3;
                break;
            }
            case OP_MUL: {
                if (vm->pc + 2 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_MUL missing operands at PC %zu.\n", vm->pc);
                    return;
                }
                int reg_dest = vm->program[vm->pc + 1];
                int reg_src  = vm->program[vm->pc + 2];
                if (reg_dest < 0 || reg_dest >= NUM_REGISTERS ||
                    reg_src  < 0 || reg_src  >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register in OP_MUL.\n");
                    return;
                }
                vm->registers[reg_dest] *= vm->registers[reg_src];
                vm->pc += 3;
                break;
            }
            case OP_DIV: {
                if (vm->pc + 2 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_DIV missing operands at PC %zu.\n", vm->pc);
                    return;
                }
                int reg_dest = vm->program[vm->pc + 1];
                int reg_src  = vm->program[vm->pc + 2];
                if (reg_dest < 0 || reg_dest >= NUM_REGISTERS ||
                    reg_src  < 0 || reg_src  >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register in OP_DIV.\n");
                    return;
                }
                if (vm->registers[reg_src] == 0) {
                    fprintf(stderr, "Error: Division by zero in OP_DIV.\n");
                    return;
                }
                vm->registers[reg_dest] /= vm->registers[reg_src];
                vm->pc += 3;
                break;
            }
            case OP_PRINT: {
                if (vm->pc + 1 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_PRINT missing operand at PC %zu.\n", vm->pc);
                    return;
                }
                int reg = vm->program[vm->pc + 1];
                if (reg < 0 || reg >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register in OP_PRINT.\n");
                    return;
                }
                printf("Register %d: %d\n", reg, vm->registers[reg]);
                vm->pc += 2;
                break;
            }
            case OP_JMP: {
                if (vm->pc + 1 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_JMP missing operand at PC %zu.\n", vm->pc);
                    return;
                }
                int address = vm->program[vm->pc + 1];
                if (address < 0 || (size_t)address >= vm->program_size) {
                    fprintf(stderr, "Error: Invalid jump address %d in OP_JMP.\n", address);
                    return;
                }
                vm->pc = address;
                break;
            }
            case OP_JMPZ: {
                if (vm->pc + 2 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_JMPZ missing operands at PC %zu.\n", vm->pc);
                    return;
                }
                int reg = vm->program[vm->pc + 1];
                int address = vm->program[vm->pc + 2];
                if (reg < 0 || reg >= NUM_REGISTERS) {
                    fprintf(stderr, "Error: Invalid register in OP_JMPZ.\n");
                    return;
                }
                if (address < 0 || (size_t)address >= vm->program_size) {
                    fprintf(stderr, "Error: Invalid jump address %d in OP_JMPZ.\n", address);
                    return;
                }
                if (vm->registers[reg] == 0) {
                    vm->pc = address;
                } else {
                    vm->pc += 3;
                }
                break;
            }
            case OP_CALL: {
                if (vm->pc + 1 >= vm->program_size) {
                    fprintf(stderr, "Error: OP_CALL missing operand at PC %zu.\n", vm->pc);
                    return;
                }
                int address = vm->program[vm->pc + 1];
                if (address < 0 || (size_t)address >= vm->program_size) {
                    fprintf(stderr, "Error: Invalid call address %d in OP_CALL.\n", address);
                    return;
                }
                if (vm->sp >= STACK_SIZE) {
                    fprintf(stderr, "Error: Stack overflow in OP_CALL.\n");
                    return;
                }
                // Push return address.
                vm->stack[vm->sp++] = vm->pc + 2;
                vm->pc = address;
                break;
            }
            case OP_RET: {
                if (vm->sp <= 0) {
                    fprintf(stderr, "Error: Stack underflow in OP_RET.\n");
                    return;
                }
                vm->pc = vm->stack[--vm->sp];
                break;
            }
            case OP_CALL_OS: {
                // Enter the nested OS shell.
                run_os();
                vm->pc += 1;
                break;
            }
            default: {
                fprintf(stderr, "Error: Unknown opcode %d at PC %zu.\n", opcode, vm->pc);
                return;
            }
        }
    }
}

