; メモリ診断 v0.4.0
bits 64
default rel
%include "os_constants.inc"
%include "constants.inc"
extern g_mb_info, g_ctx, g_heap_base, g_heap_cur, g_heap_end, g_total_ram_mb
extern write_cstr, write_u64, write_hex64_raw
extern g_regions, g_region_count, g_used_bytes, g_arena_used_mb, alloc_from_region
global diagnostics_mem, diagnostics_memtest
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
    TEXT regions_title
    lea r12, [rel g_regions]
    xor r13d, r13d
    xor r14d, r14d
    xor r15d, r15d
.region_loop:
    cmp r13, [rel g_region_count]
    jae .region_done
    DEC region_lbl, r13
    HEX heap_base, [r12]
    HEX heap_cur, [r12+8]
    HEX heap_end, [r12+16]
    mov rax, [r12+16]
    sub rax, [r12]
    add r14, rax
    mov rax, [r12+16]
    sub rax, [r12+8]
    add r15, rax
    TEXT region_free
    mov rsi, [r12+16]
    sub rsi, [r12+8]
    mov edi, 1
    call write_u64
    TEXT nl
    add r12, 24
    inc r13
    jmp .region_loop
.region_done:
    DEC total_lbl, r14
    DEC used_lbl, [rel g_used_bytes]
    DEC free_lbl, r15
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
; 各領域の未割当先頭64Bで実際のアロケータを試験する。
; BSPのみ、APは待機中。元データ・カーソル・統計を復元する。
diagnostics_memtest:
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 64
    lea r12, [rel g_regions]
    xor r13d, r13d
.loop:
    cmp r13, [rel g_region_count]
    jae .done
    DEC region_lbl, r13
    mov r14, [r12+8]
    mov rax, [r12+16]
    sub rax, r14
    cmp rax, 64
    jb .skip
    ; 元の64Bをスタックに退避。
    mov rsi, r14
    mov rdi, rsp
    mov ecx, 8
    cld
    rep movsq
    mov edi, 64
    mov rsi, r13
    call alloc_from_region
    cmp rax, r14
    jne .unexpected
    xor r15d, r15d
    xor ecx, ecx
.check_zero:
    cmp qword [r14+rcx*8], 0
    jne .restore
    inc ecx
    cmp ecx, 8
    jb .check_zero
    mov rax, 0x55AA1234FEDC9876
    mov [r14], rax
    mfence
    cmp [r14], rax
    jne .restore
    not rax
    mov [r14], rax
    mfence
    cmp [r14], rax
    jne .restore
    mov r15d, 1
.restore:
    mov rsi, rsp
    mov rdi, r14
    mov ecx, 8
    rep movsq
    mfence
    mov rsi, rsp
    mov rdi, r14
    mov ecx, 8
    repe cmpsq
    je .rollback
    xor r15d, r15d
.rollback:
    mov [r12+8], r14
    test r13, r13
    jnz .account
    mov [rel g_heap_cur], r14
.account:
    sub qword [rel g_used_bytes], 64
    mov rax, [rel g_used_bytes]
    add rax, 524288
    shr rax, 20
    mov [rel g_arena_used_mb], rax
    test r15d, r15d
    jz .fail
    TEXT test_pass
    jmp .next
.unexpected:
    ; 事前の空き確認と割当結果が矛盾した場合は継続しない。
    TEXT test_unexpected
    jmp .done
.fail:
    TEXT test_fail
    jmp .next
.skip:
    TEXT test_skip
.next:
    add r12, 24
    inc r13
    jmp .loop
.done:
    add rsp, 64
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret

section .rodata
nl: db 10, 0
cpu_title: db "[ CPU / Paging ]", 10, "Configured: 16 GiB identity map, 2 MiB pages", 10, 0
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
heap_title: db 10, "[ Heap / RAM ]", 10, "Allocator: multi-region bump; primary region follows", 10, 0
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

regions_title: db 10, "[ Heap Regions: exact bytes ]", 10, 0
region_lbl: db "Region: ", 0
region_free: db "Free bytes: ", 0
total_lbl: db "Total managed bytes: ", 0
used_lbl: db "Total used bytes: ", 0
free_lbl: db "Total free bytes: ", 0
test_pass: db "[memtest] PASS: allocation, zeroing, patterns, restored", 10, 0
test_fail: db "[memtest] FAIL: data mismatch", 10, 0
test_skip: db "[memtest] SKIP: less than 64 bytes free", 10, 0
test_unexpected: db "[memtest] FAIL: unexpected allocation; reboot recommended", 10, 0
