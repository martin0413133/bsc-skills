#include "bishengc_safety.hbs"
_Safe void f(void){ _Unsafe static int x = 1; (void)x; }
int main(void){return 0;}
