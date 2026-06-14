#include "bishengc_safety.hbs"
_Safe void alloc_out(int *_Owned *pp){
  _Unsafe { *pp = __take_from_raw((int*)malloc(sizeof(int))); }
}
int main(void){return 0;}
