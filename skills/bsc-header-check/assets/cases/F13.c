#include "bishengc_safety.hbs"
_Safe void inc(int *_Borrow p){ *p = *p + 1; }
int main(void){return 0;}
