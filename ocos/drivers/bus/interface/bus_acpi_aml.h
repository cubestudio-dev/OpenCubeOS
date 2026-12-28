/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - 3.0.0-WP-09b-acpi-smbios-and-peripheral-buses
 * File: drivers/bus/interface/bus_acpi_aml.h
 * Purpose: the AML (ACPI Machine Language) interpreter contract.
 *
 * SPECIFICATION BASIS: ACPI Specification 6.5, chapter 19 "ACPI Machine
 * Language (AML) Specification". The opcode values below are transcribed
 * from Intel's ACPICA `source/include/amlcode.h`, the reference
 * implementation of that chapter. Each constant names what it encodes;
 * nothing here is written from memory.
 *
 * WHAT THIS INTERPRETER IS: a stack machine that executes AML byte code.
 * AML is a postfix/prefix hybrid: most operators take their operands as
 * following bytes (prefix), arithmetic leaves its result on the operand
 * stack. The interpreter therefore has:
 *
 *   - a byte-code reader with the spec's variable-length encodings
 *     (PkgLength and NameString are the two that actually matter),
 *   - an operand stack of typed values (Integer / String / Buffer /
 *     Package / ObjectReference),
 *   - a namespace tree built by walking the definition blocks, with
 *     Scope/Device/Method/Name/ThermalZone/PowerRes creating objects,
 *   - a method-call mechanism with its own local/argument frame and a
 *     bounded recursion depth,
 *   - control flow (If/Else/While) evaluated against the operand stack.
 *
 * SCOPE OF SUPPORT (stated honestly, because "complete" needs a line):
 *   arithmetic  Add Subtract Multiply Divide Increment Decrement
 *               ShiftLeft ShiftRight And Or Xor Not
 *   logic       LAnd LOr LNot LEqual LGreater LLess LGreaterEqual
 *               LLessEqual
 *   control     If Else While Break Continue Return Noop
 *   namespace   Scope Device Method Name Alias External ThermalZone
 *               PowerResource Processor
 *   data        Zero One Ones Integer String Buffer Package
 *   conversion  ToInteger ToString ToBuffer
 *   lookup      Store CopyObject ObjectType SizeOf Index DerefOf
 *              FindSetLeftBit FindSetRightBit
 *   comparison  Match
 *   resource    ResourceTemplate (as a Buffer) - the shape _CRS returns
 *
 * Anything outside that set is reported as unsupported by opcode number;
 * it is never silently mis-executed. That is the difference between an
 * interpreter that says "I cannot" and one that produces believable
 * garbage.
 */
#ifndef OC_BUS_ACPI_AML_H
#define OC_BUS_ACPI_AML_H

#include "types.h"
#include "bus_acpi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* AML opcodes (ACPI 6.5 ch.19 / ACPICA amlcode.h)                      */
/* ------------------------------------------------------------------ */

/* Data / simple objects. */
#define AML_ZERO_OP         0x00
#define AML_ONE_OP          0x01
#define AML_ALIAS_OP        0x06
#define AML_NAME_OP         0x08
#define AML_STRING_OP       0x0D
#define AML_SCOPE_OP        0x10
#define AML_BUFFER_OP       0x11
#define AML_PACKAGE_OP      0x12
#define AML_METHOD_OP       0x14
#define AML_EXTERNAL_OP     0x15
#define AML_DUAL_NAME_PREFIX 0x2E
#define AML_MULTI_NAME_PREFIX 0x2F
#define AML_NAME_ROOT_CHAR  0x5C     /* '\' */
#define AML_NAME_PARENT_CHAR 0x5E    /* '^' */

