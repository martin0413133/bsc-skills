#include "bishengc_safety.hbs"
extern int *g;
_Safe void store(int *_Borrow p){ _Unsafe { g = p; } }
int main(void){return 0;}
