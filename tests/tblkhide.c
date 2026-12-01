/* BUG-099: block-scope uses bind to the innermost declaration and type. */
#include <stdint.h>
#include <stdio.h>

struct pair { int16_t m; };

static int16_t table[4] = { 1, 2, 3, 4 };
static struct pair record = { 7 };
static float ratio = 2.5f;
static int32_t wide = 5;
static int16_t word = 3;
static int16_t increment(int16_t n) { return n + 1; }
static int16_t *pointer = &word;
static int16_t (*callback)(int16_t) = increment;
static int16_t (*callbacks[2])(int16_t) = { increment, increment };

static int16_t hides_array(int16_t n) { { uint8_t table = n; table += 4; return table; } }
static int16_t hides_struct(int16_t n) { { uint8_t record = n; record += 4; return record; } }
static int16_t hides_float(int16_t n) { { uint8_t ratio = n; ratio += 4; return ratio; } }
static int16_t hides_local_array(int16_t n)
{
    int16_t values[2] = { 5, 6 };

    { uint8_t values = n; values += 4; return values; }
}
static int16_t hides_struct_parameter(int16_t n, struct pair p)
{
    { uint8_t p = n; p += 4; return p; }
}
static int16_t float_hides_word(int16_t n) { { float word = n; word += 4.5f; return (int16_t)(word * 2.0f); } }
static int16_t size_of_hiding_byte(void) { { int8_t wide = 1; return (int16_t)sizeof(wide); } }
static int16_t size_of_hiding_local(void)
{
    int32_t count = 2;

    { int8_t count = 1; return (int16_t)sizeof(count); }
}

static int16_t hides_pointers_and_function(int16_t n)
{
    {
        uint8_t pointer = n, callback = n;
        uint8_t callbacks = n, increment = n;

        pointer = 2;
        callback = 3;
        callbacks = 4;
        increment = 5;
        return pointer + callback + callbacks + increment;
    }
}

static int16_t nested_bindings(void)
{
    int16_t result = 0;

    { int16_t value = wide; result += value + sizeof(wide); }
    { int8_t wide = 1; { int16_t wide = 2; result += sizeof(wide); } result += sizeof(wide); }
    { int16_t (*wide)(int16_t) = increment; result += wide(1); }
    return result;
}

/* controls */
static int16_t same_type(int16_t n) { { int16_t word = n; word += 4; return word; } }
static int16_t hides_nothing(int16_t n) { { uint8_t fresh = n; fresh += 4; return (int16_t)(fresh + sizeof(fresh)); } }
static int16_t byte_hides_word(int16_t n) { { uint8_t word = n; word += 4; return word; } }

int main(void)
{
    struct pair p = { 9 };

    printf("hides array %d\n", hides_array(2));
    printf("hides struct %d\n", hides_struct(2));
    printf("hides float %d\n", hides_float(2));
    printf("hides local array %d\n", hides_local_array(2));
    printf("hides struct parameter %d\n", hides_struct_parameter(2, p));
    printf("float hides word %d\n", float_hides_word(2));
    printf("size of hiding byte %d\n", size_of_hiding_byte());
    printf("size of hiding local %d\n", size_of_hiding_local());
    printf("hides pointers and function %d\n", hides_pointers_and_function(1));
    printf("nested bindings %d\n", nested_bindings());
    printf("same type %d\n", same_type(2));
    printf("hides nothing %d\n", hides_nothing(2));
    printf("byte hides word %d\n", byte_hides_word(2));
    printf("outer objects %d %d %d %d %d\n", table[0], record.m, (int16_t)(ratio * 2.0f),
           (int16_t)wide, word);
    printf("outer pointers and function %d %d %d %d\n", *pointer, callback(2),
           callbacks[1](2), increment(2));
    return 0;
}
