/* Fixture for tools/lint/prefixes.py, checked as src/core/macros.h. Its macros
 * are used from src/sim/cases.h, so names declared there through them, and
 * after them, are still checked against cases.h. */
#ifndef CORE_MACROS_H
#define CORE_MACROS_H

#define CORE_EXTERN extern
#define CORE_DECLARE(name) extern int name##_count

#endif
