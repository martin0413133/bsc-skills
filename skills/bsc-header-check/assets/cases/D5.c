#include "bishengc_safety.hbs"
_Safe void take(int *_Owned _ArrayElem arr){ safe_free_array(arr); }
int main(void){return 0;}
