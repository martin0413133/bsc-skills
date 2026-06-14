#include "bishengc_safety.hbs"
_Safe void f(int **_Borrow pp, int *v){
  _Unsafe { *pp = v; }
}
int main(void){return 0;}
