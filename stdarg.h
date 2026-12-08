/* stdarg.h - minimal C89 stdarg support for dcc */
#ifndef _STDARG_H
#define _STDARG_H

/** Variadic argument cursor that walks the caller's stack frame. */
typedef char *va_list;

/** Start reading variadic arguments after the named parameter last. */
#define va_start(ap,last) __va_start(ap,last)
/** Fetch the next variadic argument as type. */
#define va_arg(ap,type)   __va_arg(ap,type)
/** Finish reading variadic arguments. */
#define va_end(ap)        __va_end(ap)
/** Copy the cursor src to dest, so both continue from the same argument. */
#define va_copy(dest,src) __va_copy(dest,src)

#endif /* _STDARG_H */
