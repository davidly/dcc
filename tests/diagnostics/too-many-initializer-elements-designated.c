/* Designated initializers on sized arrays: in-range designators fill holes
 * without error, but once every element has been initialized a further
 * positional element is excess. Expected: one DCC-E0904 near the surplus
 * '3' (a positional element after the last designator has nowhere to go). */
int a[2] = { [0] = 1, [1] = 2, 3 };