#include "bishengc_safety.hbs"
_Safe void use(int *_Borrow _ArrayElem p, size_t n);
_Safe void f(void){
  int *_Owned _ArrayElem arr = safe_malloc_array<int>(10, 0);
  use(&_Mut arr[0], 10);
  safe_free_array(arr);
}
int main(void){return 0;}
