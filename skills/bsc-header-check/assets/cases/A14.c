#include "bishengc_safety.hbs"
_Safe void f(void){ _Unsafe static int *p = (int*)0; (void)p; }
int main(void){return 0;}
