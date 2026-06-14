#include "bishengc_safety.hbs"
_Safe void f(void){
  int *_Owned _ArrayElem arr = safe_malloc_array<int>(10, 0);
  arr[0] = 1;
  safe_free_array(arr);
}
int main(void){return 0;}
