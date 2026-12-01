#ifndef COCO2GO_XROAR_DELEGATE_H
#define COCO2GO_XROAR_DELEGATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DELEGATE_DEFINED(d) ((d).func != NULL)

#define DELEGATE_S0(T)             struct { T (*func)(void *); void *sptr; }
#define DELEGATE_S1(T,T0)          struct { T (*func)(void *, T0); void *sptr; }
#define DELEGATE_S2(T,T0,T1)       struct { T (*func)(void *, T0, T1); void *sptr; }

#define DELEGATE_T0_(N)            delegate_##N
#define DELEGATE_T1_(N,N0)         delegate_##N##_##N0
#define DELEGATE_T2_(N,N0,N1)      delegate_##N##_##N0##_##N1

#define DELEGATE_T0(N)             DELEGATE_T0_(N)
#define DELEGATE_T1(N,N0)          DELEGATE_T1_(N,N0)
#define DELEGATE_T2(N,N0,N1)       DELEGATE_T2_(N,N0,N1)

typedef DELEGATE_S0(void)                    DELEGATE_T0(void);
typedef DELEGATE_S1(void, uint32_t)          DELEGATE_T1(void, uint32);
typedef DELEGATE_S2(void, bool, uint16_t)    DELEGATE_T2(void, bool, uint16);
typedef DELEGATE_S1(bool, int)               DELEGATE_T1(bool, int);
typedef DELEGATE_S2(void, int, bool)         DELEGATE_T2(void, int, bool);
typedef DELEGATE_S1(uint32_t, int)           DELEGATE_T1(uint32, int);
typedef DELEGATE_S2(void, int, uint32_t)     DELEGATE_T2(void, int, uint32);

#define DELEGATE_INIT(f,s)         { (f), (s) }
#define DELEGATE_AS0(N,f,s)        ((DELEGATE_T0(N))DELEGATE_INIT(f,s))
#define DELEGATE_AS1(N,N0,f,s)     ((DELEGATE_T1(N,N0))DELEGATE_INIT(f,s))
#define DELEGATE_AS2(N,N0,N1,f,s)  ((DELEGATE_T2(N,N0,N1))DELEGATE_INIT(f,s))

static inline void delegate_void_default_bool_uint16(void *s, bool a, uint16_t b) {
    (void)s; (void)a; (void)b;
}

#define DELEGATE_DEFAULT2(N,N0,N1) DELEGATE_AS2(N, N0, N1, delegate_##N##_default_##N0##_##N1, NULL)

#define DELEGATE_CALL0(d)          ((d).func((d).sptr))
#define DELEGATE_CALLN(d,...)      ((d).func((d).sptr, __VA_ARGS__))
#define DELEGATE_SAFE_CALL0(d)     do { if ((d).func) { DELEGATE_CALL0((d)); } } while (0)
#define DELEGATE_SAFE_CALLN(d,...) do { if ((d).func) { DELEGATE_CALLN((d), __VA_ARGS__); } } while (0)

#define DELEGATE_GET_CALL(_1,_2,_3,_4,_5,_6,_7,NAME,...) NAME
#define DELEGATE_CALL(...)      DELEGATE_GET_CALL(__VA_ARGS__, DELEGATE_CALLN, DELEGATE_CALLN, DELEGATE_CALLN, DELEGATE_CALLN, DELEGATE_CALLN, DELEGATE_CALLN, DELEGATE_CALL0, DUMMY)(__VA_ARGS__)
#define DELEGATE_SAFE_CALL(...) DELEGATE_GET_CALL(__VA_ARGS__, DELEGATE_SAFE_CALLN, DELEGATE_SAFE_CALLN, DELEGATE_SAFE_CALLN, DELEGATE_SAFE_CALLN, DELEGATE_SAFE_CALLN, DELEGATE_SAFE_CALLN, DELEGATE_SAFE_CALL0, DUMMY)(__VA_ARGS__)

#endif
