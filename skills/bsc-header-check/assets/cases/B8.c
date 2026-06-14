#include "bishengc_safety.hbs"
_Safe void f(int *_Borrow p){ p++; (void)p; }
int main(void){return 0;}
