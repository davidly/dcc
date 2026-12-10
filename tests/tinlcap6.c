/*
 * tinlcap6.c - regression test: a caller with more than 128 distinct
 * identifiers (the per-function identifier table is full) that reads a global
 * through an inlined callee. The global with a 61-character name must still
 * be read (no local of that name exists in the "none" caller, one lives in a
 * closed sibling block of the "sib" caller), and a caller local named like
 * the callee's global must not capture the callee's read in the "hide"
 * caller. Expected output comes from the host compiler.
 */
#include <stdio.h>

#define LONGG Gxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx

int LONGG = 5;
int lim = 9;

int v000 = 0, v001 = 1, v002 = 2, v003 = 3, v004 = 4, v005 = 0, v006 = 1, v007 = 2;
int v008 = 3, v009 = 4, v010 = 0, v011 = 1, v012 = 2, v013 = 3, v014 = 4, v015 = 0;
int v016 = 1, v017 = 2, v018 = 3, v019 = 4, v020 = 0, v021 = 1, v022 = 2, v023 = 3;
int v024 = 4, v025 = 0, v026 = 1, v027 = 2, v028 = 3, v029 = 4, v030 = 0, v031 = 1;
int v032 = 2, v033 = 3, v034 = 4, v035 = 0, v036 = 1, v037 = 2, v038 = 3, v039 = 4;
int v040 = 0, v041 = 1, v042 = 2, v043 = 3, v044 = 4, v045 = 0, v046 = 1, v047 = 2;
int v048 = 3, v049 = 4, v050 = 0, v051 = 1, v052 = 2, v053 = 3, v054 = 4, v055 = 0;
int v056 = 1, v057 = 2, v058 = 3, v059 = 4, v060 = 0, v061 = 1, v062 = 2, v063 = 3;
int v064 = 4, v065 = 0, v066 = 1, v067 = 2, v068 = 3, v069 = 4, v070 = 0, v071 = 1;
int v072 = 2, v073 = 3, v074 = 4, v075 = 0, v076 = 1, v077 = 2, v078 = 3, v079 = 4;
int v080 = 0, v081 = 1, v082 = 2, v083 = 3, v084 = 4, v085 = 0, v086 = 1, v087 = 2;
int v088 = 3, v089 = 4, v090 = 0, v091 = 1, v092 = 2, v093 = 3, v094 = 4, v095 = 0;
int v096 = 1, v097 = 2, v098 = 3, v099 = 4, v100 = 0, v101 = 1, v102 = 2, v103 = 3;
int v104 = 4, v105 = 0, v106 = 1, v107 = 2, v108 = 3, v109 = 4, v110 = 0, v111 = 1;
int v112 = 2, v113 = 3, v114 = 4, v115 = 0, v116 = 1, v117 = 2, v118 = 3, v119 = 4;
int v120 = 0, v121 = 1, v122 = 2, v123 = 3, v124 = 4, v125 = 0, v126 = 1, v127 = 2;
int v128 = 3, v129 = 4, v130 = 0, v131 = 1, v132 = 2, v133 = 3, v134 = 4, v135 = 0;

#define SUMV \
    s += v000 + v001 + v002 + v003 + v004 + v005 + v006 + v007; \
    s += v008 + v009 + v010 + v011 + v012 + v013 + v014 + v015; \
    s += v016 + v017 + v018 + v019 + v020 + v021 + v022 + v023; \
    s += v024 + v025 + v026 + v027 + v028 + v029 + v030 + v031; \
    s += v032 + v033 + v034 + v035 + v036 + v037 + v038 + v039; \
    s += v040 + v041 + v042 + v043 + v044 + v045 + v046 + v047; \
    s += v048 + v049 + v050 + v051 + v052 + v053 + v054 + v055; \
    s += v056 + v057 + v058 + v059 + v060 + v061 + v062 + v063; \
    s += v064 + v065 + v066 + v067 + v068 + v069 + v070 + v071; \
    s += v072 + v073 + v074 + v075 + v076 + v077 + v078 + v079; \
    s += v080 + v081 + v082 + v083 + v084 + v085 + v086 + v087; \
    s += v088 + v089 + v090 + v091 + v092 + v093 + v094 + v095; \
    s += v096 + v097 + v098 + v099 + v100 + v101 + v102 + v103; \
    s += v104 + v105 + v106 + v107 + v108 + v109 + v110 + v111; \
    s += v112 + v113 + v114 + v115 + v116 + v117 + v118 + v119; \
    s += v120 + v121 + v122 + v123 + v124 + v125 + v126 + v127; \
    s += v128 + v129 + v130 + v131 + v132 + v133 + v134 + v135;

static inline int rdlong(int x)
{
    return x + LONGG;
}

static inline int rdlim(int x)
{
    return x + lim;
}

static int none(int n)
{
    int s = 0;
    SUMV
    s += rdlong(n) + rdlim(n);
    return s;
}

static int sib(int n)
{
    int s = 0;
    {
        int LONGG = 100;
        int lim = 200;
        s += LONGG + lim;
    }
    SUMV
    s += rdlong(n) + rdlim(n);
    return s;
}

static int hide(int n)
{
    int s = 0;
    int LONGG = 100;
    int lim = 200;
    SUMV
    s += rdlong(n) + rdlim(n) + LONGG + lim;
    return s;
}

static int hidenest(int n)
{
    int s = 0;
    SUMV
    {
        int LONGG = 100;
        int lim = 200;
        s += rdlong(n) + rdlim(n) + LONGG + lim;
    }
    return s;
}

int main(void)
{
    printf("%d %d %d %d\n", none(1), sib(2), hide(3), hidenest(4));
    return 0;
}
