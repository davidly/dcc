#include <stddef.h>
#include <stdio.h>
#include "dcc.h"
#include "dcc_ast.h"
int main(void){ printf("AstNode %zu row_type@%zu row_ndims@%zu row_dims@%zu\n", sizeof(struct AstNode), offsetof(struct AstNode,row_type), offsetof(struct AstNode,row_ndims), offsetof(struct AstNode,row_dims)); printf("decl_id@%zu hides_enum@%zu sym@%zu\n", offsetof(struct AstNode,decl_id), offsetof(struct AstNode,hides_enum), offsetof(struct AstNode,sym)); printf("Sym %zu\n", sizeof(struct Sym)); return 0;}
