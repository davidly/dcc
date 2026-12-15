#ifndef PH06_H
#define PH06_H
#define HV hv
static int hf(int n)
{
    int s = 0;
    {
        int HV = n * 2;
        s += HV;
        {
            int HV = 3;
            s += HV;
        }
    }
    return s;
}
#endif