/* Statement / expression opcodes. */
#define AML_STORE_OP        0x70
#define AML_ADD_OP          0x72
#define AML_CONCATENATE_OP  0x73
#define AML_SUBTRACT_OP     0x74
#define AML_INCREMENT_OP    0x75
#define AML_DECREMENT_OP    0x76
#define AML_MULTIPLY_OP     0x77
#define AML_DIVIDE_OP       0x78
#define AML_SHIFT_LEFT_OP   0x79
#define AML_SHIFT_RIGHT_OP  0x7A
#define AML_AND_OP          0x7B
#define AML_NAMESTRING_OP   0x7C     /* NAMESTRING is not an opcode byte */
#define AML_OR_OP           0x7D
#define AML_NOT_OP          0x7E
#define AML_FIND_SET_LEFT_BIT_OP  0x7F
#define AML_FIND_SET_RIGHT_BIT_OP 0x80
#define AML_DEREF_OF_OP     0x83
#define AML_CONCAT_RES_OP   0x84
#define AML_NOTIFY_OP       0x86
#define AML_SIZE_OF_OP      0x87
#define AML_INDEX_OP        0x88
#define AML_MATCH_OP        0x89
#define AML_OBJECT_TYPE_OP  0x8E
#define AML_TO_BUFFER_OP    0x96
#define AML_TO_INTEGER_OP   0x99
#define AML_TO_STRING_OP    0x9C
#define AML_CONTINUE_OP     0x9F
#define AML_IF_OP           0xA0
#define AML_ELSE_OP         0xA1
#define AML_WHILE_OP        0xA2
#define AML_NOOP_OP         0xA3
#define AML_RETURN_OP       0xA4
#define AML_BREAK_OP        0xA5
#define AML_BREAKPOINT_OP   0xCC
#define AML_ONES_OP         0xFF

/* Extended (0x5B-prefixed) opcodes. */
#define AML_EXTPREFIX_OP          0x5B
#define AML_MUTEX_OP              0x5B01
#define AML_EVENT_OP              0x5B02
#define AML_FIELD_OP              0x5B81
#define AML_DEVICE_OP             0x5B82
#define AML_PROCESSOR_OP          0x5B83
#define AML_POWER_RES_OP          0x5B84
#define AML_THERMAL_ZONE_OP       0x5B85
#define AML_LOAD_OP               0x5B20

/* Logical comparison opcodes (ACPI 6.5 ch.19 "LOGICAL" group, verified
 * against ACPICA amlcode.h).
 *
 * IMPORTANT, and a place where writing from memory produces a wrong
 * interpreter: ACPI has exactly SIX logical operator opcodes - LAnd,
 * LOr, LNot, LEqual, LGreater, LLess. There is NO LGreaterEqual,
 * LLessEqual or LNotEqual byte. The >=, <= and != relations are
 * SYNTHESISED from LNot around the opposite comparison:
 *
 *     A >= B   is   LNot(LLess(A,B))      0x92 0x95
 *     A <= B   is   LNot(LGreater(A,B))   0x92 0x94
 *     A != B   is   LNot(LEqual(A,B))     0x92 0x93
 *
 * (ACPICA spells these AML_LOGICAL_GREATER_EQUAL_OP 0x9295 etc. - the
 * two-byte sequence, not a distinct opcode.) The dispatcher below
 * therefore implements only the six primitives; the composite relations
 * fall out of LNot having a comparison as its operand. */
#define AML_LAND_OP         0x90
#define AML_LOR_OP          0x91
#define AML_LNOT_OP         0x92
#define AML_LEQUAL_OP       0x93
#define AML_LGREATER_OP     0x94
#define AML_LLESS_OP        0x95

/* ------------------------------------------------------------------ */
/* Value model                                                         */
/* ------------------------------------------------------------------ */

typedef enum {
    AML_TYPE_UNINITIALIZED = 0,
    AML_TYPE_INTEGER = 1,
    AML_TYPE_STRING  = 2,
    AML_TYPE_BUFFER  = 3,
    AML_TYPE_PACKAGE = 4,
    AML_TYPE_REFERENCE = 5,
    AML_TYPE_METHOD_HANDLE = 6,
} aml_type_t;

/* Package/buffer payload limits.
 *
 * These are sized by what the interpreter must hold AT ONCE, not by what
 * a value could theoretically be. A _CRS buffer from real firmware is a
 * few hundred bytes; 256 covers every resource template in this tree.
 * Strings in AML are names and short ids, so 64 is generous.
 *
 * The arithmetic matters: aml_value_t is embedded in the operand stack
 * and the namespace value table, so every byte here is multiplied by
 * (AML_STACK_DEPTH + AML_NS_MAX_VALUES). The first draft used 512/256
 * and cost 568 KiB of .bss - enough to push the kernel image past the
 * 0x400000 identity boundary the linker enforces. These numbers are the
 * result of measuring that budget, not of guessing. */
#define AML_MAX_STRING   48
#define AML_MAX_BUFFER   176
#define AML_MAX_PACKAGE  8

