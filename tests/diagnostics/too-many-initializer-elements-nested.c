/* Nested braces on sized arrays: both an over-long row and a surplus row are
 * excess (C99 6.7.8p19/20 bounds every brace group by the array extent).
 * Expected: one DCC-E0904 near the surplus '3' in the first row, one near
 * the surplus '{' of the second declaration's third row, each recovered
 * cleanly so the following declaration still parses. */
int a[2][2] = { { 1, 2, 3 }, { 4, 5 } };
int b[2][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };