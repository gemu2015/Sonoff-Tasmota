// Stack-based VM instruction set

export const Op = {
    // ─── Stack operations ─────────────────────
    NOP:            0x00,
    HALT:           0x01,
    PUSH_I32:       0x02,   // push 4-byte int32
    PUSH_F32:       0x03,   // push 4-byte float32
    PUSH_I8:        0x04,   // push 1-byte int (sign-extended to 32)
    PUSH_I16:       0x05,   // push 2-byte int (sign-extended to 32)
    POP:            0x06,
    DUP:            0x07,

    // ─── Integer arithmetic ───────────────────
    ADD:            0x10,
    SUB:            0x11,
    MUL:            0x12,
    DIV:            0x13,
    MOD:            0x14,
    NEG:            0x15,

    // ─── Float arithmetic ─────────────────────
    FADD:           0x18,
    FSUB:           0x19,
    FMUL:           0x1A,
    FDIV:           0x1B,
    FNEG:           0x1C,

    // ─── Bitwise ──────────────────────────────
    BIT_AND:        0x20,
    BIT_OR:         0x21,
    BIT_XOR:        0x22,
    BIT_NOT:        0x23,
    SHL:            0x24,
    SHR:            0x25,

    // ─── Comparison (result: 0 or 1) ──────────
    EQ:             0x30,
    NEQ:            0x31,
    LT:             0x32,
    GT:             0x33,
    LTE:            0x34,
    GTE:            0x35,
    FEQ:            0x36,
    FNEQ:           0x37,
    FLT:            0x38,
    FGT:            0x39,
    FLTE:           0x3A,
    FGTE:           0x3B,

    // ─── Logical ──────────────────────────────
    LOGIC_AND:      0x40,
    LOGIC_OR:       0x41,
    LOGIC_NOT:      0x42,

    // ─── Control flow ─────────────────────────
    JMP:            0x50,   // unconditional jump (2-byte offset)
    JZ:             0x51,   // jump if zero (2-byte offset)
    JNZ:            0x52,   // jump if not zero (2-byte offset)
    CALL:           0x53,   // call function (2-byte address)
    RET:            0x54,   // return from function
    RET_VAL:        0x55,   // return with value on stack
    CALL_INDIRECT:  0x56,   // pop addr from stack, call (function pointer)

    // ─── Variables ────────────────────────────
    LOAD_LOCAL:     0x60,   // push local[index] (1-byte index)
    STORE_LOCAL:    0x61,   // pop into local[index]
    LOAD_GLOBAL:    0x62,   // push global[index] (2-byte index)
    STORE_GLOBAL:   0x63,   // pop into global[index]
    STORE_GLOBAL_UDP:0x64,  // pop into global[index] + send via UDP (u16 index, u16 name_const)

    // ─── Arrays ───────────────────────────────
    LOAD_LOCAL_ARR: 0x68,   // push local_arr[base_idx][stack_top]
    STORE_LOCAL_ARR:0x69,   // pop val, pop idx, store to local_arr[base_idx]
    LOAD_GLOBAL_ARR:0x6A,   // push global_arr[base_idx][stack_top]
    STORE_GLOBAL_ARR:0x6B,  // pop val, pop idx, store to global_arr[base_idx]

    // ─── Type conversion ──────────────────────
    I2F:            0x70,   // int to float
    F2I:            0x71,   // float to int
    I2C:            0x72,   // int to char (mask 0xFF)

    // ─── Array address refs ────────────────
    ADDR_LOCAL:     0x78,   // push local array ref: (fp<<16)|base_idx
    ADDR_GLOBAL:    0x79,   // push global array ref: 0x80000000|base_idx

    // ─── Heap arrays ────────────────────────
    LOAD_HEAP_ARR:  0xA0,   // u8 handle; pop idx → push value
    STORE_HEAP_ARR: 0xA1,   // u8 handle; pop val, pop idx → store
    ADDR_HEAP:      0xA2,   // u8 handle → push heap ref: 0xC0000000|handle

    // ─── Runtime array ref (ref params) ────────
    LOAD_REF_ARR:   0xA3,   // u8 local_idx; pop idx → push *(resolveRef(local[local_idx])+idx)
    STORE_REF_ARR:  0xA4,   // u8 local_idx; pop val, pop idx → *(resolveRef(local[local_idx])+idx)=val

    // ─── Packed byte arrays (byte[], one byte per element) ─────────────
    // Element i is byte i of the region — the same memory an int32 array uses,
    // read differently. See tinyc/docs/BYTE_ARRAYS.md.
    LOAD_LOCAL_BYTE:  0xA8,  // u8 base_idx; pop idx → push byte
    STORE_LOCAL_BYTE: 0xA9,  // u8 base_idx; pop val, pop idx → store byte
    LOAD_GLOBAL_BYTE: 0xAA,  // u16 base_idx; pop idx → push byte
    STORE_GLOBAL_BYTE:0xAB,  // u16 base_idx; pop val, pop idx → store byte
    LOAD_HEAP_BYTE:   0xAC,  // u8 handle; pop idx → push byte
    STORE_HEAP_BYTE:  0xAD,  // u8 handle; pop val, pop idx → store byte
    LOAD_REF_BYTE:    0xAE,  // u8 local_idx; pop idx → push byte via ref
    STORE_REF_BYTE:   0xAF,  // u8 local_idx; pop val, pop idx → store byte via ref

    // ── Packed 16-bit arrays ───────────────────────────────────────────────
    // Two bytes per element: (n+1)/2 slots, element i at ((int16*)base)[i].
    // Half the RAM of an int[] at full sensor resolution. Signedness sits in
    // the LOAD, so the stores are shared between int16 and uint16.
    // See tinyc/docs/INT16_ARRAYS.md.
    LOAD_LOCAL_I16:   0xB6,  // u8 base_idx; pop idx → push sign-extended
    STORE_LOCAL_I16:  0xB7,  // u8 base_idx; pop val, pop idx → store 16 bits
    LOAD_GLOBAL_I16:  0xB8,  // u16 base_idx
    STORE_GLOBAL_I16: 0xB9,  // u16 base_idx
    LOAD_HEAP_I16:    0xBA,  // u8 handle
    STORE_HEAP_I16:   0xBB,  // u8 handle
    LOAD_REF_I16:     0xBC,  // u8 local_idx
    STORE_REF_I16:    0xBD,  // u8 local_idx
    LOAD_LOCAL_U16:   0xBE,  // u8 base_idx; pop idx → push 0..65535
    LOAD_GLOBAL_U16:  0xBF,  // u16 base_idx
    LOAD_HEAP_U16:    0xC0,  // u8 handle
    LOAD_REF_U16:     0xC1,  // u8 local_idx

    // ─── Watch variables ─────────────────────────
    STORE_WATCH:    0xA5,   // u16 varIdx, u16 shadowIdx, u16 writtenIdx — store with change tracking

    // ─── Heap array ref with slot offset ────────
    // Used for strcpy(arr[i].field, ...) where arr is a heap-resident struct
    // array: field_offset within the struct element is computed at runtime.
    // Pops the computed offset (int32 slots) from the stack; packs it into the
    // ref so all downstream string ops see the sub-array starting at that offset.
    ADDR_HEAP_OFF:  0xA6,   // u8 handle; pop offset → push ref: 0xC0000000|(offset<<16)|handle
    REF_OFF:        0xA7,   // pop off, pop ref → push ref advanced by off slots (tag-aware: heap refs add into the offset bits, local/global into the index; const-pool refs unchanged)

    // ── Superinstructions (0xB0+) ───────────────────────────────────────────
    // Fused opcode runs emitted by the peephole in codegen. They add NO
    // expressiveness: each must behave exactly like the sequence it replaces,
    // so the unfused form stays valid forever and a program means the same
    // thing either way.
    // ⚠️ APPEND-ONLY like the syscall table — a .tcb in the field encodes these
    // numbers. Never renumber, never redefine.
    LK32_OP_ST:     0xB3,   // (src u8, k i32, op u8, dst u8) wide-constant twin of LK_OP_ST
    LL_CMP_JZ:      0xB4,   // (a u8, b u8, cmp u8, target u16)  if !(La CMP Lb) goto target
    LK32_CMP_JZ:    0xB5,   // (a u8, k i32, cmp u8, target u16) if !(La CMP k)  goto target
                            //   the loop head — branch on FALSE, exactly like the JZ it replaces
    LK_OP_ST:       0xB1,   // (src u8, k i8, op u8, dst u8) locals[dst] = locals[src] OP k
    LL_OP_ST:       0xB2,   // (a u8, b u8, op u8, dst u8)   locals[dst] = locals[a] OP locals[b]
                            //   `op` is the ORDINARY opcode of the operation (ADD, MUL, ...), so ONE
                            //   superinstruction covers every operator instead of one per operator.
    INC_LOCAL:      0xB0,   // (idx u8, delta i8) locals[idx] += delta, no stack effect.
                            //   replaces LOAD_LOCAL·DUP·PUSH_I8·ADD·STORE_LOCAL·POP
    LLK_OP2_ST:     0xC2,   // (y u8, z u8, k i8, op_in u8, op_out u8, dst u8)
                            //   locals[dst] = locals[y] OP_OUT (locals[z] OP_IN k)
                            //   ⚠️ The ONE nested shape that actually occurs: across the 224
                            //   shipped examples it appears ten times, and EVERY time with an
                            //   i8 constant on the inside — never with three locals, never
                            //   with a wide constant (counted 2026-09-03). Hence exactly this
                            //   one opcode and no family, and no LLK32 twin: it would not have
                            //   fired in a single example.
                            //   Replaces LOAD_LOCAL·LOAD_LOCAL·PUSH_I8·<op>·<op>·STORE_LOCAL,
                            //   i.e. SIX opcodes in 10 bytes by one in 7.

    // ─── System calls ─────────────────────────
    SYSCALL:        0x80,   // syscall with 1-byte function ID
    SYSCALL2:       0x81,   // syscall with 2-byte function ID (extended range 256+)

    // ─── Constants ────────────────────────────
    LOAD_CONST:     0x90,   // load from constant pool (2-byte index)
};

// Reverse lookup for disassembly
export const OpName = {};
for (const [name, code] of Object.entries(Op)) {
    OpName[code] = name;
}

