/*
* Copyright (c) 2026 Calvin Rose and contributors
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

/* AI-authored (P3h): run_vm's opcode handlers, one entry per opcode in
 * opcode order (index == enum value; every opcode from JOP_NOOP up to
 * JOP_INSTRUCTION_COUNT has a VM_OP handler). It builds both the
 * computed-goto table op_lookup and the switch that run_vm's native-entry
 * slow path dispatches through (see vm_native_sync in vm.c), so the two
 * cannot disagree. A new opcode adds its handler with VM_OP() in vm.c (or
 * vm_superops.h) and one X() line here; vm.c checks the count. */

#ifndef BENDER_VM_OP_LABELS_H_defined
#define BENDER_VM_OP_LABELS_H_defined

#define VM_OP_LIST(X) \
    X(JOP_NOOP) \
    X(JOP_ERROR) \
    X(JOP_TYPECHECK) \
    X(JOP_RETURN) \
    X(JOP_RETURN_NIL) \
    X(JOP_ADD_IMMEDIATE) \
    X(JOP_ADD) \
    X(JOP_SUBTRACT_IMMEDIATE) \
    X(JOP_SUBTRACT) \
    X(JOP_MULTIPLY_IMMEDIATE) \
    X(JOP_MULTIPLY) \
    X(JOP_DIVIDE_IMMEDIATE) \
    X(JOP_DIVIDE) \
    X(JOP_DIVIDE_FLOOR) \
    X(JOP_MODULO) \
    X(JOP_REMAINDER) \
    X(JOP_BAND) \
    X(JOP_BOR) \
    X(JOP_BXOR) \
    X(JOP_BNOT) \
    X(JOP_SHIFT_LEFT) \
    X(JOP_SHIFT_LEFT_IMMEDIATE) \
    X(JOP_SHIFT_RIGHT) \
    X(JOP_SHIFT_RIGHT_IMMEDIATE) \
    X(JOP_SHIFT_RIGHT_UNSIGNED) \
    X(JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE) \
    X(JOP_MOVE_FAR) \
    X(JOP_MOVE_NEAR) \
    X(JOP_JUMP) \
    X(JOP_JUMP_IF) \
    X(JOP_JUMP_IF_NOT) \
    X(JOP_JUMP_IF_NIL) \
    X(JOP_JUMP_IF_NOT_NIL) \
    X(JOP_GREATER_THAN) \
    X(JOP_GREATER_THAN_IMMEDIATE) \
    X(JOP_LESS_THAN) \
    X(JOP_LESS_THAN_IMMEDIATE) \
    X(JOP_EQUALS) \
    X(JOP_EQUALS_IMMEDIATE) \
    X(JOP_COMPARE) \
    X(JOP_LOAD_NIL) \
    X(JOP_LOAD_TRUE) \
    X(JOP_LOAD_FALSE) \
    X(JOP_LOAD_INTEGER) \
    X(JOP_LOAD_CONSTANT) \
    X(JOP_LOAD_UPVALUE) \
    X(JOP_LOAD_SELF) \
    X(JOP_SET_UPVALUE) \
    X(JOP_CLOSURE) \
    X(JOP_PUSH) \
    X(JOP_PUSH_2) \
    X(JOP_PUSH_3) \
    X(JOP_PUSH_ARRAY) \
    X(JOP_CALL) \
    X(JOP_TAILCALL) \
    X(JOP_RESUME) \
    X(JOP_SIGNAL) \
    X(JOP_PROPAGATE) \
    X(JOP_IN) \
    X(JOP_GET) \
    X(JOP_PUT) \
    X(JOP_GET_INDEX) \
    X(JOP_PUT_INDEX) \
    X(JOP_LENGTH) \
    X(JOP_MAKE_ARRAY) \
    X(JOP_MAKE_BUFFER) \
    X(JOP_MAKE_STRING) \
    X(JOP_MAKE_STRUCT) \
    X(JOP_MAKE_TABLE) \
    X(JOP_MAKE_TUPLE) \
    X(JOP_MAKE_BRACKET_TUPLE) \
    X(JOP_GREATER_THAN_EQUAL) \
    X(JOP_LESS_THAN_EQUAL) \
    X(JOP_NEXT) \
    X(JOP_NOT_EQUALS) \
    X(JOP_NOT_EQUALS_IMMEDIATE) \
    X(JOP_CANCEL) \
    X(JOP_IN_IMMEDIATE) \
    X(JOP_BAND_IMMEDIATE) \
    X(JOP_BOR_IMMEDIATE) \
    X(JOP_BXOR_IMMEDIATE) \
    X(JOP_MAKE_SCRATCH_TUPLE) \
    X(JOP_CALL_K) \
    X(JOP_CALL_I) \
    X(JOP_CALL_1) \
    X(JOP_ADD_NUM) \
    X(JOP_SUBTRACT_NUM) \
    X(JOP_MULTIPLY_NUM) \
    X(JOP_DIVIDE_NUM) \
    X(JOP_IS_LAZY_SEQ)

/* One designated op_lookup entry, one slow-path switch case, one count. */
#define VM_OP_LOOKUP_ENTRY(op) [op] = &&label_##op,
#define VM_OP_SWITCH_CASE(op) case op: goto label_##op;
#define VM_OP_COUNT_ONE(op) + 1

#endif
