#include "bishengc_safety.hbs"
_Safe void g(int *_Borrow _ArrayElem p);
_Safe void f(void){ int a[3] = {1,2,3}; g(a); }
int main(void){return 0;}