// Syscall IDs for ESP32 hardware abstraction
export const Syscall = {
    // GPIO
    PIN_MODE:       0,   // (pin, mode) -> void
    DIGITAL_WRITE:  1,   // (pin, val) -> void
    DIGITAL_READ:   2,   // (pin) -> int
    ANALOG_READ:    3,   // (pin) -> int
    ANALOG_WRITE:   4,   // (pin, val) -> void
    GPIO_INIT:      5,   // (pin, mode) -> void  (release from Tasmota + pinMode)
    // 1-Wire (native bit-bang in C)
    OW_SET_PIN:     6,   // (pin) -> void
    OW_RESET:       7,   // () -> int (1=presence)
    OW_WRITE:       8,   // (byte) -> void
    OW_READ:        9,   // () -> int (byte)
    OW_WRITE_BIT:   98,  // (bit) -> void
    OW_READ_BIT:    99,  // () -> int (0 or 1)
    OW_SEARCH_RESET: 204, // () -> void — reset search state
    OW_SEARCH:      205,  // (buf) -> int — search next ROM into buf[8]

    // Timing
    DELAY:          10,  // (ms) -> void
    DELAY_MICRO:    11,  // (us) -> void
    MILLIS:         12,  // () -> int
    MICROS:         13,  // () -> int
    TIMER_START:    14,  // (id, ms) -> void — start countdown timer
    TIMER_DONE:     15,  // (id) -> int — 1 if expired, 0 if running
    TIMER_STOP:     16,  // (id) -> void — cancel timer
    TIMER_REMAINING:17,  // (id) -> int — ms remaining (0 if done)

    // Serial
    SERIAL_BEGIN:   20,  // (rxpin, txpin, baud, config, bufsize) -> int (1=ok, -1=err, -2=pins busy)
    SERIAL_PRINT:   21,  // (str_const_id) -> void
    SERIAL_PRINT_INT: 22, // (val) -> void
    SERIAL_PRINT_FLOAT: 23, // (val) -> void
    SERIAL_PRINTLN: 24,  // (str_const_id) -> void
    SERIAL_READ:    25,  // () -> int (-1 if none)
    SERIAL_AVAILABLE: 26, // () -> int
    SERIAL_CLOSE:   27,  // () -> void
    SERIAL_WRITE_BYTE: 28, // (byte) -> void — write single raw byte
    SERIAL_WRITE_STR:  29, // (buf_ref) -> void — write string from char array
    SERIAL_WRITE_BUF:  18, // (buf_ref, len) -> void — write len bytes (binary safe)

    // Math
    MATH_ABS:       30,  // (val) -> int
    MATH_MIN:       31,  // (a, b) -> int
    MATH_MAX:       32,  // (a, b) -> int
    MATH_MAP:       33,  // (val, fromLo, fromHi, toLo, toHi) -> int
    MATH_RANDOM:    34,  // (min, max) -> int
    MATH_SQRT:      35,  // (val) -> float
    MATH_SIN:       36,  // (val) -> float
    MATH_COS:       37,  // (val) -> float
    MATH_FLOOR:     38,  // (val) -> int
    MATH_CEIL:      39,  // (val) -> int
    MATH_ROUND:     40,  // (val) -> int
    MATH_EXP:       198, // (val) -> float  — e^x
    MATH_LOG:       199, // (val) -> float  — natural logarithm
    MATH_POW:       19,  // (base, exp) -> float  — x^y
    MATH_ACOS:      123, // (val) -> float  — inverse cosine
    INT_BITS_TO_FLOAT: 49, // (int_bits) -> float — reinterpret int32 as IEEE754 float

    // String operations (work with array refs)
    STRLEN:         50,  // (ref) -> int
    STRCPY:         51,  // (dst_ref, src_ref) -> void
    STRCAT:         52,  // (dst_ref, src_ref) -> void
    STRCMP:          53,  // (ref_a, ref_b) -> int
    STR_PRINT:      54,  // (ref) -> void
    STRCPY_CONST:   55,  // (dst_ref, const_idx) -> void
    STRCAT_CONST:   56,  // (dst_ref, const_idx) -> void
    STR_FIND_CONST: 47,  // (haystack_ref, needle_const_idx) -> int (-1=not found)
    RESPONSE_CMND_STR: 48, // (const_idx) -> void — responseCmnd with string literal
    SPRINTF_INT:    57,  // (dst_ref, fmt_const_idx, int_val) -> int chars
    SPRINTF_FLT:    58,  // (dst_ref, fmt_const_idx, float_val) -> int chars
    SPRINTF_STR:    59,  // (dst_ref, fmt_const_idx, src_ref) -> int chars
    // sprintf append variants (append to existing string in dst)
    SPRINTF_INT_CAT:70,  // (dst_ref, fmt_const_idx, int_val) -> total len
    SPRINTF_FLT_CAT:71,  // (dst_ref, fmt_const_idx, float_val) -> total len
    SPRINTF_STR_CAT:72,  // (dst_ref, fmt_const_idx, src_ref) -> total len

    // Tasmota command
    TASM_CMD:       43,  // (const_idx_cmd, out_buf_ref) -> int response_length
    TASM_CMD_REF:   248, // (cmd_ref, out_buf_ref) -> int response_length — cmd from char array
    TASM_DEFER:     366, // (cmd_ref) -> void — push command into tc_defer_command queue (runs on main task between callbacks)
    TASM_DEFER_STR: 367, // (cmd_const_idx) -> void — defer a string-literal command

    // File I/O (work with const pool for filenames, array refs for buffers)
    FILE_OPEN:      60,  // (const_idx_path, mode) -> int handle (-1=err)
    FILE_CLOSE:     61,  // (handle) -> int (0=ok, -1=err)
    FILE_READ:      62,  // (handle, buf_ref, maxBytes) -> int bytes_read (-1=err)
    FILE_WRITE:     63,  // (handle, buf_ref, len) -> int bytes_written (-1=err)
    FILE_EXISTS:    64,  // (const_idx_path) -> int (1=yes, 0=no)
    FILE_DELETE:    65,  // (const_idx_path) -> int (0=ok, -1=err)
    // _REF variants: path from char array instead of string literal
    FILE_OPEN_REF:    224, // (path_ref, mode) -> int handle (-1=err)
    FILE_EXISTS_REF:  225, // (path_ref) -> int (1=yes, 0=no)
    FILE_DELETE_REF:  226, // (path_ref) -> int (0=ok, -1=err)
    // Directory listing (reuses file handle slots)
    FILE_OPENDIR:     227, // (const_idx_path) -> int handle (-1=err)
    FILE_OPENDIR_REF: 228, // (path_ref) -> int handle (-1=err)
    FILE_READDIR:     229, // (handle, name_buf_ref) -> int (1=entry, 0=end)
    FILE_RANGE:       260, // (handle, min_ref, max_ref) -> int total_rows
    FILE_SIZE:      66,  // (const_idx_path) -> int bytes (-1=err)
    FILE_FORMAT:    67,  // () -> int — format LittleFS (erases all data)
    FILE_MKDIR:     68,  // (const_idx_path) -> int (1=ok, 0=fail)
    FILE_RMDIR:     69,  // (const_idx_path) -> int (1=ok, 0=fail)
    FILE_SEEK:      73,  // (handle, offset, whence) -> int (1=ok, 0=fail)
    FILE_TELL:      79,  // (handle) -> int position (-1=err)
    FILE_DOWNLOAD:  220, // (const_idx_path, url_ref) -> int HTTP status code
    FILE_GET_STR:   221, // (dst_ref, handle, const_idx_delim, index, endChar) -> int strlen
    FILE_EXTRACT:   222, // (handle, from_ref, to_ref, col_offs, accum, arr_refs..., N) -> rows
    FILE_EXTRACT_FAST: 223, // same as above but seeks to saved position

    // Heap allocation
    HEAP_ALLOC:     80,  // pop size -> push handle (-1 on fail)
    HEAP_FREE:      81,  // pop handle -> void

    // File array I/O (tab-delimited text format)
    FILE_READ_ARR:  82,  // (arr_ref, handle) -> int element_count
    FILE_WRITE_ARR: 83,  // (arr_ref, handle, append) -> void
    FILE_LOG:       84,  // (const_idx_path, str_ref, limit) -> int file_size

    // Time / timestamp functions (Scripter-compatible formats)
    TIME_STAMP:     85,  // (buf_ref) -> int — get current Tasmota timestamp into char[]
    TIME_CONVERT:   86,  // (buf_ref, flg) -> int — convert format: 0=to web, 1=to German
    TIME_OFFSET:    87,  // (buf_ref, days, zeroFlag) -> int — add day offset, opt zero time
    TIME_TO_SECS:   88,  // (buf_ref) -> int — timestamp string to epoch seconds
    SECS_TO_TIME:   89,  // (buf_ref, secs) -> int — epoch seconds to timestamp string

    // Tasmota output (for callbacks — route to Tasmota APIs)
    RESPONSE_APPEND:    90,  // (char_ref) -> void — append to JSON telemetry
    WEB_SEND:           91,  // (char_ref) -> void — send to web page
    WEB_FLUSH:          92,  // () -> void — flush web content buffer
    RESPONSE_APPEND_STR:93,  // (const_idx) -> void — append string literal to JSON
    WEB_SEND_STR:       94,  // (const_idx) -> void — send string literal to web page
    LOG:                95,  // (char_ref) -> void — AddLog to Tasmota console
    LOG_STR:            96,  // (const_idx) -> void — AddLog string literal
    LOG_LEVEL:          269, // (level, char_ref) -> void — AddLog with explicit level
    LOG_LEVEL_STR:      270, // (level, const_idx) -> void — AddLog string literal with level
    LGETSTRING:         97,  // (index, dst_ref) -> int length — get localized string

    // UDP multicast (Scripter-compatible, 239.255.255.250:1999)
    UDP_SEND:       100, // (const_idx_name, float_val) -> void — send =>name=value
    UDP_RECV:       101, // (const_idx_name) -> float — last received value (0 if none)
    UDP_READY:      102, // (const_idx_name) -> int — 1 if value received since last read
    UDP_SEND_ARRAY: 103, // (const_idx_name, arr_ref, count) -> void — send float array
    UDP_RECV_ARRAY: 104, // (const_idx_name, arr_ref, maxcount) -> int — recv float array
    UDP_SEND_STR:   149, // (const_idx_name, str_ref) -> void — send =>name=string (ASCII mode)

    // I2C bus — sensor driver support (bus: 0 or 1)
    I2C_READ8:      105, // (addr, reg, bus) -> int — read 1 byte from register
    I2C_WRITE8:     106, // (addr, reg, val, bus) -> int — write 1 byte, returns 1=ok
    I2C_READ_BUF:   107, // (addr, reg, buf_ref, len, bus) -> int — read bytes into char[]
    I2C_WRITE_BUF:  108, // (addr, reg, buf_ref, len, bus) -> int — write bytes from char[]
    I2C_EXISTS:     109, // (addr, bus) -> int — 1 if device responds on bus
    I2C_SET_DEVICE: 127, // (addr, bus) -> int — check available & responsive (not claimed)
    I2C_SET_FOUND:  128, // (addr, const_type, bus) -> void — register as claimed + log
    I2C_READ_RS:    129, // (addr, reg, buf_ref, len, bus) -> int — repeated START read (SMBus)
    I2C_READ_BUF0:  112, // (addr, buf_ref, len, bus) -> int — read without register byte
    I2C_WRITE0:     113, // (addr, reg, bus) -> int — write register only, no data
    I2C_FREE:       249, // (addr, bus) -> void — release claimed I2C address
    WEB_CHART_SIZE: 233, // (width, height) -> void — set chart div size in pixels
    WEB_CHART_TBASE: 261, // (minutes) -> void — set time base offset from "now"
    WEB_CHART_JS:   354, // (js_str) -> void — attach script JS to the last WebChart (runs in draw scope with dt,o,el; set o.done to take over the draw)
    WEB_CHART_Q:    545, // (scale, offset) -> void — affine decode for the NEXT WebChart: value = raw * scale + offset. ONE-SHOT. Lets a chart be fed from a packed byte[] instead of a float[].

    // Console command callback
    ADD_COMMAND:    45, // (const_idx_prefix) -> void — register command prefix
    RESPONSE_CMND: 46, // (buf_ref) -> void — send console response

    // General-purpose UDP (Scripter-compatible udp() function, modes 0-7)
    UDP_FUNC:       126, // (args..., mode) -> int — general-purpose UDP dispatcher

    // SPI bus — sensor/display driver support
    SPI_INIT:       120, // (sclk, mosi, miso, speed_mhz) -> int — init SPI, returns 1=ok
    SPI_SET_CS:     121, // (index, pin) -> void — set CS pin for slot (1-4)
    SPI_TRANSFER:   122, // (cs, buf_ref, len, mode) -> int — transfer bytes, returns len

    // Smart Meter (SML) — read/write meter values when USE_SML is defined
    SML_GET:        110, // (index) -> float — get meter value (1-based, 0=count)
    SML_GETSTR:     111, // (index, buf_ref) -> int — get meter ID string into buf
    SML_WRITE:      114, // (meter, buf_ref) -> int — send hex sequence to meter
    SML_READ:       115, // (meter, buf_ref) -> int — read raw meter buffer into buf
    SML_SETBAUD:    116, // (meter, baud) -> int — change meter baud rate
    SML_SETWSTR:    117, // (meter, buf_ref) -> int — set async write string for next send
    SML_SETOPT:     118, // (options) -> int — set SML global options
    SML_GETV:       119, // (sel) -> int — get/reset data valid flags
    SML_WRITE_STR:  124, // (meter, const_idx) -> int — send string literal to meter
    SML_SETWSTR_STR:125, // (meter, const_idx) -> int — set async write from string literal

    // String manipulation
    STR_TOKEN:      74,  // (dst_ref, src_ref, delim_char, n) -> int — get nth token
    STR_SUB:        75,  // (dst_ref, src_ref, pos, len) -> int — substring
    STR_FIND:       76,  // (haystack_ref, needle_ref) -> int — find position (-1=not found)
    STR_TO_INT:     77,  // (src_ref) -> int — parse string to integer (atoi)
    STR_TO_FLOAT:   78,  // (src_ref) -> float — parse string to float (atof)

    // Tasmota sensor JSON parsing
    SENSOR_GET:     132, // (const_idx_path) -> float — read sensor by JSON path

    // HTTP
    HTTP_GET:       140, // (url_ref, response_ref) -> int length
    HTTP_POST:      141, // (url_ref, data_ref, response_ref) -> int length
    HTTP_HEADER:    142, // (name_ref, value_ref) -> void
    WEB_PARSE:      143, // (src_ref, delim_const, index, dst_ref) -> int length
    WEB_SEND_JSON_ARRAY: 148, // (arr_ref, count) -> void — send float array as JSON integer array

    // WebUI widgets (generate HTML in WebUI() callback)
    WEB_BUTTON:     150, // (gidx, label_ref) -> void — toggle button
    WEB_SLIDER:     151, // (gidx, min, max, label_ref) -> void — range slider
    WEB_CHECKBOX:   152, // (gidx, label_ref) -> void — checkbox
    WEB_TEXT:        153, // (gidx, maxlen, label_ref) -> void — text input
    WEB_NUMBER:     154, // (gidx, min, max, label_ref) -> void — number input
    WEB_PULLDOWN:   155, // (gidx, options_ref, label_ref) -> void — select dropdown
    WEB_RADIO:      156, // (gidx, options_ref, label_ref) -> void — radio buttons
    WEB_TIME:       157, // (gidx, label_ref) -> void — time input (HHMM)
    WEB_PAGE_LABEL: 158, // (page_num, label_ref) -> void — register page with button label
    WEB_PAGE:       159, // () -> int — returns current page number being rendered
    WEB_SEND_FILE:  160, // (filename_ref) -> void — send file contents to web page
    WEB_ON:         161, // (handler_num, url_ref) -> void — register custom web endpoint
    WEB_HANDLER:    162, // () -> int — returns current web handler number
    WEB_ARG:        163, // (name_ref, buf_ref) -> int — get HTTP arg into buffer
    MDNS:           164, // (name_ref, mac_ref, type_ref) -> int — register mDNS service
    WEB_CONSOLE_BUTTON: 165, // (url_const, label_const) -> void — add button to Utilities menu
    WEB_CHART:          166, // (type, title_const, unit_const, color, pos, count, array_ref, decimals, interval, ymin, ymax) -> void
    PLUGIN_QUERY:       167, // (dst_ref, index, p1, p2) -> strlen — Plugin_Query(index, (p1<<8)|p2, 0)
    SORT_ARRAY:         168, // (arr_ref, count, flags) -> void — sort array (flags: 0=int asc, 1=float asc, 2=int desc, 3=float desc)

    // Webcam (ESP32 — requires USE_WEBCAM)
    CAM_CONTROL:        169, // (sel, p1, p2) -> int — multiplexed webcam control
    CAM_INIT_PINS:      206, // (pins_ref, format, framesize, quality) -> int — init camera with custom pins

    // Hardware register peek/poke (ESP32 memory-mapped I/O)
    PEEK_REG:           207, // (addr) -> int — read 32-bit from memory-mapped address
    POKE_REG:           208, // (addr, val) -> void — write 32-bit to memory-mapped address

    // Tasmota info getters
    TASM_GET_STR:       209, // (sel, buf_ref) -> int — get Tasmota string info
    TASM_POWER:         217, // (index) -> int — power state of relay (0-based)
    TASM_SWITCH:        218, // (index) -> int — switch state (0-based)
    TASM_COUNTER:       219, // (index) -> int — pulse counter (0-based)

    // Display drawing (direct renderer calls — requires USE_DISPLAY)
    DSP_TEXT:       170, // (buf_ref) -> void — raw DisplayText command string
    DSP_CLEAR:      171, // () -> void — clear display
    DSP_POS:        172, // (x, y) -> void — set draw position
    DSP_FONT:       173, // (f) -> void — set font (0-7)
    DSP_SIZE:       174, // (s) -> void — set text size
    DSP_COLOR:      175, // (fg, bg) -> void — set fg/bg color (16-bit 565)
    DSP_DRAW:       176, // (buf_ref) -> void — draw string at current pos
    DSP_PIXEL:      177, // (x, y) -> void — draw pixel
    DSP_LINE:       178, // (x1, y1) -> void — draw line from pos to (x1,y1)
    DSP_RECT:       179, // (w, h) -> void — draw rectangle at pos
    DSP_FILL_RECT:  180, // (w, h) -> void — draw filled rectangle at pos
    DSP_CIRCLE:     181, // (r) -> void — draw circle at pos
    DSP_FILL_CIRCLE:182, // (r) -> void — draw filled circle at pos
    DSP_HLINE:      183, // (w) -> void — horizontal line from pos
    DSP_VLINE:      184, // (h) -> void — vertical line from pos
    DSP_ROUND_RECT: 185, // (w, h, r) -> void — rounded rectangle
    DSP_FILL_RRECT: 186, // (w, h, r) -> void — filled rounded rectangle
    DSP_TRIANGLE:   187, // (x1, y1, x2, y2) -> void — triangle from pos
    DSP_FILL_TRI:   188, // (x1, y1, x2, y2) -> void — filled triangle
    DSP_DIM:        189, // (val) -> void — set brightness (0-15)
    DSP_ONOFF:      190, // (on) -> void — display on/off
    DSP_UPDATE:     191, // () -> void — update display (e-paper refresh)
    DSP_PICTURE:    192, // (filename_const, scale) -> void — draw image file at pos
    DSP_WIDTH:      193, // () -> int — display width in pixels
    DSP_HEIGHT:     194, // () -> int — display height in pixels
    DSP_TEXT_STR:   195, // (const_idx) -> void — DisplayText from string literal
    DSP_DRAW_STR:   196, // (const_idx) -> void — draw string literal at current pos
    DSP_PAD:        197, // (n) -> void — set text padding for dspDraw (0=off)
    DSP_LOAD_IMG:   262, // (filename_const) -> int — load JPG to PSRAM, returns slot (0-3, -1=err)
    DSP_IMG_RECT:   263, // (slot, sx, sy, dx, dy, w, h) -> void — push sub-rect from image to screen
    DSP_IMG_WIDTH:  264, // (slot) -> int — get image width
    DSP_IMG_HEIGHT: 265, // (slot) -> int — get image height
    DSP_TEXT_WIDTH: 266, // (len) -> int — get pixel width for len chars in current font
    DSP_TEXT_HEIGHT:267, // () -> int — get pixel height for current font
    DSP_IMG_TEXT:   268, // (slot, x, y, color, fieldw, align, buf_ref) -> void — composite text on image
    DSP_LOAD_IMG_CAM: 277, // (cam_slot) -> img_slot  (-1=err)
    DSP_IMG_TEXT_BURN:278, // (slot,x,y,col,fldw,align,buf) -> void (mutates image)
    DSP_IMG_TO_CAM:   279, // (img_slot,cam_slot,quality) -> bytes  (-1=err)

    // RGB565 canvas / image slots — draw dsp* primitives into PSRAM buffers
    IMG_CREATE:     328, // (w, h) -> int slot (0..3, -1=err) — alloc blank canvas in PSRAM
    IMG_BEGIN_DRAW: 329, // (slot) -> void — redirect renderer so dsp* draws into canvas
    IMG_END_DRAW:   330, // () -> void — restore panel renderer
    IMG_CLEAR:      331, // (slot, color_rgb565) -> void — fast fill of canvas
    IMG_BLIT:       332, // (dst, src, sx, sy, dx, dy, w, h) -> void — canvas->canvas rect copy
    IMG_INVALIDATE: 333, // (slot, x, y, w, h) -> void — union rect into slot's dirty region
    IMG_FLUSH:      334, // (slot, panel_x, panel_y) -> void — push dirty region to panel + clear

    // Cross-VM shared key/value store (driver-global, mutex-protected)
    SHARE_SET_INT:  340, // (key_const_idx, val)     -> void
    SHARE_GET_INT:  341, // (key_const_idx)          -> int  (0 if missing)
    SHARE_SET_FLT:  342, // (key_const_idx, val)     -> void
    SHARE_GET_FLT:  343, // (key_const_idx)          -> float (0.0 if missing)
    SHARE_SET_STR:  344, // (key_const_idx, src_ref) -> void
    SHARE_GET_STR:  345, // (key_const_idx, dst_ref) -> int  chars copied
    SHARE_HAS:      346, // (key_const_idx)          -> int  0/1
    SHARE_DELETE:   347, // (key_const_idx)          -> int  1 if removed
    SHARE_DUMP:     352, // ()                       -> int  number of live entries
    SHARE_SET_FLT_KEY: 353, // (key_ref, val)        -> void  like shareSetFloat but key is a runtime char[] (or literal)
    PERSIST_DUMP:   395, // ()                       -> int  number of persist entries (logs each)
    DMX_WRITE:      396, // (channel, value)         -> void  set DMX512 slot (1..512) to 0..255; TX-only
    DMX_INIT:       397, // (gpio)                   -> int   configure DMX512 TX on an RMT channel at GPIO (no UART); 1=ok 0=fail
    // Matter data-model scripting (USE_MATTER_C) — append-only, never renumber
    MTR_ADD:        398, // (deviceType)             -> int   matterAdd(): new endpoint id (<0 err)
    MTR_CLUSTER:    399, // (ep, clusterId)          -> void  matterCluster(): add a cluster
    MTR_ATTR:       400, // (ep, cl, attrId, type)   -> void  matterAttr(): declare attribute
    MTR_SET:        401, // (ep, cl, attr, value)    -> void  matterSet(): publish a value
    MTR_GET:        402, // (ep, cl, attr)           -> int   matterGet(): cached value (0 if absent)
    MTR_START:      403, // ()                       -> int   matterStart(): advertise + commission, 0=ok
    MTR_RESET:      404, // ()                       -> void  matterReset(): clear data model to root
    // Addressable RGB LED (WS2812/SK6812) via RMT — no USE_LIGHT / template
    RGB_LED:        405, // (gpio, 0xRRGGBB)         -> int   rgbLed(): drive one WS2812 pixel; 1=ok
    MTR_SETF:       406, // (ep,cl,attr,fval,scale)  -> void  matterSetFloat(): store round(fval*scale) as int64 (temp/power)
    MTR_EVENT:      407, // (ep,cl,eventId,a,b)      -> void  matterEvent(): emit a Matter event (Generic Switch buttons)
    MTR_NAME:       408, // (ep, name)               -> void  matterName(): name an endpoint (bridge -> Apple Home accessory title)
    // BLE scan/observe (firmware: USE_TINYC_BLE -> USE_BLE_ESP32). 416-424 reserved for GATT client.
    BLE_SCAN:       409, // (ms)                     -> int   bleScan(): start capturing adverts (clears queue; ms>0 auto-stops)
    BLE_SCAN_STOP:  410, // ()                       -> int   bleScanStop(): stop capturing
    BLE_NEXT:       411, // ()                       -> int   bleNext(): pop next advert into current; 1=got one, 0=empty
    BLE_MAC:        412, // (buf)                    -> int   bleMac(): write 6 MAC bytes into buf[0..5]; returns 6
    BLE_RSSI:       413, // ()                       -> int   bleRssi(): RSSI of current advert (dBm, negative)
    BLE_NAME:       414, // (buf)                    -> int   bleName(): copy advert local name into char[]; returns len
    BLE_MFG:        415, // (buf)                    -> int   bleMfg(): write manufacturer-data bytes into buf; returns len
    // GATT client (non-blocking): bleTarget() then bleReadStart()/bleWriteStart(), poll bleDone(), bleResult().
    BLE_ADDRTYPE:   416, // ()                       -> int   bleAddrType(): addr type of current advert (0=public, else random)
    BLE_TARGET:     417, // (mac, addrtype, svc16)   -> int   bleTarget(): set GATT target address + service UUID
    BLE_READ_START: 418, // (notify16)               -> int   bleReadStart(): connect + subscribe notify char; 1=started, <0=busy
    BLE_WRITE_START:419, // (chr16, buf, len)        -> int   bleWriteStart(): connect + write char; 1=started, <0=busy
    BLE_DONE:       420, // ()                       -> int   bleDone(): 0=pending, >0=result len, <0=failed
    BLE_RESULT:     421, // (buf)                    -> int   bleResult(): copy received notify/read bytes; returns len
    // BLE "SPP" — a PERSISTENT GATT-client connection for continuous serial-style traffic
    // (BlueRadios/Nordic-UART-style peripherals). The client above connects, does ONE
    // read/write/notify-wait, then disconnects — fine for a device that wakes, reports,
    // and sleeps, but wrong for a stream: the link drops before a second sample can ever
    // notify. UUIDs here are STRING literals (16-bit "180a" or full 128-bit) — a
    // proprietary UART-style service is essentially always 128-bit, which the one-shot
    // family's int16 svc/chr cannot reach at all.
    BLE_SPP_TARGET: 535, // (mac, addrtype, svc_uuid) -> int   bleSppTarget(): set persistent target
    BLE_SPP_CONNECT:536, // ()                        -> int   bleSppConnect(): BLOCKS -- TaskLoop only
    BLE_SPP_STATE:  537, // ()                        -> int   bleSppState(): 1=connected, 0=not
    BLE_SPP_SUB:    538, // (notify_uuid)             -> int   bleSppSub(): subscribe notify/indicate
    BLE_SPP_AVAIL:  539, // ()                        -> int   bleSppAvailable(): queued notify bytes
    BLE_SPP_READ:   540, // (buf, max)                -> int   bleSppRead(): drain the notify ring
    BLE_SPP_WRITE:  541, // (chr_uuid, buf, len)      -> int   bleSppWrite(): write WITHOUT disconnecting
    BLE_SPP_CLOSE:  542, // ()                        -> int   bleSppClose(): disconnect
    // One-shot: connect, list every service+characteristic (UUID + R/W/N/I) as text,
    // disconnect. Run this FIRST against an unknown device -- a proprietary UUID has no
    // datasheet lookup, the device has to be asked.
    BLE_GATT_DUMP:  543, // (mac, addrtype, out_buf)  -> int   bleGattDump(): text length
    JSON_NUM:       422, // (src_ref, path_ref)           -> float  jsonNum(): parse JSON in src by '#'-path, return numeric value
    JSON_STR:       423, // (src_ref, path_ref, dst_ref)  -> int    jsonStr(): parse JSON string value into dst, return length (-1 absent)
    VAR_IDX:        424, // (var_ref)                     -> int    varIdx(): global index of a var (for hand-built tcbtn/seva/siva HTML)
    WEB_BUTTON_V:   425, // (var_ref, label_ref)          -> void   webButtonV(): like webButton but RUNTIME label (char[])
    WEB_SLIDER_V:   426, // (var_ref, min, max, label_ref)-> void   webSliderV(): like webSlider but RUNTIME label (char[])
    FAST_MUX:       427, // (flag, time, buf_ref, len)    -> int    fastMux(): HW-timer GPIO multiplexer (classic ESP32 / ESP32-S3 + USE_TINYC_FAST_MUX; -1 if not built)
    // BLE GATT server (peripheral) — device-as-peripheral so a phone connects. props: BLE_READ|BLE_WRITE|BLE_NOTIFY.
    BLE_SRV_INIT:    428, // (name)              -> int   bleServer(): begin server config + adv name
    BLE_SRV_SERVICE: 429, // (uuid)              -> int   bleService(): service UUID (16-bit "180a" or full 128-bit)
    BLE_SRV_CHAR:    430, // (uuid, props)       -> int   bleChar(): add characteristic; returns handle (>=0) or -1
    BLE_SRV_GO:      431, // ()                  -> int   bleServerStart(): build service + start advertising
    BLE_SRV_CONN:    432, // ()                  -> int   bleConnected(): 1 if a central is connected
    BLE_SRV_WRITTEN: 433, // (h)                 -> int   bleCharWritten(): bytes the central wrote since last read, else 0
    BLE_SRV_READ:    434, // (h, buf)            -> int   bleCharRead(): copy the written bytes; returns len
    BLE_SRV_SET:     435, // (h, buf, len)       -> int   bleCharSet(): set the value a central reads
    BLE_SRV_NOTIFY:  436, // (h, buf, len)       -> int   bleNotify(): set value + notify the subscribed central
    BLE_SRV_STOP:    437, // ()                  -> int   bleServerStop(): stop advertising + tear down
    // LVGL on-device GUI (firmware: USE_TINYC_LVGL -> USE_LVGL + USE_UNIVERSAL_DISPLAY). 452-499 reserved for widgets/events.
    LVGL_INIT:      450, // ()                            -> int    lvglInit(): start LVGL on the panel (idempotent); returns 1 if active
    LVGL_ACTIVE:    451, // ()                            -> int    lvglActive(): 1 if LVGL is running, else 0
    LVGL_OBJ:           452, // (parent)            -> int   lvglObj(): base container; parent 0 = active screen
    LVGL_LABEL:         453, // (parent)            -> int   lvglLabel()
    LVGL_BUTTON:        454, // (parent)            -> int   lvglButton()
    LVGL_SET_POS:       455, // (h,x,y)             -> void  lvglSetPos()
    LVGL_SET_SIZE:      456, // (h,w,ht)            -> void  lvglSetSize()
    LVGL_ALIGN:         457, // (h,align,dx,dy)     -> void  lvglAlign() — align: 9=CENTER,1=TOP_LEFT,5=BOTTOM_MID
    LVGL_SET_TEXT:      458, // (h,str)             -> void  lvglSetText() (label text)
    LVGL_SET_BG_COLOR:  459, // (h,rgb888)          -> void  lvglSetBgColor()
    LVGL_SET_TEXT_COLOR:460, // (h,rgb888)          -> void  lvglSetTextColor()
    LVGL_EVENT_ENABLE:  461, // (h,filter)          -> void  lvglEventEnable() — LVGL9.5 codes: 0=ALL,4=SHORT_CLICKED,10=CLICKED,11=RELEASED,35=VALUE_CHANGED
    LVGL_EVENT:         462, // ()                  -> int   lvglEvent(): pop next event; 1=got,0=empty
    LVGL_EVENT_OBJ:     463, // ()                  -> int   lvglEventObj(): handle of current event
    LVGL_EVENT_CODE:    464, // ()                  -> int   lvglEventCode(): code of current event
    LVGL_DELETE:        465, // (h)                 -> int   lvglDelete()
    LVGL_CLEAN:         466, // (h)                 -> int   lvglClean(): delete children
    LVGL_SLIDER:        467, // (parent)            -> int   lvglSlider()
    LVGL_BAR:           468, // (parent)            -> int   lvglBar()
    LVGL_ARC:           469, // (parent)            -> int   lvglArc()
    LVGL_SWITCH:        470, // (parent)            -> int   lvglSwitch()
    LVGL_CHECKBOX:      471, // (parent)            -> int   lvglCheckbox()
    LVGL_SET_VALUE:     472, // (h,v,anim)          -> void  lvglSetValue() (slider/bar/arc)
    LVGL_GET_VALUE:     473, // (h)                 -> int   lvglGetValue()
    LVGL_SET_RANGE:     474, // (h,min,max)         -> void  lvglSetRange()
    LVGL_SET_CHECKED:   475, // (h,on)              -> void  lvglSetChecked() (switch/checkbox)
    LVGL_IS_CHECKED:    476, // (h)                 -> int   lvglIsChecked()
    LVGL_SET_STYLE_INT: 477, // (h,prop,val)        -> void  lvglSetStyleInt() — prop:120=RADIUS,56=BORDER_WIDTH,112=OPA
    LVGL_CHART:         478, // (parent)            -> int   lvglChart()
    LVGL_CHART_TYPE:    479, // (h,type)            -> void  lvglChartType() — 1=LINE, 2=BAR
    LVGL_CHART_SERIES:  480, // (chart,rgb)         -> int   lvglChartSeries()
    LVGL_CHART_NEXT:    481, // (chart,series,v)    -> void  lvglChartNext()
    LVGL_CHART_RANGE:   482, // (chart,axis,min,max)-> void  lvglChartRange() — axis 0=PRIMARY_Y
    LVGL_CHART_COUNT:   483, // (chart,n)           -> void  lvglChartCount()
    LVGL_IMAGE:         484, // (parent)            -> int   lvglImage()
    LVGL_IMAGE_SRC:     485, // (h,path)            -> void  lvglImageSrc() — LVGL FS path
    LVGL_SCREEN_CREATE: 486, // ()                  -> int   lvglScreenCreate() — detached screen
    LVGL_SCREEN_LOAD:   487, // (h)                 -> void  lvglScreenLoad()
    LVGL_SCREEN_LOAD_ANIM:488,//(h,anim,ms)         -> void  lvglScreenLoadAnim() — anim:5=MOVE_LEFT,6=MOVE_RIGHT,9=FADE_IN
    LVGL_IMAGE_ANGLE:   489, // (h,deci_deg)         -> void  lvglImageAngle() — rotate image, 0.1° units (3600=360°)
    LVGL_IMAGE_PIVOT:   490, // (h,x,y)              -> void  lvglImagePivot() — rotation pivot, px from image top-left
    TOUCH_GET:          492, // (sel)                -> int   touchGet(sel): firmware Touch_Status — 0=pressed,1=x,2=y, -1/-2=raw x/y
    LVGL_SET_FONT:      493, // (h,size)             -> void  lvglSetFont() — label font, snapped to montserrat_tasmota 10/14/20/28
    LVGL_IMAGE_SCALE:   494, // (h,sx,sy)            -> void  lvglImageScale() — per-axis image zoom, 256=100% (lv_image_set_scale_x/y)
    LVGL_LINE:          495, // (parent)             -> int   lvglLine() — lv_line handle (cheap radial/vector bar)
    LVGL_LINE_POINTS:   496, // (h,x1,y1,x2,y2)      -> void  lvglLinePoints() — set the 2 endpoints (absolute screen px)
    LVGL_LINE_STYLE:    497, // (h,rgb,width)        -> void  lvglLineStyle() — line colour + width (rounded)
    LVGL_LINE_POLY:        517, // (h,xs,ys,n)          -> void  lvglLinePoly() — one lv_line draws a whole N-point polyline
    LVGL_ARC_BG_ANGLES:    518, // (h,start,end)        -> void  lvglArcBgAngles() — arc sweep (135,45=270° dial; 180,360=semicircle)
    LVGL_ARC_STYLE:        519, // (h,part,color,width) -> void  lvglArcStyle() — arc part colour+width (0=track,1=value,2=knob)
    LVGL_ROTATE:           520, // (h,deci_deg)         -> void  lvglRotate() — rotate any object about its centre
    WEB_CARD:              521, // (on)                 -> void  webCard() — per-slot main-page card frame toggle (0=bare)
    FILE_RENAME:           522, // (from,to)            -> int   fileRename() — Datei umbenennen (0=ok, -1=Fehler)
    FILE_RENAME_REF:       523, // (from_ref,to_ref)    -> int   fileRename() mit char[]-Pfaden
    SPP_INIT:              524, // ()                   -> int   sppInit() — Bluetooth Classic hochfahren
    SPP_CONNECT:           525, // (addr,kanal)         -> int   sppConnect() — als Master verbinden
    SPP_CONNECT_REF:       526, // (addr_ref,kanal)     -> int   sppConnect() mit char[]-Adresse
    SPP_STATE:             527, // ()                   -> int   sppState() 0=aus 1=bereit 2=verbindet 3=offen
    SPP_AVAILABLE:         528, // ()                   -> int   sppAvailable() — wartende Bytes
    SPP_READ:              529, // (buf,n)              -> int   sppRead() — nicht blockierend

    // ── FTDI am USB-Host (ESP32-S3/S2, USE_TINYC_USBSERIAL) ───────────
    USB_INIT:              546, // ()                   -> int   Host anmelden
    USB_STATE:             547, // ()                   -> int   0 aus 1 bereit 2 FTDI da 3 offen 4 Fehler
    USB_OPEN:              548, // (baud)               -> int   1 = offen
    USB_AVAILABLE:         549, // ()                   -> int   wartende Bytes
    USB_READ:              550, // (buf,n)              -> int   usbRead() — nicht blockierend
    USB_WRITE:             551, // (buf,n)              -> int   gesendete Bytes
    USB_CLOSE:             552, // ()                   -> int   0
    USB_DEINIT:            553, // ()                   -> int   0
    USB_INFO:              554, // (sel)                -> int   0 vid 1 pid 2 rx 3 tx 4 verloren
    // ⚠️ Serial in BLOCKS. serialRead() returns ONE byte per syscall; measured
    // on an ESP32-S3 that is 95 969 calls per second, about 10 us per byte --
    // at 230400 baud a quarter of the VM would go into fetching alone. Takes
    // an int32 array or a packed byte[], like usbRead/tcpReadArray, so a
    // bridge needs no copying.
    // ⚠️ READ ONLY. Writing is serialWriteBytes(h, buf, len), which has been
    // there all along and takes char[], byte[] AND int32 arrays.
    SERIAL_READ_ARR:       555, // (h,arr,n)            -> int   bytes read
    // FTP client (V32): one session per device, mode 0=STOR 1=APPE
    FTP_OPEN:              556, // (host,user,pw)       -> int 0 ok / <0
    FTP_CLOSE:             557, // ()                   -> void
    FTP_PUT:               558, // (remote,local,mode)  -> int bytes or <0
    FTP_PUT_STR:           559, // (remote,data,mode)   -> int bytes or <0
    FTP_GET:               560, // (remote,local)       -> int bytes or <0
    FTP_GET_STR:           561, // (remote,buf)         -> int bytes in buf or <0
    FTP_LIST:              562, // (dir,buf)            -> int entries or <0
    FTP_SIZE:              563, // (remote)             -> int bytes or <0
    FTP_DELETE:            564, // (remote)             -> int 0 ok / <0
    FTP_MKDIR:             565, // (dir)                -> int 0 ok / <0
    FTP_RENAME:            566, // (from,to)            -> int 0 ok / <0
    SENSOR_GET_NAN:        567, // (path_const)         -> float, NaN when absent (sensorGet gives 0)
    IS_NAN:                568, // (float)              -> int 1 if NaN
    ESPNOW_BEGIN:          569, // (channel)            -> int 1 ok / 0   espnowBegin(): 0 = keep the channel of a connected WiFi
    ESPNOW_KEY:            570, // (key16)              -> int 1 ok / 0   espnowKey(): key for the peers added afterwards
    ESPNOW_PEER:           571, // (mac)                -> int 1 ok / 0   espnowPeer()
    ESPNOW_SEND:           572, // (mac, data, len)     -> int 1 delivered / 0   espnowSend(): waits up to 100 ms for the ACK
    ESPNOW_AVAIL:          573, // ()                   -> int            espnowAvailable(): packets waiting
    ESPNOW_RECV:           574, // (mac_out,data_out,max)-> int len / 0   espnowRecv(): pops the oldest packet
    ESPNOW_RSSI:           575, // ()                   -> int            espnowRssi(): dBm of the last packet read
    ESPNOW_END:            576, // ()                   -> int 1          espnowEnd()
    PCNT_BEGIN:            577, // (unit,pinA,pinB,ns)  -> int 1 ok / 0   pcntBegin(): hardware pulse counter with a glitch filter; pinB < 0: one channel, else quadrature x4
    PCNT_READ:             578, // (unit)               -> int            pcntRead(): 32 bit count
    PCNT_CLEAR:            579, // (unit)               -> int 1 / 0      pcntClear()
    PCNT_END:              580, // (unit)               -> int 1 / 0      pcntEnd()
    BLE_ADV_RAW:           581, // (addr6, data, len, ms) -> int 1    bleAdvRaw(): ADV_NONCONN_IND from a random address, ms 0 = stop
    BLE_ADV_BUSY:          582, // ()                    -> int       bleAdvBusy(): 1 while still on air
    SPP_WRITE:             530, // (buf,n)              -> int   sppWrite()
    SPP_CLOSE:             531, // ()                   -> int   sppClose()
    SPP_SCAN:              532, // (buf,n,sekunden)     -> int   sppScan() — Geraete suchen
    SPP_DEINIT:            533, // ()                   -> int   sppDeinit() — Stapel abbauen, Speicher zurueck
    LVGL_CHART_UPD:        534, // (chart_h, mode)      -> void  lvglChartUpdateMode() — 0=schieben, 1=umlaufend
    UI_SCREEN:      310, // (id)                                       -> void
    UI_THEME:       311, // (bg, accent, text, border)                 -> void
    UI_CLEAR_SCREEN:312, // ()                                          -> void
    UI_LABEL:       320, // (num,x,y,w,h,text_const,align)             -> void
    UI_LABEL_SET:   321, // (num, text_ref_or_const)                   -> void
    UI_CHECKBOX:    322, // (num,x,y,w,h,label_const)                  -> void
    UI_PROGRESS:    323, // (num,x,y,w,h,value,max)                    -> void
    UI_PROGRESS_SET:324, // (num, value)                               -> void
    UI_GAUGE:       325, // (num,x,y,r,value,vmin,vmax)                -> void
    UI_ICON:        326, // (num,x,y,img_slot)                         -> void
    UI_BUTTON:      327, // (num,x,y,w,h,label_const)                  -> void

    // Per-slot TCP-client tuning (v1.5.1). Operate on the currently selected
    // slot. Useful for Modbus-TCP, MQTT-TLS, REST clients facing peers with
    // aggressive idle-timeouts (SMA Tripower etc.) or where Nagle slows down
    // small request/response pairs.
    TCP_KEEPALIVE:           348, // (idle_sec, intvl_sec, count) -> int 1=ok 0=err
    TCP_NODELAY:             349, // (on)                         -> void
    TCP_DISCONNECT_REASON:   350, // ()                           -> int 0..5
    // Atomic write-then-wait-for-response (v1.6.0). Folds the canonical
    // tcpWriteArray + delay/poll-tcpAvailable + tcpReadArray pattern into one
    // syscall. Returns bytes received (>=0), -1 timeout, -2 disconnect, -3 bad args.
    TCP_TRANSACT:            351, // (req_ref, req_len, resp_ref, resp_max, timeout_ms) -> int

    // Binary library call (xblib_*) — phase-1: (BUF, INT) -> INT only.
    BLIB_CALL:               370, // (name_const, buf_ref, len) -> int
    // Float blib call — fcall("name", a, b) -> float. Float args/return cross
    // as raw bits in integer regs (soft-float _32r ABI), so it also verifies
    // the bit-int float passing on the hard-float P4 (mirror of the PFB wrappers).
    BLIB_CALL_F:             371, // (name_const, float a, float b) -> float

    // TWAI / CAN-bus (380..386). ESP32-only on the device; standalone
    // IDE runs return sentinel values via the simulator stubs below.
    TWAI_BEGIN:              380, // (rxpin, txpin, bitrate_kbps, mode) -> int 1=ok 0=err
    TWAI_END:                381, // () -> void
    TWAI_AVAILABLE:          382, // () -> int frames_queued
    TWAI_RECV:               383, // (id_ref, ext_ref, dlc_ref, data_buf, max) -> int bytes | -1
    TWAI_SEND:               384, // (id, ext, dlc, data_buf) -> int 1=ok 0=err
    TWAI_STATUS:             385, // (rx_q_ref, tx_q_ref, err_ref) -> int 1=ok 0=err
    TWAI_FILTER:             386, // (id_mask, id_value, ext) -> int 1=ok 0=err

    // WebOn raw / keep-alive controls (390..392). Required for emulating
    // EcoTracker-style devices whose firmware needs an exact 3-header
    // HTTP response (no auto Server/Date/Connection) plus a kept-alive
    // TCP socket — Jackery Homepower 2000 Ultra and similar storages.
    WEB_RAW_MODE:            390, // ()           -> void  disable Tasmota auto-headers for this request
    WEB_RAW_WRITE:           391, // (str_ref)    -> void  write raw bytes to Webserver->client()
    WEB_KEEP_ALIVE:          392, // ()           -> void  keep TCP socket alive after response

    // Soft pin-availability check — does NOT halt the VM. Returns 1 if pin is
    // free, 0 if forbidden (flash/red/claimed). Use before pinMode/owSetPin/
    // i2cBegin on user-configurable pins so a stale default doesn't crash the
    // slot before the WebUI can render and let the user pick a different pin.
    PIN_FREE:                393, // (pin)        -> int (1=free, 0=forbidden)
    WEB_TOGGLE:              394, // (gidx, label_ref) -> void — latching on/off button

    // Symmetric crypto (AES-128 / SHA-256 / HMAC-SHA256). All buffers are
    // TinyC char[] (one byte per int32 slot, low 8 bits used). Lengths in
    // bytes. AES ops are in-place on the data ref. Motivating use case:
    // Local Tuya v3.3 protocol so TinyC scripts can drive Smart-Life devices
    // (pool heat pumps, plugs, switches) directly without a cloud or bridge.
    AES_ECB:         360, // (key16_ref, data16_ref, enc_flag)               -> int 1=ok 0=err
    AES_CBC:         361, // (key16_ref, iv16_ref, data_ref, len, enc_flag)  -> int 1=ok 0=err
    HMAC_SHA256:     362, // (key_ref, klen, data_ref, dlen, out32_ref)      -> int 1=ok
    SHA256:          363, // (data_ref, dlen, out32_ref)                     -> int 1=ok
    HEX2BIN:         364, // (hex_ref_or_const, hex_len, out_ref)            -> int  bytes written
    BIN2HEX:         365, // (bin_ref, bin_len, out_ref)                     -> int  chars written
    MD5:             368, // (data_ref, dlen, out16_ref)                     -> int 1=ok (16-byte digest; Tuya key derivation)

    // Audio
    AUDIO_VOL:      200, // (vol) -> void — set volume 0-100
    AUDIO_PLAY:     201, // (file_ref) -> void — play MP3 file
    AUDIO_SAY:      202, // (text_ref) -> void — text-to-speech
    AUDIO_MICGAIN:  513, // (gain) -> void — set mic gain 1-100 via the audio plugin (Plugin_Query 42/11)
    LVGL_CANVAS:    514, // (parent) -> int handle — create an lv_canvas (an lv_image, so lvglImageScale/Angle/Pivot work on it)
    LVGL_CANVAS_IMG: 515, // (canvas_handle, img_slot) -> void — point the canvas at a PSRAM RGB565 image slot (zero-copy) + redraw (live cam frames)
    DSP_FREE_IMAGE: 516, // (img_slot) -> void — free one tc_img_store RGB565 slot so a per-frame dspLoadImageFromCam loop doesn't exhaust the 4

    // Minimal I2S output (standalone, no USE_I2S_AUDIO needed)
    I2S_BEGIN:      271, // (mclk, bclk, lrclk, dout, sampleRate) -> int — init I2S TX
    I2S_WRITE:      272, // (arr_ref, len) -> int — write PCM samples
    I2S_STOP:       273, // () -> void — stop I2S
    FILE_READ_PCM16: 274, // (handle, arr, max_samples, channels) -> samples_read
    I2S_MIC_BEGIN:  498, // (mclk, bclk, lrclk, din, sampleRate) -> int — init I2S RX mic
    I2S_MIC_READ:   499, // (arr_ref, max) -> int — read int16 mono samples, returns count
    I2S_MIC_LEVEL:  500, // () -> int — RMS loudness 0..32767 over one block
    I2S_MIC_STOP:   501, // () -> void — stop the mic RX channel
    I2S_DUPLEX_BEGIN: 502, // (mclk, bclk, ws, dout, din, sampleRate) -> int — full-duplex TX+RX (WM8960 mic needs the I2S TX clock); then i2sWrite plays + i2sMicLevel reads at once
    // Raw TLS client (one connection at a time; ESP32; call from a TaskLoop — these BLOCK)
    TLS_CONNECT:     503, // (host_ref, port)      -> int  DNS+TLS connect (SNI); 0=ok, -1=fail
    TLS_WRITE:       504, // (str_ref)             -> int  write request string; bytes, -1 if not connected
    TLS_READ_LINE:   505, // (buf_ref)             -> int  read one line (to \n, strips \r); length, -1 none
    TLS_READ:        506, // (buf_ref, maxbytes)   -> int  read up to maxbytes raw; count
    TLS_AVAILABLE:   507, // ()                    -> int  bytes available
    TLS_CONNECTED:   508, // ()                    -> int  1 if connected
    TLS_STOP:        509, // ()                    -> void close + free
    BASE64_ENC:      510, // (in_ref, in_len, out_ref) -> int  base64-encode in_len bytes of in[] into out[] (binary-safe)
    UTC_SECS:        511, // ()                    -> int  current UTC unix epoch (true UTC, for stamps/signing)
    RSA_ENCRYPT:     512, // (n_ref, e_ref, pw_ref, out_ref) -> int  RSA PKCS#1 v1.5 type-2 encrypt with pubkey (n,e base64url), hex out; for RSA-encrypted-password logins

    // Persistent variables
    PERSIST_SAVE:   203, // () -> void — save all persist globals to file

    // TCP server (Scripter-compatible ws* functions)
    TCP_OPEN:       210, // (port) -> int — start TCP server (0=ok, -1=fail, -2=no net)
    TCP_CLOSE:      211, // () -> void — close TCP server
    TCP_AVAILABLE:  212, // () -> int — accept client + return bytes available
    TCP_READ_STR:   213, // (buf_ref) -> int — read string from TCP into char[]
    TCP_WRITE_STR:  214, // (str_ref) -> void — write string to TCP client
    TCP_READ_ARR:   215, // (arr_ref) -> int — read TCP bytes into int array
    TCP_WRITE_ARR:  216, // (arr_ref, count, type) -> void — write array to TCP

    // TCP outgoing client (multi-slot)
    TCP_CONNECT:     290, // (ip_const, port) -> int — connect to ip:port (0=ok, -1=fail, -2=no net)
    TCP_DISCONNECT:  291, // () -> void — close currently selected outgoing TCP slot
    TCP_CONNECTED:   292, // () -> int — 1 if selected slot connected, else 0
    TCP_SELECT:      293, // (slot) -> void — pick outgoing TCP slot 0..TC_TCP_CLI_SLOTS-1
    TCP_CONNECT_REF: 294, // (ip_ref, port) -> int — connect with IP from runtime char array
    TCP_CONNECT_TIMEOUT: 491, // (ms) -> void — bound subsequent outbound connects (tcpConnect + httpGet/httpPost); 0=default; probe absent hosts fast (WDT-safe)

    // MQTT — gated by USE_MQTT in firmware (no-ops returning -1 if not compiled)
    MQTT_SUBSCRIBE:   295, // (topic_const) -> int slot or -1
    MQTT_UNSUBSCRIBE: 296, // (topic_const) -> int 0=ok or -1
    MQTT_PUBLISH_TO:  297, // (topic_const, payload_const) -> int 0=ok or -1
    MQTT_PUBLISH_REF: 544, // (topic_ref, payload_ref, level) -> int 0=ok or -1
                           // Laufzeit-Strings + Log-Stufe (0 = still)

    // FreeRTOS spawn/kill of user-defined functions as background tasks
    SPAWN_TASK:       298, // (name_const) -> int pool_idx (0..3) or -1
    SPAWN_TASK_STACK: 299, // (name_const, stack_kb) -> int pool_idx or -1 (kb clamped 3..16)
    KILL_TASK:        300, // (name_const) -> int 0=signaled, -1=not running
    TASK_RUNNING:     301, // (name_const) -> int 1/0

    // String ops 1.5.0
    STR_REPLACE_CONST:   302, // (arr, old_const, new_const) -> int (count)
    STR_STARTS_CONST:    303, // (arr, prefix_const) -> int 1/0
    STR_ENDS_CONST:      304, // (arr, suffix_const) -> int 1/0
    STR_CONTAINS_CONST:  305, // (arr, substr_const) -> int 1/0
    STR_TO_UPPER:        306, // (arr) -> void
    STR_TO_LOWER:        307, // (arr) -> void
    STR_TRIM:            308, // (arr) -> int (new length)

    // Tasmota system variables (virtual — accessed as tasm_xxx)
    TASM_GET:       130, // (index) -> int/float — read Tasmota variable
    TASM_SET:       131, // (index, value) -> void — write Tasmota variable

    // Deep sleep (ESP32)
    DEEP_SLEEP:     230, // (seconds) -> void — deep sleep with timer wakeup
    DEEP_SLEEP_GPIO:231, // (seconds, pin, level) -> void — + GPIO wakeup
    WAKEUP_CAUSE:   232, // () -> int — return wakeup cause

    // Email (ESP32 — requires USE_SENDMAIL)
    EMAIL_BODY:     234, // (body_ref) -> void — set email body text (HTML)
    EMAIL_ATTACH:   235, // (path_const) -> void — add file attachment
    EMAIL_SEND:     236, // (params_ref) -> int — send email, returns 0=ok
    EMAIL_ATTACH_PIC: 237, // (bufnum) -> void — attach webcam picture from RAM buffer 1..4
    EMAIL_BODY_STR: 238, // (const_idx) -> void — set email body from string literal
    SPRINTF_STR_CONST:    239, // (dst_ref, fmt_const_idx, src_const_idx) -> int chars
    SPRINTF_STR_CAT_CONST:247, // (dst_ref, fmt_const_idx, src_const_idx) -> total len

    // Touch buttons & sliders (display GFX)
    DSP_BUTTON:     240, // (num,x,y,w,h,oc,fc,tc,ts,text_const) -> void — power button
    DSP_TBUTTON:    241, // (num,x,y,w,h,oc,fc,tc,ts,text_const) -> void — virtual toggle
    DSP_PBUTTON:    242, // (num,x,y,w,h,oc,fc,tc,ts,text_const) -> void — virtual push
    DSP_SLIDER:     243, // (num,x,y,w,h,ne,bg,fc,bc) -> void — slider
    DSP_BTN_STATE:  244, // (num,val) -> void — set button/slider state
    TOUCH_BUTTON:   245, // (num) -> int — read button/slider state (-1 if undef)
    DSP_BTN_DEL:    246, // (num) -> void — delete button/slider (-1 = delete all)

    // Tesla Powerwall (ESP32 — requires TESLA_POWERWALL + email SSL library)
    PWL_REQUEST:    133, // (url_const) -> int — pwlRequest(url): config or API request, 0=ok
    PWL_GET_FLOAT:  134, // (path_const) -> float — pwlGet(path): extract float from last response
    PWL_GET_STR:    135, // (path_const, buf_ref) -> int — pwlStr(path, buf): extract string, returns len
    PWL_BIND:       136, // (var_ref, path_const) -> void — pwlBind(&var, path): register auto-fill binding

    // HomeKit (ESP32 — requires USE_HOMEKIT)
    HK_SET_CODE:    137, // (const_idx_code) -> void — hkSetCode("111-22-333")
    HK_ADD:         138, // (const_idx_name, type) -> void — hkAdd("name", HK_TEMPERATURE)
    HK_START:       139, // () -> int — hkStart(): build descriptor + start HomeKit, 0=ok
    HK_VAR:         144, // (var_ref) -> void — hkVar(variable): bind variable to current device
    HK_READY:       145, // (var_ref) -> int — hkReady(variable): 1 if HomeKit changed it

    // Filesystem info
    FS_INFO:        146, // (sel) -> int — fsInfo(sel): 0=total kB, 1=free kB

    // Addressable LED strip (WS2812 — requires USE_WS2812)
    WS2812:         147, // (arr_ref, len, offset) -> void — set pixels from array + show

    HK_INIT:        253, // (desc_ref) -> int — hkInit(desc[]): start HomeKit (raw descriptor), 0=ok
    HK_STOP:        254, // () -> void — hkStop(): stop HomeKit
    HK_RESET:       255, // () -> void — hkReset(): factory reset pairings

    // Debug / Simulator
    DEBUG_PRINT:    250, // (val) -> void  (prints to console)
    DEBUG_PRINT_STR:251, // (str_const_id) -> void
    DEBUG_DUMP:     252, // () -> void (dump VM state)

    // Extended syscalls (256+, requires OP_SYSCALL2)
    SML_COPY:       256, // (arr_ref, count) -> int — copy SML values to float array
    ARRAY_FILL:     257, // (arr_ref, value, count) -> void — fill array with value
    ARRAY_COPY:     258, // (dst_ref, src_ref, count) -> void — copy array to array

    // String concatenation: str1 + str2 operator
    STRCONCAT:      259, // (left_ref, right_ref) -> scratch_ref — concat two char[] into scratch buffer

    // String literal variants (fix #5, #7)
    STRCMP_CONST:    275, // (arr_ref, const_idx) -> int — strcmp(char[], "literal")
    FILE_WRITE_STR:  276, // (handle, const_idx, len) -> int — fileWrite(fd, "literal", len)

    // Repo-pulldown widget (Scripter smlpd-compatible): fetches JSON directory,
    // downloads selected file, POSTs it to /tc_api?cmd=writefile&path=<dest>
    // (277, 278, 279 taken by SYS_DSP_LOAD_IMG_CAM / IMG_TEXT_BURN / IMG_TO_CAM)
    WEB_REPO_PULLDOWN: 280, // (gref, label_c, json_url_c, index_key_c, dest_path_c) -> void

    // SML descriptor pin substitution — idempotent, template-comment preserving.
    // For each line containing %0?rxpin% / %0?txpin% / %0?smlf% placeholders:
    //   first call inserts a "; <original>" template line above and replaces
    //   placeholders in the active copy; subsequent calls rebuild the active
    //   line from the template comment (so re-edits always derive from the
    //   original markers). Pass -1 for any value to leave that placeholder alone.
    SML_APPLY_PINS:  281, // (path_c, rx_pin, tx_pin, smlf) -> int (subs done, -1=err, 0=no change)
    SML_SCRIPTER_LOAD: 282, // (path_c) -> int — extract >F/>S sections, compile to mini-scripter bytecode (lnv0..9, switch/case, if/endif, sml(m,0,baud), sml(m,1,"HEX")). Returns # sections compiled (0..2), -1=err.
    VM_STACK_DEPTH:  283, // () -> int — current operand-stack depth before this syscall's return push (diagnostic; detect SP leaks)
    FILE_READ_BIN:   286, // (handle, arr, count) -> elements_read (-1=err) — read up-to count int32 elems as 4-byte LE binary; works for both int[] and float[]
    FILE_WRITE_BIN:  287, // (handle, arr, count) -> elements_written (-1=err) — write count int32 elems as 4-byte LE binary; works for both int[] and float[]
};

