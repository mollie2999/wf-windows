/*
 * Clean-room minimal C ABI declarations for the Adobe AIR Flash Runtime Extensions
 * (FRE) interface, covering only the types and symbols referenced by wf-windows ANEs
 * when building without an external AIR SDK include directory (e.g. CI).
 *
 * When FlashRuntimeExtensions.h from the AIR SDK is available on the include path,
 * fre_helpers.h includes that header instead.
 */
#ifndef WF_FRE_COMPAT_H
#define WF_FRE_COMPAT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *FREContext;
typedef void *FREObject;

typedef FREObject (*FREFunction)(
    FREContext ctx,
    void *functionData,
    uint32_t argc,
    FREObject argv[]
);

typedef struct FRENamedFunction_ {
    const uint8_t *name;
    void *functionData;
    FREFunction function;
} FRENamedFunction;

typedef void (*FREContextInitializer)(
    void *extData,
    const uint8_t *ctxType,
    FREContext ctx,
    uint32_t *numFunctionsToSet,
    const FRENamedFunction **functionsToSet
);

typedef void (*FREContextFinalizer)(FREContext ctx);

typedef void (*FREInitializer)(
    void **extDataToSet,
    FREContextInitializer *ctxInitializerToSet,
    FREContextFinalizer *ctxFinalizerToSet
);

typedef void (*FREFinalizer)(void *extData);

typedef enum {
    FRE_OK = 0,
    FREResult_ENUMPADDING = 0xfffff
} FREResult;

FREResult FREGetObjectAsInt32(FREObject object, int32_t *value);
FREResult FREGetObjectAsUint32(FREObject object, uint32_t *value);
FREResult FREGetObjectAsDouble(FREObject object, double *value);
FREResult FREGetObjectAsBool(FREObject object, uint32_t *value);
FREResult FREGetObjectAsUTF8(FREObject object, uint32_t *length, const uint8_t **value);

FREResult FRENewObjectFromInt32(int32_t value, FREObject *object);
FREResult FRENewObjectFromUint32(uint32_t value, FREObject *object);
FREResult FRENewObjectFromDouble(double value, FREObject *object);
FREResult FRENewObjectFromBool(uint32_t value, FREObject *object);
FREResult FRENewObjectFromUTF8(uint32_t length, const uint8_t *value, FREObject *object);

FREResult FRENewObject(
    const uint8_t *className,
    uint32_t argc,
    FREObject argv[],
    FREObject *object,
    FREObject *thrownException
);
FREResult FREGetObjectProperty(
    FREObject object,
    const uint8_t *propertyName,
    FREObject *propertyValue,
    FREObject *thrownException
);

FREResult FREGetArrayLength(FREObject arrayOrVector, uint32_t *length);
FREResult FRESetArrayLength(FREObject arrayOrVector, uint32_t length);
FREResult FREGetArrayElementAt(FREObject arrayOrVector, uint32_t index, FREObject *value);
FREResult FRESetArrayElementAt(FREObject arrayOrVector, uint32_t index, FREObject value);

/* BitmapData access (used by the share ANE stub to save the profile card as PNG). */
typedef struct {
    uint32_t  width;
    uint32_t  height;
    uint32_t  hasAlpha;        /* non-zero: ARGB32, otherwise _RGB32 */
    uint32_t  isPremultiplied; /* non-zero: color values premultiplied by alpha */
    uint32_t  lineStride32;    /* line stride in 32-bit values */
    uint32_t  isInvertedY;     /* non-zero: last row of pixels starts at bits32 */
    uint32_t *bits32;
} FREBitmapData2;

FREResult FREAcquireBitmapData2(FREObject object, FREBitmapData2 *descriptorToSet);
FREResult FREReleaseBitmapData(FREObject object);

FREResult FREDispatchStatusEventAsync(
    FREContext ctx,
    const uint8_t *code,
    const uint8_t *level
);

#ifdef __cplusplus
}
#endif

#endif
