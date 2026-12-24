[BITS 32]
global switch_task

switch_task:
    push ebp
    push edi
    push esi
    push edx
    push ecx
    push ebx
    push eax

    mov eax, [esp + 32]
    mov [eax], esp

    mov esp, [esp + 36]

    pop eax
    pop ebx
    pop ecx
    pop edx
    pop esi
    pop edi
    pop ebp
    ret