export const SyscallName = {};
for (const [name, id] of Object.entries(Syscall)) {
    SyscallName[id] = name;
}

// Binary format constants
export const MAGIC = 0x54434300; // "TCC\0"
export const VERSION = 6;       // V6: self-describing header (header_size + total_size) + syscall ABI revision
// Syscall ABI generation — BUMP IN LOCKSTEP with the firmware's TC_SYSCALL_ABI
// whenever syscall NUMBERS are inserted/renumbered (pure appends do NOT need a
// bump — old bytecode still calls the same numbers). The loader warns (but still
// loads) when a .tcb's abi_rev disagrees with the firmware it runs on.
export const SYSCALL_ABI = 37  // V37: webOn(n, url, flags) -- same syscall 161, the flags travel in bits 8..15 of the handler number (1 = web password). || PREVIOUS V36: + bleAdvRaw(addr6,data,len,ms) / bleAdvBusy() (581-582) -- raw BLE advertising (ADV_NONCONN_IND, random address) for lamp remotes that speak only advertising. Pure append. || PREVIOUS V35: + pcntBegin(unit,pinA,pinB,filter_ns) / pcntRead(unit) / pcntClear(unit) / pcntEnd(unit) (577-580) -- ESP32 hardware pulse counter with a glitch filter. V34: + ESP-NOW (569-576) -- espnowBegin(channel) / espnowKey(key16) / espnowPeer(mac) / espnowSend(mac,data,len) / espnowAvailable() / espnowRecv(mac_out,data_out,max) / espnowRssi() / espnowEnd(). Connectionless 2.4 GHz packets of up to 250 bytes between ESPs by MAC address; a battery node that sends once and goes back to sleep (deepSleepGpio) needs about 50 ms awake. Receive goes through a ring filled by the WiFi-task callback, the script polls it. Built only with USE_TINYC_ESPNOW (ESP32 family; not together with WizMote / TasMesh); otherwise the calls answer 0. Pure append, no .tcb format change. || PREVIOUS V33: + sensorGetNaN(path) / isNan(x) (567-568) -- sensorGetNaN answers NaN when the value is absent (sensorGet answers 0, which a busy slot also produces). V32: + FTP client (556-566) -- ONE session per device: ftpOpen(host,user,pw)/ftpClose(); on it ftpPut(remote,local,mode) sends a FILE, ftpPutStr(remote,data,mode) a BUFFER, ftpGet/ftpGetStr fetch, ftpList lists, ftpSize/ftpDelete/ftpMkdir/ftpRename manage (FRITZ!NAS, any NAS); mode 0 = STOR (replace), 1 = APPE (append). A dropped idle link is re-opened silently on the next call. Rolf's question of 22.09.2026: the Fritzbox media server is DLNA and read-only, what the box offers for writing is SMB and FTP, and there is no usable SMB client for the ESP32 -- so FTP. A hand-written client on WiFiClient (Tasmota's USE_FTP is only a server), every step bounded, VM mutex released like httpPost. Returns bytes sent or -1..-9 (see the vm.h comment). Pure append, no .tcb format change. || PREVIOUS V31: + serialReadArray (555) -- read a whole BLOCK off a serial port in ONE syscall, into an int32 array or a packed byte[]. serialRead() has always cost one syscall PER BYTE; measured on a real ESP32-S3 (2026-09-13) the VM manages 95 969 serial syscalls per second against 333 333 for an empty loop -- about 10 us a byte, so 230400 baud (23 kB/s) would spend a quarter of the VM on fetching alone, before any work at all. Came out of the VarioLab bridge, which needed a second source next to the USB host: same device, but wired to plain RX/TX pins on any ESP32 instead of an FTDI on the OTG socket. Read-only on purpose: serialWriteBytes(h, buf, len) has been there all along and takes char[], byte[] AND int32 arrays. ⚠️ In the same change, serialWriteBytes stopped SILENTLY DROPPING everything when len > 256 -- no error, no return value, just nothing on the wire; it writes in chunks now. Pure append, no .tcb format change. || PREVIOUS V30: + FTDI am USB-Host (546-554) — usbInit/State/Open/Available/Read/Write/Close/Deinit/Info. Ein serieller Draht zu allem, was hinter einem FTDI am USB-Host haengt; das Protokoll lebt im SKRIPT, wie bei SPP. Entstanden, weil gemus VarioLab seinen FTDI eingeloetet hat und es KEINEN Weg an die UART davor gibt. ⭐ Der USB-Host-Stapel steckte bereits in Tasmotas arduino-esp32-Zweig (libusb.a fuer den S3); es musste NICHTS am Framework geaendert werden, und die esp-usb-Komponenten werden nicht gebraucht — ein FTDI ist herstellereigen, kein CDC. ⚠️ Jedes IN-Paket beginnt mit ZWEI STATUSBYTES, die abgeschnitten werden muessen. Reines Anhaengen. || PREVIOUS V29: NO new syscall -- ONE new OPCODE, LLK_OP2_ST (0xC2), the fusion for `x = y OP (z OP k)`. It closes the last gap of the fusion run: after the six fusions of 2026-08-08 the bench_int loop still spent 13 opcodes per iteration, and SIX of them were this one unfused line, `sum = sum - (i / 2)` -- load, load, push, operate, operate, store. It is EIGHT now: one instruction per source statement plus the loop head and the jump back, which is the floor for a stack VM. ⚠️ THE SHAPE WAS COUNTED, NOT GUESSED: across the 224 shipped examples it occurs ten times, and every time with an i8 constant on the inside -- never with three locals, never with a wide constant. Hence exactly one opcode and no family, and no LLK32 twin: it would not have fired in a single example. A pure fusion, NO new expressiveness -- the unfused form stays valid and a program means the same either way. ⭐ EQUIVALENCE CHECKED: 5600 cases (all 100 operator pairs x 8 constants x 7 start values, including INT_MIN, division by zero and shifts) fused against unfused in the JS VM -- ZERO differences, error messages included (scripts/check_fusion.mjs). ⚠️ As with V21, newer bytecode on older firmware dies with BAD_OPCODE mid-loop, so the loader refuses a .tcb whose abi_rev is higher than its own. The compiler stamps 29 exactly when it emits the opcode (hook in emit()). || PREVIOUS V28: NO new syscall -- a BUG FIX that changes what eleven existing ones accept, the same shape as V26 and found the same way. tc_ref_maxlen() has long answered in BYTES for a packed byte[], but webArg, webParse, jsonStr, fileReadDir, fileGetStr, smlRead, pluginQuery, tlsReadLine, tlsRead, pwlStr and sppScan still wrote one int32 SLOT per character: handing any of them a byte[] wrote four times the array's size straight over the neighbouring heap. Reported by Hans against webArg() into a `byte a[96]` -- the mail address came back as "o", first character right and string over, which is the harmless half of the same write. All eleven now go through tc_chr_put(). ⚠️ webParse was wrong in BOTH directions: it also READ its source as int32 slots, so a byte[] source yielded one character; it goes through tc_ref_to_cstr() now, which knows both packings. jsonStr had the same reading problem on its source argument. ⚠️ Nothing about such a call LOOKS different, so the compiler stamps abi_rev 28 whenever a byte[] reaches one of those arguments (BUILTINS[].byteAbi in codegen.js) -- an older device refuses the .tcb instead of corrupting its heap. A char[] argument is unaffected and keeps its old abi_rev. Measured on an ESP32-C3 with a byte[] and a char[] in one handler on one request: before byte[16]="o" / char[16]="otto@example.org", after both "otto@example.org", and UTF-8 survives. || PREVIOUS V27: KEIN neuer Syscall — zwoelf neue OPCODES (0xB6..0xC1) fuer gepackte 16-Bit-Arrays, `int16[]` und `uint16[]`. Zwei Bytes je Element statt vier: (n+1)/2 Slots, Element i bei ((int16*)basis)[i]. Der Zweck ist derselbe wie bei byte[], nur eine Stufe feiner — ein byte[] spart zwar das Vierfache, kostet aber Aufloesung, weshalb es ueberhaupt WebChartQ mit Skala und Versatz gibt; ein int16 traegt eine Temperatur in Hundertstel Kelvin, einen rohen ADC-Wert oder ein Modbus-Register OHNE Umrechnung, bei der Haelfte des Speichers eines int[]. Gemessen an einem Ring mit 1441 Werten: float 5,6 KB, int16 2,8 KB, byte 1,4 KB. ⚠️ Das Vorzeichen steckt im LADEN, nicht in der Ablage: STORE_*_I16 schreibt fuer int16 und uint16 dieselben sechzehn Bit, waehrend der Compiler aus dem deklarierten Typ die vorzeichenerweiternde (0xB6/0xB8/0xBA/0xBC) oder die nullerweiternde Ladung (0xBE..0xC1) waehlt. Deshalb kostet uint16 vier Opcodes statt acht. ⚠️ Das Kennbit in der Referenz wurde zum ZWEI-BIT-Feld erweitert (Heap 8-9, Global 16-17, Lokal 24-25): 00 = int32, 01 = byte, 10 = int16, 11 = uint16. Die 01 ist bitgleich das alte byte-Bit, jedes vorhandene .tcb bedeutet also unveraendert dasselbe — der ABI-Sprung haengt allein an den neuen Opcodes, und der Compiler stempelt ihn genau dann, wenn er einen davon ausgibt (Haken in emit()). Ein aelteres Geraet weist das .tcb ab, statt mitten in der Schleife an BAD_OPCODE zu sterben. || VORHER V26: KEIN neuer Syscall — eine FEHLERKORREKTUR, die aendert, was vorhandene akzeptieren. httpGet, httpPost, smlGetStr und tasmCmd fuellten ihren Zielpuffer mit int32-SLOTS, waehrend tc_ref_maxlen() fuer ein gepacktes byte[] laengst in BYTES antwortete: ein byte[] dorthin zu geben schrieb das Vierfache seiner Groesse und ueberschrieb die Nachbar-Arrays im Heap — lautlos, und erst ab einer Antwort, die weit genug reichte. Alle vier gehen jetzt ueber tc_chr_put(). ⚠️ Man sieht einem solchen Aufruf nichts an, deshalb stempelt der Compiler abi_rev 26, sobald ein byte[] an eines dieser Argumente geht (BUILTINS[].byteAbi) — ein aelteres Geraet weist das .tcb ab, statt seinen Heap zu zerlegen. Ein char[]-Argument bleibt unberuehrt. || VORHER V25: + WEB_CHART_Q (545) — WebChartQ(scale, offset), eine affine Umrechnung auf die Messwerte des NAECHSTEN WebChart. Der Zweck ist der gepackte byte[]: ein Byte je Messwert statt eines int32-Slots, plus Skala/Versatz, traegt eine Temperatur in 0,5-K-Schritten ueber -40..87,5 degC oder eine Feuchte in 0,4 % — bei einem VIERTEL des Speichers. Das ist die groesste einzelne Heap-Position auf einem C3: die mitgelieferten Beispiele halten drei float[1441]-Ringe zu je 5,7 KB, aus einem TC_MAX_HEAP von 64 KB, und der Heap wird beim Laden als EIN zusammenhaengender Block geholt. ⚠️ Der byte[]-Teil ist trotz des reinen Syscall-Anhangs KEIN reines Anhaengen: WebChart (166) behaelt Nummer und Signatur, aber der Compiler markiert ein byte[]-Arrayargument jetzt mit dem Packungs-Bit, und AELTERE Firmware streift das Bit ab und liest das Array als float-Slots — Unsinn, lautlos, ohne fehlenden Syscall, der darauf zeigen wuerde. Deshalb stempelt der Compiler abi_rev 25 auf jedes WebChart, dessen Arrayargument ein byte[] ist (_istBytesVar); ein altes Geraet weist das .tcb dann ab, statt Unfug zu zeichnen. Ein WebChart auf einem float[] erzeugt weiterhin byte-identisches Bytecode und behaelt sein altes abi_rev. Ebenfalls in dieser Fassung, und voellig ohne ABI, weil rein serverseitiges HTML: die Drahtform je Messwert wechselte von _tcA mit [x,y]-Paaren auf _tcAy mit blosser y-Liste plus x0/Schrittweite — die x-Werte waren immer die Folge -(count-1-i)*interval + timebase. Aus rund 14 Byte je Punkt wurden rund 6; eine 1441-Punkt-Reihe schrumpfte von ~20 KB Antwortkoerper auf ~8 KB. _tcA bleibt daneben stehen. || VORHER V24: + SYS_MQTT_PUBLISH_REF (544) — mqttPublish mit LAUFZEIT-Strings und Log-Stufe. Bisher nahm mqttPublish nur Literale, also war ein Thema, das den Geraetenamen traegt, gar nicht erreichbar: Hans ging deshalb ueber den Befehl `Publish`, also eine geparste Befehlszeile, um eine Funktion zwei Rahmen tiefer zu treffen. Und es log IMMER mit — zwei Zeilen alle fuenf Sekunden bei weblog 2; `MqttPublishPayload` kennt die Stufe LOG_LEVEL_NONE laengst, nur TinyC kam nicht heran. Reines Anhaengen: die Zwei-Literal-Form bleibt Syscall 297 und erzeugt byte-identisches Bytecode, die neue Form entsteht nur, wenn ein Argument keine Konstante ist oder eine dritte Zahl dasteht. || VORHER V23: + LK32_OP_ST (0xB3) fuer Konstanten ausserhalb i8, sowie der Schleifenkopf LL_CMP_JZ / LK32_CMP_JZ (0xB4/0xB5). Der Vergleich-und-Springe laeuft einmal je Runde in JEDER Schleife und ist damit die breiteste der Verschmelzungen. || VORHER V22: + LK_OP_ST/LL_OP_ST (0xB1/0xB2) -- `x = y OP z` bzw. `x = y OP konst` auf einfachen int-Locals in EINEM Opcode statt vier (laden, laden/schieben, rechnen, ablegen). Genau die Stelle, an der eine Stapel-VM gegen eine Register-VM verliert. || VORHER V21: + Superinstruktionen (0xB0+). Erste: INC_LOCAL (0xB0) fuer `i++` als ANWEISUNG -- ersetzt LOAD_LOCAL/DUP/PUSH_I8/ADD/STORE_LOCAL/POP, also sechs Opcodes durch einen. Reine Verschmelzung, KEINE neue Ausdruckskraft: die unverschmolzene Form bleibt gueltig, ein Programm bedeutet dasselbe. ⚠️ Erster ABI-Sprung, bei dem NEUERES Bytecode auf AELTERER Firmware nicht mehr bloss einen fehlenden Syscall meldet, sondern mit BAD_OPCODE mitten in der Schleife stirbt -- deshalb weist der Lader ab sofort ein .tcb mit hoeherem abi_rev AB, statt es zu warnen und trotzdem zu laden. || VORHER V20: + BLE "SPP" (535-543) — bleSppTarget/Connect/State/Sub/Available/Read/Write/Close + bleGattDump. Der bisherige GATT-Client (bleTarget..bleResult) verbindet, macht EINEN Lese-/Schreib-/Notify-Vorgang und trennt danach — richtig fuer ein Geraet, das aufwacht, einmal meldet und wieder schlaeft, falsch fuer einen Strom: ein BlueRadios/Nordic-UART-artiges Geraet wuerde die Verbindung verlieren, bevor ein zweiter Messwert je ankommen koennte. Deshalb eine ZWEITE, unabhaengige NimBLE-Verbindung mit eigenem Notify-Ringpuffer, komplett in der TinyC-eigenen Datei (xdrv_79_tinyc_ble_glue.ino) — der bestehende GATT-Client (Waage, MI32, EQ3) bleibt unberuehrt. UUIDs sind hier ZEICHENKETTEN (16-Bit "180a" oder volle 128-Bit) statt der bisherigen int16-Variante — ein proprietaerer UART-Dienst ist so gut wie immer 128-Bit, int16 erreicht ihn gar nicht. bleGattDump() ist der Einzelvorgang davor: verbinden, alle Dienste+Merkmale auflisten, trennen — noetig, weil eine proprietaere UUID kein Datenblatt-Nachschlagen erlaubt. ⭐ VERIFIZIERT an echter Hardware 2026-08-05 (.39, ESP32-S3) gegen ein BlueRadios-Dualmodul: verbinden, BRSP_TX abonnieren, Datenmodus setzen, "VS\r" schreiben — Antwort kam in vier Haeppchen, und die Verbindung stand DANACH weiter. Pure append, kein .tcb-Formatwechsel. || VORHER V19: + lvglChartUpdateMode (534) — legt lv_chart_set_update_mode offen. 0 = schieben (LVGL-Vorgabe, macht die GANZE Diagrammflaeche je Wert ungueltig), 1 = umlaufend (wandernder Schreibstrich, nur eine schmale Spalte). Faktor ~250 bei einer 760x300-Flaeche — entscheidet, ob eine schnelle Messkurve ueberhaupt darstellbar ist. Pure append. || VORHER V18: + sppDeinit (533) — baut den Bluetooth-Classic-Stapel ab und gibt seine ~85 KB Heap zurueck. Ohne das scheitert der naechste Slot-Neustart an der Speicheranforderung, und das meldet sich als "Stack overflow". Pure append. || VORHER V17: + Bluetooth Classic / SPP (524-532) — sppInit, sppConnect (525 Literal / 526 char[]), sppState, sppAvailable, sppRead, sppWrite, sppClose, sppScan. Serial link to ANY Classic device; the protocol lives in the SCRIPT. ORIGINAL ESP32 ONLY (BR/EDR) and needs a firmware built with USE_TINYC_SPP against a Bluedroid framework. Pure append, no .tcb format change. || VORHER V16: + webCard (521, per-slot main-page card-frame toggle; webCard(0) renders bare like pre-card). Pure append. V15: + lvglLinePoly (517, one lv_line draws a whole N-point polyline) / lvglArcBgAngles (518, arc sweep) / lvglArcStyle (519, arc part colour+width — zoned gauges) / lvglRotate (520, rotate any object, for vertical y-axis titles). Pure append. V14: + lvglCanvas (514) / lvglCanvasSetImgSlot (515) / dspFreeImage (516) — a PSRAM RGB565 image slot (e.g. a HW-decoded camera frame from dspLoadImageFromCam) becomes an lv_canvas (an lv_image, so lvglImageAngle/Scale rotate+size it); dspFreeImage frees a slot so a live cam loop doesn't exhaust the 4. Pure append. V13: + audioMicGain (513, set mic gain 1-100 via the audio plugin, mirror of audioVol). Pure append. V12: + rsaEncrypt (512, RSA PKCS#1 v1.5 type-2 encrypt via BearSSL br_rsa_public, for RSA-encrypted-password logins). Pure append. V11: + utcSecs (511, current UTC unix epoch for stamps/signing). Pure append. V10: + raw TLS client (503-509: tlsConnect/tlsWrite/tlsReadLine/tlsRead/tlsAvailable/tlsConnected/tlsStop) + base64Enc (510) — a TinyC app can speak raw HTTPS (OAuth redirect/cookie flows, request signing), hot-reloadable. Pure append. V9: + SYS_I2S_DUPLEX_BEGIN (502, i2sDuplexBegin — full-duplex TX+RX for combined codecs like the WM8960 whose ADC is clocked by the I2S TX). Pure append. V8: i2sBegin (271) gained a leading mclk arg (i2sBegin(mclk,bclk,lrclk,dout,rate)) — existing syscall's arg count changed, so a mandatory bump. V7: + SYS_I2S_MIC_BEGIN/READ/LEVEL/STOP (498-501, mic RX / loudness). Pure append. V6: + SYS_LVGL_LINE/LINE_POINTS/LINE_STYLE (495-497, radial/vector bars). Pure append. V5: + SYS_LVGL_IMAGE_SCALE (494, lvglImageScale(h,sx,sy)). Pure append. V4: + SYS_LVGL_SET_FONT (493, lvglSetFont(h,size)). Pure append (old bytecode unaffected); bumped so the IDE flags a lvglSetFont .tcb on pre-font firmware. V3: + SYS_TOUCH_GET (492, touchGet(sel) -> Touch_Status). V2: + SYS_BLIB_CALL_F (371, fcall float blib call).

