#include "bishengc_safety.hbs"
struct S { int *p; };
_Safe const int *_Borrow get(const struct S *_Borrow s){
  _Unsafe { return s->p; }
}
int main(void){return 0;}
