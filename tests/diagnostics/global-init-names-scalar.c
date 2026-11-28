/* A file-scope initializer that names a scalar is not a constant: dcc
 * stored the variable's address, so `y + 1` became `dw _y+2`. */
int y = 3;
int x = y + 1;
