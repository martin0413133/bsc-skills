#include "bishengc_safety.hbs"
_Safe void alloc_out(int **pp){
  _Unsafe { *pp = (int*)malloc(sizeof(int)); }
}
int main(void){return 0;}
