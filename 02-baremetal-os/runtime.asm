; ============================================================================
; os/runtime.asm — Bare-Metal Platform Layer (Bump Allocator + String/Fmt API)
;
; Drop-in bare-metal replacement for src/syscalls.asm:
;   - sys_write_all -> unified COM1 + VGA console output
;   - sys_mmap_anon -> 64-byte-aligned AVX2-zeroed bump allocator over the
;                      eligible physical RAM regions from Multiboot mmap
;   - sys_clock_ns  -> PIT-calibrated RDTSC nanosecond timer
;   - String & number formatting/parsing utilities (identical ABI to Phase 1)
; ============================================================================

bits 64
default rel

%include "os_constants.inc"

extern _kernel_end
extern console_write
extern timer_ns

section .text

global mem_init
global sys_mmap_anon
global sys_munmap
global sys_write_all
global sys_clock_ns
global str_len
global str_eq
global parse_u64
global parse_f32
global write_cstr
global write_u64
global write_f64_2dp
global write_hex64_raw

global g_total_ram_mb
global g_heap_base
global g_heap_cur
global g_heap_end
global g_arena_used_mb

; ----------------------------------------------------------------------------
; int64 mem_init(const void *mbi in rdi, uint64 mod_start in rsi, uint64 mod_end in rdx)
; Collects usable RAM regions in low RAM or [4 GiB, 16 GiB) that do NOT
; overlap [0, kernel_end) or [mod_start, mod_end).
; Returns 0 on success, -1 if no usable heap found.
; ----------------------------------------------------------------------------
mem_init:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov r12, rsi
    and r12, -4096
    lea r13, [rdx+4095]
    and r13, -4096
    lea r14, [rel _kernel_end]
    add r14, 4095
    and r14, -4096
    cmp r14, 0x200000
    jae .floor_ok
    mov r14, 0x200000
.floor_ok:
    mov qword [rel g_region_count], 0
    mov qword [rel g_used_bytes], 0
    mov qword [rel g_arena_used_mb], 0
    mov qword [rel total_ram_bytes], 0
    ; 単一モデルの起動構成のみ対応。マップなしでは安全側に停止。
    cmp dword [rdi+MBI_MODS_COUNT], 1
    jne .err
    test dword [rdi+MBI_FLAGS], 0x40
    jz .err
    mov ebx, [rdi+MBI_MMAP_ADDR]
    mov ebp, [rdi+MBI_MMAP_LENGTH]
    add rbp, rbx
    mov rax, 0x100000000
    cmp rbp, rax
    ja .err
    mov [rel map_start], rbx
    mov [rel map_end], rbp
    mov [rel mbi_ptr], rdi
    ; 全エントリの構造を先に検証する。
    mov r15, rbx
.validate:
    cmp r15, rbp
    je .scan
    mov rax, rbp
    sub rax, r15
    cmp rax, 24
    jb .err
    mov ecx, [r15]
    cmp ecx, 20
    jb .err
    add rcx, 4
    cmp rcx, rax
    ja .err
    mov rax, [r15+4]
    add rax, [r15+12]
    jc .err
    add r15, rcx
    jmp .validate
.scan:
    cmp rbx, rbp
    je .done
    cmp dword [rbx+20], 1
    jne .next
    mov rax, [rbx+12]
    add [rel total_ram_bytes], rax
    jc .err
    ; 下位と上位の窓を独立に切り出す。
    mov r8, [rbx+4]
    mov r9, r8
    add r9, [rbx+12]
    cmp r8, r14
    cmovb r8, r14
    mov eax, 0xF0000000
    cmp r9, rax
    cmova r9, rax
    call .subtract_model
    jc .err
    mov r8, [rbx+4]
    mov r9, r8
    add r9, [rbx+12]
    mov rax, 0x100000000
    cmp r8, rax
    cmovb r8, rax
    mov rax, 0x400000000
    cmp r9, rax
    cmova r9, rax
    call .subtract_model
    jc .err
