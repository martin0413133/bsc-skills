#include "bishengc_safety.hbs"
struct S { int v; };
_Safe const int *get(const struct S *_Borrow s){
  _Unsafe { return &s->v; }
}
int main(void){return 0;}
