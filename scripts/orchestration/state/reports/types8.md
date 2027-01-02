# Landing 8: old type representation, what could be deleted

- Deleted: `Sym.has_addr_cache`, `Sym.addr_cache_offset`, the table `g_addr_cache_arrays` and their code. No reader.
  Output identical over `tests/`, with and without `-g`.
- Kept: the 2-byte frame slot after an array named three times or more. Nothing reads it, but removing it makes 39 rows
  rise (tnarrow 52551 -> 83835 cycles) and 20 fall: the recorded MIR kernels compare frame offsets
  (`dcc_mir_kview.c`, `secondary_offset`, `declared_offsets`). To remove it, the kernels must be recorded again
  or compare offsets relative to the frame.
- Not deleted: `g_typedef_*`, `g_ptr_array_*`, `g_funcptr_*`. They are still read. The audit still finds members whose
  older fields do not say what the type row says, and 5 members of unknown type (structs defined inside `sizeof` in
  an array bound, `ttagbind.c:19-21`).
