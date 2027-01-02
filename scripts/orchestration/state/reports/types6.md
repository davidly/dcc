# Landing 6: sizeof from the type table

- `sizeof` asks the type table for the type of the operand or of the type name (`ct_grouped_name_size`,
  `ct_deref_size`, `ct_object_size`, `ast_size_type`). The row and dimension fields are no longer read for it.
- Fixed: BUG-390, BUG-439 (struct members keep 13 dimensions, not 4) and BUG-445 (`char (*[3])[7]` as a type name).
  The diagnostic fixture for members moved from 5 to 13 dimensions.
- BUG-447 (rows of a struct defined after the pointer) and BUG-448 (`sizeof "a" "b"`) are recorded, not fixed.
- A kernel of wumpus is matched again, so that no performance row rises (outside the listed scope).
- A syntax error inside nested unsized names took exponential time (`types68-review.md`); fixed here.
- Reviews: `types6-review1.md`, `types68-review.md` (NON-BLOCKING ONLY).
