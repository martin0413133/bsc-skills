#include "bishengc_safety.hbs"
struct S { int *_Owned p; };
_Safe void f(struct S *_Owned s){
  _Unsafe {
    free(__move_to_raw(s->p));
    free((void*)__move_to_raw(s));
  }
}
int main(void){return 0;}
