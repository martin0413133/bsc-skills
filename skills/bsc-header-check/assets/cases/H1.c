#include "bishengc_safety.hbs"
#include "/home/zly/bsc/BiShengCSkills/common/bsc_compat.h"
_Safe void f(void){ int *_Owned p = SAFE_MEMALLOC(int); _Unsafe { (void)p; } }
int main(void){return 0;}