.next:
    mov eax, [rbx]
    lea rbx, [rbx+rax+4]
    jmp .scan
.subtract_model:
    cmp r8, r9
    jae .empty
    cmp r9, r12
    jbe .add_region
    cmp r8, r13
    jae .add_region
    push r9
    cmp r9, r12
    cmova r9, r12
    call .add_region
    pop r9
    jc .return
    mov r8, r13
    jmp .add_region
.empty:
    clc
.return:
    ret
.add_region:
    ; 4KiB境界に内側へ丸める。小さな領域も保持する。
    add r8, 4095
    jc .empty
    and r8, -4096
    and r9, -4096
    cmp r8, r9
    jae .empty
    ; 予約マップと重複する候補は全体を除外（保守的）。
    mov r10, [rel map_start]
.check_reserved:
    cmp r10, [rel map_end]
    jae .check_boot
    cmp dword [r10+20], 1
    je .advance
    mov rax, [r10+4]
    cmp rax, r9
    jae .advance
    add rax, [r10+12]
    cmp rax, r8
    ja .empty
.advance:
    mov eax, [r10]
    lea r10, [r10+rax+4]
    jmp .check_reserved
.check_boot:
    ; 起動情報を含む候補は除外する（通常は2MiB未満）。
    mov rax, [rel map_start]
    cmp rax, r9
    jae .check_mbi
    cmp [rel map_end], r8
    ja .empty
.check_mbi:
    mov rax, [rel mbi_ptr]
    cmp rax, r9
    jae .check_existing
    add rax, 4096
    cmp rax, r8
    ja .empty
.check_existing:
    lea r10, [rel g_regions]
    mov rcx, [rel g_region_count]
    xor edx, edx
.overlap:
    cmp rdx, rcx
    jae .store
    cmp r8, [r10+16]
    jae .advance_region
    cmp r9, [r10]
    jbe .advance_region
    ; 重複するavailableエントリは二重割当を避けるため起動拒否。
    stc
    ret
.advance_region:
    add r10, 24
    inc rdx
    jmp .overlap
.store:
    cmp rcx, 64
    jae .full
    mov [r10], r8
    mov [r10+8], r8
    mov [r10+16], r9
    inc qword [rel g_region_count]
    clc
    ret
.full:
    stc
    ret
.done:
    ; 最大領域を先頭へ移す。既存のArena配置を維持する。
    lea r10, [rel g_regions]
    mov rcx, [rel g_region_count]
    xor r15d, r15d
    xor r11d, r11d
    xor edx, edx
.best:
    cmp rdx, rcx
    jae .best_done
    mov rax, [r10+16]
    sub rax, [r10]
    cmp rax, r15
    jbe .best_next
    mov r15, rax
    mov r11, r10
.best_next:
    add r10, 24
    inc rdx
    jmp .best
.best_done:
    cmp r15, 0x1000000
    jb .err
    lea r10, [rel g_regions]
    mov rax, [r11]
    xchg rax, [r10]
    mov [r11], rax
    mov rax, [r11+8]
    xchg rax, [r10+8]
    mov [r11+8], rax
    mov rax, [r11+16]
    xchg rax, [r10+16]
    mov [r11+16], rax
    mov rax, [r10]
    mov [rel g_heap_base], rax
    mov [rel g_heap_cur], rax
    mov rax, [r10+16]
    mov [rel g_heap_end], rax
    mov rax, [rel total_ram_bytes]
    add rax, 524288
    shr rax, 20
    mov [rel g_total_ram_mb], rax
    xor eax, eax
    jmp .ret
.err:
    mov rax, -1
.ret:
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

; BSP専用。各要求は一つの連続領域内で完結する。
sys_mmap_anon:
    xor esi, esi
    jmp alloc_from_region
; rdi=size, rsi=開始領域番号。診断用の領域指定入口。
global alloc_from_region
alloc_from_region:
    mov rcx, rdi
    test rcx, rcx
    jz .oom
    add rcx, 63
    jc .oom
    and rcx, -64
    lea r10, [rel g_regions]
    lea rax, [rsi+rsi*2]
    lea r10, [r10+rax*8]
