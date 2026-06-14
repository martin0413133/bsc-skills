#include "bishengc_safety.hbs"
#include "/home/zly/bsc/BiShengCSkills/common/bsc_compat.h"
_Safe void f(void){
  int *_Owned _ArrayElem _Nullable arr = SAFE_MEMALLOC_ARR(int, 10);
  if (arr == nullptr) return;
  SAFE_FREE_ARR(arr);
}
int main(void){return 0;}
