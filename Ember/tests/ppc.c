#include "recomp_funcs.h"
#include <stdio.h>
int main(void){
    CPU c={0};
    fn_80003100(&c);
    printf("synthetic PowerPC addi + blr returned %u\n", (unsigned)c.r[3]);
    return c.r[3]!=42;
}
