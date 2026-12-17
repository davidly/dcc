/* File-scope scalar arrays are bounded by their declared extent just like
 * automatic arrays (too-many-initializer-elements.c): the third element of
 * int a[2] is excess and must be reported, not stored past the object.
 * Expected: one DCC-E0904 near the surplus '33'. */
int a[2] = { 11, 22, 33 };