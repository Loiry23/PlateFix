option casemap:none
EXTERN g_cache:BYTE
EXTERN g_events:BYTE
EXTERN g_count:DWORD
EXTERN g_epoch:DWORD
EXTERN g_original:QWORD
EXTERN g_continue:QWORD
PUBLIC learn_entry
PUBLIC fallback_entry

SAVE_REGS MACRO
 pushfq
 push rax
 push rcx
 push rdx
 push r8
 push r9
 push r10
 push r11
ENDM
RESTORE_REGS MACRO
 pop r11
 pop r10
 pop r9
 pop r8
 pop rdx
 pop rcx
 pop rax
 popfq
ENDM
; r10d=record, r8d=model, r11d=base, rdx=plate. Log only; full buffer never blocks restore.
EMIT MACRO action
 LOCAL skip
 mov eax,1
 lock xadd dword ptr [g_count],eax
 cmp eax,8192
 jae skip
 mov ecx,eax
 shl rcx,5
 lea r9,g_events
 add r9,rcx
 mov dword ptr [r9+4],action
 mov dword ptr [r9+8],r10d
 mov dword ptr [r9+12],r8d
 mov dword ptr [r9+16],r11d
 mov eax,dword ptr [g_epoch]
 mov dword ptr [r9+20],eax
 mov qword ptr [r9+24],rdx
 mov dword ptr [r9],1
skip:
ENDM
.code
learn_entry PROC
 ; The original success path had already loaded the 8-byte plate into RAX.
 mov [rdi+60h],rax
 SAVE_REGS
 movzx r10d,word ptr [rsi+0F8h]
 test r10d,r10d
 jz learn_end
 movzx eax,word ptr [rdi+14h]
 cmp eax,r10d
 jne learn_end
 mov r8d,[rdi+1Ch]
 test r8d,r8d
 jz learn_end
 mov r11d,[rdi+18h]
 mov rdx,[rdi+60h]
 test rdx,rdx
 jz learn_end
 mov rax,0055522020424F42h
 cmp rdx,rax
 je learn_end
 mov rax,2055522020424F42h
 cmp rdx,rax
 je learn_end
 ; Accept printable plate bytes; nulls only as trailing padding.
 mov rcx,rdx
 xor eax,eax
validate_byte:
 test rcx,rcx
 jz validated
 mov r9b,cl
 test r9b,r9b
 jz learn_end
 cmp r9b,20h
 jb learn_end
 cmp r9b,7Eh
 ja learn_end
 cmp r9b,20h
 je next_byte
 mov eax,1
next_byte:
 shr rcx,8
 jmp validate_byte
validated:
 test eax,eax
 jz learn_end
 mov eax,r10d
 shl rax,5
 lea r9,g_cache
 add r9,rax
 xor eax,eax
 mov ecx,1
 lock cmpxchg dword ptr [r9],ecx
 jne learn_end
 mov eax,dword ptr [g_epoch]
 cmp dword ptr [r9+24],eax
 je same_generation
 mov dword ptr [r9+24],eax
 mov dword ptr [r9+4],0
same_generation:
 cmp dword ptr [r9+4],2
 je learn_unlock
 cmp dword ptr [r9+4],0
 je learn_store
 cmp dword ptr [r9+8],r8d
 jne learn_conflict
 cmp dword ptr [r9+12],r11d
 jne learn_store
 cmp qword ptr [r9+16],rdx
 je learn_unlock
learn_store:
 mov dword ptr [r9+8],r8d
 mov dword ptr [r9+12],r11d
 mov qword ptr [r9+16],rdx
 mov dword ptr [r9+4],1
 mov dword ptr [r9],0
 EMIT 1
 jmp learn_end
learn_conflict:
 mov dword ptr [r9+4],2
 mov dword ptr [r9],0
 EMIT 4
 jmp learn_end
learn_unlock:
 mov dword ptr [r9],0
learn_end:
 RESTORE_REGS
 jmp qword ptr [g_continue]
learn_entry ENDP

fallback_entry PROC
 SAVE_REGS
 lea rax,[rdi+60h]
 cmp rcx,rax
 jne pass_original
 movzx r10d,word ptr [rsi+0F8h]
 test r10d,r10d
 jz pass_original
 movzx eax,word ptr [rdi+14h]
 cmp eax,r10d
 jne pass_original
 mov r8d,[rdi+1Ch]
 test r8d,r8d
 jz pass_original
 mov r11d,[rdi+18h]
 mov eax,r10d
 shl rax,5
 lea r9,g_cache
 add r9,rax
 xor eax,eax
 mov edx,1
 lock cmpxchg dword ptr [r9],edx
 jne pass_original
 mov eax,dword ptr [g_epoch]
 cmp dword ptr [r9+24],eax
 jne fallback_unlock
 cmp dword ptr [r9+4],1
 jne fallback_unlock
 cmp dword ptr [r9+8],r8d
 jne fallback_unlock
 cmp dword ptr [r9+12],r11d
 jne fallback_unlock
 mov rdx,qword ptr [r9+16]
 mov [rcx],rdx
 mov dword ptr [r9],0
 EMIT 2
 RESTORE_REGS
 mov rax,rcx
 mov rdx,qword ptr [rax]
 ret
fallback_unlock:
 mov dword ptr [r9],0
 xor edx,edx
 EMIT 3
pass_original:
 RESTORE_REGS
 jmp qword ptr [g_original]
fallback_entry ENDP
END
