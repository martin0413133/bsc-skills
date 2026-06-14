#include "bishengc_safety.hbs"
_Safe int *_Owned make(void){
  _Unsafe { return __take_from_raw((int*)calloc(1, sizeof(int))); }
}
int main(void){return 0;}
