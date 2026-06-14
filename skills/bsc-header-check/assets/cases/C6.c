#include "bishengc_safety.hbs"
_Safe void f(int *_Owned *_Owned pp){
  _Unsafe {
    free(__move_to_raw(*pp));
    free((void*)__move_to_raw(pp));
  }
}
int main(void){return 0;}