// Release version — bump on any compiler/VM/syscall change
export const TINYC_RELEASE = "1.3.23"; // RGB LED via RMT: new builtin 'rgbLed(gpio, 0xRRGGBB)' (SYS_RGB_LED=405) drives a single WS2812/SK6812 addressable LED (the onboard RGB LED on most ESP32-C3/C6/S3 dev boards) straight off the RMT peripheral — no USE_LIGHT, no GPIO template, no NeoPixelBus. Bit timing at 0.1us/tick (0=0.3/0.9us, 1=0.9/0.3us) + 50us reset; colour 0xRRGGBB sent in WS2812 G,R,B order. Mirrors the ESP-IDF RMT WS2812 example. Distinct from the existing setPixels (which drives a strip through Tasmota's light stack). Prior: Matter command callback: 'MatterInvoke(ep, cluster, cmd)' added to CALLBACK_NAMES so a .tc script can handle controller-invoked commands (the Matter twin of HomeKitWrite). The firmware routes an OnOff/app-cluster Invoke to MatterInvoke on every slot that defines it; if no script handles it, the built-in OnOff->relay default applies (no double-toggle). Device-verified on a C6: OnOff.Toggle -> MatterInvoke -> relay flip. Prior: Matter data-model scripting syscalls (398-404): matterAdd / matterCluster / matterAttr / matterSet / matterGet / matterStart / matterReset. A .tc script declares the Matter device (endpoints/clusters/attributes) on the firmware-agnostic matter_c engine and publishes attribute values; the IM Read/Subscribe paths + the report engine serve them. ESP32-only via USE_MATTER_C (replaces USE_HOMEKIT in the shared TinyC integration slot); non-Matter builds pop args + return -1/0. Predefined script constants: device types MATTER_PLUG/MATTER_ONOFF_LIGHT/MATTER_DIMM_LIGHT/MATTER_TEMP_SENSOR/MATTER_HUM_SENSOR, clusters CLUSTER_ONOFF/CLUSTER_LEVEL/CLUSTER_TEMP/CLUSTER_HUM/CLUSTER_POWER/CLUSTER_ENERGY, attr types MTR_BOOL/MTR_U8/MTR_U16/MTR_U32/MTR_U64/MTR_ENUM8. Prior: Symmetric crypto syscalls (360-365): aesEcb / aesCbc (AES-128, in-place on TinyC char[] buffers), hmacSha256, sha256, plus hex2bin / bin2hex byte-twiddling helpers. ESP32-only via mbedtls (already linked for HTTPS/MQTT-TLS); ESP8266 returns 0/no-op. Motivating use case: TinyC scripts speaking the Tuya local protocol (v3.3 = AES-128-ECB) so users can drive Smart-Life-controlled devices (pool heat pumps, plugs, switches, dehumidifiers) directly from Tasmota without a cloud round-trip or a bridge. Also enables custom signed REST APIs (HMAC-SHA256), encrypted SML decoders not covered by AmsLib, and per-device MQTT-TLS fingerprinting. Buffers follow TinyC convention (one byte per int32 slot, low 8 bits used); lengths in bytes. AES-CBC stack-allocates up to 4 KB per call, falls back to malloc above; HMAC/SHA bounded at 1024 B key / 4 KB data. AES key fixed at 128 bits (Tuya/most Smart-Life devices). Tuya v3.4 (ECDH+AES-GCM) not exposed — most Smart-Life devices still use v3.3.

