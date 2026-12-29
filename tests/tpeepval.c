/* Shapes dccpeep's register-value and loop-rotation passes rewrite, and the
 * ones they must leave alone. Every expected value was checked with a host
 * compiler. */
#include <stdio.h>
#include <stdint.h>

extern uint16_t __fastcall scale3( uint16_t x );
extern uint16_t __fastcall weigh( uint16_t a, uint16_t b, uint16_t c );

#asm
        public _scale3
_scale3:
        ld      d,h
        ld      e,l
        add     hl,hl
        add     hl,de
        ret

        ; a in HL, b in DE, c in BC -> a*2 + b + c
        public _weigh
_weigh:
        add     hl,hl
        add     hl,de
        add     hl,bc
        ret
#endasm

struct Node { int key; int count; unsigned char tag; struct Node *next; };

static int failures;
static int word_a, word_b;
static volatile int ticks;
static unsigned char bytes[ 40 ];
static struct Node nodes[ 4 ];

static void check( const char *name, long got, long want )
{
    if ( got != want )
    {
        printf( "FAIL %s: %ld, expected %ld\n", name, got, want );
        failures++;
    }
}

/* The exchange after an early return is still needed. */
static int early( int *p, int *q )
{
    if ( p == q )
        return -1;
    if ( p > q )
        return *q + 1;
    return *p + 2;
}

static int dispatch( unsigned char op, int v )
{
    switch ( op )
    {
        case 0: return v + 1;
        case 1: return v - 1;
        case 2: return v + v;
        case 3: return -v;
        case 4: return v ^ 0x55;
        case 5: return v >> 1;
        case 6: return v & 0x0f0f;
        default: return 0;
    }
}

/* Loops that run zero times, once and often, with a known and an unknown
 * first test, a continue, a second way out, and a carry into the high byte. */
static int count_up( int from, int to )
{
    int i, n = 0;
    for ( i = from; i < to; i++ )
        n += i;
    return n;
}

static int skip_odd( int n )
{
    int i, sum = 0;
    for ( i = 0; i < n; i++ )
    {
        if ( i & 1 )
            continue;
        sum += i;
    }
    return sum;
}

static int find_byte( unsigned char want, int n )
{
    int i;
    for ( i = 0; i < n; i++ )
        if ( bytes[ i ] == want )
            return i;
    return -1;
}

static unsigned fill_wide( void )
{
    unsigned i, sum = 0;
    for ( i = 0; i < 300; i++ )
        sum += i ^ ( sum << 1 );
    return sum;
}

/* A store through a pointer may change the global just stored. */
static int alias( int *p, int v )
{
    word_a = v;
    word_b = v + 1;
    *p = 100;
    return word_a + word_b;
}

static int volatile_reads( void )
{
    ticks = 5;
    ticks = ticks + 1;
    return ticks + ticks;
}

static int walk( struct Node *n )
{
    int sum = 0;
    while ( n )
    {
        if ( n->tag )
            sum += n->key + n->count;
        n = n->next;
    }
    return sum;
}

static int nested( int rows, int cols )
{
    int r, c, sum = 0;
    for ( r = 0; r < rows; r++ )
        for ( c = 0; c < cols; c++ )
            sum += r * cols + c;
    return sum;
}

int main( void )
{
    int i, pair[ 2 ];

    check( "scale3", scale3( 21 ), 63 );
    check( "weigh", weigh( 10, 5, 3 ), 28 );
    pair[ 0 ] = 7;
    pair[ 1 ] = 9;
    check( "weigh loads", weigh( pair[ 1 ], scale3( pair[ 0 ] ), 2 ), 41 );

    check( "early same", early( pair, pair ), -1 );
    check( "early above", early( pair + 1, pair ), 8 );
    check( "early below", early( pair, pair + 1 ), 9 );

    word_a = 0;
    for ( i = 0; i < 8; i++ )
        word_a += dispatch( (unsigned char) i, 1000 + i );
    check( "dispatch", word_a, 5239 );

    check( "count none", count_up( 5, 5 ), 0 );
    check( "count once", count_up( 5, 6 ), 5 );
    check( "count many", count_up( -3, 200 ), 19894 );
    check( "skip none", skip_odd( 0 ), 0 );
    check( "skip once", skip_odd( 1 ), 0 );
    check( "skip many", skip_odd( 259 ), 16770 );
    check( "wide", fill_wide(), 150 );

    for ( i = 0; i < 40; i++ )
        bytes[ i ] = (unsigned char) ( i * 7 );
    check( "find first", find_byte( 0, 40 ), 0 );
    check( "find last", find_byte( 17, 40 ), 39 );
    check( "find none", find_byte( 4, 40 ), -1 );
    check( "find empty", find_byte( 0, 0 ), -1 );

    check( "alias a", alias( &word_a, 4 ), 105 );
    check( "alias b", alias( &word_b, 4 ), 104 );
    check( "alias none", alias( pair, 4 ), 9 );
    check( "volatile", volatile_reads(), 12 );

    for ( i = 0; i < 4; i++ )
    {
        nodes[ i ].key = i * 300;
        nodes[ i ].count = i + 1;
        nodes[ i ].tag = (unsigned char) ( i != 1 );
        nodes[ i ].next = i < 3 ? &nodes[ i + 1 ] : (struct Node *) 0;
    }
    check( "walk", walk( nodes ), 1508 );
    check( "walk none", walk( (struct Node *) 0 ), 0 );
    check( "nested", nested( 5, 6 ), 435 );
    check( "nested none", nested( 5, 0 ), 0 );

    if ( failures == 0 )
        printf( "tpeepval passed\n" );
    return failures != 0;
}
