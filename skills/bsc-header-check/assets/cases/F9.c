#include "bishengc_safety.hbs"
static int g_v = 0;
_Safe int *_Borrow get(void){ _Unsafe { return &_Mut g_v; } }
int main(void){return 0;}
