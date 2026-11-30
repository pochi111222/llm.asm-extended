; メモリ診断 v0.1.0 — 読み取り専用、ページテーブル変更なし
bits 64
default rel
%include "os_constants.inc"
%include "constants.inc"
extern g_mb_info, g_ctx, g_heap_base, g_heap_cur, g_heap_end, g_total_ram_mb
extern write_cstr, write_u64, write_hex64_raw
global diagnostics_mem
section .text
%macro TEXT 1
    mov edi, 1
    lea rsi, [rel %1]
    call write_cstr
%endmacro
%macro HEX 2
    TEXT %1
    mov rdi, %2
    call write_hex64_raw
    TEXT nl
%endmacro
%macro DEC 2
    TEXT %1
    mov edi, 1
    mov rsi, %2
    call write_u64
    TEXT nl
%endmacro
diagnostics_mem:
    push rbx
    push r12
    push r13
    push r14
    push r15
    TEXT cpu_title
    ; 制御レジスタは読み取りのみ
    TEXT cr0_lbl
    mov rdi, cr0
    call write_hex64_raw
    TEXT nl
    TEXT cr3_lbl
    mov rdi, cr3
    call write_hex64_raw
    TEXT nl
    TEXT cr4_lbl
    mov rdi, cr4
    call write_hex64_raw
    TEXT nl
    TEXT efer_lbl
    mov ecx, 0xC0000080
    rdmsr
    shl rdx, 32
    or rax, rdx
    mov rdi, rax
    call write_hex64_raw
    TEXT nl
    TEXT map_title
    ; Multiboot 1 の可変長エントリを境界確認しながら読む
    mov ebx, [rel g_mb_info]
    test dword [rbx + MBI_FLAGS], 0x40
    jz .no_map
    mov r12d, [rbx + MBI_MMAP_ADDR]
    mov r13d, [rbx + MBI_MMAP_LENGTH]
    add r13, r12
    mov rax, 0x100000000
    cmp r13, rax
    ja .bad_map
.loop:
    cmp r12, r13
    je .summary
    mov rax, r13
    sub rax, r12
    cmp rax, 24
    jb .bad_map
    mov r14d, [r12]
    cmp r14, 20
    jb .bad_map
    add r14, 4
    cmp r14, rax
    ja .bad_map
    mov r15, [r12+4]
    add r15, [r12+12]
    jc .bad_map
    TEXT addr_prefix
    mov rdi, [r12+4]
    call write_hex64_raw
    TEXT range_sep
    mov rdi, r15
    call write_hex64_raw
    TEXT type_sep
    mov edi, 1
    mov esi, [r12+20]
    call write_u64
    cmp dword [r12+20], 1
    jne .reserved
    TEXT available
    jmp .next
.reserved:
    TEXT reserved
.next:
    add r12, r14
    jmp .loop
.no_map:
    TEXT no_map
    jmp .summary
.bad_map:
    TEXT bad_map
