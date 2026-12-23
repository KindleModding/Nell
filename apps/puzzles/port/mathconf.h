/* What uClibc's own build would define for its maths functions */
#ifndef MATHCONF_H
#define MATHCONF_H
#include <features.h>
#include <endian.h>
#include <sys/types.h>
#define attribute_hidden
#define libm_hidden_proto(x)
#define libm_hidden_def(x)
#define libm_hidden_weak(x)
#define strong_alias(a, b)
#define weak_alias(a, b)
#define strong_alias_untyped(a, b)
#define weak_alias_untyped(a, b)
#endif
