/* The declarator's own dimensions plus those of an array typedef count
 * against the 12-dimension limit exactly as the spelled-out array does
 * (BUG-151); they must not be silently undersized. */
typedef char t4[2][2][2][2];
typedef char t12[2][2][2][2][2][2][2][2][2][2][2][2];

int main(void)
{
    t4 y[2][2][2][2][2][2][2][2][2];
    static t12 f[2];

    return (int)(sizeof y + sizeof f);
}
