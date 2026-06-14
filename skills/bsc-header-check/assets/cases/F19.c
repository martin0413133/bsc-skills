#include "bishengc_safety.hbs"
struct S { int v; };
_Safe const int *_Borrow get(const struct S *_Borrow s){
  struct S local = {0};
  return &_Const local.v;
}
int main(void){return 0;}
