/* A later declaration of the same block does not declare the operand. */
int g(void)
{
    {
        return sizeof late[1] + sizeof (short);
        char late[4];
    }
}
