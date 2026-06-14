#include "bishengc_safety.hbs"
_Safe void f(void){ static int *_Owned p = nullptr; (void)p; }
int main(void){return 0;}