.summary:
    TEXT heap_title
    DEC ram_lbl, [rel g_total_ram_mb]
    HEX heap_base, [rel g_heap_base]
    HEX heap_cur, [rel g_heap_cur]
    HEX heap_end, [rel g_heap_end]
    TEXT heap_free
    mov rsi, [rel g_heap_end]
    sub rsi, [rel g_heap_cur]
    shr rsi, 20
    mov edi, 1
    call write_u64
    TEXT nl
    TEXT llm_title
    lea rbx, [rel g_ctx]
    DEC dim_lbl, [rbx+CTX_DIM]
    DEC layers_lbl, [rbx+CTX_N_LAYERS]
    DEC ctx_lbl, [rbx+CTX_MAX_SEQ]
    HEX model_base, [rbx+CTX_MMAP_BASE]
    DEC model_size, [rbx+CTX_MMAP_SIZE]
    HEX arena_base, [rbx+CTX_ARENA_BASE]
    DEC arena_size, [rbx+CTX_ARENA_SIZE]
    HEX k_base, [rbx+CTX_BUF_K_CACHE]
    HEX v_base, [rbx+CTX_BUF_V_CACHE]
    TEXT kv_size
    mov rsi, [rbx+CTX_N_LAYERS]
    imul rsi, [rbx+CTX_MAX_SEQ]
    imul rsi, [rbx+CTX_KV_DIM]
    shl rsi, 3
    mov edi, 1
    call write_u64
    TEXT nl
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
section .rodata
nl: db 10, 0
cpu_title: db 91, 32, 67, 80, 85, 32, 47, 32, 80, 97, 103, 105, 110, 103, 32, 93, 10, 67, 111, 110, 102, 105, 103, 117, 114, 101, 100, 58, 32, 52, 32, 71, 105, 66, 32, 105, 100, 101, 110, 116, 105, 116, 121, 32, 109, 97, 112, 44, 32, 50, 32, 77, 105, 66, 32, 112, 97, 103, 101, 115, 10, 0
cr0_lbl: db 67, 82, 48, 58, 32, 48, 120, 0
cr3_lbl: db 67, 82, 51, 32, 47, 32, 80, 77, 76, 52, 58, 32, 48, 120, 0
cr4_lbl: db 67, 82, 52, 58, 32, 48, 120, 0
efer_lbl: db 69, 70, 69, 82, 58, 32, 48, 120, 0
map_title: db 10, 91, 32, 77, 117, 108, 116, 105, 98, 111, 111, 116, 32, 109, 101, 109, 111, 114, 121, 32, 109, 97, 112, 58, 32, 101, 110, 100, 32, 101, 120, 99, 108, 117, 115, 105, 118, 101, 32, 93, 10, 0
addr_prefix: db 48, 120, 0
range_sep: db 32, 45, 32, 48, 120, 0
type_sep: db 32, 116, 121, 112, 101, 61, 0
available: db 32, 65, 118, 97, 105, 108, 97, 98, 108, 101, 10, 0
reserved: db 32, 78, 111, 116, 32, 97, 118, 97, 105, 108, 97, 98, 108, 101, 10, 0
no_map: db 77, 101, 109, 111, 114, 121, 32, 109, 97, 112, 32, 117, 110, 97, 118, 97, 105, 108, 97, 98, 108, 101, 10, 0
bad_map: db 73, 110, 118, 97, 108, 105, 100, 32, 109, 101, 109, 111, 114, 121, 32, 109, 97, 112, 32, 101, 110, 116, 114, 121, 59, 32, 115, 116, 111, 112, 112, 101, 100, 10, 0
heap_title: db 10, 91, 32, 72, 101, 97, 112, 32, 47, 32, 82, 65, 77, 32, 93, 10, 65, 108, 108, 111, 99, 97, 116, 111, 114, 32, 97, 100, 100, 114, 101, 115, 115, 32, 99, 101, 105, 108, 105, 110, 103, 58, 32, 48, 120, 70, 48, 48, 48, 48, 48, 48, 48, 10, 0
ram_lbl: db 82, 101, 112, 111, 114, 116, 101, 100, 32, 117, 115, 97, 98, 108, 101, 32, 82, 65, 77, 32, 40, 77, 105, 66, 44, 32, 114, 111, 117, 110, 100, 101, 100, 41, 58, 32, 0
heap_base: db 72, 101, 97, 112, 32, 98, 97, 115, 101, 58, 32, 48, 120, 0
heap_cur: db 72, 101, 97, 112, 32, 99, 117, 114, 114, 101, 110, 116, 58, 32, 48, 120, 0
heap_end: db 72, 101, 97, 112, 32, 101, 110, 100, 58, 32, 48, 120, 0
heap_free: db 72, 101, 97, 112, 32, 102, 114, 101, 101, 32, 40, 77, 105, 66, 44, 32, 102, 108, 111, 111, 114, 41, 58, 32, 0
llm_title: db 10, 91, 32, 76, 76, 77, 32, 77, 101, 109, 111, 114, 121, 32, 93, 10, 0
dim_lbl: db 77, 111, 100, 101, 108, 32, 100, 105, 109, 101, 110, 115, 105, 111, 110, 58, 32, 0
layers_lbl: db 76, 97, 121, 101, 114, 115, 58, 32, 0
ctx_lbl: db 67, 111, 110, 116, 101, 120, 116, 58, 32, 0
model_base: db 77, 111, 100, 101, 108, 32, 98, 97, 115, 101, 58, 32, 48, 120, 0
model_size: db 77, 111, 100, 101, 108, 32, 98, 121, 116, 101, 115, 58, 32, 0
arena_base: db 65, 114, 101, 110, 97, 32, 98, 97, 115, 101, 58, 32, 48, 120, 0
arena_size: db 65, 114, 101, 110, 97, 32, 98, 121, 116, 101, 115, 58, 32, 0
k_base: db 75, 32, 99, 97, 99, 104, 101, 32, 98, 97, 115, 101, 58, 32, 48, 120, 0
v_base: db 86, 32, 99, 97, 99, 104, 101, 32, 98, 97, 115, 101, 58, 32, 48, 120, 0
kv_size: db 75, 43, 86, 32, 99, 97, 99, 104, 101, 32, 98, 121, 116, 101, 115, 58, 32, 0
