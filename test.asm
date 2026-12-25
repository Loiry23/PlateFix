option casemap:none
EXTERN learn_entry:PROC
EXTERN fallback_entry:PROC
PUBLIC run_learn
PUBLIC run_fallback
PUBLIC old_leaf
PUBLIC learn_return
.code
run_learn PROC
 push rsi
 push rdi
 sub rsp,28h
 mov rsi,rcx
 mov rdi,rdx
 mov rax,r8
 call learn_entry
 add rsp,28h
 pop rdi
 pop rsi
 ret
run_learn ENDP
run_fallback PROC
 push rsi
 push rdi
 sub rsp,28h
 mov rsi,rdx
 mov rdi,r8
 call fallback_entry
 add rsp,28h
 pop rdi
 pop rsi
 ret
run_fallback ENDP
old_leaf PROC
 mov rax,rcx
 mov rdx,0055522020424F42h
 mov [rax],rdx
 ret
old_leaf ENDP
learn_return PROC
 ret
learn_return ENDP
END
