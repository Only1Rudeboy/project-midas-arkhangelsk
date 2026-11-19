/* test-only Bunker 3 switch for the offline anim harnesses (anim_converter, death_v21_1):
 * the same two functions as port/src/port_bunker3.c, without the level code. Not in the game build. */
#include "port_bunker3.h"
static int s_b3Active;
int portBunker3Active(void) { return s_b3Active; }
void portBunker3SetActive(int on) { s_b3Active = on ? 1 : 0; }
