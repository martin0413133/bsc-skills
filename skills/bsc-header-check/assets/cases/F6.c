#include "bishengc_safety.hbs"
struct S { int v; };
_Safe const int *_Borrow get(const struct S *_Borrow s){ return &_Const s->v; }
int main(void){return 0;}
