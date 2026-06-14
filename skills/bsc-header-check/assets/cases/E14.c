#include "bishengc_safety.hbs"
_Safe int *_Owned _ArrayElem _Nullable make(size_t n){
  return safe_malloc_array<int>(n, 0);
}
int main(void){return 0;}
