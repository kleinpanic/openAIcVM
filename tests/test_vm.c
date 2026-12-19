// Unit tests for the bytecode interpreter in src/vm.c.
// Each test loads a small program, runs it and checks registers, the stack
// pointer and the program counter. Error cases print an "Error: ..." line to
// stderr (expected) and must stop at the faulting instruction.
#include <limits.h>
#include <stdio.h>
#include "vm.h"
#include "opcodes.h"

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

static void run(VM *vm, const int *prog, size_t n) {
    init_vm(vm);
    CHECK(load_program(vm, prog, n) == 0);
    run_vm(vm);
}

#define RUN(vm, prog) run(&(vm), (prog), sizeof(prog) / sizeof((prog)[0]))

static void test_arithmetic(void) {
    VM vm;
    const int prog[] = {
        OP_LOAD, 0, 7, OP_LOAD, 1, 5,
        OP_SUB, 0, 1,           // R0 = 2
        OP_LOAD, 2, 6,
        OP_MUL, 2, 0,           // R2 = 12
        OP_LOAD, 3, 4,
        OP_DIV, 2, 3,           // R2 = 3
        OP_ADD, 2, 1,           // R2 = 8
        OP_HALT
    };
    RUN(vm, prog);
    CHECK(vm.registers[0] == 2);
    CHECK(vm.registers[2] == 8);
}

static void test_loop(void) {
    // Sum 5+4+3+2+1 with JMPZ/JMP.
    VM vm;
    const int prog[] = {
        OP_LOAD, 0, 5,          //  0: counter
        OP_LOAD, 1, 0,          //  3: accumulator
        OP_LOAD, 2, 1,          //  6: constant 1
        OP_JMPZ, 0, 22,         //  9: exit when counter == 0
        OP_ADD, 1, 0,           // 12
        OP_SUB, 0, 2,           // 15
        OP_JMP, 9,              // 18
        OP_HALT,                // 20 (unused)
        OP_HALT,                // 21 (unused)
        OP_HALT                 // 22
    };
    RUN(vm, prog);
    CHECK(vm.registers[1] == 15);
    CHECK(vm.pc == 22);
}

static void test_call_ret_and_stack(void) {
    VM vm;
    const int prog[] = {
        OP_LOAD, 0, 30,         //  0
        OP_PUSH, 1, OP_PUSH, 2, //  3: push 1, push 2
        OP_POP, 4, OP_POP, 5,   //  7: R4 = 2, R5 = 1
        OP_CALL, 15,            // 11
        OP_HALT,                // 13
        OP_HALT,                // 14
        OP_LOAD, 3, 2,          // 15: function
        OP_MUL, 0, 3,           // 18
        OP_RET                  // 21
    };
    RUN(vm, prog);
    CHECK(vm.registers[0] == 60);
    CHECK(vm.registers[4] == 2);
    CHECK(vm.registers[5] == 1);
    CHECK(vm.sp == 0);
    CHECK(vm.pc == 13);
}

static void test_overflow_wraps(void) {
    VM vm;
    const int prog[] = { OP_LOAD, 0, INT_MAX, OP_LOAD, 1, 1, OP_ADD, 0, 1, OP_HALT };
    RUN(vm, prog);
    CHECK(vm.registers[0] == INT_MIN);
}

static void test_errors_stop_execution(void) {
    VM vm;

    const int pop_empty[] = { OP_POP, 0, OP_LOAD, 1, 9, OP_HALT };
    RUN(vm, pop_empty);
    CHECK(vm.pc == 0 && vm.registers[1] == 0);

    const int bad_ret[] = { OP_PUSH, 9999, OP_RET, OP_HALT };
    RUN(vm, bad_ret);
    CHECK(vm.pc == 2);

    const int ret_empty[] = { OP_RET, OP_HALT };
    RUN(vm, ret_empty);
    CHECK(vm.pc == 0);

    const int div_zero[] = { OP_LOAD, 0, 1, OP_DIV, 0, 1, OP_HALT };
    RUN(vm, div_zero);
    CHECK(vm.pc == 3 && vm.registers[0] == 1);

    const int div_ovf[] = { OP_LOAD, 0, INT_MIN, OP_LOAD, 1, -1, OP_DIV, 0, 1, OP_HALT };
    RUN(vm, div_ovf);
    CHECK(vm.pc == 6 && vm.registers[0] == INT_MIN);

    const int bad_reg[] = { OP_LOAD, NUM_REGISTERS, 1, OP_HALT };
    RUN(vm, bad_reg);
    CHECK(vm.pc == 0);

    const int bad_jump[] = { OP_JMP, -1, OP_HALT };
    RUN(vm, bad_jump);
    CHECK(vm.pc == 0);

    const int bad_opcode[] = { 99 };
    RUN(vm, bad_opcode);
    CHECK(vm.pc == 0);

    const int missing_operand[] = { OP_LOAD, 0 };
    RUN(vm, missing_operand);
    CHECK(vm.pc == 0 && vm.registers[0] == 0);

    // Push forever: must stop with a full stack, not write past it.
    const int push_forever[] = { OP_PUSH, 1, OP_JMP, 0 };
    RUN(vm, push_forever);
    CHECK(vm.sp == STACK_SIZE && vm.pc == 0);
}

static void test_program_too_large(void) {
    static VM vm;
    static int big[PROGRAM_SIZE + 1];
    init_vm(&vm);
    CHECK(load_program(&vm, big, PROGRAM_SIZE + 1) == -1);
}

static void test_stop_request(void) {
    VM vm;
    const int prog[] = { OP_LOAD, 0, 1, OP_HALT };
    vm_stop_requested = 1;
    RUN(vm, prog);
    vm_stop_requested = 0;
    CHECK(vm.registers[0] == 0);
}

int main(void) {
    test_arithmetic();
    test_loop();
    test_call_ret_and_stack();
    test_overflow_wraps();
    test_errors_stop_execution();
    test_program_too_large();
    test_stop_request();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("test_vm: all checks passed\n");
    return 0;
}
