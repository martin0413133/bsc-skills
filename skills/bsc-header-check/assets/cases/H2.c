#include "bishengc_safety.hbs"
#include "/home/zly/bsc/BiShengCSkills/common/bsc_compat.h"
_Safe void f(void){ int *_Owned _Nullable p = SAFE_MEMALLOC(int); SAFE_FREE(p); }
int main(void){return 0;}
