#include "bishengc_safety.hbs"
_Safe int f(const int *_Borrow _ArrayElem _Nullable arr){
  if (arr == nullptr) return 0;
  return arr[0];
}
int main(void){return 0;}
