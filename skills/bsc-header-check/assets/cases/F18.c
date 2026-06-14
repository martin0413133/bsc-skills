#include "bishengc_safety.hbs"
struct S { int v; };
_Safe const int *_Borrow inner(const struct S *_Borrow s){ return &_Const s->v; }
_Safe const int *_Borrow outer(const struct S *_Borrow s){ return inner(s); }
int main(void){return 0;}
