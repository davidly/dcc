/* A later declaration of the same block does not declare the operand. */
int f(void)
{
    {
        return sizeof late;
        int late;
    }
}
