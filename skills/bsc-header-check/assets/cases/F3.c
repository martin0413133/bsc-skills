#include "bishengc_safety.hbs"
_Safe int *_Borrow make(void){
  _Unsafe { return (int*)malloc(sizeof(int)); }
}
int main(void){return 0;}
