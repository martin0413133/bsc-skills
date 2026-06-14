#include "bishengc_safety.hbs"
_Safe void f(int *_Borrow *_Owned pp){
  _Unsafe { free((void*)__move_to_raw(pp)); }
}
int main(void){return 0;}