.find:
    cmp rsi, [rel g_region_count]
    jae .oom
    mov rax, [r10+8]
    mov rdx, rax
    add rdx, rcx
    jc .next
    cmp rdx, [r10+16]
    ja .next
    mov [r10+8], rdx
    test rsi, rsi
    jnz .account
    mov [rel g_heap_cur], rdx
.account:
    add [rel g_used_bytes], rcx
    mov r8, [rel g_used_bytes]
    add r8, 524288
    shr r8, 20
    mov [rel g_arena_used_mb], r8
    vxorps ymm0, ymm0, ymm0
    mov r8, rax
    mov r9, rcx
.zero:
    test r9, r9
    jz .done
    vmovdqa [r8], ymm0
    vmovdqa [r8+32], ymm0
    add r8, 64
    sub r9, 64
    jmp .zero
.done:
    vzeroupper
    ret
.next:
    inc rsi
    add r10, 24
    jmp .find
.oom:
    mov rax, -1
    ret

; ----------------------------------------------------------------------------
; int64 sys_munmap(void *addr, uint64 size) -> no-op in bare-metal bump arena
; ----------------------------------------------------------------------------
sys_munmap:
    xor     eax, eax
    ret

; ----------------------------------------------------------------------------
; int64 sys_write_all(int fd, const void *buf, uint64 len)
; Routes stdout/stderr directly to our bare-metal console (COM1 + VGA).
; ----------------------------------------------------------------------------
sys_write_all:
    mov     rdi, rsi
    mov     rsi, rdx
    call    console_write
    xor     eax, eax
    ret

; ----------------------------------------------------------------------------
; uint64 sys_clock_ns(void)
; ----------------------------------------------------------------------------
sys_clock_ns:
    jmp     timer_ns

; ============================================================================
; String & Numeric Formatting / Parsing Helpers (Identical ABI to Phase 1)
; ============================================================================

str_len:
    xor     eax, eax
.lp:
    cmp     byte [rdi + rax], 0
    je      .ret
    inc     rax
    jmp     .lp
.ret:
    ret

str_eq:
.lp:
    movzx   eax, byte [rdi]
    movzx   edx, byte [rsi]
    cmp     al, dl
    jne     .ne
    test    al, al
    jz      .eq
    inc     rdi
    inc     rsi
    jmp     .lp
.eq:
    mov     eax, 1
    ret
.ne:
    xor     eax, eax
    ret

parse_u64:
    xor     eax, eax
.lp:
    movzx   edx, byte [rdi]
    sub     edx, '0'
    cmp     edx, 9
    ja      .done
    imul    rax, rax, 10
    add     rax, rdx
    inc     rdi
    jmp     .lp
.done:
    ret

parse_f32:
    vxorps  xmm0, xmm0, xmm0
    vmovsd  xmm1, [rel d_ten]
    xor     ecx, ecx
    cmp     byte [rdi], '-'
    jne     .int_lp
    mov     ecx, 1
    inc     rdi
.int_lp:
    movzx   eax, byte [rdi]
    sub     eax, '0'
    cmp     eax, 9
    ja      .check_dot
    vmulsd  xmm0, xmm0, xmm1
    vcvtsi2sd xmm2, xmm2, eax
    vaddsd  xmm0, xmm0, xmm2
    inc     rdi
    jmp     .int_lp
.check_dot:
    cmp     byte [rdi], '.'
    jne     .finish
    inc     rdi
    vmovsd  xmm3, [rel d_tenth]
.frac_lp:
    movzx   eax, byte [rdi]
    sub     eax, '0'
    cmp     eax, 9
    ja      .finish
    vcvtsi2sd xmm2, xmm2, eax
    vmulsd  xmm2, xmm2, xmm3
    vaddsd  xmm0, xmm0, xmm2
    vmulsd  xmm3, xmm3, [rel d_tenth]
    inc     rdi
    jmp     .frac_lp
