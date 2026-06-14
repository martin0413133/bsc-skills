#include "bishengc_safety.hbs"
_Unsafe void f(void){ static int *p = (int*)0; (void)p; }
int main(void){return 0;}
