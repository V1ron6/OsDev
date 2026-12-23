; ByteBandit ring-3 process API smoke workload.
; The initial task spawns itself with one argument and waits for its child.

bits 32

%define USER_BASE 0x08000000

org USER_BASE

ehdr:
    db 0x7F, "ELF"
    db 1, 1, 1, 0
    times 8 db 0
    dw 2
    dw 3
    dd 1
    dd USER_BASE + code - $$
    dd 52
    dd 0
    dd 0
    dw 52
    dw 32
    dw 1
    dw 0
    dw 0
    dw 0

phdr:
    dd 1
    dd 0
    dd USER_BASE
    dd USER_BASE
    dd file_end - $$
    dd file_end - $$
    dd 5
    dd 0x1000

code:
    test eax, eax
    jnz child_task

    ; Queue four children before waiting so their timer slices overlap.
    sub esp, 28
    mov dword [esp + 20], child_argument
    mov dword [esp + 24], 0
    xor esi, esi
spawn_loop:
    mov eax, 110
    mov ebx, executable_path
    mov ecx, esp
    add ecx, 20
    xor edx, edx
    int 0x80
    test eax, eax
    jle failed_spawn
    mov [esp + esi], eax
    add esi, 4
    cmp esi, 16
    jne spawn_loop

    ; Wait for all four children and verify their exit statuses.
    xor esi, esi
wait_loop:
    mov eax, 111
    mov ebx, [esp + esi]
    mov ecx, esp
    add ecx, 16
    xor edx, edx
    int 0x80
    test eax, eax
    jnz failed_wait
    cmp dword [esp + 16], 42
    jne failed_status
    add esi, 4
    cmp esi, 16
    jne wait_loop
    add esp, 28
    xor ebx, ebx
    jmp exit_task

child_task:
    cmp eax, 1
    jne failed_child_argument
    test ebx, ebx
    jz failed_child_argument
    mov edx, [ebx]
    test edx, edx
    jz failed_child_argument
    cmp byte [edx], 'c'
    jne failed_child_argument
    cmp byte [edx + 1], 'h'
    jne failed_child_argument
    cmp byte [edx + 2], 'i'
    jne failed_child_argument
    cmp byte [edx + 3], 'l'
    jne failed_child_argument
    cmp byte [edx + 4], 'd'
    jne failed_child_argument
    cmp byte [edx + 5], 0
    jne failed_child_argument
    mov eax, 101
    mov ebx, 20
    int 0x80
    test eax, eax
    jne failed_child_sleep
    mov ebx, 42
    jmp exit_task

failed_spawn:
    mov ebx, 13
    jmp exit_task

failed_wait:
    mov ebx, 14
    jmp exit_task

failed_status:
    mov ebx, 15
    jmp exit_task

failed_child_argument:
    mov ebx, 21
    jmp exit_task

failed_child_sleep:
    mov ebx, 23

exit_task:
    mov eax, 1
    int 0x80
    hlt
    jmp $

executable_path:
    db "/bin/smoke", 0
child_argument:
    db "child", 0

file_end:
