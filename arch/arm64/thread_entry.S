/* R OS — First-entry bootstrap trampoline for newly created kernel threads */

.section .text
.balign 4
.global thread_entry_trampoline
.type thread_entry_trampoline, %function
thread_entry_trampoline:
    bl thread_bootstrap_enter

1:
    wfe
    b 1b
.size thread_entry_trampoline, . - thread_entry_trampoline
