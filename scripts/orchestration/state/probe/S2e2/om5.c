/**
 */
#include <stdbool.h>
#include <stdint.h>
static void check(int condition, const char *name)
{
    if (!condition) {
    }
}
union ByteFloat {
    unsigned char bytes[4];
};
enum MessageKind {
    MESSAGE_TEXT,
    MESSAGE_CODE
};
struct Message {
    enum MessageKind kind;
    union {
        char text[8];
    };
};
static void check_union_initializers(void)
{
    struct Message messages[2] = {
    };
}
struct Counter {
    union {
        struct {
            unsigned value : 12;
        };
    };
};
static void increment(struct Counter *counter)
{
    if (counter->value == 4095) {
    }
}
static void check_bitfield_store(void)
{
}
static unsigned hash2(const char *text)
{
}
static void add_word(unsigned char *bits, const char *text)
{
    check(maybe_has_word(bits, "GAMMA") &&
          !maybe_has_word(bits, "DELTA"), "double logical not lifetime");
}
static void hex_dump(const uint8_t *data, int length, char *out, int capacity)
{
    int position = 0;
}
static bool can_jump(int count, const int jumps[count])
{
    int reach = 0;
}
static int diagonal_sum(int size, const int values[size][3])
{
    int total = 0;
}
static long local_long_vla_sum(int count)
{
}
static void check_for_scope_and_vlas(void)
{
    uint8_t data[4] = { 0xde, 0xad, 0xbe, 0xef };
    char out[16];
    int reachable[6] = { 2, 3, 1, 1, 4, 0 };
    int blocked[5] = { 3, 2, 1, 0, 4 };
    int matrix[3][3] = {
    };
    int outer = 73;
    int sum = 0;
    check(out[0] == 'D' && out[1] == 'E' &&
          out[6] == 'E' && out[7] == 'F', "compound for condition");
    check(can_jump(6, reachable) && !can_jump(5, blocked),
          "VLA parameter and compound for condition");
    for (int outer = 0, end = 4;
         outer < end && sum < 10;
         ++outer)
        sum += outer;
    check(outer == 73 && sum == 6, "for declaration scope boundary");
}
enum JobKind {
    JOB_COPY,
    JOB_DELETE
};
struct Job {
    enum JobKind kind;
    union {
        struct {
            int source;
            int target;
        };
        int file;
    };
};
static void check_local_global_name_collision(void)
{
    struct Job copy = { JOB_COPY, { .source = 2, .target = 9 } };
    struct Job remove = { JOB_DELETE, { .file = 7 } };
    check(copy.source == 2 && copy.target == 9 &&
          remove.kind == JOB_DELETE && remove.file == 7,
          "local and global name collision");
}
int main(void)
{
    check_for_scope_and_vlas();
}