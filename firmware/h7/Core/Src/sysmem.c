#include <stdint.h>
#include <stddef.h>
#include <errno.h>
extern char _end, __heap_end;
void _init(void) {}
void _fini(void) {}
void *_sbrk(ptrdiff_t increment) {
    static uintptr_t top=(uintptr_t)&_end;
    uintptr_t next=top+increment;
    if(next>(uintptr_t)&__heap_end || next<(uintptr_t)&_end) {
        errno=ENOMEM;
        return (void *)-1;
    }
    uintptr_t old=top;
    top=next;
    return (void *)old;
}