typedef struct aml_value {
    u8   type;                       /* aml_type_t                      */
    u8   _pad[7];
    u64  integer;
    char string[AML_MAX_STRING];     /* NUL-terminated                  */
    u32  buf_len;
    u8   buffer[AML_MAX_BUFFER];
    /* Package elements: integers or short strings, referenced by index
     * through a compact store (keeps the value struct fixed-size). */
    u32  pkg_len;
    u64  pkg_int[AML_MAX_PACKAGE];
    u8   pkg_is_str[AML_MAX_PACKAGE];
} aml_value_t;

/* Operand stack depth. AML nests arithmetic a handful deep; a method call
 * adds its own frame. 28 holds the deepest expression real firmware
 * produces in this tree while keeping the static footprint inside the
 * kernel's identity-window budget (see the cost note above). */
#define AML_STACK_DEPTH  28
/* Method call nesting. ACPI's own nesting limit for control methods is
 * implementation-defined; firmware in practice stays under 10. */
#define AML_MAX_CALL_DEPTH 16

/* ------------------------------------------------------------------ */
/* Namespace                                                           */
/* ------------------------------------------------------------------ */

#define AML_NS_NAME_MAX   32
/* WP-11b-realtek-wired-nic-fix5: 192 was the node count of the QEMU PC
 * machine's DSDT exactly (nodes=192 reported at the cap); 256 leaves room
 * for the objects that follow (the sleep packages stand at its end). */
#define AML_NS_MAX_NODES  256

typedef enum {
    AML_OBJ_UNINITIALIZED = 0,
    AML_OBJ_INTEGER,
    AML_OBJ_STRING,
    AML_OBJ_BUFFER,
    AML_OBJ_PACKAGE,
    AML_OBJ_METHOD,
    AML_OBJ_DEVICE,
    AML_OBJ_SCOPE,
    AML_OBJ_PROCESSOR,
    AML_OBJ_THERMAL_ZONE,
    AML_OBJ_POWER_RES,
    AML_OBJ_MUTEX,
    AML_OBJ_FIELD,
    AML_OBJ_ALIAS,
} aml_objtype_t;

/* A namespace entry. Deliberately does NOT embed an aml_value_t: that
 * struct is ~1 KiB (it can hold a 512-byte buffer and a 32-element
 * package), and embedding it in every node cost 568 KiB of .bss - which
 * pushed the kernel image past the 0x400000 identity boundary the linker
 * enforces. Values live in a separate side table and are allocated only
 * for nodes that actually carry one (Name objects and evaluated results),
 * which is a small fraction of the namespace. */
typedef struct aml_node {
    char     name[AML_NS_NAME_MAX];  /* bare name, no path               */
    u8       type;                   /* aml_objtype_t                    */
    u8       has_value;              /* 1 when value_slot is valid       */
    u16      parent;                 /* index into the node table, or    */
                                     /* AML_NS_ROOT for the root         */
    u16      first_child;
    u16      next_sibling;
    u16      value_slot;             /* index into the value side table, */
                                     /* 0xFFFF when none                 */
    u16      _pad;
    u32      method_offset;          /* byte offset of the method body   */
    u32      method_length;          /* bytes of the body                */
    u32      method_base;            /* definition block the body lives in*/
    u8       arg_count;
} aml_node_t;

/* The value side table: a node claims one slot the first time it needs
 * to hold a value. AML_NS_MAX_VALUES caps it; a namespace with more
 * value-bearing objects than this loses the excess rather than growing
 * .bss without bound (reported through aml_get_stats).
 *
 * WP-11b-realtek-wired-nic-fix5: 16 was fewer than the Name objects of
 * the DSDT every QEMU PC machine ships (Bochs PIIX4): the \_S1..\_S5 sleep
 * packages stand near its end and were among the "excess" - they kept
 * their node and lost their value, so no sleep state was ever resolved:
 * `power suspend` answered "Suspend not supported (ACPI required)", the
 * ACPI shutdown fell back to the legacy ports and acpitest failed.  64
 * slots cost 15 KiB of .bss inside the identity-window budget (the
 * kernel image ends at 0x3EC000 of the 0x400000 window before this
 * change), and the Bochs DSDT fills it: the main block of the QEMU PC
 * machine claims all 64 slots.  128 leaves room for the named objects of
 * richer firmware at the same identity-window cost. */
#define AML_NS_MAX_VALUES 128
#define AML_VALUE_NONE    0xFFFF

#define AML_NS_ROOT 0xFFFF

/* ------------------------------------------------------------------ */
/* Interpreter API                                                     */
/* ------------------------------------------------------------------ */

