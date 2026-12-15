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

    ; Open and close a VFS descriptor through the process-owned fd table.
    mov eax, 5
    mov ebx, motd_path
    xor ecx, ecx
    xor edx, edx
    int 0x80
    cmp eax, 3
    jne failed
    mov ebx, eax
    mov eax, 6
    int 0x80
    test eax, eax
    jne failed

    ; Spawn /bin/smoke with argv = {"child", NULL}.
    sub esp, 8
    mov dword [esp], child_argument
    mov dword [esp + 4], 0
    mov eax, 110
    mov ebx, executable_path
    mov ecx, esp
    xor edx, edx
    int 0x80
    test eax, eax
    jle failed
    mov esi, eax

    ; Queue a second child before waiting so both children can be scheduled.
    mov eax, 110
    mov ebx, executable_path
    mov ecx, esp
    xor edx, edx
    int 0x80
    test eax, eax
    jle failed
    mov edi, eax

    ; Wait for both children and verify their exit statuses.
    sub esp, 4
    mov eax, 111
    mov ebx, esi
    mov ecx, esp
    xor edx, edx
    int 0x80
    test eax, eax
    jnz failed
    cmp dword [esp], 42
    jne failed
    mov eax, 111
    mov ebx, edi
    mov ecx, esp
    xor edx, edx
    int 0x80
    test eax, eax
    jnz failed
    cmp dword [esp], 42
    jne failed
    add esp, 4
    add esp, 8
    xor ebx, ebx
    jmp exit_task

child_task:
    cmp eax, 1
    jne failed
    test ebx, ebx
    jz failed
    mov edx, [ebx]
    test edx, edx
    jz failed
    cmp byte [edx], 'c'
    jne failed
    cmp byte [edx + 1], 'h'
    jne failed
    cmp byte [edx + 2], 'i'
    jne failed
    cmp byte [edx + 3], 'l'
    jne failed
    cmp byte [edx + 4], 'd'
    jne failed
    cmp byte [edx + 5], 0
    jne failed
    mov eax, 5
    mov ebx, motd_path
    xor ecx, ecx
    xor edx, edx
    int 0x80
    cmp eax, 3
    jne failed
    mov ebx, eax
    mov eax, 6
    int 0x80
    test eax, eax
    jne failed
    mov ebx, 42
    jmp exit_task

failed:
    mov ebx, 1

exit_task:
    mov eax, 1
    int 0x80
    hlt
    jmp $

executable_path:
    db "/bin/smoke", 0
motd_path:
    db "/etc/motd", 0
child_argument:
    db "child", 0

file_end:
