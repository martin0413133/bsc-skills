#include "bishengc_safety.hbs"
_Safe int *_Owned make(size_t n){
  _Unsafe { return __take_from_raw((int*)calloc(n, sizeof(int))); }
}
int main(void){return 0;}