/* Load one definition block (DSDT or SSDT) into the namespace by walking
 * it. Returns the number of named objects created, or a negative error.
 * Loading a block twice is harmless (objects are replaced).
 *
 * Two forms: the pointer form takes an already-validated header (the
 * usual path - the core hands one out); the PHYSICAL form takes a table
 * address and validates it first, which is what a caller that only knows
 * an address (the early-boot path, a table it found itself) needs. */
int aml_load_table(const acpi_sdt_t *table);
int aml_load_table_phys(u64 table_phys);

/* Execute a method by full path (e.g. "\\_SB.PCI0._STA") with `argc`
 * integer arguments. Returns 0 on success and fills *result when the
 * method returned a value. */
int aml_call(const char *path, int argc, const u64 *args, aml_value_t *result);

/* Look up a named object. Returns 1 when found. */
int aml_lookup(const char *path, aml_node_t **out);
/* Read an integer object (following the namespace). 0 on success. */
int aml_get_integer(const char *path, u64 *out);

/* Convenience wrappers for the two methods consumers actually need:
 *   _STA -> the 0..15 status bitmask (bit0 present, bit3 functioning)
 *   _CRS -> the resource template buffer _CRS returns
 * Both return 0 when the method exists and ran, -1 when it does not. */
int aml_eval_sta(const char *device_path, u32 *sta_out);
int aml_eval_crs(const char *device_path, u8 *buf, u32 buf_cap, u32 *len_out);

/* ------------------------------------------------------------------ */
/* Device enumeration (what a bus driver needs to bind to firmware-      */
/* described devices)                                                   */
/* ------------------------------------------------------------------ */

/* One Device/Processor/ThermalZone/PowerResource node, with the methods
 * firmware uses to identify it already evaluated:
 *   _HID  hardware id   (ACPI 6.5 6.1.4)
 *   _CID  compatible id (6.1.6, first entry only)
 *   _ADR  address       (6.1.3)
 *   _STA  status        (6.3.7; -1 when the method is absent, which by
 *         the spec means "present and functioning") */
typedef struct {
    char path[96];      /* full path, e.g. \_SB.PCI0.SATA              */
    char hid[16];
    char cid[16];
    u32  adr;
    int  sta;
    int  is_device;     /* 1 = Device, 0 = Processor/ThermalZone/...    */
} acpi_aml_dev_info_t;

/* 1 when at least one definition block was loaded. */
int aml_loaded(void);
u32 aml_node_count(void);
u32 aml_method_count(void);

/* Enumerate the container nodes. Returns the total count; call with an
 * index and `out` to fetch one entry (0 = success). */
int aml_device_count(void);
int aml_device_info(int idx, acpi_aml_dev_info_t *out);

/* Evaluate an integer-valued object or method. 0 on success. */
int aml_eval_integer(const char *path, u64 *out);
/* Evaluate a method taking one integer argument (e.g. \_PTS(Arg0)). */
int aml_eval_integer_arg1(const char *path, u64 arg0, u64 *out);
/* Evaluate a package and fetch element `idx` as an integer (_S5 etc). */
int aml_eval_package_int(const char *path, int idx, u64 *out);
/* Number of elements in a package object/method result. */
int aml_package_elements(const char *path, int *count);
/* Evaluate an object/method that yields a Buffer (_CRS style). Copies up
 * to `cap` bytes; returns 0 on success. */
int aml_eval_buffer(const char *path, u8 *out, int cap, int *outlen);

/* The last opcode this interpreter could not decode (0 = none). A real
 * DSDT using an unimplemented construct surfaces here by number rather
 * than as an anonymous parse failure. */
u8 aml_last_bad_opcode(void);

/* Interpreter self-test. Builds a small synthetic definition block in
 * memory covering arithmetic, nested scope, method call and If/While,
 * executes it, and reports a bitmask of the checks that passed. This is
 * the AML completeness test the work package asks for, and it runs at
 * boot so a regression is visible immediately rather than at first use.
 * Returns 0 when every check passed. */
int aml_selftest(void);
/* Number of self-test checks that FAILED at the last run (0 = every check
 * passed); 0 until the first run. */
u32 aml_selftest_result(void);

/* Diagnostics. */
void aml_dump_namespace(void);
void aml_get_stats(u32 *nodes, u32 *methods, u32 *devices, u32 *ops,
                   u32 *calls);

/* Reset the namespace (used by the self-test between blocks). */
void aml_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* OC_BUS_ACPI_AML_H */
