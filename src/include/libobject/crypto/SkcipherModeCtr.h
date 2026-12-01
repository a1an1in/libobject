#ifndef __SkcipherModeCtr_H__
#define __SkcipherModeCtr_H__

#include <stdio.h>
#include <libobject/core/Obj.h>
#include <libobject/crypto/SkcipherMode.h>

typedef struct SkcipherModeCtr_s SkcipherModeCtr;

struct SkcipherModeCtr_s{
    SkcipherMode parent;

    int (*construct)(SkcipherModeCtr *,char *);
    int (*deconstruct)(SkcipherModeCtr *);

    /*virtual methods reimplement*/
    int (*set)(SkcipherModeCtr *ak, char *attrib, void *value);
    void *(*get)(SkcipherModeCtr *, char *attrib);
    int (*create)(SkcipherModeCtr *, char *sub_algo, SkcipherAlgo *algo);
};

#endif
