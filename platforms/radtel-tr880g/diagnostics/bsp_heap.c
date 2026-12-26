/* Bare-metal newlib heap: never overlap the reserved stack. */
#include <stddef.h>
#include <stdint.h>
#include <errno.h>
extern unsigned char _end, _stack_limit;
void *_sbrk(ptrdiff_t increment){
 static uintptr_t current;
 uintptr_t base=(uintptr_t)&_end,limit=(uintptr_t)&_stack_limit;
 if(!current)current=base;
 uintptr_t old=current;
 if(current<base||current>limit){errno=ENOMEM;return (void *)-1;}
 if(increment>=0){
  if((uintptr_t)increment>limit-current){errno=ENOMEM;return (void *)-1;}
  current+=(uintptr_t)increment;
 }else{
  uintptr_t amount=(uintptr_t)(-(increment+1))+1u;
  if(amount>current-base){errno=ENOMEM;return (void *)-1;}
  current-=amount;
 }
 return (void *)old;
}
