#include "bishengc_safety.hbs"
_Safe int f(int *_Borrow p){ return p[0]; }
int main(void){return 0;}