.finish:
    test    ecx, ecx
    jz      .to_f32
    vxorpd  xmm0, xmm0, [rel d_signbit]
.to_f32:
    vcvtsd2ss xmm0, xmm0, xmm0
    ret

write_cstr:
    push    rbx
    push    r12
    mov     ebx, edi
    mov     r12, rsi
    mov     rdi, rsi
    call    str_len
    mov     edi, ebx
    mov     rsi, r12
    mov     rdx, rax
    call    sys_write_all
    pop     r12
    pop     rbx
    ret

write_u64:
    push    rbx
    sub     rsp, 32
    mov     ebx, edi
    mov     rax, rsi
    lea     rcx, [rsp + 31]
    mov     r8, rcx
    mov     r9d, 10
    test    rax, rax
    jnz     .lp
    dec     rcx
    mov     byte [rcx], '0'
    jmp     .emit
.lp:
    xor     edx, edx
    div     r9
    add     dl, '0'
    dec     rcx
    mov     [rcx], dl
    test    rax, rax
    jnz     .lp
.emit:
    mov     edi, ebx
    mov     rsi, rcx
    mov     rdx, r8
    sub     rdx, rcx
    call    sys_write_all
    add     rsp, 32
    pop     rbx
    ret

write_f64_2dp:
    push    rbx
    push    r12
    sub     rsp, 24
    mov     ebx, edi
    vmulsd  xmm0, xmm0, [rel d_100]
    vaddsd  xmm0, xmm0, [rel d_half]
    vcvttsd2si rax, xmm0
    test    rax, rax
    jns     .pos
    xor     eax, eax
.pos:
    xor     edx, edx
    mov     rcx, 100
    div     rcx
    mov     r12, rdx
    mov     edi, ebx
    mov     rsi, rax
    call    write_u64
    mov     byte [rsp], '.'
    mov     rax, r12
    xor     edx, edx
    mov     rcx, 10
    div     rcx
    add     al, '0'
    add     dl, '0'
    mov     [rsp + 1], al
    mov     [rsp + 2], dl
    mov     edi, ebx
    mov     rsi, rsp
    mov     edx, 3
    call    sys_write_all
    add     rsp, 24
    pop     r12
    pop     rbx
    ret

; void write_hex64_raw(uint64 val in rdi) — prints 8 or 16 hex digits (no 0x prefix)
write_hex64_raw:
    push    rbx
    sub     rsp, 24
    mov     rax, rdi
    lea     rbx, [rel hex_digits]
    ; Print compact: 8 digits if upper 32 bits == 0, else 16 digits
    mov     rcx, rax
    shr     rcx, 32
    test    ecx, ecx
    jz      .hex8
    mov     ecx, 16
    jmp     .gen
.hex8:
    mov     ecx, 8
.gen:
    mov     r8d, ecx
    lea     rdx, [rsp + rcx]
.lp:
    dec     rdx
    mov     r9, rax
    and     r9d, 0x0F
    mov     r9b, [rbx + r9]
    mov     [rdx], r9b
    shr     rax, 4
    dec     ecx
    jnz     .lp
    mov     rdi, rsp
    mov     rsi, r8
    call    console_write
    add     rsp, 24
    pop     rbx
    ret

section .rodata
align 16
d_ten:      dq 10.0
d_tenth:    dq 0.1
d_100:      dq 100.0
d_half:     dq 0.5
d_signbit:  dq 0x8000000000000000, 0
hex_digits: db "0123456789ABCDEF"

section .bss
alignb 8
total_ram_bytes: resq 1
g_total_ram_mb:  resq 1
g_heap_base:     resq 1
g_heap_cur:      resq 1
g_heap_end:      resq 1
g_arena_used_mb: resq 1

alignb 8
global g_regions, g_region_count, g_used_bytes
g_regions: resq 64*3
g_region_count: resq 1
g_used_bytes: resq 1
map_start: resq 1
map_end: resq 1
mbi_ptr: resq 1
