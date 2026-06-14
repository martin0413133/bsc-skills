#include "bishengc_safety.hbs"
struct S { int *_Owned p; };
_Safe void f(struct S *_Borrow s){(void)s;}
int main(void){return 0;}
