#include "bishengc_safety.hbs"
static int g_v = 0;
_Safe int *get(void){ _Unsafe { return &g_v; } }
int main(void){return 0;}
